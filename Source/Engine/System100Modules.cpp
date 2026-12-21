/*
    "System 100": Studio-Rack-Module (112, 121, 130, 140, 150, 172, 182, 297, 305).
    Breiten, Regler, Schalter und Buchsen folgen den Handbuechern der Hardware; DSP und
    Frontplatten sind eigene Implementierungen.
*/

#include "ModuleFactory.h"
#include "Dsp.h"
#include "DspBlocks.h"
#include "PanelHelpers.h"

#include <algorithm>
#include <array>
#include <vector>

namespace mod
{
namespace
{
using namespace blocks;
using namespace panels;

constexpr uint32_t kAccent = 0xff6fcf97;

inline void plateRow (Pn& pn, float c0, float c1, int cy, int rows = 1)
{
    pn.plateCols (c0, c1, cy - 27, 38 + (rows - 1) * 32);
}


/** Linke/rechte Haelfte (3 Spalten) fuer die Doppelmodule 112/121/130. */
inline void halfSec (PanelLayout& p, int h, const char* title) { p.sections.push_back ({ 3 + h * 117, 30, 114, 330, title }); }

/** Frequenz-Skalierung eines Reglers 0..1 in einem Bereich lo..hi (logarithmisch). */
inline float logMap (float x, float lo, float hi) { return lo * std::pow (hi / lo, clampv (x, 0.0f, 1.0f)); }

// ===========================================================================
// 112 Dual VCO (16 HP)
// ===========================================================================
class Vco112 : public Module
{
public:
    static constexpr int kPer = 7;   // wave, range, pitch, pw, manual, modlvl, sync

    Vco112() : Module ("s100_dualvco")
    {
        for (int v = 1; v <= 2; ++v)
        {
            const juce::String n (v);
            addInput ("pwm" + n, "PW Mod");
            addInput ("cva" + n, "Mod 1");
            addInput ("cvb" + n, "Mod 2");
            addInput ("cvc" + n, "Mod 3");
            addInput ("sync" + n, "Sync In");
        }
        for (int v = 1; v <= 2; ++v)
        {
            const juce::String n (v);
            addOutput ("outa" + n, "Out A");
            addOutput ("outb" + n, "Out B");
            addOutput ("syncout" + n, "Sync");
        }
        for (int v = 1; v <= 2; ++v)
        {
            const juce::String n (v);
            addParam (ParamInfo::choice ("wave" + n, "Waveform " + n, { "Pulse", "Triangle", "Saw" }, 2));
            addParam (ParamInfo::choice ("range" + n, "Range " + n, { "32'", "16'", "8'", "4'", "2'" }, 2));
            addParam (ParamInfo::knob ("pitch" + n, "Pitch", -12.0f, 12.0f, 0.0f, "st"));
            addParam (ParamInfo::knob ("pw" + n, "PWM", 0.0f, 1.0f, 0.0f));
            addParam (ParamInfo::knob ("manual" + n, "Man", 0.05f, 0.5f, 0.5f));
            addParam (ParamInfo::knob ("modlvl" + n, "Mod", 0.0f, 1.0f, 0.0f));
            addParam (ParamInfo::choice ("sync" + n, "Sync " + n, { "Weak", "Strong" }, 1));
        }
        buildPanel();
    }

    const PanelLayout* customPanel() const override { return &panel; }
    void reset() override { v[0].reset(); v[1].reset(); ed[0] = ed[1] = {}; }

    void process (int n) override
    {
        static const float rangeOct[] = { -2.0f, -1.0f, 0.0f, 1.0f, 2.0f };
        for (int c = 0; c < 2; ++c)
        {
            const int pb = c * kPer, ib = c * 5, ob = c * 3;
            const bool syncPatched = isConnected (ib + 4);
            const bool strong = p (pb + 6) > 0.5f;
            const float base = rangeOct[(int) p (pb + 1) % 5] + p (pb + 2) / 12.0f;
            const int wv = (int) p (pb);
            for (int i = 0; i < n; ++i)
            {
                const float cv = in (ib + 1)[i] + in (ib + 2)[i] + in (ib + 3)[i];
                const float pw = p (pb + 4) - p (pb + 3) * in (ib)[i] * 0.45f;
                bool sy = false;
                if (syncPatched && ed[c].rising (in (ib + 4)[i]))
                    sy = strong || v[c].ph > 0.5;
                float s, t, w, q;
                v[c].tick (octToHz (base + cv * p (pb + 5)), sampleRate, pw, sy, s, t, w, q);
                const float o = wv == 0 ? q : (wv == 1 ? t : w);
                out (ob)[i] = o;
                out (ob + 1)[i] = o;
                out (ob + 2)[i] = v[c].wrapped ? 1.0f : 0.0f;
            }
        }
    }

private:
    void buildPanel()
    {
        Pn pn (panel, 16, "112 DUAL VCO", kAccent, 38, 6);
        pn.theme (1);
        for (int c = 1; c <= 2; ++c)
        {
            const juce::String n (c);
            const float b = (float) (c - 1) * 3.0f;
            halfSec (panel, c - 1, c == 1 ? "VCO 1" : "VCO 2");
            pn.knob (("pitch" + n).toRawUTF8(), b, 44);
            pn.knob (("manual" + n).toRawUTF8(), b + 1, 44);
            pn.knob (("pw" + n).toRawUTF8(), b + 2, 44);
            pn.knob (("modlvl" + n).toRawUTF8(), b, 84);
            pn.comboCols (("sync" + n).toRawUTF8(), b + 1, 2, 98);
            pn.comboCols (("wave" + n).toRawUTF8(), b, 3, 128);
            pn.comboCols (("range" + n).toRawUTF8(), b, 3, 156);
            const int j = jy (184, 0);
            pn.in (("pwm" + n).toRawUTF8(), b, j);
            pn.in (("cva" + n).toRawUTF8(), b + 1, j);
            pn.in (("cvb" + n).toRawUTF8(), b + 2, j);
            pn.in (("cvc" + n).toRawUTF8(), b, jy (184, 1));
            pn.in (("sync" + n).toRawUTF8(), b + 1, jy (184, 1));
            plateRow (pn, b, b + 3, jy (184, 2));
            pn.out (("outa" + n).toRawUTF8(), b, jy (184, 2));
            pn.out (("outb" + n).toRawUTF8(), b + 1, jy (184, 2));
            pn.out (("syncout" + n).toRawUTF8(), b + 2, jy (184, 2));
        }
    }

    PanelLayout panel;
    Vco v[2];
    EdgeDetector ed[2];
};

// ===========================================================================
// 121 Dual Filter (16 HP)
// ===========================================================================
class Filter121 : public Module
{
public:
    static constexpr int kPer = 7;   // l1 l2 l3 res cutoff hpf modlvl

