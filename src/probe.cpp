// Diagnostic: a hardware write breakpoint on the "gameplay camera active" flag of the camera
// object. Whenever game code changes that byte (crash camera, water reset, race outro...), the
// vectored exception handler notes the writing instruction and the return addresses on the
// stack; the camera update writes them to the log. Nothing in the game is changed.
#include "dronecam.h"
#include <tlhelp32.h>
#include <stdio.h>
#include <string.h>

namespace {

struct ProbeHit {
    DWORD eip, tid;
    BYTE before, after;
    DWORD stack[8];
    int depth;
};

ProbeHit g_hits[64];
volatile LONG g_head, g_read;
BYTE* volatile g_watch;
BYTE g_last;
unsigned long g_lo, g_hi;
PVOID g_veh;
// 0.30: a second watch (DR1, 4 bytes, every write): which game code writes the sim clock's time scale (the cop
// scene's slow motion was written over at once). The writers seen (by address), how often, the value they wrote
struct Writer { DWORD eip, n, stack[4]; float v; int depth; bool logged; };
Writer g_wr[16];
volatile LONG g_wrN;
DWORD* volatile g_watch2;

bool LooksLikeReturn(DWORD v)
{
    if (v < g_lo + 7 || v >= g_hi) return false;
    unsigned char b[7];
    if (!SafeRead((void*)(v - 7), b, 7)) return false;
    if (b[2] == 0xE8) return true;                                   // call rel32
    if (b[1] == 0xFF && (b[2] & 0x38) == 0x10) return true;          // call [mem] (6 bytes)
    if (b[5] == 0xFF && (b[6] & 0x38) == 0x10) return true;          // call reg (2 bytes)
    if (b[4] == 0xFF && (b[5] & 0x38) == 0x10) return true;          // call [reg+disp8] (3 bytes)
    return false;
}

LONG CALLBACK ProbeHandler(PEXCEPTION_POINTERS ep)
{
    if (ep->ExceptionRecord->ExceptionCode != EXCEPTION_SINGLE_STEP) return EXCEPTION_CONTINUE_SEARCH;
    CONTEXT* c = ep->ContextRecord;
    if (c->Dr6 & 2) {   // (0.30: the second watch)
        c->Dr6 = 0;
        DWORD eip = c->Eip;
        LONG n = g_wrN;
        int k = 0;
        for (; k < n && k < 16; ++k) if (g_wr[k].eip == eip) break;
        if (k == n && n < 16) {
            Writer& w = g_wr[n];
            w.eip = eip; w.n = 0; w.depth = 0; w.logged = false;
            DWORD* sp = (DWORD*)c->Esp;
            for (int i = 0; i < 120 && w.depth < 4; ++i) {
                DWORD v;
                if (!SafeRead(sp + i, &v, 4)) break;
                if (LooksLikeReturn(v)) w.stack[w.depth++] = v;
            }
            InterlockedIncrement(&g_wrN);
        }
        if (k < 16) { ++g_wr[k].n; SafeRead(g_watch2, &g_wr[k].v, 4); }
        return EXCEPTION_CONTINUE_EXECUTION;
    }
    if (!(c->Dr6 & 1)) return EXCEPTION_CONTINUE_SEARCH;
    c->Dr6 = 0;
    BYTE now = 0;
    SafeRead(g_watch, &now, 1);
    if (now != g_last) {
        LONG slot = InterlockedIncrement(&g_head) & 63;
        ProbeHit& h = g_hits[slot];
        h.eip = c->Eip;
        h.tid = GetCurrentThreadId();
        h.before = g_last;
        h.after = now;
        h.depth = 0;
        DWORD* sp = (DWORD*)c->Esp;
        for (int i = 0; i < 160 && h.depth < 8; ++i) {
            DWORD v;
            if (!SafeRead(sp + i, &v, 4)) break;
            if (LooksLikeReturn(v)) h.stack[h.depth++] = v;
        }
        g_last = now;
    }
    return EXCEPTION_CONTINUE_EXECUTION;
}

DWORD WINAPI ArmThread(LPVOID)
{
    DWORD self = GetCurrentThreadId(), pid = GetCurrentProcessId();
    DWORD tids[256];
    int n = 0;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (snap == INVALID_HANDLE_VALUE) return 0;
    THREADENTRY32 te;
    te.dwSize = sizeof(te);
    if (Thread32First(snap, &te)) {
        do {
            if (te.th32OwnerProcessID == pid && te.th32ThreadID != self && n < 256) tids[n++] = te.th32ThreadID;
        } while (Thread32Next(snap, &te));
    }
    CloseHandle(snap);
    // No logging or allocation while a thread is suspended (it may hold a lock we need).
    int armed = 0;
    for (int i = 0; i < n; ++i) {
        HANDLE h = OpenThread(THREAD_GET_CONTEXT | THREAD_SET_CONTEXT | THREAD_SUSPEND_RESUME, FALSE, tids[i]);
        if (!h) continue;
        if (SuspendThread(h) != (DWORD)-1) {
            CONTEXT ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.ContextFlags = CONTEXT_DEBUG_REGISTERS;
            if (GetThreadContext(h, &ctx)) {
                if (g_watch) {
                    ctx.Dr0 = (DWORD)g_watch;
                    ctx.Dr7 = (ctx.Dr7 & ~0x000F0003u) | 0x1u | (0x1u << 16);  // L0, break on write, 1 byte
                }
                if (g_watch2) {
                    ctx.Dr1 = (DWORD)g_watch2;
                    ctx.Dr7 = (ctx.Dr7 & ~0x00F0000Cu) | 0x4u | (0x1u << 20) | (0x3u << 22);  // L1, on write, 4 bytes
                }
                if (SetThreadContext(h, &ctx)) ++armed;
            }
            ResumeThread(h);
        }
        CloseHandle(h);
    }
    Log("probe: write breakpoints on %p / %p armed in %d of %d threads (value now %02X)", g_watch, g_watch2, armed, n, g_last);
    return 0;
}

}  // namespace

