/*
    "System 100": Studio-Rack-Module (112, 121, 130, 140, 150, 172, 182, 297, 305).
    Breiten, Regler, Schalter und Buchsen folgen den Handbuechern der Hardware; DSP und
    Frontplatten sind eigene Implementierungen.
*/

#include "ModuleFactory.h"
#include "AnalogWaves.h"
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
        for (int v = 1; v <= 2; ++v)
        {
            addParam (ParamInfo::knob ("modb" + juce::String (v), "Mod 2", 0.0f, 1.0f, 0.0f));
            addParam (ParamInfo::knob ("modc" + juce::String (v), "Mod 3", 0.0f, 1.0f, 0.0f));
        }
        buildPanel();
    }

    const PanelLayout* customPanel() const override { return &panel; }
    void reset() override { v[0].reset(); v[1].reset(); ed[0] = ed[1] = {}; coupling[0].reset(); coupling[1].reset(); }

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
                const float cv = in (ib + 1)[i] * p (pb + 5) + in (ib + 2)[i] * p (2 * kPer + c * 2) + in (ib + 3)[i] * p (2 * kPer + c * 2 + 1);
                const float pw = p (pb + 4) - p (pb + 3) * in (ib)[i] * 0.45f;
                bool sy = false;
                if (syncPatched && ed[c].rising (in (ib + 4)[i]))
                    sy = strong || v[c].ph > 0.5;
                float s, t, w, q;
                v[c].tick (octToHz (base + cv), sampleRate, pw, sy, s, t, w, q);
                const float raw = wv == 0 ? q * waves::kRolandPulse : (wv == 1 ? t * waves::kRolandTri : w * waves::kRolandSaw);
                const float o = coupling[c].process (raw, wv == 0 ? waves::kRolandPulseHz : (wv == 1 ? waves::kRolandTriHz : waves::kRolandSawHz), octToHz (base + cv), sampleRate);
                out (ob)[i] = o;
                out (ob + 1)[i] = o;
                out (ob + 2)[i] = v[c].wrapped ? 1.0f : 0.0f;
            }
        }
    }