    Filter121() : Module ("s100_dualvcf")
    {
        for (int f = 1; f <= 2; ++f)
        {
            const juce::String n (f);
            for (int k = 1; k <= 3; ++k) addInput ("s" + juce::String (k) + n, "Sig In");
            for (int k = 1; k <= 3; ++k) addInput ("m" + juce::String (k) + n, "Mod In");
        }
        for (int f = 1; f <= 2; ++f)
        {
            addOutput ("out1" + juce::String (f), "Out 1");
            addOutput ("out2" + juce::String (f), "Out 2");
        }
        for (int f = 1; f <= 2; ++f)
        {
            const juce::String n (f);
            for (int k = 1; k <= 3; ++k) addParam (ParamInfo::knob ("l" + juce::String (k) + n, "Sig " + juce::String (k), 0.0f, 1.0f, k == 1 ? 1.0f : 0.0f));
            addParam (ParamInfo::knob ("res" + n, "Res", 0.0f, 1.0f, 0.2f));
            addParam (ParamInfo::knob ("cut" + n, "Cutoff", 20.0f, 20000.0f, 2000.0f, "Hz", 1000.0f));
            addParam (ParamInfo::choice ("hpf" + n, "Fixed HPF " + n, { "HPF Off", "1 kHz", "2 kHz", "5 kHz" }, 0));
            addParam (ParamInfo::knob ("modlvl" + n, "Mod", 0.0f, 1.0f, 0.5f));
        }
        buildPanel();
    }

    const PanelLayout* customPanel() const override { return &panel; }
    void reset() override { for (auto& c : ch) { c.lad.reset(); c.hp.reset(); } }

    void process (int n) override
    {
        static const float hpFc[] = { 0.0f, 1000.0f, 2000.0f, 5000.0f };
        for (int f = 0; f < 2; ++f)
        {
            const int pb = f * kPer, ib = f * 6;
            const int hm = (int) p (pb + 5);
            for (int i = 0; i < n; ++i)
            {
                float x = in (ib)[i] * p (pb) + in (ib + 1)[i] * p (pb + 1) + in (ib + 2)[i] * p (pb + 2);
                if (hm > 0)
                {
                    float lp, bp, h;
                    ch[f].hp.process (x, hpFc[hm], 0.7f, sampleRate, lp, bp, h);
                    x = h;
                }
                const float cv = (in (ib + 3)[i] + in (ib + 4)[i] + in (ib + 5)[i]) * p (pb + 6) * 4.0f;
                const float y = ch[f].lad.process (x, p (pb + 4) * std::exp2 (cv), p (pb + 3), 1.0f, sampleRate);
                out (f * 2)[i] = y;
                out (f * 2 + 1)[i] = y;
            }
        }
    }

private:
    struct Chan { Ladder lad; Svf hp; };

    void buildPanel()
    {
        Pn pn (panel, 16, "121 DUAL FILTER", kAccent, 38, 6);
        pn.theme (1);
        for (int f = 1; f <= 2; ++f)
        {
            const juce::String n (f);
            const float b = (float) (f - 1) * 3.0f;
            halfSec (panel, f - 1, f == 1 ? "VCF 1" : "VCF 2");
            pn.in (("s1" + n).toRawUTF8(), b, jy (44, 0)); pn.in (("s2" + n).toRawUTF8(), b + 1, jy (44, 0)); pn.in (("s3" + n).toRawUTF8(), b + 2, jy (44, 0));
            pn.knob (("l1" + n).toRawUTF8(), b, 90); pn.knob (("l2" + n).toRawUTF8(), b + 1, 90); pn.knob (("l3" + n).toRawUTF8(), b + 2, 90);
            pn.fader (("cut" + n).toRawUTF8(), b, 134, 104);
            pn.fader (("res" + n).toRawUTF8(), b + 1, 134, 104);
            pn.knob (("modlvl" + n).toRawUTF8(), b + 2, 134);
            pn.comboCols (("hpf" + n).toRawUTF8(), b, 3, 242);
            pn.in (("m1" + n).toRawUTF8(), b, jy (262, 0)); pn.in (("m2" + n).toRawUTF8(), b + 1, jy (262, 0)); pn.in (("m3" + n).toRawUTF8(), b + 2, jy (262, 0));
            plateRow (pn, b, b + 2, jy (262, 1));
            pn.out (("out1" + n).toRawUTF8(), b, jy (262, 1)); pn.out (("out2" + n).toRawUTF8(), b + 1, jy (262, 1));
        }
    }

    PanelLayout panel;
    Chan ch[2];
};

// ===========================================================================
// 130 Dual VCA (16 HP)
// ===========================================================================
class Vca130 : public Module
{
public:
    static constexpr int kPer = 8;   // sl1 sl2 sl3 ml1 ml2 ml3 init mode

    Vca130() : Module ("s100_dualvca")
    {
        for (int c = 1; c <= 2; ++c)
        {
            const juce::String n (c);
            for (int k = 1; k <= 3; ++k) addInput ("s" + juce::String (k) + n, "Sig In");
            for (int k = 1; k <= 3; ++k) addInput ("m" + juce::String (k) + n, "Mod In");
        }
        for (int c = 1; c <= 2; ++c)
        {
            addOutput ("hi" + juce::String (c), "High");
            addOutput ("lo" + juce::String (c), "Low");
        }
        for (int c = 1; c <= 2; ++c)
        {
            const juce::String n (c);
            for (int k = 1; k <= 3; ++k) addParam (ParamInfo::knob ("sl" + juce::String (k) + n, "Sig " + juce::String (k), 0.0f, 1.0f, k == 1 ? 1.0f : 0.0f));
            for (int k = 1; k <= 3; ++k) addParam (ParamInfo::knob ("ml" + juce::String (k) + n, "Mod " + juce::String (k), 0.0f, 1.0f, k == 1 ? 1.0f : 0.0f));
            addParam (ParamInfo::knob ("init" + n, "Initial", 0.0f, 1.0f, 0.0f));
            addParam (ParamInfo::choice ("mode" + n, "Response " + n, { "Linear", "Exponential" }, 1));
        }
        buildPanel();
    }

    const PanelLayout* customPanel() const override { return &panel; }

