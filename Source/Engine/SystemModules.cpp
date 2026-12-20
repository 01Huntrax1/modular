/*
    System-Module: drei klassische Modularsystem-Familien als Kernmodule.

      "System 100"  - Studio-Rack-Stil (Dual-VCO, Dual-Filter mit 3-Kanal-Mixer, Dual-VCA, ...)
      "System 55"   - Gross-Rack-Stil (Oszillator, 24-dB-Ladder, Hochpass, 911-artige Huellkurve, ...)
      "System 2500" - Matrix-Rack-Stil (Dual-Huellkurve mit Delay, Mod-Amp, Filter/Amp, 3-Reihen-Sequencer)

    Alle Implementierungen sind eigener Code, nur nach dem klanglichen/funktionalen Vorbild
    der Hardware. Die Modulnamen sind bewusst generisch (Hersteller-/Modellnamen sind Marken).
*/

#include "ModuleFactory.h"
#include "Dsp.h"

#include <algorithm>
#include <array>
#include <vector>

namespace mod
{
namespace
{
// ===========================================================================
// DSP-Bausteine
// ===========================================================================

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
        tri = 1.0f - 4.0f * std::abs (t - 0.5f);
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

    void reset() { s[0] = s[1] = s[2] = s[3] = 0.0f; }

    /** @return 24-dB-Tiefpass; lp12 liefert den Abgriff nach 2 Polen. */
    float process (float x, float fc, float res, float drive, double sr, float* lp12 = nullptr)
    {
        fc = clampv (fc, 10.0f, 0.4f * (float) sr);
        const float g = 1.0f - std::exp (-kTwoPi * fc / (float) sr);
        const float k = 4.0f * res;

        const float u = std::tanh (x * drive - k * s[3]);
        const float t0 = std::tanh (s[0]), t1 = std::tanh (s[1]), t2 = std::tanh (s[2]), t3 = std::tanh (s[3]);
        s[0] += g * (u - t0);
        s[1] += g * (t0 - t1);
        s[2] += g * (t1 - t2);
        s[3] += g * (t2 - t3);

        const float makeup = 1.0f + 0.5f * res;
        if (lp12 != nullptr) *lp12 = s[1] * makeup;
        return s[3] * makeup;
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

/** Anzahl Eingaenge/Parameter-Hilfen */
juce::String num (const char* base, int i) { return juce::String (base) + juce::String (i); }

// ===========================================================================
// System 100
// ===========================================================================

/** Dual-VCO: zwei Oszillatoren mit Saege/Puls/Dreieck, PWM, Hard-Sync und LFO-Bereich. */
class S100DualVco : public Module
{
public:
    enum { Oct1, Tune1, Pw1, Oct2, Tune2, Pw2, Sync, Lo2 };

    S100DualVco() : Module ("s100_dualvco")
    {
        addInput ("v1", "V/Oct 1");
        addInput ("v2", "V/Oct 2");
        addInput ("pwm1", "PWM 1");
        addInput ("pwm2", "PWM 2");
        addOutput ("saw1", "Saw 1");
        addOutput ("pulse1", "Pulse 1");
        addOutput ("tri1", "Tri 1");
        addOutput ("saw2", "Saw 2");
        addOutput ("pulse2", "Pulse 2");
        addOutput ("tri2", "Tri 2");

        addParam (ParamInfo::knob ("oct1", "Octave 1", -3.0f, 3.0f, 0.0f, "oct", 0.0f, 1.0f));
        addParam (ParamInfo::knob ("tune1", "Tune 1", -7.0f, 7.0f, 0.0f, "st"));
        addParam (ParamInfo::knob ("pw1", "Width 1", 0.05f, 0.95f, 0.5f));
        addParam (ParamInfo::knob ("oct2", "Octave 2", -3.0f, 3.0f, 0.0f, "oct", 0.0f, 1.0f));
        addParam (ParamInfo::knob ("tune2", "Tune 2", -7.0f, 7.0f, 0.0f, "st"));
        addParam (ParamInfo::knob ("pw2", "Width 2", 0.05f, 0.95f, 0.5f));
        addParam (ParamInfo::choice ("sync", "Sync 2", { "Off", "Hard (1 > 2)" }, 0));
        addParam (ParamInfo::toggle ("lo2", "Osc 2 LFO range"));
    }

    void reset() override { a.reset(); b.reset(); }

    void process (int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            const float f1 = octToHz (p (Oct1) + p (Tune1) / 12.0f + in (0)[i]);
            const float lo = p (Lo2) > 0.5f ? -7.0f : 0.0f;
            const float f2 = octToHz (p (Oct2) + p (Tune2) / 12.0f + in (1)[i] + lo);
            float s1, t1, w1, q1, s2, t2, w2, q2;
            a.tick (f1, sampleRate, p (Pw1) + 0.4f * in (2)[i], false, s1, t1, w1, q1);
            b.tick (f2, sampleRate, p (Pw2) + 0.4f * in (3)[i], p (Sync) > 0.5f && a.wrapped, s2, t2, w2, q2);
            out (0)[i] = w1; out (1)[i] = q1; out (2)[i] = t1;
            out (3)[i] = w2; out (4)[i] = q2; out (5)[i] = t2;
        }
    }

private:
    Vco a, b;
};

/** Ein Kanal: 3-Kanal-Mixer -> Hochpass -> 24-dB-Tiefpass. */
struct S100FilterChan
{
    Ladder lad;
    Svf hp;

