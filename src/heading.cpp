// Finds the car's transform in memory so drift can be measured against the
// car's nose instead of the (lagging) game camera.
//
// While the car drives straight, its forward axis matches the travel direction.
// We walk memory reachable from the camera object (the object itself, then up to
// two pointer hops) looking for a 4x4 transform sitting near the look-at target
// whose horizontal axis lines up with the velocity. A pointer path that keeps
// matching on several straight stretches in different directions is accepted.
#include "dronecam.h"
#include <string.h>
#include <stdio.h>

bool SafeRead(const void* src, void* dst, size_t n)
{
    __try {
        memcpy(dst, src, n);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

namespace {

struct Path {
    int depth;   // 0: matrix in the camera object, 1-2: pointer hops
    int off0;    // depth >= 1: pointer at obj + off0
    int off1;    // depth == 2: pointer at p1 + off1
    int moff;    // matrix offset in the final block (relative to obj for depth 0)
    int row;     // which row is the car's forward axis
    int sign;    // +1 or -1
};

bool SamePath(const Path& a, const Path& b)
{
    return a.depth == b.depth && a.off0 == b.off0 && a.off1 == b.off1 &&
           a.moff == b.moff && a.row == b.row && a.sign == b.sign;
}

struct Candidate {
    Path path;
    int passes, lastPass;
    float yaw0;
    bool diverse;
};

struct Block {
    const unsigned char* base;
    int depth, off0, off1;
};

const int kDepth0Before = 0x200, kDepth0Size = 0xA00;
const int kBlockSize = 0x800, kPtrScan = 0x400;
const int kQueueCap = 1 << 16, kVisitedCap = 1 << 17, kCandCap = 256;
const int kBlocksPerFrame = 160;

Block g_queue[kQueueCap];
int g_qHead, g_qTail;
unsigned long g_visited[kVisitedCap];
Candidate g_cand[kCandCap];
int g_candCount, g_passId;
bool g_passActive;
int g_cooldown;  // straight-driving frames to wait between passes
double g_passFrames;

bool g_found;
Path g_path;
int g_lostFrames;
char g_desc[160] = "searching";

bool Visit(unsigned long v)
{
    unsigned long h = (v >> 2) * 2654435761u;
    for (int i = 0; i < 64; ++i) {
        unsigned long& slot = g_visited[(h + i) & (kVisitedCap - 1)];
        if (slot == v) return false;
        if (slot == 0) { slot = v; return true; }
    }
    return false;
}

bool PlausiblePtr(unsigned long v) { return v >= 0x10000 && v < 0x7FFE0000 && (v & 3) == 0; }

// 4x4 rigid transform (rows unit and orthogonal, w column 0 0 0 1) near the target.
bool IsTransform(const float* m, V3 T, float maxDist)
{
    if (fabsf(m[3]) > 1e-4f || fabsf(m[7]) > 1e-4f || fabsf(m[11]) > 1e-4f || fabsf(m[15] - 1.0f) > 1e-4f)
        return false;
    V3 r0 = Load(m), r1 = Load(m + 4), r2 = Load(m + 8), p = Load(m + 12);
    if (!Finite(r0) || !Finite(r1) || !Finite(r2) || !Finite(p)) return false;
    if (fabsf(Dot(r0, r0) - 1) > 0.04f || fabsf(Dot(r1, r1) - 1) > 0.04f || fabsf(Dot(r2, r2) - 1) > 0.04f) return false;
    if (fabsf(Dot(r0, r1)) > 0.03f || fabsf(Dot(r0, r2)) > 0.03f || fabsf(Dot(r1, r2)) > 0.03f) return false;
    V3 d = p - T;
    return sqrtf(d.x * d.x + d.z * d.z) < maxDist && fabsf(d.y) < maxDist;
}

bool ReadPathMatrix(const unsigned char* obj, const Path& p, float* m)
{
    const unsigned char* base = obj;
    unsigned long ptr;
    if (p.depth >= 1) {
        if (!SafeRead(obj + p.off0, &ptr, 4) || !PlausiblePtr(ptr)) return false;
        base = (const unsigned char*)ptr;
    }
    if (p.depth >= 2) {
        if (!SafeRead(base + p.off1, &ptr, 4) || !PlausiblePtr(ptr)) return false;
        base = (const unsigned char*)ptr;
    }
    return SafeRead(base + p.moff, m, 64);
}

float RowYaw(const float* m, int row, int sign)
{
    const float* r = m + row * 4;
    return atan2f(r[0] * sign, r[2] * sign);
}

void Enqueue(const unsigned char* base, int depth, int off0, int off1)
{
    int next = (g_qTail + 1) & (kQueueCap - 1);
    if (next == g_qHead) return;
    g_queue[g_qTail].base = base;
    g_queue[g_qTail].depth = depth;
    g_queue[g_qTail].off0 = off0;
    g_queue[g_qTail].off1 = off1;
    g_qTail = next;
}

void StartPass(const unsigned char* obj)
{
    memset(g_visited, 0, sizeof(g_visited));
    g_qHead = g_qTail = 0;
    ++g_passId;
    g_passActive = true;
    g_passFrames = 0;
    Visit((unsigned long)obj);
    Enqueue(obj - kDepth0Before, 0, 0, 0);
}

void Hit(const Path& p, float velYaw)
{
    for (int i = 0; i < g_candCount; ++i) {
        Candidate& c = g_cand[i];
        if (!SamePath(c.path, p)) continue;
        if (c.lastPass != g_passId) {
            c.lastPass = g_passId;
            ++c.passes;
            if (fabsf(WrapPi(velYaw - c.yaw0)) > 25.0f * kDeg) c.diverse = true;
        }
        return;
    }
    if (g_candCount >= kCandCap) return;
    Candidate& c = g_cand[g_candCount++];
    c.path = p;
    c.passes = 1;
    c.lastPass = g_passId;
    c.yaw0 = velYaw;
    c.diverse = false;
}

void ScanBlock(const unsigned char* obj, const Block& b, V3 T, V3 dir, float velYaw)
{
    static unsigned char buf[kDepth0Size];
    int size = b.depth == 0 ? kDepth0Size : kBlockSize;
    if (!SafeRead(b.base, buf, size)) {
        size = 0x100;  // block may run into an unmapped page; try a small piece
        if (!SafeRead(b.base, buf, size)) return;
    }
    for (int i = 0; i + 64 <= size; i += 4) {
        const float* m = (const float*)(buf + i);
        if (*(const unsigned long*)(buf + i + 60) != 0x3F800000) continue;  // w == 1.0f exactly
        if (!IsTransform(m, T, 3.0f)) continue;
        bool upFound = false;
        for (int r = 0; r < 3; ++r) if (fabsf(m[r * 4 + 1]) > 0.9f) upFound = true;
        if (!upFound) continue;
        for (int r = 0; r < 3; ++r) {
            V3 h = { m[r * 4], 0.0f, m[r * 4 + 2] };
            if (fabsf(m[r * 4 + 1]) > 0.25f || Len(h) < 0.5f) continue;
            float d = Dot(Norm(h), dir);
            if (fabsf(d) < 0.985f) continue;
            Path p;
            p.depth = b.depth; p.off0 = b.off0; p.off1 = b.off1;
            p.moff = b.depth == 0 ? (int)((b.base + i) - obj) : i;
            p.row = r; p.sign = d > 0 ? 1 : -1;
            Hit(p, velYaw);
        }
    }
    if (b.depth >= 2) return;
    int scan = size < kPtrScan ? size : kPtrScan;
    if (b.depth == 0) scan = size;
    for (int i = 0; i + 4 <= scan; i += 4) {
        unsigned long v = *(const unsigned long*)(buf + i);
        if (!PlausiblePtr(v) || !Visit(v)) continue;
        if (b.depth == 0) Enqueue((const unsigned char*)v, 1, (int)((b.base + i) - obj), 0);
        else Enqueue((const unsigned char*)v, 2, b.off0, i);
    }
}

void Describe(const Path& p)
{
    if (p.depth == 0)
        _snprintf(g_desc, sizeof(g_desc), "cam%+#x row %d sign %+d", p.moff, p.row, p.sign);
    else if (p.depth == 1)
        _snprintf(g_desc, sizeof(g_desc), "[cam%+#x]+%#x row %d sign %+d", p.off0, p.moff, p.row, p.sign);
    else
        _snprintf(g_desc, sizeof(g_desc), "[[cam%+#x]+%#x]+%#x row %d sign %+d", p.off0, p.off1, p.moff, p.row, p.sign);
}

void TryAccept()
{
    int best = -1;
    for (int i = 0; i < g_candCount; ++i) {
        const Candidate& c = g_cand[i];
        if (c.passes < 3 || !c.diverse) continue;
        if (best < 0) { best = i; continue; }
        const Candidate& b = g_cand[best];
        if (c.path.depth < b.path.depth || (c.path.depth == b.path.depth && c.passes > b.passes)) best = i;
    }
    if (best < 0) return;
    g_found = true;
    g_path = g_cand[best].path;
    g_lostFrames = 0;
    Describe(g_path);
    Log("heading: car transform found at %s (%d candidates)", g_desc, g_candCount);
    int listed = 0;
    for (int i = 0; i < g_candCount && listed < 12; ++i) {
        if (g_cand[i].passes < 2) continue;
        Path keep = g_path;
        Describe(g_cand[i].path);
        Log("heading:   candidate %s passes %d diverse %d", g_desc, g_cand[i].passes, g_cand[i].diverse);
        g_path = keep;
        ++listed;
    }
    Describe(g_path);
}

}  // namespace

void Heading_Reset()
{
    g_found = false;
    g_passActive = false;
    g_candCount = 0;
    g_lostFrames = 0;
    _snprintf(g_desc, sizeof(g_desc), "searching");
}

const char* Heading_Describe() { return g_found ? g_desc : "searching"; }

bool Heading_Update(const unsigned char* obj, V3 T, V3 vel, float speed, float velYawRate, float* carYaw)
{
    if (g_found) {
        float m[16];
        if (ReadPathMatrix(obj, g_path, m) && IsTransform(m, T, 4.0f)) {
            g_lostFrames = 0;
            *carYaw = RowYaw(m, g_path.row, g_path.sign);
            return true;
        }
        if (++g_lostFrames > 30) {
            Log("heading: lost car transform at %s, searching again", g_desc);
            Heading_Reset();
        }
        return false;
    }

    bool straight = speed > 10.0f && fabsf(velYawRate) < 3.0f * kDeg;
    if (!straight) return false;
    if (!g_passActive) {
        if (g_cooldown > 0) { --g_cooldown; return false; }
        StartPass(obj);
    }

    V3 dir = { vel.x, 0.0f, vel.z };
    dir = Norm(dir);
    float velYaw = atan2f(vel.x, vel.z);
    for (int n = 0; n < kBlocksPerFrame && g_qHead != g_qTail; ++n) {
        Block b = g_queue[g_qHead];
        g_qHead = (g_qHead + 1) & (kQueueCap - 1);
        ScanBlock(obj, b, T, dir, velYaw);
    }
    if (++g_passFrames > 3600 || g_qHead == g_qTail) {
        g_passActive = false;
        g_cooldown = 120;
        if (g_passId <= 2 || g_passId % 50 == 0)
            Log("heading: pass %d done, %d candidates", g_passId, g_candCount);
        TryAccept();
    }
    return false;
}