void Probe_Arm(void* flagByte, unsigned long textLo, unsigned long textHi)
{
    if (g_watch) return;
    g_watch = (BYTE*)flagByte;
    SafeRead(g_watch, &g_last, 1);
    g_lo = textLo; g_hi = textHi;
    g_veh = AddVectoredExceptionHandler(1, ProbeHandler);
    HANDLE t = CreateThread(NULL, 0, ArmThread, NULL, 0, NULL);
    if (t) CloseHandle(t);
}

// 0.30: watch every write of a dword (the clock's scale); re-arms all threads (both watches)
void Probe_ArmDword(void* addr, unsigned long textLo, unsigned long textHi)
{
    if (g_watch2) return;
    g_watch2 = (DWORD*)addr;
    if (!g_lo) { g_lo = textLo; g_hi = textHi; }
    if (!g_veh) g_veh = AddVectoredExceptionHandler(1, ProbeHandler);
    HANDLE t = CreateThread(NULL, 0, ArmThread, NULL, 0, NULL);
    if (t) CloseHandle(t);
}

void Probe_Drain()
{
    static DWORD lastSum;
    LONG wn = g_wrN;
    for (int k = 0; k < wn && k < 16; ++k) {
        Writer& w = g_wr[k];
        if (w.logged) continue;
        w.logged = true;
        char st[80]; int len = 0; st[0] = 0;
        for (int i = 0; i < w.depth; ++i) len += _snprintf(st + len, sizeof(st) - len, " %08lX", w.stack[i]);
        Log("probe: the clock's scale written by %08lX (value %.4f), calls:%s", w.eip, w.v, st);
    }
    DWORD now = GetTickCount();
    if (wn && now - lastSum > 5000) {
        lastSum = now;
        char b[300]; int len = 0; b[0] = 0;
        for (int k = 0; k < wn && k < 16 && len < 260; ++k) len += _snprintf(b + len, sizeof(b) - len, " %08lX x%lu (%.3f)", g_wr[k].eip, g_wr[k].n, g_wr[k].v);
        Log("probe: the clock's scale writers:%s", b);
    }

    LONG head = g_head;
    if (head - g_read > 64) g_read = head - 64;
    while (g_read < head) {
        ProbeHit h = g_hits[(g_read + 1) & 63];
        ++g_read;
        char st[160];
        int len = 0;
        st[0] = 0;
        for (int i = 0; i < h.depth && len < 140; ++i) len += _snprintf(st + len, sizeof(st) - len, " %08lX", h.stack[i]);
        Log("probe: camera flag %02X -> %02X (gameplay %s) written by %08lX, thread %lu, calls:%s", h.before, h.after,
            (h.after & 8) ? "ON" : "OFF", h.eip, h.tid, st);
    }
}