    float run (float x, float hpFc, float lpFc, float res, double sr)
    {
        float lp, bp, h;
        hp.process (x, hpFc, 0.7f, sr, lp, bp, h);
        return lad.process (h, lpFc, res, 1.0f, sr);
    }
    void reset() { lad.reset(); hp.reset(); }
};

class S100DualFilter : public Module
{
public:
    // je Kanal: g1 g2 g3 hpf cutoff res cvamt
    static constexpr int kPer = 7;

    S100DualFilter() : Module ("s100_dualvcf")
    {
        for (int c = 0; c < 2; ++c)
        {
            const juce::String ch = c == 0 ? "A" : "B";
            for (int k = 1; k <= 3; ++k) addInput (ch.toLowerCase() + juce::String (k), "In " + ch + juce::String (k));
            addInput ("cv" + ch.toLowerCase(), "CV " + ch);
        }
        addOutput ("outa", "Out A");
        addOutput ("outb", "Out B");

        for (int c = 0; c < 2; ++c)
        {
            const juce::String ch = c == 0 ? "A" : "B";
            const juce::String id = c == 0 ? "a" : "b";
            addParam (ParamInfo::knob ("g1" + id, "Level " + ch + "1", 0.0f, 1.0f, 1.0f));
            addParam (ParamInfo::knob ("g2" + id, "Level " + ch + "2", 0.0f, 1.0f, 0.0f));
            addParam (ParamInfo::knob ("g3" + id, "Level " + ch + "3", 0.0f, 1.0f, 0.0f));
            addParam (ParamInfo::knob ("hpf" + id, "HPF " + ch, 10.0f, 5000.0f, 20.0f, "Hz", 300.0f));
            addParam (ParamInfo::knob ("cut" + id, "Cutoff " + ch, 20.0f, 18000.0f, 2000.0f, "Hz", 900.0f));
            addParam (ParamInfo::knob ("res" + id, "Res " + ch, 0.0f, 1.0f, 0.2f));
            addParam (ParamInfo::knob ("cvamt" + id, "CV " + ch, 0.0f, 4.0f, 1.0f, "oct"));
        }
    }

    void reset() override { ch[0].reset(); ch[1].reset(); }

    void process (int n) override
    {
        for (int c = 0; c < 2; ++c)
        {
            const int pb = c * kPer;
            const float* a = in (c * 4);
            const float* b = in (c * 4 + 1);
            const float* d = in (c * 4 + 2);
            const float* cv = in (c * 4 + 3);
            float* o = out (c);
            for (int i = 0; i < n; ++i)
            {
                const float x = a[i] * p (pb) + b[i] * p (pb + 1) + d[i] * p (pb + 2);
                const float fc = p (pb + 4) * std::exp2 (cv[i] * p (pb + 6));
                o[i] = ch[c].run (x, p (pb + 3), fc, p (pb + 5), sampleRate);
            }
        }
    }

private:
    S100FilterChan ch[2];
};

/** Dual-VCA, je Kanal 3-Kanal-Mixer, linearer CV-Eingang. */
class S100DualVca : public Module
{
public:
    S100DualVca() : Module ("s100_dualvca")
    {
        for (int c = 0; c < 2; ++c)
        {
            const juce::String ch = c == 0 ? "A" : "B";
            for (int k = 1; k <= 3; ++k) addInput (ch.toLowerCase() + juce::String (k), "In " + ch + juce::String (k));
            addInput ("cv" + ch.toLowerCase(), "CV " + ch, 1.0f);
        }
        addOutput ("outa", "Out A");
        addOutput ("outb", "Out B");

        for (int c = 0; c < 2; ++c)
        {
            const juce::String ch = c == 0 ? "A" : "B";
            const juce::String id = c == 0 ? "a" : "b";
            addParam (ParamInfo::knob ("g1" + id, "Level " + ch + "1", 0.0f, 1.0f, 1.0f));
            addParam (ParamInfo::knob ("g2" + id, "Level " + ch + "2", 0.0f, 1.0f, 0.0f));
            addParam (ParamInfo::knob ("g3" + id, "Level " + ch + "3", 0.0f, 1.0f, 0.0f));
            addParam (ParamInfo::knob ("gain" + id, "Gain " + ch, 0.0f, 2.0f, 1.0f));
        }
    }

    void process (int n) override
    {
        for (int c = 0; c < 2; ++c)
        {
            const int pb = c * 4;
            for (int i = 0; i < n; ++i)
            {
                const float x = in (c * 4)[i] * p (pb) + in (c * 4 + 1)[i] * p (pb + 1) + in (c * 4 + 2)[i] * p (pb + 2);
                out (c)[i] = x * p (pb + 3) * clampv (in (c * 4 + 3)[i], 0.0f, 4.0f);
            }
        }
    }
};

/** Zwei ADSR-Huellkurven und ein LFO. */
class S100EnvLfo : public Module
{
public:
    S100EnvLfo() : Module ("s100_envlfo")
    {
        addInput ("gate1", "Gate 1");
        addInput ("gate2", "Gate 2");
        addInput ("lfocv", "LFO CV");
        addOutput ("env1", "Env 1");
        addOutput ("env2", "Env 2");
        addOutput ("sine", "LFO Sin");
        addOutput ("tri", "LFO Tri");
        addOutput ("saw", "LFO Saw");
        addOutput ("sq", "LFO Sq");

        for (int e = 1; e <= 2; ++e)
        {
            const juce::String s (e);
            addParam (ParamInfo::knob ("a" + s, "Attack " + s, 0.001f, 8.0f, 0.01f, "s", 0.3f));
            addParam (ParamInfo::knob ("d" + s, "Decay " + s, 0.005f, 8.0f, 0.3f, "s", 0.5f));
            addParam (ParamInfo::knob ("s" + s, "Sustain " + s, 0.0f, 1.0f, 0.6f));
            addParam (ParamInfo::knob ("r" + s, "Release " + s, 0.005f, 8.0f, 0.3f, "s", 0.5f));
        }
        addParam (ParamInfo::knob ("rate", "LFO Rate", 0.05f, 60.0f, 4.0f, "Hz", 5.0f));
    }