    void process (int n) override
    {
        for (int c = 0; c < 2; ++c)
        {
            const int pb = c * kPer, ib = c * 6;
            const bool expo = p (pb + 7) > 0.5f;
            for (int i = 0; i < n; ++i)
            {
                const float x = in (ib)[i] * p (pb) + in (ib + 1)[i] * p (pb + 1) + in (ib + 2)[i] * p (pb + 2);
                float g = p (pb + 6) + in (ib + 3)[i] * p (pb + 3) + in (ib + 4)[i] * p (pb + 4) + in (ib + 5)[i] * p (pb + 5);
                g = clampv (g, 0.0f, 2.0f);
                if (expo) g *= g;
                const float y = x * g;
                out (c * 2)[i] = y;
                out (c * 2 + 1)[i] = y * 0.1f;
            }
        }
    }

private:
    void buildPanel()
    {
        Pn pn (panel, 16, "130 DUAL VCA", kAccent, 38, 6);
        pn.theme (1);
        for (int c = 1; c <= 2; ++c)
        {
            const juce::String n (c);
            const float b = (float) (c - 1) * 3.0f;
            halfSec (panel, c - 1, c == 1 ? "VCA 1" : "VCA 2");
            for (int k = 1; k <= 3; ++k) pn.knob (("sl" + juce::String (k) + n).toRawUTF8(), b + (float) (k - 1), 44);
            for (int k = 1; k <= 3; ++k) pn.knob (("ml" + juce::String (k) + n).toRawUTF8(), b + (float) (k - 1), 88);
            pn.knob (("init" + n).toRawUTF8(), b, 132);
            pn.comboCols (("mode" + n).toRawUTF8(), b + 1, 2, 146);
            for (int k = 1; k <= 3; ++k) pn.in (("s" + juce::String (k) + n).toRawUTF8(), b + (float) (k - 1), jy (176, 0));
            for (int k = 1; k <= 3; ++k) pn.in (("m" + juce::String (k) + n).toRawUTF8(), b + (float) (k - 1), jy (176, 1));
            plateRow (pn, b, b + 2, jy (176, 2));
            pn.out (("hi" + n).toRawUTF8(), b, jy (176, 2));
            pn.out (("lo" + n).toRawUTF8(), b + 1, jy (176, 2));
        }
    }

    PanelLayout panel;
};

// ===========================================================================
// 140 Dual Envelope / LFO (16 HP)
// ===========================================================================
class EnvLfo140 : public Module
{
public:
    enum P { Manual, Attack, Decay, Sustain, Release, Range, Freq, Delay, Level, Wave };

    EnvLfo140() : Module ("s100_envlfo")
    {
        addInput ("gate", "Ext Gate");
        addInput ("fcv", "Freq CV");
        addInput ("trig", "Trigger");
        addOutput ("env1", "Env +");
        addOutput ("env2", "Env +");
        addOutput ("envn", "Env -");
        addOutput ("lfo", "LFO");
        addOutput ("lfon", "Inv");

        addParam (ParamInfo::toggle ("manual", "Manual Gate"));
        addParam (ParamInfo::knob ("a", "Attack", 0.001f, 10.0f, 0.01f, "s", 0.5f));
        addParam (ParamInfo::knob ("d", "Decay", 0.005f, 10.0f, 0.3f, "s", 0.8f));
        addParam (ParamInfo::knob ("s", "Sustain", 0.0f, 1.0f, 0.6f));
        addParam (ParamInfo::knob ("r", "Release", 0.005f, 10.0f, 0.3f, "s", 0.8f));
        addParam (ParamInfo::choice ("range", "Freq Range", { "Low", "Mid", "High" }, 1));
        addParam (ParamInfo::knob ("freq", "Freq", 0.0f, 1.0f, 0.5f));
        addParam (ParamInfo::knob ("delay", "Delay", 0.0f, 7.0f, 0.0f, "s", 1.5f));
        addParam (ParamInfo::choice ("level", "Output Level", { "1 V pk-pk", "10 V pk-pk" }, 1));
        addParam (ParamInfo::choice ("wave", "Waveform", { "Sine", "Triangle", "Pulse", "Saw", "Rev Saw" }, 1));
        buildPanel();
    }

    const PanelLayout* customPanel() const override { return &panel; }
    void reset() override { env.reset(); ph = 0.0; edTrig = {}; sinceTrig = 1 << 30; }

    void process (int n) override
    {
        static const float lo[] = { 0.05f, 0.2f, 0.5f }, hi[] = { 1.8f, 9.0f, 30.0f };
        const int r = (int) p (Range) % 3;
        const bool trigPatched = isConnected (2);
        const float lvl = p (Level) > 0.5f ? 1.0f : 0.1f;
        const int wv = (int) p (Wave);
        for (int i = 0; i < n; ++i)
        {
            const float g = (p (Manual) > 0.5f || in (0)[i] > 0.5f) ? 1.0f : 0.0f;
            const float e = env.process (g, p (Attack), p (Decay), p (Sustain), p (Release), 0.0f, sampleRate);
            out (0)[i] = e;
            out (1)[i] = e;
            out (2)[i] = -e;

            if (trigPatched && edTrig.rising (in (2)[i])) { sinceTrig = 0; ph = 0.0; }
            else if (sinceTrig < (1 << 30)) ++sinceTrig;
            const float f = logMap (p (Freq), lo[r], hi[r]) * std::exp2 (in (1)[i]);
            ph += (double) f / sampleRate;
            ph -= std::floor (ph);
            const float t = (float) ph;
            float v;
            switch (wv)
            {
                case 0: v = std::sin (kTwoPi * t); break;
                case 1: v = 1.0f - 4.0f * std::abs (t - 0.5f); break;
                case 2: v = t < 0.5f ? 1.0f : -1.0f; break;
                case 3: v = 2.0f * t - 1.0f; break;
                default: v = 1.0f - 2.0f * t; break;
            }
            const bool waiting = trigPatched && (double) sinceTrig < (double) p (Delay) * sampleRate;
            const float o = waiting ? 0.0f : v * lvl;
            out (3)[i] = o;
            out (4)[i] = -o;
        }
    }

private:
    void buildPanel()
    {
        Pn pn (panel, 16, "140 ENV / LFO", kAccent);
        pn.theme (1);
        pn.sec (30, 172, "ENVELOPE");
        pn.fader ("a", 0, 44, 112); pn.fader ("d", 1, 44, 112); pn.fader ("s", 2, 44, 112); pn.fader ("r", 3, 44, 112);
        pn.in ("gate", 4, 82);
        pn.comboCols ("manual", 4.0f, 1.0f, 120);
        const int j = jy (160, 0);
        plateRow (pn, 0, 3, j);
        pn.out ("env1", 0, j); pn.out ("env2", 1, j); pn.out ("envn", 2, j);

        pn.sec (206, 164, "LFO");
        pn.comboCols ("range", 0.0f, 1.667f, 220);
        pn.comboCols ("wave", 1.667f, 1.667f, 220);
        pn.comboCols ("level", 3.333f, 1.667f, 220);
        pn.knob ("freq", 0, 250); pn.knob ("delay", 1, 250);
        pn.in ("trig", 2, jy (250, 0)); pn.in ("fcv", 3, jy (250, 0));
        plateRow (pn, 3, 5, jy (250, 1));
        pn.out ("lfo", 3, jy (250, 1)); pn.out ("lfon", 4, jy (250, 1));
    }

