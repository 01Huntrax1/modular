#pragma once

#include <cmath>
#include <cstdint>

namespace mod
{
constexpr float kPi = 3.14159265358979323846f;
constexpr float kTwoPi = 6.28318530717958647692f;

/** 0 V == C4 (MIDI-Note 60). */
constexpr float kC4Hz = 261.6255653f;

template <typename T>
inline T clampv (T v, T lo, T hi) { return v < lo ? lo : (v > hi ? hi : v); }

/** Glaettet Knicke (z. B. Dreieck), analog zu polyBlep fuer Spruenge. */
inline float polyBlamp (float t, float dt)
{
    if (t < dt)        { t = t / dt - 1.0f;          return -t * t * t / 3.0f; }
    if (t > 1.0f - dt) { t = (t - 1.0f) / dt + 1.0f; return t * t * t / 3.0f; }
    return 0.0f;
}

/** Bandbegrenztes Dreieck: -1 bei t = 0, +1 bei t = 0.5. */
inline float blTriangle (float t, float dt)
{
    float t2 = t + 0.5f; if (t2 >= 1.0f) t2 -= 1.0f;
    const float tri = 1.0f - 4.0f * std::abs (t - 0.5f);
    return dt > 0.0f ? tri + 4.0f * dt * (polyBlamp (t, dt) - polyBlamp (t2, dt)) : tri;
}

inline float polyBlep (float t, float dt)
{
    if (t < dt)
    {
        t /= dt;
        return t + t - t * t - 1.0f;
    }
    if (t > 1.0f - dt)
    {
        t = (t - 1.0f) / dt;
        return t * t + t + t + 1.0f;
    }
    return 0.0f;
}

/** Einpoliger Glaetter fuer Parameter. */
struct Smooth
{
    float z = 0.0f, a = 1.0f;
    bool init = false;

    void setTime (float ms, double sr)
    {
        a = ms <= 0.0f ? 1.0f : 1.0f - std::exp (-1.0f / (0.001f * ms * (float) sr));
    }

    void snap (float v) { z = v; init = true; }

    float next (float target)
    {
        if (! init) { z = target; init = true; }
        z += a * (target - z);
        return z;
    }
};

struct Rng
{
    uint32_t s = 0x12345678u;

    float white()
    {
        s ^= s << 13;
        s ^= s >> 17;
        s ^= s << 5;
        return (float) (int32_t) s * (1.0f / 2147483648.0f);
    }
};

/** Schmitt-Trigger fuer Gate/Clock-Eingaenge. */
struct EdgeDetector
{
    bool high = false;

    /** true bei steigender Flanke. */
    bool rising (float v)
    {
        const bool now = high ? v > 0.3f : v > 0.6f;
        const bool r = now && ! high;
        high = now;
        return r;
    }
};

/** Kurzer Impuls (1 ms) fuer Trigger-Ausgaenge. */
struct PulseGen
{
    int left = 0;

    void trigger (double sr) { left = left > 0 ? left : (int) (0.001 * sr) + 1; if (left < 1) left = 1; }
    bool process() { const bool r = left > 0; if (left > 0) --left; return r; }
};

inline int floorDiv (int a, int b) { int q = a / b; return (a % b != 0 && ((a < 0) != (b < 0))) ? q - 1 : q; }
inline int floorMod (int a, int b) { return a - floorDiv (a, b) * b; }
} // namespace mod