    void reset() override { e[0].reset(); e[1].reset(); lfo = {}; }

    void process (int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            for (int k = 0; k < 2; ++k)
                out (k)[i] = e[k].process (in (k)[i], p (k * 4), p (k * 4 + 1), p (k * 4 + 2), p (k * 4 + 3), 0.0f, sampleRate);
            float s, t, w, q;
            lfo.tick (p (8) * std::exp2 (in (2)[i]), sampleRate, s, t, w, q);
            out (2)[i] = s; out (3)[i] = t; out (4)[i] = w; out (5)[i] = q;
        }
    }

private:
    Adsr e[2];
    Lfo lfo;
};

/** Ringmodulator und Rauschquelle. */
class S100RingNoise : public Module
{
public:
    S100RingNoise() : Module ("s100_ringnoise")
    {
        addInput ("a", "In A");
        addInput ("b", "In B");
        addOutput ("ring", "Ring");
        addOutput ("white", "White");
        addOutput ("pink", "Pink");
        addParam (ParamInfo::knob ("ringlvl", "Ring Level", 0.0f, 2.0f, 1.0f));
        addParam (ParamInfo::knob ("noiselvl", "Noise Level", 0.0f, 1.0f, 0.5f));
    }

    void reset() override { pink = {}; }

    void process (int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            const float w = rng.white();
            out (0)[i] = in (0)[i] * in (1)[i] * p (0);
            out (1)[i] = w * p (1);
            out (2)[i] = pink.process (w) * p (1) * 3.0f;
        }
    }

private:
    Rng rng;
    Pink pink;
};

/** Sequencer mit mehreren CV-Reihen (2 = System 100, 3 = System 2500), 8 Stufen. */
class SeqModule : public Module
{
public:
    static constexpr int kSteps = 8;

    SeqModule (const char* typeId, int numRows) : Module (typeId), rows (numRows)
    {
        addInput ("clock", "Clock");
        addInput ("reset", "Reset");
        addInput ("hold", "Hold");
        for (int r = 0; r < rows; ++r)
            addOutput (juce::String ("cv") + juce::String (r + 1), juce::String ("CV ") + juce::String (r + 1));
        addOutput ("gate", "Gate");
        addOutput ("trig", "Trig");
        addOutput ("eos", "End");

        addParam (ParamInfo::knob ("len", "Length", 1.0f, (float) kSteps, (float) kSteps, "", 0.0f, 1.0f));
        addParam (ParamInfo::knob ("gatelen", "Gate Length", 0.05f, 0.95f, 0.5f));
        addParam (ParamInfo::toggle ("quant", "Quantize rows"));
        for (int r = 0; r < rows; ++r)
            for (int s = 0; s < kSteps; ++s)
                addParam (ParamInfo::knob ("r" + juce::String (r + 1) + "s" + juce::String (s + 1),
                                           "R" + juce::String (r + 1) + " S" + juce::String (s + 1),
                                           -2.0f, 3.0f, r == 0 ? 0.0f : 0.0f, "V"));
        for (int s = 0; s < kSteps; ++s)
            addParam (ParamInfo::toggle ("on" + juce::String (s + 1), "Gate " + juce::String (s + 1), true));
    }

    void reset() override { cur = -1; sinceClock = 1 << 30; period = 0.25 * sampleRate; edC = edR = {}; pulse = {}; eos = {}; }

    void process (int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            const int len = juce::jlimit (1, kSteps, (int) std::lround (p (0)));
            const bool c = edC.rising (in (0)[i]);
            const bool r = edR.rising (in (1)[i]);
            if (r) cur = -1;
            if (c && in (2)[i] < 0.5f)
            {
                if (sinceClock < (1 << 29)) period = 0.9 * period + 0.1 * (double) sinceClock;
                sinceClock = 0;
                const int next = cur + 1;
                if (next >= len) { eos.trigger (sampleRate); cur = 0; }
                else cur = next;
                pulse.trigger (sampleRate);
            }
            else if (sinceClock < (1 << 29))
                ++sinceClock;

            const int st = cur < 0 ? 0 : cur;
            const bool quant = p (2) > 0.5f;
            for (int k = 0; k < rows; ++k)
            {
                float v = p (3 + k * kSteps + st);
                if (quant) v = std::round (v * 12.0f) / 12.0f;
                out (k)[i] = v;
            }
            const bool on = cur >= 0 && p (3 + rows * kSteps + st) > 0.5f
                            && (double) sinceClock < (double) p (1) * period;
            out (rows)[i] = on ? 1.0f : 0.0f;
            out (rows + 1)[i] = pulse.process() ? 1.0f : 0.0f;
            out (rows + 2)[i] = eos.process() ? 1.0f : 0.0f;
        }
    }

private:
    int rows;
    int cur = -1;
    int sinceClock = 1 << 30;
    double period = 12000.0;
    EdgeDetector edC, edR;
    PulseGen pulse, eos;
};