    PanelLayout panel;
    Adsr env;
    EdgeDetector edTrig;
    double ph = 0.0;
    int sinceTrig = 1 << 30;
};

// ===========================================================================
// 150 Ring Mod / Noise / S&H / LFO (16 HP)
// ===========================================================================
class RingNoise150 : public Module
{
public:
    enum P { ShSrc, ClkRate, Lag, LfoWave, LfoRange, LfoFreq, LfoDelay, LfoLevel };
    enum In { IX, IY, IShIn, IShClk, ITrig, IFcv };
    enum Out { ORing, OPink1, OPink2, OWhite1, OWhite2, OClkOut, OShOut, OLfo1, OLfo2 };

    RingNoise150() : Module ("s100_ringnoise")
    {
        addInput ("x", "X In");
        addInput ("y", "Y In");
        addInput ("shin", "S&H In");
        addInput ("shclk", "Clk In");
        addInput ("trig", "Trigger");
        addInput ("fcv", "Freq CV");
        addOutput ("ring", "Ring");
        addOutput ("pink1", "Pink");
        addOutput ("pink2", "Pink");
        addOutput ("white1", "White");
        addOutput ("white2", "White");
        addOutput ("clkout", "Clk Out");
        addOutput ("shout", "S&H");
        addOutput ("lfo1", "LFO Out");
        addOutput ("lfo2", "LFO Out");

        addParam (ParamInfo::choice ("shsrc", "S&H Source", { "Ext", "LFO", "Noise" }, 2));
        addParam (ParamInfo::knob ("clkrate", "Rate", 0.1f, 60.0f, 4.0f, "Hz", 5.0f));
        addParam (ParamInfo::knob ("lag", "Lag", 0.0f, 1.0f, 0.0f, "s", 0.2f));
        addParam (ParamInfo::choice ("lfowave", "Waveform", { "Sine", "Triangle", "Square", "Ramp", "Saw" }, 1));
        addParam (ParamInfo::choice ("lforange", "Freq Range", { "Low", "Mid", "High" }, 1));
        addParam (ParamInfo::knob ("lfofreq", "Freq", 0.0f, 1.0f, 0.5f));
        addParam (ParamInfo::knob ("lfodelay", "Delay", 0.0f, 7.0f, 0.0f, "s", 1.5f));
        addParam (ParamInfo::choice ("lfolevel", "Output Level", { "x1", "x1/10" }, 0));
        buildPanel();
    }

    const PanelLayout* customPanel() const override { return &panel; }
    void reset() override { pink = {}; ph = 0.0; shVal = 0.0f; lagged = 0.0f; clkAcc = 0.0; edClk = {}; edTrig = {}; sinceTrig = 1 << 30; }

    void process (int n) override
    {
        static const float lo[] = { 0.05f, 0.2f, 0.5f }, hi[] = { 1.8f, 9.0f, 30.0f };
        const int r = (int) p (LfoRange) % 3;
        const int wv = (int) p (LfoWave);
        const float lvl = p (LfoLevel) > 0.5f ? 0.1f : 1.0f;
        const bool trigPatched = isConnected (ITrig), clkPatched = isConnected (IShClk);
        for (int i = 0; i < n; ++i)
        {
            const float w = rng.white();
            const float pk = pink.process (w) * 3.0f;
            out (OPink1)[i] = pk; out (OPink2)[i] = pk;
            out (OWhite1)[i] = w * 0.7f; out (OWhite2)[i] = w * 0.7f;

            // LFO
            if (trigPatched && edTrig.rising (in (ITrig)[i])) { sinceTrig = 0; ph = 0.0; }
            else if (sinceTrig < (1 << 30)) ++sinceTrig;
            ph += (double) (logMap (p (LfoFreq), lo[r], hi[r]) * std::exp2 (in (IFcv)[i])) / sampleRate;
            ph -= std::floor (ph);
            const float t = (float) ph;
            float v;
            switch (wv)
            {
                case 0: v = std::sin (kTwoPi * t); break;
                case 1: v = 1.0f - 4.0f * std::abs (t - 0.5f); break;
                case 2: v = t < 0.5f ? 1.0f : -1.0f; break;
                case 3: v = 1.0f - 2.0f * t; break;
                default: v = 2.0f * t - 1.0f; break;
            }
            const bool waiting = trigPatched && (double) sinceTrig < (double) p (LfoDelay) * sampleRate;
            const float lfo = waiting ? 0.0f : v * lvl;
            out (OLfo1)[i] = lfo; out (OLfo2)[i] = lfo;

            // Ringmodulator: X normalisiert auf Rauschen, Y auf den LFO
            const float x = isConnected (IX) ? in (IX)[i] : w * 0.7f;
            const float y = isConnected (IY) ? in (IY)[i] : lfo;
            out (ORing)[i] = x * y;

            // Sample & Hold
            bool tickNow = false;
            if (clkPatched) tickNow = edClk.rising (in (IShClk)[i]);
            else
            {
                clkAcc += (double) p (ClkRate) / sampleRate;
                if (clkAcc >= 1.0) { clkAcc -= 1.0; tickNow = true; }
            }
            out (OClkOut)[i] = clkAcc < 0.5 ? 1.0f : 0.0f;
            if (tickNow)
            {
                const int src = (int) p (ShSrc);
                shVal = src == 0 ? in (IShIn)[i] : (src == 1 ? lfo : w);
            }
            lagged = slewStep (lagged, shVal, p (Lag), sampleRate);
            out (OShOut)[i] = lagged;
        }
    }

private:
    void buildPanel()
    {
        Pn pn (panel, 16, "150 RING / NOISE", kAccent);
        pn.theme (1);
        pn.sec (30, 90, "RING MOD / NOISE");
        const int j1 = jy (44, 0), j2 = jy (44, 1);
        pn.in ("x", 0, j1); pn.in ("y", 1, j1);
        plateRow (pn, 2, 5, j1);
        pn.out ("ring", 2, j1); pn.out ("pink1", 3, j1); pn.out ("pink2", 4, j1);
        plateRow (pn, 0, 2, j2);
        pn.out ("white1", 0, j2); pn.out ("white2", 1, j2);
        pn.sec (124, 120, "SAMPLE & HOLD");
        pn.comboCols ("shsrc", 0.0f, 3.0f, 138);
        pn.fader ("clkrate", 0, 160, 80); pn.fader ("lag", 1, 160, 80);
        pn.in ("shin", 2, jy (166, 0)); pn.in ("shclk", 3, jy (166, 0));
        plateRow (pn, 3, 5, jy (166, 1));
        pn.out ("clkout", 3, jy (166, 1)); pn.out ("shout", 4, jy (166, 1));
        pn.sec (248, 124, "LFO");
        pn.comboCols ("lfowave", 0.0f, 1.667f, 262);
        pn.comboCols ("lforange", 1.667f, 1.667f, 262);
        pn.comboCols ("lfolevel", 3.333f, 1.667f, 262);
        pn.knob ("lfofreq", 0, 288); pn.knob ("lfodelay", 1, 288);
        pn.in ("trig", 2, jy (288, 0)); pn.in ("fcv", 2, jy (288, 1));
        plateRow (pn, 3, 5, jy (288, 0));
        pn.out ("lfo1", 3, jy (288, 0)); pn.out ("lfo2", 4, jy (288, 0));
    }