private:
    void buildPanel()
    {
        Abs a (panel, 16, 1);
        panel.dials = 3;
        for (int c = 0; c < 2; ++c)
        {
            const juce::String n (c + 1);
            const int x = c * 238;
            a.pill (x + 119, 30, "VCO");
            a.text (x + 45, 50, "PW MOD"); a.text (x + 160, 50, "1 VCO OUT 2");
            a.in ("pwm" + n, x + 44, 86); a.out ("outa" + n, x + 119, 86); a.out ("outb" + n, x + 193, 86);
            a.text (x + 119, 145, "MANUAL");
            a.knob ("pw" + n, x + 45, 185, 42); a.knob ("manual" + n, x + 119, 185, 42);
            a.lever ("wave" + n, x + 193, 162, 212);
            a.text (x + 222, 165, "PUL", 6); a.text (x + 222, 186, "TRI", 6); a.text (x + 222, 207, "SAW", 6);
            a.text (x + 80, 255, "RANGE");
            a.rotary ("range" + n, x + 80, 328, 80);
            a.text (x + 20, 310, "32'", 7); a.text (x + 36, 282, "16'", 7); a.text (x + 80, 270, "8'", 7);
            a.text (x + 124, 282, "4'", 7); a.text (x + 140, 310, "2'", 7);
            a.text (x + 193, 255, "SYNC"); a.text (x + 156, 275, "OUT", 7); a.out ("syncout" + n, x + 193, 297);
            a.in ("sync" + n, x + 193, 363); a.text (x + 158, 388, "IN", 7);
            a.text (x + 80, 392, "PITCH");
            a.knob ("pitch" + n, x + 80, 465, 80, 0, 0xffff7a30);
            a.text (x + 193, 430, "WEAK", 7); a.lever ("sync" + n, x + 193, 443, 488); a.text (x + 193, 502, "STRONG", 7);
            a.knob ("modlvl" + n, x + 44, 563, 42); a.knob ("modb" + n, x + 119, 563, 42); a.knob ("modc" + n, x + 193, 563, 42);
            a.in ("cva" + n, x + 44, 670); a.in ("cvb" + n, x + 119, 670); a.in ("cvc" + n, x + 193, 670);
            a.text (x + 119, 712, "1 MOD IN 2 MOD IN 3", 7);
        }
        a.vline (239, 20, 720);
        a.text (240, 742, "112", 12);
    }

    PanelLayout panel;
    Vco v[2];
    waves::RolandCoupling coupling[2];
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
            addParam (ParamInfo::choice ("hpf" + n, "Fixed HPF " + n, { "Off", "1K", "2K", "5K" }, 0));
            addParam (ParamInfo::knob ("modlvl" + n, "Mod", 0.0f, 1.0f, 0.5f));
        }
        for (int f = 1; f <= 2; ++f)
        {
            addParam (ParamInfo::knob ("modb" + juce::String (f), "Mod 2", 0.0f, 1.0f, 0.5f));
            addParam (ParamInfo::knob ("modc" + juce::String (f), "Mod 3", 0.0f, 1.0f, 0.5f));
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
                const float cv = (in (ib + 3)[i] * p (pb + 6) + in (ib + 4)[i] * p (2 * kPer + f * 2) + in (ib + 5)[i] * p (2 * kPer + f * 2 + 1)) * 4.0f;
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
        Abs a (panel, 16, 1);
        panel.dials = 3;
        for (int f = 0; f < 2; ++f)
        {
            const juce::String n (f + 1);
            const int x = f * 238;
            a.pill (x + 119, 30, "VCF"); a.text (x + 119, 50, "1 SIG IN 2 SIG IN 3", 7);
            a.in ("s1" + n, x + 45, 86); a.in ("s2" + n, x + 120, 86); a.in ("s3" + n, x + 193, 86);
            a.knob ("l1" + n, x + 45, 185, 42); a.knob ("l2" + n, x + 120, 185, 42); a.knob ("l3" + n, x + 193, 185, 42);
            a.text (x + 45, 268, "CUTOFF", 7); a.text (x + 117, 268, "RES", 7);
            a.fader ("cut" + n, x + 45, 283, 512, 0xffe0403a); a.fader ("res" + n, x + 117, 283, 512, 0xffe0403a);
            a.text (x + 205, 258, "VCF OUT", 7);
            a.out ("out1" + n, x + 193, 297); a.out ("out2" + n, x + 193, 363);
            a.text (x + 193, 398, "FIXED", 7); a.text (x + 193, 414, "HPF", 7);
            a.lever ("hpf" + n, x + 193, 433, 510, true);
            a.text (x + 224, 440, "3", 7); a.text (x + 224, 462, "2", 7); a.text (x + 224, 483, "1", 7); a.text (x + 224, 505, "OFF", 6);
            a.knob ("modlvl" + n, x + 45, 563, 42); a.knob ("modb" + n, x + 120, 563, 42); a.knob ("modc" + n, x + 193, 563, 42);
            a.in ("m1" + n, x + 45, 670); a.in ("m2" + n, x + 120, 670); a.in ("m3" + n, x + 193, 670);
            a.text (x + 119, 712, "1 MOD IN 2 MOD IN 3", 7);
        }
        a.vline (239, 20, 720);
        a.text (240, 742, "121", 12);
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
            addParam (ParamInfo::choice ("mode" + n, "Response " + n, { "Lin", "Exp" }, 1));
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
        Abs a (panel, 16, 1);
        panel.dials = 3;
        for (int c = 0; c < 2; ++c)
        {
            const juce::String n (c + 1);
            const int x = c * 238;
            a.pill (x + 119, 30, "VCA"); a.text (x + 119, 50, "1 SIG IN 2 SIG IN 3", 7);
            a.in ("s1" + n, x + 45, 86); a.in ("s2" + n, x + 120, 86); a.in ("s3" + n, x + 193, 86);
            a.knob ("sl1" + n, x + 45, 185, 42); a.knob ("sl2" + n, x + 120, 185, 42); a.knob ("sl3" + n, x + 193, 185, 42);
            a.text (x + 205, 258, "VCA OUT", 7);
            a.text (x + 145, 297, "HIGH", 7); a.out ("hi" + n, x + 193, 297);
            a.text (x + 145, 363, "LOW", 7); a.out ("lo" + n, x + 193, 363);
            a.text (x + 75, 405, "INITIAL GAIN", 7);
            a.knob ("init" + n, x + 75, 465, 80, 0, 0xffff7a30);
            a.text (x + 193, 430, "LINEAR", 7); a.lever ("mode" + n, x + 193, 443, 488); a.text (x + 193, 502, "EXPON.", 7);
            a.knob ("ml1" + n, x + 45, 563, 42); a.knob ("ml2" + n, x + 120, 563, 42); a.knob ("ml3" + n, x + 193, 563, 42);
            a.in ("m1" + n, x + 45, 670); a.in ("m2" + n, x + 120, 670); a.in ("m3" + n, x + 193, 670);
            a.text (x + 119, 712, "1 MOD IN 2 MOD IN 3", 7);
        }
        a.vline (239, 20, 720);
        a.text (240, 742, "130", 12);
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
        addInput ("gate2", "Gate In 2");
        addOutput ("e2a", "Env +"); addOutput ("e2b", "Env +"); addOutput ("e2n", "Env -");

        addParam (ParamInfo::choice ("manual", "Manual", { "Off", "On" }, 0));
        addParam (ParamInfo::knob ("a", "Attack", 0.001f, 10.0f, 0.01f, "s", 0.5f));
        addParam (ParamInfo::knob ("d", "Decay", 0.005f, 10.0f, 0.3f, "s", 0.8f));
        addParam (ParamInfo::knob ("s", "Sustain", 0.0f, 1.0f, 0.6f));
        addParam (ParamInfo::knob ("r", "Release", 0.005f, 10.0f, 0.3f, "s", 0.8f));
        addParam (ParamInfo::choice ("range", "Freq Range", { "Low", "Mid", "High" }, 1));
        addParam (ParamInfo::knob ("freq", "Freq", 0.0f, 1.0f, 0.5f));
        addParam (ParamInfo::knob ("delay", "Delay", 0.0f, 7.0f, 0.0f, "s", 1.5f));
        addParam (ParamInfo::choice ("level", "Output Level", { "1 V", "10 V" }, 1));
        addParam (ParamInfo::choice ("wave", "Waveform", { "Sine", "Triangle", "Pulse", "Saw", "Rev Saw" }, 1));
        addParam (ParamInfo::choice ("manual2", "Manual 2", { "Off", "On" }, 0));
        addParam (ParamInfo::knob ("a2", "Attack", 0.001f, 10.0f, 0.01f, "s", 0.5f));
        addParam (ParamInfo::knob ("d2", "Decay", 0.005f, 10.0f, 0.3f, "s", 0.8f));
        addParam (ParamInfo::knob ("s2", "Sustain", 0.0f, 1.0f, 0.6f));
        addParam (ParamInfo::knob ("r2", "Release", 0.005f, 10.0f, 0.3f, "s", 0.8f));
        buildPanel();
    }

    const PanelLayout* customPanel() const override { return &panel; }
    void reset() override { env.reset(); env2.reset(); ph = 0.0; edTrig = {}; sinceTrig = 1 << 30; }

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
            const float g2 = (p (Wave + 1) > 0.5f || in (3)[i] > 0.5f) ? 1.0f : 0.0f;
            const float eb = env2.process (g2, p (Wave + 2), p (Wave + 3), p (Wave + 4), p (Wave + 5), 0.0f, sampleRate);
            out (5)[i] = eb; out (6)[i] = eb; out (7)[i] = -eb;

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
        Abs a (panel, 16, 1);
        panel.dials = 3;
        for (int e = 0; e < 2; ++e)
        {
            const juce::String sfx = e == 0 ? "" : "2";
            const int y = e * 218;
            a.pill (240, 30 + y, e == 0 ? "ENVELOPE 1" : "ENVELOPE 2");
            a.button ("manual" + sfx, 51, 91 + y, 38, false);
            a.text (51, 128 + y, "MANUAL", 7); a.text (51, 143 + y, "GATE", 7);
            a.text (51, 180 + y, "GATE IN", 7);
            a.in (e == 0 ? "gate" : "gate2", 51, 217 + y);
            const char* ids[4] = { "a", "d", "s", "r" };
            const char* names[4] = { "A", "D", "S", "R" };
            const int xs[4] = { 142, 207, 272, 338 };
            for (int k = 0; k < 4; ++k)
            {
                a.text (xs[k], 66 + y, names[k]);
                a.fader (juce::String (ids[k]) + sfx, xs[k], 85 + y, 242 + y, 0xffe0403a);
            }
            a.text (418, 52 + y, e == 0 ? "ENV 1 OUT" : "ENV 2 OUT", 7);
            a.out (e == 0 ? "env1" : "e2a", 430, 91 + y); a.out (e == 0 ? "env2" : "e2b", 430, 153 + y); a.out (e == 0 ? "envn" : "e2n", 430, 217 + y);
            a.text (462, 91 + y, "1", 6); a.text (462, 153 + y, "2", 6); a.text (462, 217 + y, "-", 8);
            a.hline (10, 470, 253 + y);
        }
        a.pill (240, 482, "LFO");
        a.in ("fcv", 51, 498); a.text (51, 533, "FREQ CV IN", 6);
        a.in ("trig", 51, 568); a.text (51, 603, "TRIGGER", 6);
        a.lever ("range", 40, 625, 675, true);
        a.text (80, 630, "HIGH", 6); a.text (80, 650, "MID", 6); a.text (80, 670, "LOW", 6);
        a.text (51, 704, "FREQ RANGE", 6);
        a.fader ("freq", 142, 515, 670, 0xffe0403a); a.fader ("delay", 207, 515, 670, 0xffe0403a);
        a.text (142, 690, "FREQ", 7); a.text (207, 690, "DELAY", 7);
        a.text (320, 505, "WAVEFORM", 7);
        a.rotary ("wave", 320, 590, 76);
        a.text (268, 592, "SIN", 6); a.text (282, 553, "TRI", 6); a.text (320, 537, "PUL", 6);
        a.text (358, 553, "SAW", 6); a.text (372, 592, "RSAW", 6);
        a.slide ("level", 298, 342, 682); a.text (274, 682, "1V", 6); a.text (366, 682, "10V", 6);
        a.text (320, 710, "OUTPUT LEVEL", 6);
        a.out ("lfo", 430, 527); a.out ("lfon", 430, 655); a.text (430, 710, "LFO OUT", 7);
        a.text (240, 742, "140", 12);
    }

    PanelLayout panel;
    Adsr env, env2;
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
        addParam (ParamInfo::choice ("lfolevel", "Output Level", { "x1/10", "x1" }, 1));
        buildPanel();
    }

    const PanelLayout* customPanel() const override { return &panel; }
    void reset() override { pink = {}; ph = 0.0; shVal = 0.0f; lagged = 0.0f; clkAcc = 0.0; edClk = {}; edTrig = {}; sinceTrig = 1 << 30; }

    void process (int n) override
    {
        static const float lo[] = { 0.05f, 0.2f, 0.5f }, hi[] = { 1.8f, 9.0f, 30.0f };
        const int r = (int) p (LfoRange) % 3;
        const int wv = (int) p (LfoWave);
        const float lvl = p (LfoLevel) > 0.5f ? 1.0f : 0.1f;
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
        Abs a (panel, 16, 1);
        panel.dials = 3;
        a.text (51, 50, "X"); a.text (88, 50, "SIG IN", 6); a.text (125, 50, "Y");
        a.in ("x", 51, 86); a.in ("y", 125, 86);
        a.text (89, 168, "RING MOD", 7);
        a.text (38, 215, "RING", 6); a.text (38, 229, "MOD", 6); a.text (38, 243, "OUT", 6);
        a.out ("ring", 89, 229);
        a.hline (10, 160, 262);
        a.text (89, 288, "NOISE GEN", 7);
        a.out ("white1", 51, 354); a.out ("white2", 51, 418); a.out ("pink1", 126, 354); a.out ("pink2", 126, 418);
        a.text (89, 354, "1", 7); a.text (89, 418, "2", 7); a.text (51, 455, "WHITE", 7); a.text (126, 455, "PINK", 7);
        a.vline (163, 30, 462);
        a.text (201, 50, "SIG IN", 7); a.in ("shin", 201, 86);
        a.text (313, 34, "CLOCK", 7); a.text (313, 50, "OUT", 7); a.out ("clkout", 313, 86);
        a.text (388, 34, "S&H", 7); a.text (388, 50, "OUT", 7); a.out ("shout", 388, 86);
        a.lever ("shsrc", 201, 205, 255);
        a.text (238, 210, "EXT", 6); a.text (238, 230, "LFO", 6); a.text (242, 250, "NOISE", 6);
        a.fader ("clkrate", 313, 150, 308, 0xffe0403a); a.fader ("lag", 388, 150, 308, 0xffe0403a);
        a.text (313, 324, "CLK RATE", 6); a.text (388, 324, "LAG TIME", 6);
        a.pill (236, 354, "S & H");
        a.in ("shclk", 313, 418); a.text (313, 455, "EXT CLOCK IN", 7);
        a.hline (10, 470, 466);
        a.pill (238, 482, "LFO");
        a.in ("fcv", 51, 498); a.text (51, 533, "FREQ CV IN", 6);
        a.in ("trig", 51, 568); a.text (51, 603, "TRIGGER", 6);
        a.lever ("lforange", 51, 625, 672, true);
        a.text (90, 630, "HIGH", 6); a.text (90, 649, "MID", 6); a.text (90, 668, "LOW", 6);
        a.text (51, 700, "FREQ RANGE", 6);
        a.fader ("lfofreq", 143, 512, 672, 0xffe0403a); a.fader ("lfodelay", 207, 512, 672, 0xffe0403a);
        a.text (143, 690, "FREQ", 7); a.text (207, 690, "DELAY", 7);
        a.text (318, 505, "WAVEFORM", 7);
        a.rotary ("lfowave", 318, 590, 76);
        a.text (266, 592, "SIN", 6); a.text (280, 553, "TRI", 6); a.text (318, 537, "SQR", 6);
        a.text (356, 553, "RMP", 6); a.text (370, 592, "SAW", 6);
        a.slide ("lfolevel", 297, 341, 682); a.text (268, 682, "x1/10", 6); a.text (360, 682, "x1", 6);
        a.text (318, 710, "OUTPUT LEVEL", 6);
        a.out ("lfo1", 430, 527); a.out ("lfo2", 430, 655); a.text (430, 710, "LFO OUT", 7);
        a.text (240, 742, "150", 12);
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
// 172 Phase Shifter / Audio Delay / LFO / Gate Delay (16 HP)
// ===========================================================================
class Phaser172 : public Module
{
public:
    enum P { ModInt, On, Shift, Res, DModInt, DOn, Delay, DRes, LfoFreq, Thresh, GDelay, GateTime };
    enum In { ICv, IIn, IDcv, IDin, IGate };
    enum Out { OOut, ODout, OLfo, OLfoInv, OGate };

    Phaser172() : Module ("s100_phaser")
    {
        addInput ("cv", "CV In"); addInput ("in", "Sig In"); addInput ("dcv", "Delay CV"); addInput ("din", "Delay In"); addInput ("gatein", "Gate In");
        addOutput ("out", "Sig Out"); addOutput ("dout", "Delay Out"); addOutput ("lfo", "LFO"); addOutput ("lfon", "Inv"); addOutput ("gateout", "Gate Out");
        addParam (ParamInfo::knob ("modint", "Mod", 0.0f, 1.0f, 0.7f));
        addParam (ParamInfo::choice ("on", "Effect", { "Off", "On" }, 1));
        addParam (ParamInfo::knob ("shift", "Shift", 50.0f, 5000.0f, 600.0f, "Hz", 500.0f));
        addParam (ParamInfo::knob ("res", "Res", 0.0f, 0.95f, 0.4f));
        addParam (ParamInfo::knob ("dmodint", "Delay Mod", 0.0f, 1.0f, 0.0f));
        addParam (ParamInfo::choice ("don", "Delay Effect", { "Off", "On" }, 1));
        addParam (ParamInfo::knob ("delay", "Delay", 0.3f, 0.7f, 0.5f, "ms"));   // Laufzeit wie beim Vorbild (Flanger-Bereich)
        addParam (ParamInfo::knob ("dres", "Delay Res", 0.0f, 0.95f, 0.35f));
        addParam (ParamInfo::knob ("lfofreq", "Freq", 0.02f, 20.0f, 0.5f, "Hz", 1.0f));
        addParam (ParamInfo::knob ("thresh", "Thresh", 0.0f, 1.0f, 0.3f));
        addParam (ParamInfo::knob ("gdelay", "Gate Delay", 0.0f, 6.0f, 0.0f, "s", 1.0f));
        addParam (ParamInfo::knob ("gatetime", "Time", 0.005f, 2.0f, 0.1f, "s", 0.3f));
        buildPanel();
    }

    const PanelLayout* customPanel() const override { return &panel; }

    void prepare (double sr) override
    {
        Module::prepare (sr);
        buf.assign ((size_t) (sr * 1.8) + 8, 0.0f);
        wp = 0;
    }

    void reset() override { std::fill (buf.begin(), buf.end(), 0.0f); wp = 0; for (auto& z : ap) z = 0.0f; fbz = 0.0f; ph = 0.0; wait = gateLeft = 0; above = false; }

    void process (int n) override
    {
        const int size = (int) buf.size();
        for (int i = 0; i < n; ++i)
        {
            ph += (double) p (LfoFreq) / sampleRate; ph -= std::floor (ph);
            const float l = 1.0f - 4.0f * std::abs ((float) ph - 0.5f);
            out (OLfo)[i] = l; out (OLfoInv)[i] = -l;

            // Phasenschieber
            const float mod = isConnected (ICv) ? in (ICv)[i] : l;
            const float fc = p (Shift) * std::exp2 (mod * p (ModInt) * 2.5f);
            const float tn = std::tan (kPi * clampv (fc, 20.0f, 0.45f * (float) sampleRate) / (float) sampleRate);
            const float a = (tn - 1.0f) / (tn + 1.0f);
            float x = std::tanh (in (IIn)[i] + p (Res) * fbz);
            for (auto& z : ap) { const float y = a * x + z; z = x - a * y; x = y; }
            fbz = std::tanh (x);
            out (OOut)[i] = p (On) > 0.5f ? 0.5f * (in (IIn)[i] + x) : in (IIn)[i];

            // Audio-Delay
            const float dmod = isConnected (IDcv) ? in (IDcv)[i] : l;
            const float time = p (Delay) * std::exp2 (dmod * p (DModInt));
            const float d = clampv (time * 0.001f * (float) sampleRate, 1.0f, (float) (size - 3));
            const int d0 = (int) d;
            const float frac = d - (float) d0;
            const float dl = buf[(size_t) ((wp - d0 + size) % size)] * (1.0f - frac)
                           + buf[(size_t) ((wp - d0 - 1 + size) % size)] * frac;
            buf[(size_t) wp] = std::tanh (in (IDin)[i] + dl * p (DRes));
            wp = (wp + 1) % size;
            out (ODout)[i] = p (DOn) > 0.5f ? 0.5f * (in (IDin)[i] + dl) : in (IDin)[i];

            // Gate-Delay: Ueberschreiten der Schwelle startet die Wartezeit, danach der Gate-Impuls
            const bool now = std::abs (in (IGate)[i]) > p (Thresh);
            if (now && ! above) { wait = 1 + (int) (p (GDelay) * (float) sampleRate); gateLeft = 0; }
            above = now;
            if (wait > 0 && --wait == 0) gateLeft = (int) (p (GateTime) * (float) sampleRate);
            out (OGate)[i] = gateLeft > 0 ? 1.0f : 0.0f;
            if (gateLeft > 0) --gateLeft;
        }
    }

private:
    void buildPanel()
    {
        Abs a (panel, 16, 1);
        panel.dials = 3;
        auto section = [&a] (int y, const char* cv, const char* onId, const char* inId, const char* outId,
                             const char* k1, const char* k2, const char* k3, const char* title, const char* l2)
        {
            a.pill (238, 30 + y + (y > 0 ? 15 : 0), title);
            a.text (82, 50 + y, "CV IN", 7); a.in (cv, 82, 86 + y);
            a.text (238, 64 + y, "EFFECT", 7); a.text (193, 87 + y, "OFF", 6); a.slide (onId, 214, 262, 87 + y); a.text (282, 87 + y, "ON", 6);
            a.text (395, 50 + y, "IN  SIG  OUT", 7); a.in (inId, 357, 86 + y); a.out (outId, 433, 86 + y);
            a.knob (k1, 80, 164 + y, 80, 0, 0xffff7a30); a.knob (k2, 238, 164 + y, 80, 0, 0xffff7a30); a.knob (k3, 397, 164 + y, 80, 0, 0xffff7a30);
            a.text (80, 231 + y, "MOD INTENSITY", 6); a.text (238, 231 + y, l2, 6); a.text (397, 231 + y, "RESONANCE", 6);
        };
        section (0, "cv", "on", "in", "out", "modint", "shift", "res", "PHASE SHIFTER", "SHIFT FREQ");
        a.hline (10, 470, 244);
        section (211, "dcv", "don", "din", "dout", "dmodint", "delay", "dres", "AUDIO DELAY", "DELAY TIME");
        a.hline (10, 470, 456);
        a.pill (160, 468, "LFO"); a.knob ("lfofreq", 80, 508, 80, 0, 0xffff7a30); a.text (80, 573, "FREQUENCY", 6);
        a.text (238, 511, "LFO OUT", 7); a.out ("lfo", 201, 547); a.out ("lfon", 276, 547);
        a.vline (320, 458, 582);
        a.pill (395, 468, "GATE DELAY"); a.text (395, 511, "IN GATE OUT", 7); a.in ("gatein", 357, 547); a.out ("gateout", 433, 547);
        a.hline (10, 320, 582);
        a.knob ("thresh", 80, 637, 80, 0, 0xffff7a30); a.knob ("gdelay", 238, 637, 80, 0, 0xffff7a30); a.knob ("gatetime", 397, 637, 80, 0, 0xffff7a30);
        a.text (80, 708, "THRESHOLD", 6); a.text (238, 708, "DELAY TIME", 6); a.text (397, 708, "GATE TIME", 6);
        a.text (240, 742, "172", 12);
    }

    PanelLayout panel;
    std::vector<float> buf;
    int wp = 0, wait = 0, gateLeft = 0;
    bool above = false;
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
        addParam (ParamInfo::choice ("run", "Start/Stop", { "Off", "On" }, 1));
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
        Abs a (panel, 16, 1);
        panel.dials = 3;
        a.pill (118, 30, "SEQUENCER");
        const int rowY[8] = { 86, 166, 248, 329, 408, 490, 571, 651 };
        for (int k = 0; k < 8; ++k)
        {
            const juce::String n (k + 1);
            a.knob ("c1s" + n, 42, rowY[k], 40); a.knob ("c2s" + n, 193, rowY[k], 40);
            a.text (118, rowY[k] - 24, n, 7);
            a.hline (74, 162, rowY[k]);
        }
        a.text (42, 712, "CH-1", 7); a.text (193, 712, "CH-2", 7);
        a.vline (235, 30, 720);
        a.text (282, 46, "TEMPO", 7); a.text (358, 46, "DELAY", 7); a.text (436, 46, "GATE TIME", 7);
        a.knob ("tempo", 282, 86, 40); a.knob ("delay", 358, 86, 40); a.knob ("gate", 433, 86, 40);
        a.knob ("steps", 357, 213, 76, 0, 0xffff7a30);
        a.text (357, 275, "STEP NUMBER", 7);
        a.text (357, 316, "STEP", 7); a.text (290, 340, "REPEAT", 6); a.slide ("stepmode", 330, 384, 340); a.text (424, 340, "SINGLE", 6);
        a.text (357, 368, "START/STOP", 7); a.button ("run", 357, 401, 40, false);
        a.text (285, 460, "PARALLEL", 6); a.slide ("series", 336, 381, 460); a.text (426, 460, "SERIES", 6);
        a.out ("cv1", 316, 522); a.out ("cv2", 400, 522); a.text (316, 558, "CV OUT-1", 6); a.text (400, 558, "CV OUT-2", 6);
        a.out ("gate", 316, 598); a.in ("tempocv", 400, 598); a.text (316, 634, "GATE OUT", 6); a.text (400, 634, "TEMPO CV IN", 6);
        a.out ("trigout", 316, 672); a.in ("trig", 400, 672); a.text (316, 708, "TRIG OUT", 6); a.text (400, 708, "TRIG IN", 6);
        a.text (240, 742, "182", 12);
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
            for (int k = 1; k <= 4; ++k)
                addInput ("m" + juce::String (m) + juce::String (k), "Mix In");
        for (int c = 1; c <= 2; ++c) addOutput ("pout" + juce::String (c), "Out");
        for (int m = 1; m <= 2; ++m)
        {
            const juce::String n (m);
            addOutput ("inv" + n, "Inv Out"); addOutput ("non" + n, "Non-Inv");
            addOutput ("inv" + n + "b", "Inv Out 2"); addOutput ("non" + n + "b", "Non-Inv 2");
        }
        addOutput ("pos10", "+10 V");
        addOutput ("neg10", "-10 V");

        addParam (ParamInfo::knob ("time1", "Time 1", 0.0f, 3.0f, 0.1f, "s", 0.3f));
        addParam (ParamInfo::knob ("time2", "Time 2", 0.0f, 3.0f, 0.1f, "s", 0.3f));
        for (int m = 1; m <= 2; ++m)
            for (int k = 1; k <= 4; ++k)
                addParam (ParamInfo::knob ("l" + juce::String (m) + juce::String (k), "Lvl " + juce::String (k), 0.0f, 1.0f, 1.0f));
        addParam (ParamInfo::knob ("v10", "+10 V", 0.0f, 1.0f, 0.5f));
        addParam (ParamInfo::knob ("v10n", "-10 V", 0.0f, 1.0f, 0.5f));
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
                float sum = 0.0f;
                for (int k = 0; k < 4; ++k) sum += in (4 + m * 4 + k)[i] * p (2 + m * 4 + k);
                out (2 + m * 4)[i] = -sum; out (3 + m * 4)[i] = sum;
                out (4 + m * 4)[i] = -sum; out (5 + m * 4)[i] = sum;
            }
            out (10)[i] = p (10) * 2.0f;
            out (11)[i] = -p (11) * 2.0f;
        }
    }