/** Zweikanaliger Portamento-Regler plus zwei CV-Mixer-Eingaenge. */
class S100Portamento : public Module
{
public:
    S100Portamento() : Module ("s100_portamento")
    {
        addInput ("a", "In A");
        addInput ("b", "In B");
        addInput ("c", "Mix C");
        addInput ("d", "Mix D");
        addOutput ("glidea", "Glide A");
        addOutput ("glideb", "Glide B");
        addOutput ("mix", "Mix C+D");
        addParam (ParamInfo::knob ("timea", "Time A", 0.0f, 3.0f, 0.1f, "s", 0.3f));
        addParam (ParamInfo::knob ("timeb", "Time B", 0.0f, 3.0f, 0.1f, "s", 0.3f));
        addParam (ParamInfo::knob ("lvlc", "Level C", -1.0f, 1.0f, 1.0f));
        addParam (ParamInfo::knob ("lvld", "Level D", -1.0f, 1.0f, 1.0f));
        addParam (ParamInfo::knob ("offset", "Offset", -2.0f, 2.0f, 0.0f));
    }

    void reset() override { ya = yb = 0.0f; }

    void process (int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            ya = slewStep (ya, in (0)[i], p (0), sampleRate);
            yb = slewStep (yb, in (1)[i], p (1), sampleRate);
            out (0)[i] = ya;
            out (1)[i] = yb;
            out (2)[i] = in (2)[i] * p (2) + in (3)[i] * p (3) + p (4);
        }
    }

private:
    float ya = 0.0f, yb = 0.0f;
};

/** Phaser (4 Allpass-Stufen), LFO und einfaches Delay. */
class S100PhaserDelay : public Module
{
public:
    S100PhaserDelay() : Module ("s100_phaser")
    {
        addInput ("in", "In");
        addOutput ("phaser", "Phaser");
        addOutput ("delay", "Delay");
        addOutput ("lfo", "LFO");
        addParam (ParamInfo::knob ("rate", "Rate", 0.02f, 10.0f, 0.4f, "Hz", 1.0f));
        addParam (ParamInfo::knob ("depth", "Depth", 0.0f, 1.0f, 0.7f));
        addParam (ParamInfo::knob ("fb", "Feedback", 0.0f, 0.95f, 0.4f));
        addParam (ParamInfo::knob ("mix", "Phaser Mix", 0.0f, 1.0f, 0.5f));
        addParam (ParamInfo::knob ("time", "Delay Time", 0.001f, 0.8f, 0.25f, "s", 0.2f));
        addParam (ParamInfo::knob ("dfb", "Delay Fdbk", 0.0f, 0.95f, 0.35f));
        addParam (ParamInfo::knob ("dmix", "Delay Mix", 0.0f, 1.0f, 0.5f));
    }

    void prepare (double sr) override
    {
        Module::prepare (sr);
        buf.assign ((size_t) (sr * 0.85) + 8, 0.0f);
        wp = 0;
    }

    void reset() override { std::fill (buf.begin(), buf.end(), 0.0f); wp = 0; for (auto& z : ap) z = 0.0f; fbz = 0.0f; ph = 0.0; }

    void process (int n) override
    {
        const int size = (int) buf.size();
        for (int i = 0; i < n; ++i)
        {
            ph += (double) p (0) / sampleRate; ph -= std::floor (ph);
            const float l = std::sin (kTwoPi * (float) ph);
            out (2)[i] = l;

            // Phaser
            const float fc = 300.0f * std::exp2 (3.5f * p (1) * (0.5f + 0.5f * l) + 0.5f);
            const float tn = std::tan (kPi * clampv (fc, 20.0f, 0.45f * (float) sampleRate) / (float) sampleRate);
            const float a = (tn - 1.0f) / (tn + 1.0f);
            float x = in (0)[i] + p (2) * fbz;
            for (auto& z : ap)
            {
                const float y = a * x + z;
                z = x - a * y;
                x = y;
            }
            fbz = x;
            out (0)[i] = in (0)[i] * (1.0f - p (3)) + x * p (3);

            // Delay
            const int d = clampv ((int) (p (4) * (float) sampleRate), 1, size - 2);
            const int rp = (wp - d + size) % size;
            const float dl = buf[(size_t) rp];
            buf[(size_t) wp] = std::tanh (in (0)[i] + dl * p (5));
            wp = (wp + 1) % size;
            out (1)[i] = in (0)[i] * (1.0f - p (6)) + dl * p (6);
        }
    }

private:
    std::vector<float> buf;
    int wp = 0;
    float ap[4] = { 0, 0, 0, 0 };
    float fbz = 0.0f;
    double ph = 0.0;
};

/** Parametrischer EQ: Low-Shelf, Peak, High-Shelf. */
class S100ParamEq : public Module
{
public:
    S100ParamEq() : Module ("s100_eq")
    {
        addInput ("in", "In");
        addOutput ("out", "Out");
        addParam (ParamInfo::knob ("lowg", "Low Gain", -15.0f, 15.0f, 0.0f, "dB"));
        addParam (ParamInfo::knob ("lowf", "Low Freq", 40.0f, 500.0f, 120.0f, "Hz", 150.0f));
        addParam (ParamInfo::knob ("midg", "Mid Gain", -15.0f, 15.0f, 0.0f, "dB"));
        addParam (ParamInfo::knob ("midf", "Mid Freq", 150.0f, 6000.0f, 1000.0f, "Hz", 1000.0f));
        addParam (ParamInfo::knob ("midq", "Mid Q", 0.3f, 8.0f, 1.0f));
        addParam (ParamInfo::knob ("highg", "High Gain", -15.0f, 15.0f, 0.0f, "dB"));
        addParam (ParamInfo::knob ("highf", "High Freq", 1000.0f, 14000.0f, 6000.0f, "Hz", 5000.0f));
    }

    void reset() override { lo.reset(); mid.reset(); hi.reset(); }