    PanelLayout panel;
    Rng rng;
    Pink pink;
    EdgeDetector edClk, edTrig;
    double ph = 0.0, clkAcc = 0.0;
    float shVal = 0.0f, lagged = 0.0f;
    int sinceTrig = 1 << 30;
};

// ===========================================================================
// 172 Phase Shifter / Delay / LFO (16 HP)
// ===========================================================================
class Phaser172 : public Module
{
public:
    enum P { ModInt, On, Shift, Res, Delay, LfoFreq, Thresh, GateTime };

    Phaser172() : Module ("s100_phaser")
    {
        addInput ("cv", "CV In");
        addInput ("in", "Sig In");
        addInput ("gatein", "Gate In");
        addOutput ("out", "Sig Out");
        addOutput ("lfo", "LFO");
        addOutput ("lfon", "Inv");
        addOutput ("gateout", "Gate Out");
        addParam (ParamInfo::knob ("modint", "Mod", 0.0f, 1.0f, 0.7f));
        addParam (ParamInfo::toggle ("on", "Effect", true));
        addParam (ParamInfo::knob ("shift", "Shift", 50.0f, 5000.0f, 600.0f, "Hz", 500.0f));
        addParam (ParamInfo::knob ("res", "Res", 0.0f, 0.95f, 0.4f));
        addParam (ParamInfo::knob ("delay", "Delay", 0.001f, 0.8f, 0.005f, "s", 0.1f));
        addParam (ParamInfo::knob ("lfofreq", "Freq", 0.02f, 20.0f, 0.5f, "Hz", 1.0f));
        addParam (ParamInfo::knob ("thresh", "Thresh", 0.0f, 1.0f, 0.3f));
        addParam (ParamInfo::knob ("gatetime", "Time", 0.005f, 2.0f, 0.1f, "s", 0.3f));
        buildPanel();
    }

    const PanelLayout* customPanel() const override { return &panel; }

    void prepare (double sr) override
    {
        Module::prepare (sr);
        buf.assign ((size_t) (sr * 0.85) + 8, 0.0f);
        wp = 0;
    }

    void reset() override { std::fill (buf.begin(), buf.end(), 0.0f); wp = 0; for (auto& z : ap) z = 0.0f; fbz = 0.0f; ph = 0.0; gateLeft = 0; }

    void process (int n) override
    {
        const int size = (int) buf.size();
        const bool cvPatched = isConnected (0);
        for (int i = 0; i < n; ++i)
        {
            ph += (double) p (LfoFreq) / sampleRate; ph -= std::floor (ph);
            const float l = 1.0f - 4.0f * std::abs ((float) ph - 0.5f);
            out (1)[i] = l; out (2)[i] = -l;

            const float mod = cvPatched ? in (0)[i] : l;
            const float fc = p (Shift) * std::exp2 (mod * p (ModInt) * 2.5f);
            const float tn = std::tan (kPi * clampv (fc, 20.0f, 0.45f * (float) sampleRate) / (float) sampleRate);
            const float a = (tn - 1.0f) / (tn + 1.0f);
            float x = std::tanh (in (1)[i] + p (Res) * fbz);
            for (auto& z : ap) { const float y = a * x + z; z = x - a * y; x = y; }
            fbz = std::tanh (x);
            const float wet = p (On) > 0.5f ? 0.5f * (in (1)[i] + x) : in (1)[i];

            const int d = clampv ((int) (p (Delay) * (float) sampleRate), 1, size - 2);
            const float dl = buf[(size_t) ((wp - d + size) % size)];
            buf[(size_t) wp] = std::tanh (wet);
            wp = (wp + 1) % size;
            out (0)[i] = p (Delay) > 0.006f ? 0.5f * (wet + dl) : wet;

            // Gate: Signal ueber der Schwelle loest einen Gate-Impuls aus
            if (std::abs (in (2)[i]) > p (Thresh)) gateLeft = (int) (p (GateTime) * (float) sampleRate);
            else if (gateLeft > 0) --gateLeft;
            out (3)[i] = gateLeft > 0 ? 1.0f : 0.0f;
        }
    }

private:
    void buildPanel()
    {
        Pn pn (panel, 16, "172 PHASE / DELAY", kAccent);
        pn.theme (1);
        pn.sec (30, 170, "PHASE SHIFTER / DELAY");
        pn.knob ("modint", 0, 44); pn.knob ("shift", 1, 44); pn.knob ("res", 2, 44); pn.knob ("delay", 3, 44);
        pn.comboCols ("on", 4.0f, 1.0f, 57);
        pn.in ("cv", 0, jy (92, 0)); pn.in ("in", 1, jy (92, 0));
        plateRow (pn, 2, 4, jy (92, 0));
        pn.out ("out", 2, jy (92, 0));
        pn.sec (204, 78, "LFO");
        pn.knob ("lfofreq", 0, 218);
        plateRow (pn, 1.5f, 3.5f, 218 + 30);
        pn.out ("lfo", 1.75f, 218 + 30); pn.out ("lfon", 2.75f, 218 + 30);
        pn.sec (286, 84, "GATE");
        pn.knob ("thresh", 0, 300); pn.knob ("gatetime", 1, 300);
        pn.in ("gatein", 2.5f, 300 + 30);
        plateRow (pn, 3.4f, 5, 300 + 30);
        pn.out ("gateout", 4.0f, 300 + 30);
    }

    PanelLayout panel;
    std::vector<float> buf;
    int wp = 0, gateLeft = 0;
    float ap[4] = { 0, 0, 0, 0 };
    float fbz = 0.0f;
    double ph = 0.0;
};

// ===========================================================================
// 182 Sequencer (16 HP): zwei Kanaele a 8 Stufen
// ===========================================================================
class Seq182 : public Module
{
public:
    enum P { Tempo, Delay, Gate, Steps, StepMode, Run, Series, ChBase };   // dann 16 Stufen
    enum In { ITempoCv, ITrig };
    enum Out { OCv1, OCv2, OGate, OTrig };

