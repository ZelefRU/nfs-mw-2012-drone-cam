// Shared math, config and logging for DroneCam.
#pragma once
#include <windows.h>
#include <math.h>
#include <float.h>

struct V3 { float x, y, z; };
inline V3 operator+(V3 a, V3 b) { V3 r = { a.x + b.x, a.y + b.y, a.z + b.z }; return r; }
inline V3 operator-(V3 a, V3 b) { V3 r = { a.x - b.x, a.y - b.y, a.z - b.z }; return r; }
inline V3 operator*(V3 a, float s) { V3 r = { a.x * s, a.y * s, a.z * s }; return r; }
inline float Dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V3 Cross(V3 a, V3 b) { V3 r = { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; return r; }
inline float Len(V3 a) { return sqrtf(Dot(a, a)); }
inline V3 Norm(V3 a) { float l = Len(a); return l > 1e-6f ? a * (1.0f / l) : a; }
inline V3 Load(const float* p) { V3 r = { p[0], p[1], p[2] }; return r; }
inline void Store(float* p, V3 v) { p[0] = v.x; p[1] = v.y; p[2] = v.z; }
inline bool Finite(V3 v) { return _finite(v.x) && _finite(v.y) && _finite(v.z); }

const float kPi = 3.14159265f, kDeg = kPi / 180.0f;
inline float Clamp(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
// (0.25b: never loops forever: a huge or broken angle hung the game at loading in 0.25)
inline float WrapPi(float a)
{
    if (!(a == a) || a > 1e6f || a < -1e6f) return 0.0f;
    if (a > 8 * kPi || a < -8 * kPi) a = fmodf(a, 2 * kPi);
    while (a > kPi) a -= 2 * kPi;
    while (a < -kPi) a += 2 * kPi;
    return a;
}

void Log(const char* fmt, ...);

// Reads memory that may be invalid; returns false instead of crashing.
bool SafeRead(const void* src, void* dst, size_t n);

// Car heading search (heading.cpp).
void Heading_Reset();
// Called once per gameplay frame. Returns true and the car's yaw (atan2(x, z) of
// its forward axis) when a car transform has been found and is still valid.
bool Heading_Update(const unsigned char* camObj, V3 target, V3 vel, float speed, float velYawRate, float* carYaw);
const char* Heading_Describe();