private:
    void buildPanel()
    {
        Abs a (panel, 16, 1);
        panel.dials = 3;
        const int xs[4] = { 44, 120, 197, 273 };
        for (int m = 0; m < 2; ++m)
        {
            const juce::String n (m + 1);
            const int o = m * 339;
            a.pill (158, 30 + o, m == 0 ? "MIXER 1" : "MIXER 2");
            for (int k = 0; k < 4; ++k)
            {
                a.text (xs[k], 48 + o, juce::String (k + 1), 7);
                a.in ("m" + n + juce::String (k + 1), xs[k], 86 + o);
                a.knob ("l" + n + juce::String (k + 1), xs[k], 168 + o, 42);
            }
            a.out ("inv" + n, 120, 251 + o); a.out ("inv" + n + "b", 197, 251 + o);
            a.out ("non" + n, 120, 332 + o); a.out ("non" + n + "b", 197, 332 + o);
            a.text (60, 286 + o, "INV OUT", 6); a.text (55, 348 + o, "NON", 6); a.text (60, 362 + o, "INV OUT", 6);
            a.vline (236, 228 + o, 372 + o);
            a.knob (m == 0 ? "v10" : "v10n", 273, 251 + o, 42);
            a.out (m == 0 ? "pos10" : "neg10", 273, 332 + o);
            a.text (273, 369 + o, m == 0 ? "+10V OUT" : "-10V OUT", 6);

            a.pill (m == 0 ? 364 : 395, 30 + o, m == 0 ? "PORTA 1" : "PORTA 2");
            a.text (364, 48 + o, "SIG IN", 6); a.in ("pin" + n, 364, 86 + o);
            a.text (364, 131 + o, "SIG OUT", 6); a.out ("pout" + n, 364, 168 + o);
            a.in ("pcv" + n, 364, 251 + o); a.text (364, 287 + o, "CV IN", 6);
            a.text (433, 75 + o, "TIME", 7);
            a.fader ("time" + n, 433, 95 + o, 325 + o, 0xffe0403a);
        }
        a.hline (10, 318, 378); a.hline (325, 478, 378);
        a.vline (322, 20, 720);
        a.text (240, 742, "297", 12);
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
        addParam (ParamInfo::choice ("tone", "Tone", { "Off", "220", "440", "880" }, 0));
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
        Abs a (panel, 24, 1);
        panel.dials = 3;
        a.pill (208, 30, "PARAMETRIC EQ"); a.pill (533, 30, "OUTPUT MIXER");
        const int ex[4] = { 72, 161, 252, 343 };
        static const char* fl[4] = { "100", "400", "1.6K", "6K" };
        for (int k = 0; k < 4; ++k)
        {
            const juce::String n (k + 1);
            a.text (ex[k], 48, n, 7);
            a.knob ("eqlvl" + n, ex[k], 99, 40); a.knob ("eqbw" + n, ex[k], 220, 40); a.knob ("eqfreq" + n, ex[k], 343, 40);
            a.text (ex[k], 303, fl[k], 7);
        }
        a.text (208, 60, "LEVEL", 7); a.text (208, 178, "BANDWIDTH", 7); a.text (208, 283, "FREQUENCY", 7);
        a.in ("eqin", 72, 470); a.text (72, 507, "IN", 7);
        a.slide ("eqbyp", 140, 186, 470); a.text (142, 494, "EQ", 6); a.text (184, 494, "BYP", 6);
        a.out ("eqout1", 252, 470); a.out ("eqout2", 343, 470); a.text (298, 507, "1  EQ OUT  2", 7);
        a.vline (383, 20, 515);
        const int mx[4] = { 422, 498, 573, 648 };
        for (int k = 0; k < 4; ++k)
        {
            const juce::String n (k + 1);
            a.text (mx[k], 48, n, 7);
            a.in ("m" + n, mx[k], 86);
            a.fader ("vol" + n, mx[k], 165, 395, 0xffe0403a);
            a.text (mx[k], 420, "PANPOT", 6);
            a.knob ("pan" + n, mx[k], 470, 40);
        }
        a.hline (10, 708, 521);
        a.text (125, 536, "MIX LEVEL", 7); a.knob ("mixlvl", 125, 576, 40);
        a.text (65, 652, "OFF", 6); a.text (102, 640, "220", 6); a.text (142, 640, "440", 6); a.text (180, 652, "880", 6);
        a.slide ("tone", 90, 162, 670);
        a.text (125, 710, "STANDARD OSC", 7);
        a.out ("outl", 302, 570); a.text (302, 710, "L/MONO", 7);
        a.out ("outr", 422, 570); a.text (422, 710, "R", 7);
        a.knob ("master", 545, 615, 80, 0, 0xffff7a30); a.text (545, 690, "MASTER", 7); a.text (545, 705, "VOLUME", 7);
        a.text (649, 536, "LEVEL", 7); a.knob ("phones", 649, 576, 40);
        a.out ("phones", 649, 672); a.text (649, 710, "PHONES", 7);
        a.text (360, 742, "305", 12);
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
        addInput ("in", "In"); addOutput ("out", "Out 1"); addOutput ("out2", "Out 2");
        static const float fr[4] = { 100.0f, 400.0f, 1600.0f, 6000.0f };
        for (int k = 1; k <= 4; ++k) addParam (ParamInfo::knob ("lvl" + juce::String (k), "Level " + juce::String (k), -15.0f, 15.0f, 0.0f, "dB"));
        for (int k = 1; k <= 4; ++k) addParam (ParamInfo::knob ("bw" + juce::String (k), "BW " + juce::String (k), 0.3f, 6.0f, 1.0f));
        for (int k = 1; k <= 4; ++k) addParam (ParamInfo::knob ("freq" + juce::String (k), "Freq " + juce::String (k), 40.0f, 14000.0f, fr[k - 1], "Hz", 800.0f));
        addParam (ParamInfo::choice ("byp", "EQ / Bypass", { "EQ", "Bypass" }, 0));
        Abs a (panel, 16, 1);
        panel.dials = 3;
        a.pill (240, 38, "PARAMETRIC EQUALIZER");
        const int ex[4] = { 81, 187, 290, 395 };
        for (int k = 0; k < 4; ++k)
        {
            const juce::String n (k + 1);
            a.text (ex[k], 62, n, 7);
            a.fader ("lvl" + n, ex[k], 102, 260, 0xffe8e8ec); a.fader ("bw" + n, ex[k], 316, 474, 0xffe8e8ec);
            a.knob ("freq" + n, ex[k], 551, 40);
        }
        a.text (240, 82, "LEVEL", 7); a.text (240, 292, "BANDWIDTH", 7); a.text (240, 505, "FREQUENCY", 7);
        a.vline (134, 60, 590); a.vline (238, 60, 590); a.vline (342, 60, 590);
        a.hline (10, 470, 600);
        a.in ("in", 80, 672); a.text (80, 712, "IN", 7);
        a.text (148, 672, "EQ", 6); a.slide ("byp", 166, 208, 672); a.text (240, 672, "BYPASS", 6);
        a.out ("out", 291, 672); a.out ("out2", 395, 672); a.text (343, 712, "1  OUT  2", 7);
        a.text (240, 742, "174", 12);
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
            out (0)[i] = x; out (1)[i] = x;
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