    Seq182() : Module ("s100_seq")
    {
        addInput ("tempocv", "Tempo");
        addInput ("trig", "Clk In");
        addOutput ("cv1", "CV 1");
        addOutput ("cv2", "CV 2");
        addOutput ("gate", "Gate");
        addOutput ("trigout", "Trig");
        addParam (ParamInfo::knob ("tempo", "Tempo", 20.0f, 400.0f, 120.0f, "bpm", 150.0f));
        addParam (ParamInfo::knob ("delay", "Delay", 0.0f, 10.0f, 0.0f, "s", 1.0f));
        addParam (ParamInfo::knob ("gate", "Gate", 0.1f, 0.9f, 0.5f));
        addParam (ParamInfo::knob ("steps", "Steps", 1.0f, 8.0f, 8.0f, "", 0.0f, 1.0f));
        addParam (ParamInfo::choice ("stepmode", "Step Mode", { "Repeat", "Step", "Single" }, 0));
        addParam (ParamInfo::toggle ("run", "Start/Stop", true));
        addParam (ParamInfo::choice ("series", "Mode", { "Parallel", "Series" }, 0));
        static const int pat1[8] = { 0, 3, 7, 10, 12, 10, 7, 3 }, pat2[8] = { 0, 0, 5, 5, 7, 7, 12, 0 };
        for (int c = 1; c <= 2; ++c)
            for (int s = 1; s <= 8; ++s)
                addParam (ParamInfo::knob ("c" + juce::String (c) + "s" + juce::String (s), juce::String (s),
                                           -12.0f, 24.0f, (float) (c == 1 ? pat1[s - 1] : pat2[s - 1]), "st", 0.0f, 1.0f));
        buildPanel();
    }

    const PanelLayout* customPanel() const override { return &panel; }
    void reset() override { acc = 1.0; gateT = 1.0; edClk = {}; step = -1; pos = 0; cv1Z = 0.0f; pulse = {}; finished = false; edRunLast = true; }

    void process (int n) override
    {
        const bool extClock = isConnected (ITrig);
        const bool seriesMode = p (Series) > 0.5f;
        const int mode = (int) p (StepMode);
        const int len = juce::jlimit (1, 8, (int) std::lround (p (Steps)));
        const int total = seriesMode ? len * 2 : len;
        for (int i = 0; i < n; ++i)
        {
            const bool run = p (Run) > 0.5f && ! finished;
            if (p (Run) > 0.5f && ! edRunLast) finished = false;
            edRunLast = p (Run) > 0.5f;
            const float bpm = p (Tempo) * std::exp2 (in (ITempoCv)[i]);
            bool fire = false;
            if (run)
            {
                if (extClock) fire = edClk.rising (in (ITrig)[i]);
                else
                {
                    acc += (double) bpm / 60.0 * 2.0 / sampleRate;
                    if (acc >= 1.0) { acc -= 1.0; fire = true; }
                }
            }
            if (fire) gateT = 0.0;
            if (! extClock) gateT = acc; else gateT += (double) bpm / 60.0 * 2.0 / sampleRate;
            if (fire)
            {
                pos = step + 1;
                if (pos >= total)
                {
                    if (mode == 2) { finished = true; pos = total - 1; }
                    else pos = 0;
                }
                step = pos;
                pulse.trigger (sampleRate);
            }
            const int st = step < 0 ? 0 : step;
            float a, b;
            if (seriesMode)
            {
                const int k = st % len, half = st >= len ? 1 : 0;
                a = b = p (ChBase + half * 8 + k);
            }
            else
            {
                a = p (ChBase + (st % len));
                b = p (ChBase + 8 + (st % len));
            }
            cv1Z = slewStep (cv1Z, a / 12.0f, p (Delay), sampleRate);
            out (OCv1)[i] = cv1Z;
            out (OCv2)[i] = b / 12.0f;
            out (OGate)[i] = (step >= 0 && run && gateT < (double) p (Gate)) ? 1.0f : 0.0f;
            out (OTrig)[i] = pulse.process() ? 1.0f : 0.0f;
        }
    }

private:
    void buildPanel()
    {
        Pn pn (panel, 16, "182 SEQUENCER", kAccent, 38, 6);
        pn.theme (1);
        pn.sec (30, 96, "CHANNEL 1");
        for (int s = 1; s <= 8; ++s)
            pn.knob (("c1s" + juce::String (s)).toRawUTF8(), (float) ((s - 1) % 6), 44 + ((s - 1) / 6) * 38);
        pn.sec (128, 96, "CHANNEL 2");
        for (int s = 1; s <= 8; ++s)
            pn.knob (("c2s" + juce::String (s)).toRawUTF8(), (float) ((s - 1) % 6), 142 + ((s - 1) / 6) * 38);
        pn.knob ("tempo", 0, 228); pn.knob ("delay", 1, 228); pn.knob ("gate", 2, 228); pn.knob ("steps", 3, 228);
        pn.comboCols ("run", 4.0f, 2.0f, 240);
        pn.comboCols ("stepmode", 0.0f, 3.0f, 268);
        pn.comboCols ("series", 3.0f, 3.0f, 268);
        const int j = jy (296, 0);
        pn.in ("tempocv", 0, j); pn.in ("trig", 1, j);
        plateRow (pn, 2, 6, j);
        pn.out ("cv1", 2, j); pn.out ("cv2", 3, j); pn.out ("gate", 4, j); pn.out ("trigout", 5, j);
    }

    PanelLayout panel;
    EdgeDetector edClk;
    double acc = 1.0, gateT = 1.0;
    PulseGen pulse;
    int step = -1, pos = 0;
    float cv1Z = 0.0f;
    bool finished = false, edRunLast = true;
};

// ===========================================================================
// 297 Dual Portamento / CV-Mixer (16 HP)
// ===========================================================================
class Porta297 : public Module
{
public:
    Porta297() : Module ("s100_portamento")
    {
        for (int c = 1; c <= 2; ++c)
        {
            addInput ("pin" + juce::String (c), "In");
            addInput ("pcv" + juce::String (c), "CV");
        }
        for (int m = 1; m <= 2; ++m)
            for (int k = 1; k <= 3; ++k)
                addInput ("m" + juce::String (m) + juce::String (k), "Mix In");
        for (int c = 1; c <= 2; ++c) addOutput ("pout" + juce::String (c), "Out");
        for (int m = 1; m <= 2; ++m)
        {
            addOutput ("inv" + juce::String (m), "Inv Out");
            addOutput ("non" + juce::String (m), "Non-Inv");
        }
        addOutput ("pos10", "+10 V");
        addOutput ("neg10", "-10 V");

        addParam (ParamInfo::knob ("time1", "Time 1", 0.0f, 3.0f, 0.1f, "s", 0.3f));
        addParam (ParamInfo::knob ("time2", "Time 2", 0.0f, 3.0f, 0.1f, "s", 0.3f));
        for (int m = 1; m <= 2; ++m)
            for (int k = 1; k <= 3; ++k)
                addParam (ParamInfo::knob ("l" + juce::String (m) + juce::String (k), "Lvl " + juce::String (k), 0.0f, 1.0f, 1.0f));
        addParam (ParamInfo::knob ("v10", "+/-10 V", 0.0f, 1.0f, 0.5f));
        buildPanel();
    }