    void process (int n) override
    {
        lo.setShelf (false, p (1), p (0), sampleRate);
        mid.setPeak (p (3), p (4), p (2), sampleRate);
        hi.setShelf (true, p (6), p (5), sampleRate);
        for (int i = 0; i < n; ++i)
            out (0)[i] = hi.process (mid.process (lo.process (in (0)[i])));
    }

private:
    Biquad lo, mid, hi;
};

/** Mixer mit n Kanaelen und Master (System 100: 4, System 55: 5). */
class MixerModule : public Module
{
public:
    MixerModule (const char* typeId, int channels) : Module (typeId), nCh (channels)
    {
        for (int i = 1; i <= nCh; ++i) addInput ("in" + juce::String (i), "In " + juce::String (i));
        addOutput ("out", "Out");
        addOutput ("inv", "Inverted");
        for (int i = 1; i <= nCh; ++i)
            addParam (ParamInfo::knob ("lvl" + juce::String (i), "Level " + juce::String (i), 0.0f, 1.5f, i == 1 ? 1.0f : 0.0f));
        addParam (ParamInfo::knob ("master", "Master", 0.0f, 2.0f, 1.0f));
    }

    void process (int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            float s = 0.0f;
            for (int c = 0; c < nCh; ++c) s += in (c)[i] * p (c);
            s *= p (nCh);
            out (0)[i] = s;
            out (1)[i] = -s;
        }
    }

private:
    int nCh;
};

// ===========================================================================
// System 55
// ===========================================================================

class S55Osc : public Module
{
public:
    S55Osc() : Module ("s55_osc")
    {
        addInput ("v", "V/Oct");
        addInput ("fm", "FM");
        addInput ("pwm", "PWM");
        addInput ("sync", "Sync");
        addOutput ("tri", "Triangle");
        addOutput ("saw", "Sawtooth");
        addOutput ("ramp", "Ramp");
        addOutput ("square", "Square");
        addOutput ("pulse", "Pulse");
        addParam (ParamInfo::choice ("range", "Range", { "32'", "16'", "8'", "4'", "2'", "Low" }, 2));
        addParam (ParamInfo::knob ("freq", "Frequency", -12.0f, 12.0f, 0.0f, "st"));
        addParam (ParamInfo::knob ("fmamt", "FM Amount", 0.0f, 4.0f, 0.0f, "oct"));
        addParam (ParamInfo::knob ("pw", "Pulse Width", 0.05f, 0.95f, 0.25f));
        addParam (ParamInfo::knob ("pwmamt", "PWM Amount", 0.0f, 1.0f, 0.0f));
    }

    void reset() override { v.reset(); edS = {}; }

    void process (int n) override
    {
        static const float oct[] = { -2.0f, -1.0f, 0.0f, 1.0f, 2.0f, -7.0f };
        const float base = oct[(int) p (0) % 6] + p (1) / 12.0f;
        for (int i = 0; i < n; ++i)
        {
            const float f = octToHz (base + in (0)[i] + in (1)[i] * p (2));
            const bool sy = edS.rising (in (3)[i]);
            float s, t, w, q;
            v.tick (f, sampleRate, p (3) + 0.45f * p (4) * in (2)[i], sy, s, t, w, q);
            out (0)[i] = t;
            out (1)[i] = w;
            out (2)[i] = -w;
            // Rechteck mit fester Breite
            const float ph = (float) v.ph;
            out (3)[i] = (ph < 0.5f ? 1.0f : -1.0f);
            out (4)[i] = q;
        }
    }

private:
    Vco v;
    EdgeDetector edS;
};

class S55Ladder : public Module
{
public:
    S55Ladder() : Module ("s55_ladder")
    {
        addInput ("in1", "In 1");
        addInput ("in2", "In 2");
        addInput ("in3", "In 3");
        addInput ("cv1", "CV 1");
        addInput ("cv2", "CV 2");
        addInput ("cv3", "CV 3");
        addOutput ("out", "Out");
        addParam (ParamInfo::knob ("cutoff", "Fixed Control", 20.0f, 18000.0f, 1200.0f, "Hz", 900.0f));
        addParam (ParamInfo::knob ("emph", "Emphasis", 0.0f, 1.0f, 0.25f));
        addParam (ParamInfo::knob ("cv1", "CV 1 Amt", 0.0f, 1.0f, 0.0f));
        addParam (ParamInfo::knob ("cv2", "CV 2 Amt", 0.0f, 1.0f, 0.0f));
        addParam (ParamInfo::knob ("cv3", "CV 3 Amt", 0.0f, 1.0f, 0.0f));
        addParam (ParamInfo::knob ("drive", "Drive", 0.5f, 3.0f, 1.0f));
    }

    void reset() override { lad.reset(); }

    void process (int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            const float x = in (0)[i] + in (1)[i] + in (2)[i];
            const float cv = in (3)[i] * p (2) + in (4)[i] * p (3) + in (5)[i] * p (4);
            out (0)[i] = lad.process (x, p (0) * std::exp2 (cv * 4.0f), p (1), p (5), sampleRate);
        }
    }

private:
    Ladder lad;
};

class S55Hpf : public Module
{
public:
    S55Hpf() : Module ("s55_hpf")
    {
        addInput ("in", "In");
        addInput ("cv", "CV");
        addOutput ("out", "Out");
        addParam (ParamInfo::knob ("cutoff", "Cutoff", 10.0f, 10000.0f, 200.0f, "Hz", 500.0f));
        addParam (ParamInfo::knob ("emph", "Emphasis", 0.0f, 1.0f, 0.2f));
        addParam (ParamInfo::knob ("cvamt", "CV Amt", 0.0f, 4.0f, 1.0f, "oct"));
    }

