#pragma once
/*
    Geruest fuer nachempfundene Tisch- und Bodengeraete als Rack-Module.
    Koordinaten sind Bildpunkte der (vergroesserten) Vorlagen; nur die Anordnung folgt den Vorbildern,
    Grafik, Namen und DSP sind eigene Naeherungen.
*/
#include "A100Common.h"
#include "PlayBlocks.h"

#include <array>
#include <vector>

namespace mod::dev
{
using namespace blocks;
using a100::Line;
using a100::Pole4;
using panels::Abs;

struct Dev : public Module
{
    PanelLayout panel;
    Abs a;
    float sc;

    Dev (const char* id, float viewW, float viewH, int theme)
        : Module (id), a (panel, (int) std::lround (viewW * 760.0f / viewH / 30.0f), theme), sc (760.0f / viewH)
    {
        if (theme == 3)
        {
            panel.light = false;
            panel.top = 0xff1c1d21; panel.bottom = 0xff0e0f12;
        }
        panel.dials = 0;
    }
    const PanelLayout* customPanel() const override { return &panel; }

    int X (float x) const { return (int) std::lround (x * sc); }
    int D (float d) const { return (int) std::lround (d * sc); }

    void text (float x, float y, const char* t, int size = 6) { a.text (X (x), X (y), t, size); }
    void tint (float x, float y, const char* t, int size, uint32_t colour) { a.label (X (x), X (y), t, size, colour); }
    void line (float x0, float y0, float x1, float y1) { a.poly ({ X (x0), X (y0), X (x1), X (y1) }); }
    void box (float x0, float y0, float x1, float y1) { a.frame (X (x0), X (y0), X (x1), X (y1)); }
    void led (float x, float y, float d, uint32_t colour, const char* param = "", int value = 0) { a.dot (X (x), X (y), D (d), colour, param, value); }

    /** Regler; ly = Abstand der Beschriftung zur Reglermitte (negativ: oberhalb). */
    int knob (const char* id, const char* name, float lo, float hi, float def, float x, float y, float d,
              const char* label, float ly, uint32_t cap, uint32_t ptr)
    {
        const int i = addParam (ParamInfo::knob (id, name, lo, hi, def));
        a.knob (id, X (x), X (y), D (d), cap, ptr);
        if (label != nullptr) text (x, y + ly, label);
        return i;
    }
    int lever (const char* id, const char* name, juce::StringArray items, int def, float x, float y, float half = 30.0f)
    {
        const int i = addParam (ParamInfo::choice (id, name, items, def));
        a.lever (id, X (x), X (y - half), X (y + half), true);
        return i;
    }
    int rot (const char* id, const char* name, juce::StringArray items, int def, float x, float y, float d, uint32_t cap)
    {
        const int i = addParam (ParamInfo::choice (id, name, items, def));
        a.rotary (id, X (x), X (y), D (d), cap);
        return i;
    }
    /** style: 6 rastend, 7 tastend, 10 weiterschaltend */
    int push (const char* id, const char* name, juce::StringArray items, int def, float x, float y, float d, uint32_t cap, int style = 6)
    {
        const int i = addParam (ParamInfo::choice (id, name, items, def));
        const int s = D (d);
        a.add (Abs::K::Param, id, X (x) / 2 - s / 4 - 1, X (y) / 2 - s / 4 - 1, s / 2 + 2, s / 2 + 2, style, cap);
        return i;
    }
    int fader (const char* id, const char* name, float def, float x, float y0, float y1, uint32_t cap)
    {
        const int i = addParam (ParamInfo::knob (id, name, 0.0f, 1.0f, def));
        a.fader (id, X (x), X (y0), X (y1), cap);
        return i;
    }
    int jackIn (const char* id, const char* name, float x, float y, const char* label = nullptr, float ly = -34.0f)
    {
        const int i = addInput (id, name);
        a.in (id, X (x), X (y));
        if (label != nullptr) text (x, y + ly, label, 5);
        return i;
    }
    int jackOut (const char* id, const char* name, float x, float y, const char* label = nullptr, float ly = -34.0f)
    {
        const int i = addOutput (id, name);
        a.out (id, X (x), X (y));
        if (label != nullptr) text (x, y + ly, label, 5);
        return i;
    }