    const PanelLayout* customPanel() const override { return &panel; }
    void reset() override { y[0] = y[1] = 0.0f; }

    void process (int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            for (int c = 0; c < 2; ++c)
            {
                const float t = p (c) * std::exp2 (-in (c * 2 + 1)[i] * 2.0f);
                y[c] = slewStep (y[c], in (c * 2)[i], t, sampleRate);
                out (c)[i] = y[c];
            }
            for (int m = 0; m < 2; ++m)
            {
                const float s = in (4 + m * 3)[i] * p (2 + m * 3) + in (5 + m * 3)[i] * p (3 + m * 3) + in (6 + m * 3)[i] * p (4 + m * 3);
                out (2 + m * 2)[i] = -s;
                out (3 + m * 2)[i] = s;
            }
            out (6)[i] = p (8) * 2.0f;
            out (7)[i] = -p (8) * 2.0f;
        }
    }

private:
    void buildPanel()
    {
        Pn pn (panel, 16, "297 PORTAMENTO", kAccent, 40);
        pn.theme (1);
        const int lw = (int) std::lround (pn.colw * 3.0f) + 2, rx = 3 + lw + 3;
        for (int m = 1; m <= 2; ++m)
        {
            const int y = m == 1 ? 30 : 166;
            panel.sections.push_back ({ 3, y, lw, 132, m == 1 ? "MIXER 1" : "MIXER 2" });
            const juce::String n (m);
            for (int k = 1; k <= 3; ++k) pn.knob (("l" + n + juce::String (k)).toRawUTF8(), (float) (k - 1), y + 14);
            for (int k = 1; k <= 3; ++k) pn.in (("m" + n + juce::String (k)).toRawUTF8(), (float) (k - 1), jy (y + 60, 0));
            plateRow (pn, 0, 2, jy (y + 60, 1));
            pn.out (("inv" + n).toRawUTF8(), 0, jy (y + 60, 1));
            pn.out (("non" + n).toRawUTF8(), 1, jy (y + 60, 1));
        }
        panel.sections.push_back ({ 3, 302, lw, 68, "OFFSET" });
        pn.knob ("v10", 0, 314);
        plateRow (pn, 1, 3, jy (314, 0));
        pn.out ("pos10", 1, jy (314, 0)); pn.out ("neg10", 2, jy (314, 0));
        panel.sections.push_back ({ rx, 30, 237 - rx, 340, "PORTAMENTO" });
        pn.fader ("time1", 3, 46, 150); pn.fader ("time2", 4, 46, 150);
        pn.in ("pin1", 3, jy (204, 0)); pn.in ("pin2", 4, jy (204, 0));
        pn.in ("pcv1", 3, jy (204, 1)); pn.in ("pcv2", 4, jy (204, 1));
        plateRow (pn, 3, 5, jy (204, 2));
        pn.out ("pout1", 3, jy (204, 2)); pn.out ("pout2", 4, jy (204, 2));
    }

    PanelLayout panel;
    float y[2] = { 0, 0 };
};

// ===========================================================================
// 305 EQ / Mixer / Output (24 HP)
// ===========================================================================
class Mixer305 : public Module
{
public:
    enum P { Vol1 = 0, Pan1 = 4, EqLvl1 = 8, EqBw1 = 12, EqFreq1 = 16, EqByp = 20, MixLvl, Tone, Master, Phones };

    Mixer305() : Module ("s100_305")
    {
        for (int k = 1; k <= 4; ++k) addInput ("m" + juce::String (k), "Mix In " + juce::String (k));
        addInput ("eqin", "EQ In");
        addOutput ("eqout1", "EQ Out");
        addOutput ("eqout2", "EQ Out");
        addOutput ("outl", "Out L");
        addOutput ("outr", "Out R");
        addOutput ("phones", "Phones");

        for (int k = 1; k <= 4; ++k) addParam (ParamInfo::knob ("vol" + juce::String (k), "Vol " + juce::String (k), 0.0f, 1.5f, k == 1 ? 1.0f : 0.0f));
        for (int k = 1; k <= 4; ++k) addParam (ParamInfo::knob ("pan" + juce::String (k), "Pan " + juce::String (k), -1.0f, 1.0f, 0.0f));
        for (int k = 1; k <= 4; ++k) addParam (ParamInfo::knob ("eqlvl" + juce::String (k), "Level " + juce::String (k), -15.0f, 15.0f, 0.0f, "dB"));
        for (int k = 1; k <= 4; ++k) addParam (ParamInfo::knob ("eqbw" + juce::String (k), "BW " + juce::String (k), 0.3f, 6.0f, 1.0f));
        static const float fr[4] = { 100.0f, 400.0f, 1600.0f, 6000.0f };
        for (int k = 1; k <= 4; ++k) addParam (ParamInfo::knob ("eqfreq" + juce::String (k), "Freq " + juce::String (k), 40.0f, 14000.0f, fr[k - 1], "Hz", 800.0f));
        addParam (ParamInfo::choice ("eqbyp", "EQ / Bypass", { "EQ", "Bypass" }, 0));
        addParam (ParamInfo::knob ("mixlvl", "Mix", 0.0f, 1.5f, 1.0f));
        addParam (ParamInfo::choice ("tone", "Tone", { "Off", "220 Hz", "440 Hz", "880 Hz" }, 0));
        addParam (ParamInfo::knob ("master", "Master", 0.0f, 1.5f, 1.0f));
        addParam (ParamInfo::knob ("phones", "Phones", 0.0f, 1.0f, 0.5f));
        buildPanel();
    }

    const PanelLayout* customPanel() const override { return &panel; }
    void reset() override { for (auto& b : eq) b.reset(); tonePh = 0.0; }