    void reset() override { s1.reset(); s2.reset(); }

    void process (int n) override
    {
        const float q = 0.6f + p (1) * 6.0f;
        for (int i = 0; i < n; ++i)
        {
            const float fc = p (0) * std::exp2 (in (1)[i] * p (2));
            float lp, bp, hp1, hp2;
            s1.process (in (0)[i], fc, 0.7f, sampleRate, lp, bp, hp1);
            s2.process (hp1, fc, q, sampleRate, lp, bp, hp2);
            out (0)[i] = hp2;
        }
    }

private:
    Svf s1, s2;
};

class S55Vca : public Module
{
public:
    S55Vca() : Module ("s55_vca")
    {
        addInput ("in1", "In 1");
        addInput ("in2", "In 2");
        addInput ("cv1", "CV 1");
        addInput ("cv2", "CV 2");
        addOutput ("out", "Out");
        addParam (ParamInfo::knob ("initial", "Initial Gain", 0.0f, 1.0f, 0.0f));
        addParam (ParamInfo::choice ("mode", "Response", { "Linear", "Exponential" }, 1));
        addParam (ParamInfo::knob ("lvl1", "Level 1", 0.0f, 1.0f, 1.0f));
        addParam (ParamInfo::knob ("lvl2", "Level 2", 0.0f, 1.0f, 1.0f));
    }

    void process (int n) override
    {
        const bool expo = p (1) > 0.5f;
        for (int i = 0; i < n; ++i)
        {
            float g = clampv (p (0) + in (2)[i] + in (3)[i], 0.0f, 2.0f);
            if (expo) g *= g;
            out (0)[i] = (in (0)[i] * p (2) + in (1)[i] * p (3)) * g;
        }
    }
};

class S55Envelope : public Module
{
public:
    S55Envelope() : Module ("s55_env")
    {
        addInput ("gate", "Gate");
        addOutput ("env", "Env");
        addOutput ("inv", "Inverted");
        addParam (ParamInfo::knob ("t1", "Attack T1", 0.001f, 10.0f, 0.01f, "s", 0.4f));
        addParam (ParamInfo::knob ("t2", "Decay T2", 0.005f, 10.0f, 0.4f, "s", 0.6f));
        addParam (ParamInfo::knob ("sus", "Sustain", 0.0f, 1.0f, 0.5f));
        addParam (ParamInfo::knob ("t3", "Release T3", 0.005f, 10.0f, 0.4f, "s", 0.6f));
    }

    void reset() override { e.reset(); }

    void process (int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            const float v = e.process (in (0)[i], p (0), p (1), p (2), p (3), 0.0f, sampleRate);
            out (0)[i] = v;
            out (1)[i] = 1.0f - v;
        }
    }

private:
    Adsr e;
};

/** Zweifache Trigger-/Gate-Verzoegerung. */
class S55TrigDelay : public Module
{
public:
    S55TrigDelay() : Module ("s55_trigdelay")
    {
        addInput ("in1", "Gate 1");
        addInput ("in2", "Gate 2");
        addOutput ("out1", "Delayed 1");
        addOutput ("out2", "Delayed 2");
        addParam (ParamInfo::knob ("delay1", "Delay 1", 0.0f, 5.0f, 0.2f, "s", 0.5f));
        addParam (ParamInfo::knob ("delay2", "Delay 2", 0.0f, 5.0f, 0.5f, "s", 0.5f));
    }

    void reset() override { count[0] = count[1] = 0; hi[0] = hi[1] = false; }

    void process (int n) override
    {
        for (int i = 0; i < n; ++i)
            for (int c = 0; c < 2; ++c)
            {
                const bool g = in (c)[i] > 0.5f;
                if (g && ! hi[c]) count[c] = 0;
                hi[c] = g;
                if (g) ++count[c];
                out (c)[i] = (g && (double) count[c] >= (double) p (c) * sampleRate) ? 1.0f : 0.0f;
            }
    }

private:
    long long count[2] = { 0, 0 };
    bool hi[2] = { false, false };
};

class S55Noise : public Module
{
public:
    S55Noise() : Module ("s55_noise")
    {
        addOutput ("white", "White");
        addOutput ("pink", "Pink");
        addOutput ("red", "Red");
        addParam (ParamInfo::knob ("level", "Level", 0.0f, 1.0f, 0.5f));
    }

    void reset() override { pink = {}; red = 0.0f; }

    void process (int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            const float w = rng.white();
            red = 0.995f * red + 0.06f * w;
            out (0)[i] = w * p (0);
            out (1)[i] = pink.process (w) * p (0) * 3.0f;
            out (2)[i] = clampv (red * 4.0f, -1.0f, 1.0f) * p (0);
        }
    }

private:
    Rng rng;
    Pink pink;
    float red = 0.0f;
};

/** Summierer/Abschwaecher fuer Steuerspannungen. */
class S55CvSum : public Module
{
public:
    S55CvSum() : Module ("s55_cvsum")
    {
        addInput ("a", "In A");
        addInput ("b", "In B");
        addInput ("c", "In C");
        addOutput ("out", "Out");
        addOutput ("inv", "Inverted");
        addParam (ParamInfo::knob ("lvla", "Level A", -1.0f, 1.0f, 1.0f));
        addParam (ParamInfo::knob ("lvlb", "Level B", -1.0f, 1.0f, 0.0f));
        addParam (ParamInfo::knob ("lvlc", "Level C", -1.0f, 1.0f, 0.0f));
        addParam (ParamInfo::knob ("offset", "Offset", -2.0f, 2.0f, 0.0f));
    }

