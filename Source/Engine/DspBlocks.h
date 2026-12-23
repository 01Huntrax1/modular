#pragma once

#include "Dsp.h"

#include <algorithm>
#include <cmath>

namespace mod
{
/** Gemeinsame DSP-Bausteine fuer die System- und Semi-Modular-Module. */
namespace blocks
{
inline float octToHz (float oct) { return kC4Hz * std::exp2 (oct); }

/** Bandbegrenzter Oszillator (PolyBLEP) mit Sync und Pulsbreite. */
struct Vco
{
    double ph = 0.0;
    bool wrapped = false;

    void reset() { ph = 0.0; wrapped = false; }

    void tick (double f, double sr, float pw, bool syncNow,
               float& sine, float& tri, float& saw, float& pulse)
    {
        const double dt = clampv (f / sr, 0.0, 0.45);
        if (syncNow) ph = 0.0;
        ph += dt;
        wrapped = false;
        if (ph >= 1.0) { ph -= 1.0; wrapped = true; }

        const float t = (float) ph, d = (float) dt;
        pw = clampv (pw, 0.05f, 0.95f);

        saw = 2.0f * t - 1.0f - polyBlep (t, d);
        float t2 = t - pw; if (t2 < 0.0f) t2 += 1.0f;
        pulse = (t < pw ? 1.0f : -1.0f) + polyBlep (t, d) - polyBlep (t2, d);
        tri = blTriangle (t, d);
        sine = std::sin (kTwoPi * t);
    }
};

/** ADSR mit analogem Verlauf (exponentiell, Anstieg mit Ueberschwinger-Ziel) und optionalem Delay. */
struct Adsr
{
    enum class St { Idle, Delay, Att, Dec, Sus, Rel };
    St st = St::Idle;
    float v = 0.0f;
    int delayLeft = 0;
    EdgeDetector edge;
    bool gate = false;

    void reset() { st = St::Idle; v = 0.0f; delayLeft = 0; edge = {}; gate = false; }

    float process (float gateIn, float a, float d, float s, float r, float delaySec, double sr)
    {
        const bool g = gateIn > 0.5f;
        if (g && ! gate)
        {
            delayLeft = (int) (delaySec * (float) sr);
            st = delayLeft > 0 ? St::Delay : St::Att;
        }
        else if (! g && gate)
            st = St::Rel;
        gate = g;

        auto coef = [sr] (float t) { return 1.0f - std::exp (-4.6f / (std::max (0.0005f, t) * (float) sr)); };

        switch (st)
        {
            case St::Idle: break;
            case St::Delay:
                if (--delayLeft <= 0) st = St::Att;
                break;
            case St::Att:
            {
                const float k = 1.0f - std::exp (-1.0f / ((std::max (0.0005f, a) / 1.79f) * (float) sr));
                v += (1.2f - v) * k;
                if (v >= 1.0f) { v = 1.0f; st = St::Dec; }
                break;
            }
            case St::Dec:
                v += (s - v) * coef (d);
                if (std::abs (v - s) < 1e-4f) st = St::Sus;
                break;
            case St::Sus: v = s; break;
            case St::Rel:
                v += (0.0f - v) * coef (r);
                if (v < 1e-4f) { v = 0.0f; st = St::Idle; }
                break;
        }
        return v;
    }
};

/** Transistor-Leiter (4 Pole) mit Saettigung. */
struct Ladder
{
    float s[4] = { 0, 0, 0, 0 };
    float last = 0.0f;

    void reset() { s[0] = s[1] = s[2] = s[3] = last = 0.0f; }

    /** Rechnet intern mit doppelter Rate (weniger Verstimmung und Aliasing).
        @return 24-dB-Tiefpass; lp12 liefert den Abgriff nach 2 Polen. */
    float process (float x, float fc, float res, float drive, double sr, float* lp12 = nullptr)
    {
        fc = clampv (fc, 10.0f, 0.4f * (float) sr);
        const float g = 1.0f - std::exp (-kTwoPi * fc / (2.0f * (float) sr));
        const float k = 4.0f * res;
        const float in[2] = { 0.5f * (last + x), x };
        last = x;

        float y = 0.0f, y2 = 0.0f;
        for (float v : in)
        {
            const float u = std::tanh (v * drive - k * s[3]);
            const float t0 = std::tanh (s[0]), t1 = std::tanh (s[1]), t2 = std::tanh (s[2]), t3 = std::tanh (s[3]);
            s[0] += g * (u - t0);
            s[1] += g * (t0 - t1);
            s[2] += g * (t1 - t2);
            s[3] += g * (t2 - t3);
            y += 0.5f * s[3];
            y2 += 0.5f * s[1];
        }

        const float makeup = 1.0f + 0.5f * res;
        if (lp12 != nullptr) *lp12 = y2 * makeup;
        return y * makeup;
    }
};

/** Zustandsvariablenfilter (TPT). */
struct Svf
{
    float ic1 = 0.0f, ic2 = 0.0f;

    void reset() { ic1 = ic2 = 0.0f; }

    void process (float x, float fc, float q, double sr, float& lp, float& bp, float& hp)
    {
        fc = clampv (fc, 5.0f, 0.45f * (float) sr);
        const float g = std::tan (kPi * fc / (float) sr);
        const float k = 1.0f / std::max (0.3f, q);
        const float a1 = 1.0f / (1.0f + g * (g + k));
        const float a2 = g * a1;
        const float v3 = x - ic2;
        const float v1 = a1 * ic1 + a2 * v3;
        const float v2 = ic2 + g * v1;
        ic1 = 2.0f * v1 - ic1;
        ic2 = 2.0f * v2 - ic2;
        bp = v1;
        lp = v2;
        hp = x - k * v1 - v2;
    }
};

// Filter im Polivoks-Stil: zwei Verstaerker-Integratoren, deren Eingang saettigt (begrenzte
// Anstiegsgeschwindigkeit). Laute Signale klingen dadurch rau und dumpfer, bei viel Resonanz schwingt
// das Filter selbst. Trapezintegration mit geschaetzter Saettigung, 2-fach ueberabgetastet.
struct PolivoksCore
{
    float s1 = 0.0f, s2 = 0.0f, v1 = 0.0f, e = 0.0f;