    void process (int n) override
    {
        for (int k = 0; k < 4; ++k) eq[k].setPeak (p (EqFreq1 + k), p (EqBw1 + k), p (EqLvl1 + k), sampleRate);
        const bool byp = p (EqByp) > 0.5f;
        static const float toneHz[] = { 0.0f, 220.0f, 440.0f, 880.0f };
        const float th = toneHz[(int) p (Tone) % 4];
        const bool eqPatched = isConnected (4);
        for (int i = 0; i < n; ++i)
        {
            float x = in (4)[i];
            if (! byp) for (auto& b : eq) x = b.process (x);
            out (0)[i] = x; out (1)[i] = x;

            float l = 0.0f, r = 0.0f;
            for (int k = 0; k < 4; ++k)
            {
                const float s = (k == 0 && ! isConnected (0) && eqPatched) ? x : in (k)[i];
                const float g = s * p (Vol1 + k);
                const float pan = p (Pan1 + k);
                l += g * std::sqrt (0.5f * (1.0f - pan));
                r += g * std::sqrt (0.5f * (1.0f + pan));
            }
            if (th > 0.0f)
            {
                tonePh += (double) th / sampleRate; tonePh -= std::floor (tonePh);
                const float t = 0.2f * std::sin (kTwoPi * (float) tonePh);
                l += t; r += t;
            }
            l *= p (MixLvl) * p (Master);
            r *= p (MixLvl) * p (Master);
            out (2)[i] = l; out (3)[i] = r;
            out (4)[i] = 0.5f * (l + r) * p (Phones) * 2.0f;
        }
    }

private:
    void buildPanel()
    {
        Pn pn (panel, 24, "305 EQ / MIXER / OUTPUT", kAccent);
        pn.theme (1);
        const int lw = (int) std::lround (pn.colw * 4.0f) + 2;
        panel.sections.push_back ({ 3, 30, lw, 218, "PARAMETRIC EQ" });
        panel.sections.push_back ({ 3 + lw + 3, 30, 354 - lw - 3, 218, "MIXER" });
        for (int k = 1; k <= 4; ++k)
        {
            pn.knob (("eqlvl" + juce::String (k)).toRawUTF8(), (float) (k - 1), 44);
            pn.knob (("eqbw" + juce::String (k)).toRawUTF8(), (float) (k - 1), 88);
            pn.knob (("eqfreq" + juce::String (k)).toRawUTF8(), (float) (k - 1), 132);
            pn.fader (("vol" + juce::String (k)).toRawUTF8(), (float) (3 + k), 44, 104);
            pn.knob (("pan" + juce::String (k)).toRawUTF8(), (float) (3 + k), 152);
            pn.in (("m" + juce::String (k)).toRawUTF8(), (float) (3 + k), jy (196, 0));
        }
        pn.comboCols ("eqbyp", 0, 3, 174);
        pn.in ("eqin", 0, jy (200, 0));
        plateRow (pn, 1.5f, 4, jy (200, 0));
        pn.out ("eqout1", 2, jy (200, 0)); pn.out ("eqout2", 3, jy (200, 0));
        panel.sections.push_back ({ 3, 252, 354, 118, "OUTPUT" });
        pn.knob ("mixlvl", 0, 268); pn.knob ("master", 1, 268); pn.knob ("phones", 2, 268);
        pn.comboCols ("tone", 3, 2, 280);
        const int jo = jy (288, 0);
        plateRow (pn, 5, 8, jo);
        pn.out ("outl", 5, jo); pn.out ("outr", 6, jo); pn.out ("phones", 7, jo);
    }

    PanelLayout panel;
    Biquad eq[4];
    double tonePh = 0.0;
};

// ===========================================================================
// 174 Parametric EQ (16 HP)
// ===========================================================================
class Eq174 : public Module
{
public:
    Eq174() : Module ("s100_eq")
    {
        addInput ("in", "In"); addOutput ("out", "Out");
        static const float fr[4] = { 100.0f, 400.0f, 1600.0f, 6000.0f };
        for (int k = 1; k <= 4; ++k) addParam (ParamInfo::knob ("lvl" + juce::String (k), "Level " + juce::String (k), -15.0f, 15.0f, 0.0f, "dB"));
        for (int k = 1; k <= 4; ++k) addParam (ParamInfo::knob ("bw" + juce::String (k), "BW " + juce::String (k), 0.3f, 6.0f, 1.0f));
        for (int k = 1; k <= 4; ++k) addParam (ParamInfo::knob ("freq" + juce::String (k), "Freq " + juce::String (k), 40.0f, 14000.0f, fr[k - 1], "Hz", 800.0f));
        addParam (ParamInfo::choice ("byp", "EQ / Bypass", { "EQ", "Bypass" }, 0));
        Pn pn (panel, 16, "174 PARAMETRIC EQ", kAccent, 52, 4);
        pn.theme (1);
        pn.sec (30, 340, "EQ");
        for (int k = 1; k <= 4; ++k)
        {
            pn.fader (("lvl" + juce::String (k)).toRawUTF8(), (float) (k - 1), 44, 100);
            pn.fader (("bw" + juce::String (k)).toRawUTF8(), (float) (k - 1), 150, 80);
            pn.knob (("freq" + juce::String (k)).toRawUTF8(), (float) (k - 1), 234);
        }
        pn.comboCols ("byp", 1, 2, 292);
        pn.in ("in", 0, jy (300, 0));
        plateRow (pn, 3, 4, jy (300, 0)); pn.out ("out", 3, jy (300, 0));
    }
    const PanelLayout* customPanel() const override { return &panel; }
    void reset() override { for (auto& b : eq) b.reset(); }
    void process (int n) override
    {
        for (int k = 0; k < 4; ++k) eq[k].setPeak (p (8 + k), p (4 + k), p (k), sampleRate);
        const bool byp = p (12) > 0.5f;
        for (int i = 0; i < n; ++i)
        {
            float x = in (0)[i];
            if (! byp) for (auto& b : eq) x = b.process (x);
            out (0)[i] = x;
        }
    }
private:
    PanelLayout panel; Biquad eq[4];
};
} // namespace

void registerSystem100Modules (std::vector<ModuleType>& list)
{
    auto add = [&list] (const char* id, const char* name, auto factory)
    {
        list.push_back ({ id, name, "System 100", [factory]() { return std::unique_ptr<Module> (factory()); } });
    };
    add ("s100_dualvco",    "112 Dual VCO",              [] { return new Vco112(); });
    add ("s100_dualvcf",    "121 Dual Filter",           [] { return new Filter121(); });
    add ("s100_dualvca",    "130 Dual VCA",              [] { return new Vca130(); });
    add ("s100_envlfo",     "140 Dual Envelope / LFO",   [] { return new EnvLfo140(); });
    add ("s100_ringnoise",  "150 Ring Mod / Noise / S&H", [] { return new RingNoise150(); });
    add ("s100_phaser",     "172 Phase Shifter / Delay", [] { return new Phaser172(); });
    add ("s100_seq",        "182 Sequencer",             [] { return new Seq182(); });
    add ("s100_portamento", "297 Dual Portamento",       [] { return new Porta297(); });
    add ("s100_eq",         "174 Parametric EQ",         [] { return new Eq174(); });
    add ("s100_305",        "305 EQ / Mixer / Output",   [] { return new Mixer305(); });
}
} // namespace mod