    void process (int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            const float s = in (0)[i] * p (0) + in (1)[i] * p (1) + in (2)[i] * p (2) + p (3);
            out (0)[i] = s;
            out (1)[i] = -s;
        }
    }
};

/** Fester Filterbank (8 Baender, je eine Oktave). */
class S55FilterBank : public Module
{
public:
    static constexpr int kBands = 8;

    S55FilterBank() : Module ("s55_filterbank")
    {
        addInput ("in", "In");
        addOutput ("out", "Out");
        static const char* names[kBands] = { "125", "250", "500", "1k", "2k", "4k", "8k", "12k" };
        for (int b = 0; b < kBands; ++b)
            addParam (ParamInfo::knob ("b" + juce::String (b + 1), juce::String (names[b]) + " Hz", 0.0f, 1.0f, 0.0f));
    }

    void reset() override { for (auto& f : bank) f.reset(); }

    void process (int n) override
    {
        static const float centres[kBands] = { 125, 250, 500, 1000, 2000, 4000, 8000, 12000 };
        for (int i = 0; i < n; ++i)
        {
            float s = 0.0f;
            for (int b = 0; b < kBands; ++b)
            {
                float lp, bp, hp;
                bank[(size_t) b].process (in (0)[i], centres[b], 1.4f, sampleRate, lp, bp, hp);
                s += bp * p (b) * 1.4f;
            }
            out (0)[i] = s;
        }
    }

private:
    std::array<Svf, kBands> bank;
};

// ===========================================================================
// System 2500
// ===========================================================================

class S2500Env : public Module
{
public:
    S2500Env() : Module ("s2500_env")
    {
        addInput ("gate1", "Gate 1");
        addInput ("gate2", "Gate 2");
        addOutput ("env1", "Env 1");
        addOutput ("env2", "Env 2");
        addOutput ("inv1", "Inv 1");
        addOutput ("inv2", "Inv 2");
        for (int e = 1; e <= 2; ++e)
        {
            const juce::String s (e);
            addParam (ParamInfo::knob ("delay" + s, "Delay " + s, 0.0f, 5.0f, 0.0f, "s", 0.4f));
            addParam (ParamInfo::knob ("a" + s, "Attack " + s, 0.001f, 8.0f, 0.02f, "s", 0.4f));
            addParam (ParamInfo::knob ("d" + s, "Decay " + s, 0.005f, 8.0f, 0.3f, "s", 0.5f));
            addParam (ParamInfo::knob ("s" + s, "Sustain " + s, 0.0f, 1.0f, 0.6f));
            addParam (ParamInfo::knob ("r" + s, "Release " + s, 0.005f, 8.0f, 0.4f, "s", 0.5f));
        }
    }

    void reset() override { e[0].reset(); e[1].reset(); }

    void process (int n) override
    {
        for (int i = 0; i < n; ++i)
            for (int k = 0; k < 2; ++k)
            {
                const int b = k * 5;
                const float v = e[k].process (in (k)[i], p (b + 1), p (b + 2), p (b + 3), p (b + 4), p (b), sampleRate);
                out (k)[i] = v;
                out (2 + k)[i] = 1.0f - v;
            }
    }

private:
    Adsr e[2];
};

/** Modulationsverstaerker: Ringmodulator + VCA. */
class S2500ModAmp : public Module
{
public:
    S2500ModAmp() : Module ("s2500_modamp")
    {
        addInput ("a", "In A");
        addInput ("b", "In B");
        addInput ("cv", "CV");
        addOutput ("ring", "Ring");
        addOutput ("amp", "Amp");
        addOutput ("mix", "Ring+Amp");
        addParam (ParamInfo::knob ("ringlvl", "Ring Level", 0.0f, 2.0f, 1.0f));
        addParam (ParamInfo::knob ("initial", "Initial Gain", 0.0f, 1.0f, 0.0f));
        addParam (ParamInfo::knob ("cvamt", "CV Amt", 0.0f, 2.0f, 1.0f));
    }

    void process (int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            const float r = in (0)[i] * in (1)[i] * p (0);
            const float g = clampv (p (1) + in (2)[i] * p (2), 0.0f, 3.0f);
            const float a = in (0)[i] * g;
            out (0)[i] = r;
            out (1)[i] = a;
            out (2)[i] = r + a;
        }
    }
};

/** 24-dB-Tiefpass mit nachgeschaltetem VCA. */
class S2500FiltAmp : public Module
{
public:
    S2500FiltAmp() : Module ("s2500_filtamp")
    {
        addInput ("in", "In");
        addInput ("cv1", "Freq CV 1");
        addInput ("cv2", "Freq CV 2");
        addInput ("acv", "Amp CV", 1.0f);
        addOutput ("filter", "Filter");
        addOutput ("out", "Out");
        addParam (ParamInfo::knob ("cutoff", "Cutoff", 20.0f, 18000.0f, 1500.0f, "Hz", 900.0f));
        addParam (ParamInfo::knob ("res", "Resonance", 0.0f, 1.0f, 0.3f));
        addParam (ParamInfo::knob ("cv1", "CV 1 Amt", 0.0f, 4.0f, 1.0f, "oct"));
        addParam (ParamInfo::knob ("cv2", "CV 2 Amt", 0.0f, 4.0f, 0.0f, "oct"));
        addParam (ParamInfo::knob ("drive", "Drive", 0.5f, 3.0f, 1.2f));
        addParam (ParamInfo::knob ("gain", "Amp Gain", 0.0f, 2.0f, 1.0f));
    }