    void reset() { s1 = s2 = v1 = e = 0.0f; }

    // damp < 0: Selbstoszillation. slew: Aussteuergrenze der Integratoren, rail: Versorgungsspannung.
    void process (float x, float fc, float damp, float slew, float rail, double sr, float& lp, float& bp, float& hp)
    {
        fc = clampv (fc, 5.0f, 0.45f * (float) sr);
        const float g = std::tan (kPi * fc / (2.0f * (float) sr));
        const auto gain = [slew] (float u) { u = std::abs (u / slew); return u < 1.0e-3f ? 1.0f : std::tanh (u) / u; };
        for (int os = 0; os < 2; ++os)
        {
            const float a = g * gain (e), b = g * gain (v1);
            const float k = damp + 1.5f * (v1 / rail) * (v1 / rail);   // begrenzt die Schwingung
            v1 = (s1 + a * (x - s2)) / std::max (0.1f, 1.0f + a * k + a * b);
            const float v2 = s2 + b * v1;
            e = x - k * v1 - v2;
            s1 = clampv (2.0f * v1 - s1, -2.0f * rail, 2.0f * rail);
            s2 = clampv (2.0f * v2 - s2, -2.0f * rail, 2.0f * rail);
            lp = v2; bp = v1; hp = e;
        }
    }
};

struct Biquad
{
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    float z1 = 0, z2 = 0;

    void reset() { z1 = z2 = 0.0f; }

    float process (float x)
    {
        const float y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }

    void setPeak (float f, float q, float gainDb, double sr)
    {
        const float A = std::pow (10.0f, gainDb / 40.0f);
        const float w = kTwoPi * clampv (f, 20.0f, 0.45f * (float) sr) / (float) sr;
        const float al = std::sin (w) / (2.0f * q), c = std::cos (w);
        const float a0 = 1.0f + al / A;
        b0 = (1.0f + al * A) / a0; b1 = -2.0f * c / a0; b2 = (1.0f - al * A) / a0;
        a1 = -2.0f * c / a0;       a2 = (1.0f - al / A) / a0;
    }

    void setShelf (bool high, float f, float gainDb, double sr)
    {
        const float A = std::pow (10.0f, gainDb / 40.0f);
        const float w = kTwoPi * clampv (f, 20.0f, 0.45f * (float) sr) / (float) sr;
        const float c = std::cos (w), sn = std::sin (w);
        const float al = sn / 2.0f * std::sqrt (2.0f);
        const float sq = 2.0f * std::sqrt (A) * al;
        float a0;
        if (! high)
        {
            a0 = (A + 1) + (A - 1) * c + sq;
            b0 = A * ((A + 1) - (A - 1) * c + sq) / a0;
            b1 = 2 * A * ((A - 1) - (A + 1) * c) / a0;
            b2 = A * ((A + 1) - (A - 1) * c - sq) / a0;
            a1 = -2 * ((A - 1) + (A + 1) * c) / a0;
            a2 = ((A + 1) + (A - 1) * c - sq) / a0;
        }
        else
        {
            a0 = (A + 1) - (A - 1) * c + sq;
            b0 = A * ((A + 1) + (A - 1) * c + sq) / a0;
            b1 = -2 * A * ((A - 1) + (A + 1) * c) / a0;
            b2 = A * ((A + 1) + (A - 1) * c - sq) / a0;
            a1 = 2 * ((A - 1) - (A + 1) * c) / a0;
            a2 = ((A + 1) - (A - 1) * c - sq) / a0;
        }
    }
};

/** Einpoliger Tiefpass-Slew mit Zeitkonstante in Sekunden. */
inline float slewStep (float y, float x, float seconds, double sr)
{
    if (seconds < 1e-4f) return x;
    return y + (x - y) * (1.0f - std::exp (-1.0f / (seconds * (float) sr)));
}

struct Lfo
{
    double ph = 0.0;
    float last = 0.0f;
    Rng rng;

    /** Liefert Sinus, Dreieck, Saege, Rechteck. */
    void tick (float hz, double sr, float& sine, float& tri, float& saw, float& sq)
    {
        ph += (double) hz / sr;
        ph -= std::floor (ph);
        const float t = (float) ph;
        sine = std::sin (kTwoPi * t);
        tri = 1.0f - 4.0f * std::abs (t - 0.5f);
        saw = 2.0f * t - 1.0f;
        sq = t < 0.5f ? 1.0f : -1.0f;
    }
};

struct Pink
{
    float b0 = 0, b1 = 0, b2 = 0, b3 = 0, b4 = 0, b5 = 0, b6 = 0;

    float process (float w)
    {
        b0 = 0.99886f * b0 + w * 0.0555179f;
        b1 = 0.99332f * b1 + w * 0.0750759f;
        b2 = 0.96900f * b2 + w * 0.1538520f;
        b3 = 0.86650f * b3 + w * 0.3104856f;
        b4 = 0.55000f * b4 + w * 0.5329522f;
        b5 = -0.7616f * b5 - w * 0.0168980f;
        const float o = b0 + b1 + b2 + b3 + b4 + b5 + b6 + w * 0.5362f;
        b6 = w * 0.115926f;
        return o * 0.11f;
    }
};

} // namespace blocks
} // namespace mod