    int sel (int i) const { return (int) std::lround (p (i)); }
    float sig (int i, int s) const { return in (i)[s]; }
    float sig (int i, int s, float normal) const { return isConnected (i) ? in (i)[s] : normal; }
};

/** Biquad (RBJ-Formeln). */
struct Bq
{
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void reset() { z1 = z2 = 0.0f; }
    float process (float x)
    {
        const float y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
    void set (float B0, float B1, float B2, float A0, float A1, float A2) { b0 = B0 / A0; b1 = B1 / A0; b2 = B2 / A0; a1 = A1 / A0; a2 = A2 / A0; }
    void peak (float f, float q, float db, double sr)
    {
        const float A = std::pow (10.0f, db / 40.0f), w = kTwoPi * clampv (f, 10.0f, 0.45f * (float) sr) / (float) sr;
        const float al = std::sin (w) / (2.0f * q), c = std::cos (w);
        set (1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A);
    }
    void shelf (float f, float db, bool high, double sr)
    {
        const float A = std::pow (10.0f, db / 40.0f), w = kTwoPi * clampv (f, 10.0f, 0.45f * (float) sr) / (float) sr;
        const float c = std::cos (w), k = 2.0f * std::sqrt (A) * std::sin (w) * 0.7071f, s = high ? -1.0f : 1.0f;
        set (A * ((A + 1) - s * (A - 1) * c + k), s * 2 * A * ((A - 1) - s * (A + 1) * c), A * ((A + 1) - s * (A - 1) * c - k),
             (A + 1) + s * (A - 1) * c + k, s * -2 * ((A - 1) + s * (A + 1) * c), (A + 1) + s * (A - 1) * c - k);
    }
};

/** Hallraum: Eingangs-Diffusion und acht rueckgekoppelte Verzoegerungen. */
struct Fdn
{
    std::array<Line, 8> l;
    std::array<Line, 4> ap;
    std::array<float, 8> lp {}, lo {};
    double ph = 0.0;
    double sr = 44100.0;

    void prepare (double s)
    {
        sr = s;
        for (auto& x : l) x.prepare ((size_t) (0.35 * sr) + 8);
        for (auto& x : ap) x.prepare ((size_t) (0.03 * sr) + 8);
        lp = {}; lo = {};
    }
    void clear() { for (auto& x : l) x.clear(); for (auto& x : ap) x.clear(); lp = {}; lo = {}; }

    void process (float inL, float inR, float size, float rt60, float lowDamp, float highDamp, float modDepth, bool freeze, float& outL, float& outR)
    {
        static const float ms[8] = { 29.7f, 37.1f, 41.1f, 43.7f, 53.0f, 61.3f, 67.9f, 79.3f };
        static const float apMs[4] = { 4.7f, 3.6f, 12.7f, 9.3f };
        float d[2] = { inL, inR };
        for (int i = 0; i < 4; ++i)
        {
            float& x = d[i % 2];
            const float z = ap[(size_t) i].read (apMs[i] * 0.001f * (float) sr);
            const float v = x + 0.6f * z;
            ap[(size_t) i].write (v);
            x = z - 0.6f * v;
        }
        ph += 0.7 / sr;
        if (ph >= 1.0) ph -= 1.0;

        const float scale = 0.15f + 2.6f * clampv (size, 0.0f, 1.0f);
        float y[8];
        for (int i = 0; i < 8; ++i)
        {
            const float len = ms[i] * scale * 0.001f;
            const float wob = modDepth * 0.0012f * (float) sr * std::sin (kTwoPi * (float) ph + (float) i);
            float v = l[(size_t) i].read (len * (float) sr + (freeze ? 0.0f : wob));
            if (! freeze)
            {
                lp[(size_t) i] += (1.0f - 0.9f * highDamp) * (v - lp[(size_t) i]);
                v = lp[(size_t) i];
                lo[(size_t) i] += 0.03f * (v - lo[(size_t) i]);
                v -= lo[(size_t) i] * lowDamp * 0.5f;
                v *= std::pow (10.0f, -3.0f * len / std::max (0.001f, rt60));
            }
            y[i] = v;
        }
        outL = (y[0] + y[2] - y[4] + y[6]) * 0.5f;
        outR = (y[1] - y[3] + y[5] + y[7]) * 0.5f;
        for (int step = 1; step < 8; step <<= 1)        // Hadamard-Mischung
            for (int i = 0; i < 8; i += step << 1)
                for (int k = i; k < i + step; ++k)
                {
                    const float u = y[k], v = y[k + step];
                    y[k] = u + v; y[k + step] = u - v;
                }
        for (int i = 0; i < 8; ++i)
        {
            const float inject = freeze ? 0.0f : d[i % 2] * 0.5f;
            l[(size_t) i].write (clampv (inject + y[i] * 0.35355339f, -4.0f, 4.0f));
        }
    }
};

/** Tonhoehenverschiebung mit zwei umlaufenden Lesekoepfen. */
struct Shifter
{
    Line d;
    double ph = 0.0;
    void prepare (double sr) { d.prepare ((size_t) (0.09 * sr) + 8); }
    void clear() { d.clear(); ph = 0.0; }
    float process (float x, float ratio, double sr)
    {
        const float win = 0.06f * (float) sr;
        d.write (x);
        ph += (1.0 - (double) ratio) / win;
        ph -= std::floor (ph);
        const float a = (float) ph, b = a < 0.5f ? a + 0.5f : a - 0.5f;
        const float wa = std::sin (kPi * a), wb = std::sin (kPi * b);
        return d.read (a * win + 2.0f) * wa * wa + d.read (b * win + 2.0f) * wb * wb;
    }
};

struct Noise
{
    uint32_t r = 22222u;
    float next() { r = r * 196314165u + 907633515u; return (float) (r >> 8) / 8388607.5f - 1.0f; }
};

inline void addDevice (std::vector<ModuleType>& list, const char* id, const char* name, const char* category, std::function<std::unique_ptr<Module>()> f)
{
    list.push_back ({ id, name, category, std::move (f) });
}
} // namespace mod::dev