    void reset() override { lad.reset(); }

    void process (int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            const float fc = p (0) * std::exp2 (in (1)[i] * p (2) + in (2)[i] * p (3));
            const float f = lad.process (in (0)[i], fc, p (1), p (4), sampleRate);
            out (0)[i] = f;
            out (1)[i] = f * p (5) * clampv (in (3)[i], 0.0f, 3.0f);
        }
    }

private:
    Ladder lad;
};

class S2500Vco : public Module
{
public:
    S2500Vco() : Module ("s2500_vco")
    {
        addInput ("v", "V/Oct");
        addInput ("fm1", "FM 1");
        addInput ("fm2", "FM 2");
        addInput ("pwm", "PWM");
        addInput ("sync", "Sync");
        addOutput ("sine", "Sine");
        addOutput ("tri", "Triangle");
        addOutput ("saw", "Saw");
        addOutput ("pulse", "Pulse");
        addParam (ParamInfo::knob ("oct", "Octave", -4.0f, 3.0f, 0.0f, "oct", 0.0f, 1.0f));
        addParam (ParamInfo::knob ("tune", "Tune", -7.0f, 7.0f, 0.0f, "st"));
        addParam (ParamInfo::knob ("fm1", "FM 1 Amt", 0.0f, 4.0f, 0.0f, "oct"));
        addParam (ParamInfo::knob ("fm2", "FM 2 Amt", 0.0f, 4.0f, 0.0f, "oct"));
        addParam (ParamInfo::knob ("pw", "Pulse Width", 0.05f, 0.95f, 0.5f));
        addParam (ParamInfo::knob ("pwmamt", "PWM Amt", 0.0f, 1.0f, 0.0f));
    }

    void reset() override { v.reset(); edS = {}; }

    void process (int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            const float f = octToHz (p (0) + p (1) / 12.0f + in (0)[i] + in (1)[i] * p (2) + in (2)[i] * p (3));
            float s, t, w, q;
            v.tick (f, sampleRate, p (4) + 0.45f * p (5) * in (3)[i], edS.rising (in (4)[i]), s, t, w, q);
            out (0)[i] = s; out (1)[i] = t; out (2)[i] = w; out (3)[i] = q;
        }
    }

private:
    Vco v;
    EdgeDetector edS;
};
} // namespace

void registerSystemModules (std::vector<ModuleType>& list)
{
    auto add = [&list] (const char* id, const char* name, const char* cat, auto factory)
    {
        list.push_back ({ id, name, cat, [factory]() { return std::unique_ptr<Module> (factory()); } });
    };

    // System 100
    add ("s100_dualvco",   "112 Dual VCO",              "System 100", [] { return new S100DualVco(); });
    add ("s100_dualvcf",   "121 Dual Filter",           "System 100", [] { return new S100DualFilter(); });
    add ("s100_dualvca",   "130 Dual VCA",              "System 100", [] { return new S100DualVca(); });
    add ("s100_envlfo",    "140 Dual Envelope / LFO",   "System 100", [] { return new S100EnvLfo(); });
    add ("s100_ringnoise", "150 Ring Mod / Noise",      "System 100", [] { return new S100RingNoise(); });
    add ("s100_seq",       "182 Sequencer",       "System 100", [] { return new SeqModule ("s100_seq", 2); });
    add ("s100_portamento","297 Dual Portamento / Mixer",       "System 100", [] { return new S100Portamento(); });
    add ("s100_phaser",    "172 Phaser / Delay / LFO",  "System 100", [] { return new S100PhaserDelay(); });
    add ("s100_eq",        "174 Parametric EQ",         "System 100", [] { return new S100ParamEq(); });
    add ("s100_mixer",     "305 Mixer",               "System 100", [] { return new MixerModule ("s100_mixer", 4); });

    // System 55
    add ("s55_osc",        "921 Oscillator",            "System 55",  [] { return new S55Osc(); });
    add ("s55_ladder",     "904A Low-Pass Filter",         "System 55",  [] { return new S55Ladder(); });
    add ("s55_hpf",        "904B High-Pass Filter",      "System 55",  [] { return new S55Hpf(); });
    add ("s55_vca",        "902 VCA",        "System 55",  [] { return new S55Vca(); });
    add ("s55_env",        "911 Envelope Generator",     "System 55",  [] { return new S55Envelope(); });
    add ("s55_trigdelay",  "911A Dual Trigger Delay",    "System 55",  [] { return new S55TrigDelay(); });
    add ("s55_noise",      "903A Noise Generator",          "System 55",  [] { return new S55Noise(); });
    add ("s55_cvsum",      "992 Control Voltages",             "System 55",  [] { return new S55CvSum(); });
    add ("s55_filterbank", "914 Fixed Filter Bank",     "System 55",  [] { return new S55FilterBank(); });
    add ("s55_mixer",      "CP3A Mixer",               "System 55",  [] { return new MixerModule ("s55_mixer", 5); });

    // System 2500
    add ("s2500_vco",      "1004 Oscillator",            "System 2500", [] { return new S2500Vco(); });
    add ("s2500_env",      "1003 Dual ADSR",     "System 2500", [] { return new S2500Env(); });
    add ("s2500_modamp",   "1005 Modamp",        "System 2500", [] { return new S2500ModAmp(); });
    add ("s2500_filtamp",  "1006 Filtamp",          "System 2500", [] { return new S2500FiltAmp(); });
    add ("s2500_seq",      "1027 Sequencer",       "System 2500", [] { return new SeqModule ("s2500_seq", 3); });
}
} // namespace mod
