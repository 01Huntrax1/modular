/*
    "System 55": Module in Frontplatten-Breiten und mit den Bedienelementen der klassischen
    Vorbilder (921, 904A, 904B, 902, 911, 911A, 903A, 992, 914, CP3A-M). Eigene Implementierung.
*/
#include "ModuleFactory.h"
#include "AnalogWaves.h"
#include "Dsp.h"
#include "DspBlocks.h"
#include "PanelHelpers.h"

#include <algorithm>
#include <vector>

namespace mod
{
namespace
{
using namespace blocks;
using namespace panels;

constexpr uint32_t kAcc = 0xffe0a458;
constexpr uint32_t kCap = 0xffc9c9ce;   // helle Reglerkappe

inline float expMap (float x01, float lo, float hi) { return lo * std::pow (hi / lo, clampv (x01, 0.0f, 1.0f)); }

// ---------------------------------------------------------------- 921 Oscillator (14 HP)
class Osc921 : public Module
{
public:
    enum P { Freq, Range, Scale, Coarse, Width, Clamp, AuxWave, AuxLvl };

    Osc921() : Module ("s55_osc")
    {
        addInput ("cntrl1", "Cntrl 1");
        addInput ("cntrl2", "Cntrl 2");
        addInput ("trig", "Trig In");
        addInput ("fcv1", "Freq CV 1");
        addInput ("fcv2", "Freq CV 2");
        addInput ("fcv3", "Freq CV 3");
        addOutput ("sine", "Sine");
        addOutput ("tri", "Tri");
        addOutput ("saw", "Saw");
        addOutput ("rect", "Rect");
        addOutput ("aux", "Aux");
        addInput ("trig2", "Trig S");
        addOutput ("auxinv", "Aux -");
        addParam (ParamInfo::knob ("freq", "Freq", -6.0f, 6.0f, 0.0f, "oct"));
        addParam (ParamInfo::choice ("range", "Range", { "32'", "16'", "8'", "4'", "2'", "1'" }, 2));
        addParam (ParamInfo::choice ("scale", "Scale", { "6 oct", "12 st" }, 0));
        addParam (ParamInfo::choice ("coarse", "Coarse", { "Audio", "Sub-audio" }, 0));
        addParam (ParamInfo::knob ("width", "Width", 0.05f, 0.95f, 0.5f));
        addParam (ParamInfo::knob ("clamp", "Clamp", 0.1f, 1.0f, 1.0f));
        addParam (ParamInfo::choice ("auxwave", "Aux Wave", { "Sine", "Triangle", "Saw", "Rect", "Rev Saw", "Noise" }, 1));
        addParam (ParamInfo::knob ("auxlvl", "Aux", 0.0f, 1.0f, 0.8f));

        Abs a (panel, 14, 3);

        panel.dials = 2;
        a.text (210, 48, "VOLTAGE CONTROLLED OSCILLATOR", 9);
        a.text (40, 86, "SCALE", 7); a.lever ("scale", 52, 105, 150, true);
        a.text (82, 108, "12 ST", 6); a.text (82, 148, "6 OCT", 6);
        a.text (70, 168, "COARSE RNG", 6); a.lever ("coarse", 52, 182, 227, true);
        a.text (76, 186, "SUB", 6); a.text (82, 225, "AUDIO", 6);
        a.text (173, 68, "FREQUENCY", 7); a.knob ("freq", 173, 142, 96, kCap);
        a.text (332, 66, "RANGE", 7); a.rotary ("range", 332, 142, 86, kCap);
        a.text (272, 168, "32'", 6); a.text (272, 118, "16'", 6); a.text (308, 84, "8'", 6);
        a.text (356, 84, "4'", 6); a.text (392, 118, "2'", 6); a.text (392, 168, "1'", 6);
        a.hline (10, 410, 232);
        a.text (52, 245, "CTRL IN", 6); a.in ("cntrl1", 52, 288); a.in ("cntrl2", 52, 363);
        a.text (175, 245, "RECT. WIDTH", 6); a.knob ("width", 173, 322, 92, kCap);
        a.text (332, 245, "AUX OUT WAVEFORM", 6); a.rotary ("auxwave", 332, 325, 84, kCap);
        a.text (272, 350, "SIN", 6); a.text (272, 300, "TRI", 6); a.text (308, 268, "SAW", 6);
        a.text (356, 268, "RCT", 6); a.text (394, 300, "RSAW", 6); a.text (394, 350, "NSE", 6);
        a.hline (10, 258, 400);
        a.text (52, 405, "TRIG", 6); a.in ("trig", 52, 447); a.in ("trig2", 52, 523);
        a.text (82, 447, "V", 6); a.text (82, 523, "S", 6);
        a.text (175, 405, "CLAMPING POINT", 6); a.knob ("clamp", 173, 485, 92, kCap);
        a.text (332, 405, "AUX OUT LEVEL", 6); a.knob ("auxlvl", 332, 485, 92, kCap);
        a.vline (258, 232, 636);
        a.hline (10, 410, 566);
        a.text (126, 572, "FREQ. CONTROL INPUTS", 6); a.in ("fcv1", 50, 606); a.in ("fcv2", 126, 606); a.in ("fcv3", 201, 606);
        a.text (335, 572, "AUX OUTPUTS", 6); a.out ("auxinv", 292, 606); a.out ("aux", 367, 606);
        a.text (268, 606, "-", 9); a.text (398, 590, "+", 9);
        a.hline (10, 410, 638);
        a.out ("sine", 50, 672); a.out ("tri", 155, 672); a.out ("saw", 262, 672); a.out ("rect", 367, 672);
        a.text (50, 710, "SIN", 7); a.text (155, 710, "TRI", 7); a.text (262, 710, "SAW", 7); a.text (367, 710, "RECT", 7);
        a.text (210, 740, "921", 11);
    }
    const PanelLayout* customPanel() const override { return &panel; }
    void reset() override { v.reset(); ed = {}; }

    void process (int n) override
    {
        const float rangeOct = (float) ((int) p (Range) - 2) - (p (Coarse) > 0.5f ? 7.0f : 0.0f);
        const float fk = p (Scale) > 0.5f ? p (Freq) / 6.0f * 1.0f : p (Freq);
        const float clampv_ = p (Clamp);
        for (int i = 0; i < n; ++i)
        {
            if (isConnected (2) && ed.rising (in (2)[i])) v.ph = 0.0;
            if (isConnected (6) && ed2.rising (in (6)[i])) v.ph = 0.0;
            const float cv = in (0)[i] + in (3)[i] + in (4)[i] + in (5)[i];
            float s, t, w, q;
            v.tick (octToHz (rangeOct + fk + cv), sampleRate, p (Width) + in (1)[i] * 0.3f, false, s, t, w, q);
            const float ph = (float) v.ph;
            s = waves::moogSine (ph);
            t = waves::moogTriangle (t, ph);
            w = waves::moogSaw (w, ph);
            q = waves::moogPulse (q, ph, p (Width) + in (1)[i] * 0.3f);
            const float c = clampv_ * 1.2f;      // Grundstellung laesst die Wellen ungekappt
            out (0)[i] = clampv (s, -c, c);
            out (1)[i] = clampv (t, -c, c);
            out (2)[i] = clampv (w, -c, c);
            out (3)[i] = q;
            float a;
            switch ((int) p (AuxWave))
            {
                case 0: a = s; break; case 1: a = t; break; case 2: a = w; break;
                case 3: a = q; break; case 4: a = -w; break; default: a = rng.white(); break;
            }
            out (4)[i] = a * p (AuxLvl);
            out (5)[i] = -a * p (AuxLvl);
        }
    }
private:
    PanelLayout panel; Vco v; EdgeDetector ed, ed2; Rng rng;
};

// ---------------------------------------------------------------- 904A Low Pass (8 HP)
class Lpf904A : public Module
{
public:
    Lpf904A() : Module ("s55_ladder")
    {
        addInput ("in", "In");
        for (int k = 1; k <= 3; ++k) addInput ("cv" + juce::String (k), "CV " + juce::String (k));
        addOutput ("out", "Out");
        addParam (ParamInfo::knob ("fixed", "Fixed", 0.0f, 10.0f, 6.0f));
        addParam (ParamInfo::choice ("range", "Range", { "5K", "20K", "80K" }, 1));
        addParam (ParamInfo::knob ("regen", "Regen", 0.0f, 1.0f, 0.2f));
        Abs a (panel, 8, 3);
        panel.dials = 2;
        a.text (120, 48, "VOLTAGE CONTROLLED", 8); a.text (120, 68, "LOW PASS FILTER", 8);
        a.text (120, 92, "FIXED CONTROL VOLTAGE", 6); a.knob ("fixed", 112, 160, 74, kCap);
        a.text (112, 240, "FREQUENCY RANGE", 6); a.rotary ("range", 112, 326, 90, kCap);
        a.text (64, 282, "1", 8); a.text (112, 262, "2", 8); a.text (160, 282, "3", 8);
        a.text (112, 410, "REGENERATION", 6); a.knob ("regen", 112, 485, 74, kCap);
        a.text (40, 563, "SIG IN", 6); a.in ("in", 40, 600); a.text (186, 563, "SIG OUT", 6); a.out ("out", 188, 600);
        a.text (112, 636, "CONTROL INPUTS", 6); a.in ("cv1", 40, 672); a.in ("cv2", 114, 672); a.in ("cv3", 188, 672);
        a.text (114, 712, "904A", 10);
    }
    const PanelLayout* customPanel() const override { return &panel; }
    void reset() override { lad.reset(); }
    void process (int n) override
    {
        static const float lo[] = { 1.0f, 4.0f, 16.0f }, hi[] = { 5000.0f, 20000.0f, 80000.0f };
        const int r = (int) p (1) % 3;
        const float base = expMap (p (0) / 10.0f, lo[r], hi[r]);
        for (int i = 0; i < n; ++i)
        {
            const float cv = in (1)[i] + in (2)[i] + in (3)[i];
            const float fc = clampv (base * std::exp2 (cv), 1.0f, 0.45f * (float) sampleRate);
            out (0)[i] = lad.process (in (0)[i], fc, p (2) * 1.05f, 1.0f, sampleRate);
        }
    }
private:
    PanelLayout panel; Ladder lad;
};

// ---------------------------------------------------------------- 904B High Pass (8 HP)
class Hpf904B : public Module
{
public:
    Hpf904B() : Module ("s55_hpf")
    {
        addInput ("in", "In");
        for (int k = 1; k <= 3; ++k) addInput ("cv" + juce::String (k), "CV " + juce::String (k));
        addOutput ("out", "Out");
        addParam (ParamInfo::knob ("fixed", "Fixed", 0.0f, 10.0f, 3.0f));
        addParam (ParamInfo::choice ("range", "Range", { "Low", "High" }, 0));
        Abs a (panel, 8, 3);
        panel.dials = 2;
        a.text (120, 48, "VOLTAGE CONTROLLED", 8); a.text (120, 68, "HIGH PASS FILTER", 8);
        a.text (120, 92, "FIXED CONTROL VOLTAGE", 6); a.knob ("fixed", 112, 160, 74, kCap);
        a.text (112, 240, "FREQUENCY RANGE", 6); a.rotary ("range", 112, 326, 90, kCap);
        a.text (86, 262, "LOW", 7); a.text (142, 262, "HIGH", 7);
        a.text (40, 563, "SIG IN", 6); a.in ("in", 40, 600); a.text (186, 563, "SIG OUT", 6); a.out ("out", 188, 600);
        a.text (112, 636, "CONTROL INPUTS", 6); a.in ("cv1", 40, 672); a.in ("cv2", 114, 672); a.in ("cv3", 188, 672);
        a.text (114, 712, "904B", 10);
    }
    const PanelLayout* customPanel() const override { return &panel; }
    void reset() override { f.reset(); g.reset(); }
    void process (int n) override
    {
        const float base = p (1) > 0.5f ? expMap (p (0) / 10.0f, 10.0f, 50000.0f) : expMap (p (0) / 10.0f, 4.0f, 20000.0f);
        for (int i = 0; i < n; ++i)
        {
            const float cv = in (1)[i] + in (2)[i] + in (3)[i];
            float lp, bp, hp;
            const float fc = clampv (base * std::exp2 (cv), 4.0f, 0.45f * (float) sampleRate);
            float hp1;                                       // zwei Stufen = 24 dB/Okt
            f.process (in (0)[i], fc, 0.54f, sampleRate, lp, bp, hp1);
            g.process (hp1, fc, 1.31f, sampleRate, lp, bp, hp);
            out (0)[i] = hp;
        }
    }
private:
    PanelLayout panel; Svf f, g;
};

// ---------------------------------------------------------------- 902 VCA (8 HP)
class Vca902 : public Module
{
public:
    Vca902() : Module ("s55_vca")
    {
        addInput ("in1", "In 1"); addInput ("in2", "In 2");
        for (int k = 1; k <= 3; ++k) addInput ("cv" + juce::String (k), "CV " + juce::String (k));
        addOutput ("out1", "Out -"); addOutput ("out2", "Out +");
        addParam (ParamInfo::choice ("mode", "Response", { "Lin", "Exp" }, 1));
        addParam (ParamInfo::knob ("fixed", "Fixed", 0.0f, 10.0f, 0.0f));
        Abs a (panel, 8, 3);
        panel.dials = 2;
        a.text (120, 48, "VOLTAGE CONTROLLED", 8); a.text (120, 68, "AMPLIFIER", 8);
        a.text (112, 126, "CONTROL MODE", 6); a.slide ("mode", 76, 150, 163);
        a.text (44, 163, "LIN", 7); a.text (186, 163, "EXP", 7);
        a.text (112, 262, "FIXED CONTROL VOLTAGE", 6); a.knob ("fixed", 112, 333, 74, kCap);
        a.hline (10, 230, 408);
        a.text (60, 424, "SIG IN", 7); a.text (168, 424, "SIG OUT", 7);
        a.text (28, 458, "+", 10); a.in ("in1", 60, 458); a.text (28, 528, "-", 10); a.in ("in2", 60, 528);
        a.out ("out1", 165, 458); a.text (202, 458, "-", 10); a.out ("out2", 165, 528); a.text (202, 528, "+", 10);
        a.vline (112, 410, 556); a.hline (10, 230, 558);
        a.text (112, 572, "CONTROL INPUTS", 6); a.in ("cv1", 60, 607); a.in ("cv2", 165, 607); a.in ("cv3", 112, 672);
        a.text (112, 712, "902", 10);
    }
    const PanelLayout* customPanel() const override { return &panel; }
    void process (int n) override
    {
        const bool ex = p (0) > 0.5f;
        for (int i = 0; i < n; ++i)
        {
            const float knob = p (1) / 10.0f, cv = std::max (0.0f, in (2)[i] + in (3)[i] + in (4)[i]);
            const float g = std::min (3.0f, ex ? 2.0f * knob * knob + cv * cv : 2.0f * knob + cv);
            const float x = (in (0)[i] - in (1)[i]) * g;
            out (0)[i] = -x;
            out (1)[i] = x;
        }
    }
private:
    PanelLayout panel;
};

// ---------------------------------------------------------------- 911 Envelope (8 HP)
class Env911 : public Module
{
public:
    Env911() : Module ("s55_env")
    {
        addInput ("gate", "S-Trig In");
        addOutput ("env", "Out");
        addParam (ParamInfo::knob ("t1", "T1", 0.002f, 10.0f, 0.01f, "s", 0.5f));
        addParam (ParamInfo::knob ("t2", "T2", 0.002f, 10.0f, 0.3f, "s", 0.8f));
        addParam (ParamInfo::knob ("esus", "E Sus", 0.0f, 1.0f, 0.6f));
        addParam (ParamInfo::knob ("t3", "T3", 0.002f, 10.0f, 0.3f, "s", 0.8f));
        Abs a (panel, 8, 3);
        panel.dials = 2;
        a.text (120, 48, "ENVELOPE GENERATOR", 8);
        a.text (112, 94, "T1", 8); a.knob ("t1", 112, 162, 72, kCap);
        a.text (112, 234, "T2", 8); a.knob ("t2", 112, 302, 72, kCap);
        a.text (112, 374, "T3", 8); a.knob ("t3", 112, 442, 72, kCap);
        a.text (112, 514, "E SUS", 7); a.knob ("esus", 112, 572, 72, kCap);
        a.text (60, 636, "S-TRIG IN", 6); a.in ("gate", 60, 672); a.text (165, 636, "OUT", 7); a.out ("env", 165, 672);
        a.text (112, 712, "911", 10);
    }
    const PanelLayout* customPanel() const override { return &panel; }
    void reset() override { e.reset(); }
    void process (int n) override
    {
        for (int i = 0; i < n; ++i)
            out (0)[i] = e.process (in (0)[i] > 0.5f ? 1.0f : 0.0f, p (0), p (1), p (2), p (3), 0.0f, sampleRate);
    }
private:
    PanelLayout panel; Adsr e;
};

// ---------------------------------------------------------------- 911A Trigger Delay (8 HP)
class Delay911A : public Module
{
public:
    Delay911A() : Module ("s55_trigdelay")
    {
        addInput ("trig1", "S-Trig 1"); addInput ("trig2", "S-Trig 2");
        addOutput ("out1", "Out 1"); addOutput ("out2", "Out 2");
        addParam (ParamInfo::knob ("time1", "Delay 1", 0.001f, 5.0f, 0.1f, "s", 0.5f));
        addParam (ParamInfo::knob ("time2", "Delay 2", 0.001f, 5.0f, 0.1f, "s", 0.5f));
        addParam (ParamInfo::choice ("coupling", "Coupling", { "Off", "Par", "Ser" }, 0));
        Abs a (panel, 8, 3);
        panel.dials = 2;
        a.text (120, 48, "DUAL TRIGGER DELAY", 8);
        a.text (112, 90, "DELAY TIME", 6); a.knob ("time1", 112, 160, 74, kCap);
        a.text (60, 235, "S-TRIG IN", 6); a.in ("trig1", 60, 270); a.text (165, 235, "S-TRIG OUT", 6); a.out ("out1", 165, 270);
        a.hline (10, 230, 305);
        a.text (112, 320, "COUPLING MODE", 6); a.rotary ("coupling", 112, 410, 90, kCap);
        a.text (58, 358, "OFF", 7); a.text (112, 340, "PARALLEL", 7); a.text (174, 358, "SERIES", 7);
        a.hline (10, 230, 470);
        a.text (112, 486, "DELAY TIME", 6); a.knob ("time2", 112, 566, 74, kCap);
        a.text (60, 636, "S-TRIG IN", 6); a.in ("trig2", 60, 672); a.text (165, 636, "S-TRIG OUT", 6); a.out ("out2", 165, 672);
        a.text (112, 712, "911A", 10);
    }
    const PanelLayout* customPanel() const override { return &panel; }
    void reset() override { cnt[0] = cnt[1] = 0; o[0] = o[1] = 0.0f; }
    void process (int n) override
    {
        const int mode = (int) p (2);
        for (int i = 0; i < n; ++i)
        {
            const float in1 = in (0)[i] > 0.5f ? 1.0f : 0.0f;
            const float in2 = mode == 2 ? o[0] : (mode == 1 ? in1 : (in (1)[i] > 0.5f ? 1.0f : 0.0f));
            const float x[2] = { in1, in2 };
            for (int c = 0; c < 2; ++c)
            {
                const int len = (int) (p (c) * sampleRate);
                if (x[c] > 0.5f) { if (cnt[c] < len) ++cnt[c]; } else cnt[c] = 0;
                o[c] = (x[c] > 0.5f && cnt[c] >= len) ? 1.0f : 0.0f;
                out (c)[i] = o[c];
            }
        }
    }
private:
    PanelLayout panel; int cnt[2] = { 0, 0 }; float o[2] = { 0, 0 };
};

// ---------------------------------------------------------------- 903A Noise (4 HP)
class Noise903A : public Module
{
public:
    Noise903A() : Module ("s55_noise")
    {
        addOutput ("white", "White"); addOutput ("pink", "Pink");
        Abs a (panel, 4, 3);
        panel.dials = 2;
        a.text (60, 48, "NOISE", 8);
        a.text (60, 180, "WHITE", 7); a.out ("white", 60, 220);
        a.text (60, 300, "PINK", 7); a.out ("pink", 60, 340);
        a.text (60, 712, "903A", 10);
    }
    const PanelLayout* customPanel() const override { return &panel; }
    void reset() override { pk = {}; }
    void process (int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            const float w = rng.white();
            out (0)[i] = w * 0.7f;
            out (1)[i] = pk.process (w) * 3.0f;
        }
    }
private:
    PanelLayout panel; Rng rng; Pink pk;
};

// ---------------------------------------------------------------- 992 Control Voltages (8 HP)
class Cv992 : public Module
{
public:
    Cv992() : Module ("s55_cvsum")
    {
        addInput ("ext", "Ext In");
        for (int k = 1; k <= 3; ++k) addInput ("cv" + juce::String (k), "CV In " + juce::String (k));
        for (int k = 1; k <= 3; ++k) addOutput ("out" + juce::String (k), "CV Out " + juce::String (k));
        for (int k = 1; k <= 4; ++k)
            addParam (ParamInfo::choice ("sw" + juce::String (k), "Switch " + juce::String (k), { "+", "Off", "-" }, 0));
        addParam (ParamInfo::knob ("atten", "Atten", -10.0f, 10.0f, 0.0f));
        Abs a (panel, 8, 3);
        panel.dials = 2;
        a.text (120, 48, "CONTROL VOLTAGES", 8);
        a.lever ("sw1", 64, 142, 190); a.text (90, 165, "1", 8); a.text (136, 165, "2", 8); a.lever ("sw2", 165, 142, 190);
        a.lever ("sw3", 64, 281, 329); a.text (90, 305, "3", 8); a.text (136, 305, "4", 8); a.lever ("sw4", 165, 281, 329);
        a.text (58, 406, "EXT INPUT", 6); a.in ("ext", 63, 442);
        a.vline (166, 330, 390); a.knob ("atten", 166, 442, 70, kCap);
        a.hline (63, 166, 510); a.vline (63, 468, 510); a.vline (166, 490, 510);
        a.text (112, 542, "CONTROL INPUTS", 6);
        a.text (37, 566, "1", 7); a.text (112, 566, "2", 7); a.text (187, 566, "3", 7);
        a.in ("cv1", 37, 600); a.in ("cv2", 112, 600); a.in ("cv3", 187, 600);
        a.text (112, 636, "FREQ. CONTROL TO LPF", 6);
        a.hline (58, 92, 672); a.hline (132, 166, 672);
        a.out ("out1", 37, 672); a.out ("out2", 112, 672); a.out ("out3", 187, 672);
        a.text (112, 712, "992", 10);
    }
    const PanelLayout* customPanel() const override { return &panel; }
    void process (int n) override
    {
        auto sg = [this] (int k) { const int m = (int) p (k); return m == 0 ? 1.0f : (m == 1 ? 0.0f : -1.0f); };
        const bool extP = isConnected (0);
        for (int i = 0; i < n; ++i)
        {
            const float e = extP ? in (0)[i] * p (4) / 10.0f : p (4) * 0.2f;
            const float s = e * sg (0) + in (1)[i] * sg (1) + in (2)[i] * sg (2) + in (3)[i] * sg (3);
            out (0)[i] = s; out (1)[i] = s; out (2)[i] = s;
        }
    }
private:
    PanelLayout panel;
};

// ---------------------------------------------------------------- 914 Fixed Filter Bank (28 HP)
class Bank914 : public Module
{
public:
    static constexpr int kBands = 12;
    Bank914() : Module ("s55_filterbank")
    {
        addInput ("in1", "In 1"); addInput ("in2", "In 2");
        addOutput ("out1", "Out 1"); addOutput ("out2", "Out 2");
        addParam (ParamInfo::knob ("lp", "LP", 20.0f, 20000.0f, 20000.0f, "Hz", 1000.0f));
        addParam (ParamInfo::knob ("hp", "HP", 20.0f, 20000.0f, 20.0f, "Hz", 1000.0f));
        static const char* names[kBands] = { "125", "175", "250", "350", "500", "700", "1000", "1400", "2000", "2800", "4000", "5600" };
        for (int b = 0; b < kBands; ++b)
            addParam (ParamInfo::knob ("b" + juce::String (b + 1), names[b], 0.0f, 1.0f, 0.5f));
        Abs a (panel, 28, 3);
        panel.dials = 2;
        a.text (420, 48, "FIXED FILTER BANK", 11);
        static const int grid[3][4] = { { 0, 3, 6, 9 }, { 1, 4, 7, 10 }, { 2, 5, 8, 11 } };
        static const char* fl[3][4] = { { "125", "350", "1000", "2800" }, { "175", "500", "1400", "4000" }, { "250", "700", "2000", "5600" } };
        const int xs[4] = { 213, 351, 488, 624 }, ys[3] = { 162, 345, 527 };
        for (int r = 0; r < 3; ++r)
            for (int c = 0; c < 4; ++c)
            {
                a.text (xs[c], ys[r] - 76, fl[r][c], 7);
                a.knob ("b" + juce::String (grid[r][c] + 1), xs[c], ys[r], 76, kCap);
            }
        a.text (74, 178, "LOW PASS", 7); a.knob ("lp", 74, 253, 76, kCap);
        a.text (762, 178, "HIGH PASS", 7); a.knob ("hp", 762, 253, 76, kCap);
        a.text (80, 570, "INPUT", 7); a.in ("in1", 80, 607); a.in ("in2", 80, 673);
        a.text (757, 570, "OUTPUT", 7); a.out ("out1", 757, 607); a.out ("out2", 757, 673);
        a.text (420, 712, "914", 11);
    }
    const PanelLayout* customPanel() const override { return &panel; }
    void reset() override { for (auto& f : band) f.reset(); lpF.reset(); hpF.reset(); }
    void process (int n) override
    {
        static const float fc[kBands] = { 125, 175, 250, 350, 500, 700, 1000, 1400, 2000, 2800, 4000, 5600 };
        for (int i = 0; i < n; ++i)
        {
            float x = in (0)[i] + in (1)[i], lp, bp, hp, d;
            hpF.process (x, clampv (p (1), 20.0f, 0.45f * (float) sampleRate), 0.7f, sampleRate, d, d, hp); x = hp;
            lpF.process (x, clampv (p (0), 20.0f, 0.45f * (float) sampleRate), 0.7f, sampleRate, lp, d, d); x = lp;
            float sum = 0.0f;
            for (int b = 0; b < kBands; ++b)
            {
                band[b].process (x, fc[b], 4.0f, sampleRate, d, bp, d);
                sum += std::tanh (bp / 4.0f) * p (2 + b) * 2.0f;
            }
            out (0)[i] = sum; out (1)[i] = sum;
        }
    }
private:
    PanelLayout panel; Svf band[kBands], lpF, hpF;
};

// ---------------------------------------------------------------- CP3A-M Mixer (14 HP)
class MixerCp3 : public Module
{
public:
    MixerCp3() : Module ("s55_mixer")
    {
        for (int k = 1; k <= 4; ++k) addInput ("in" + juce::String (k), "In " + juce::String (k));
        addInput ("m1", "Mult 1"); addInput ("m2", "Mult 2");
        addOutput ("pos1", "Out +"); addOutput ("pos2", "Out +");
        addOutput ("neg1", "Out -"); addOutput ("neg2", "Out -");
        for (int k = 1; k <= 3; ++k) addOutput ("ma" + juce::String (k), "Out");
        for (int k = 1; k <= 3; ++k) addOutput ("mb" + juce::String (k), "Out");
        for (int k = 1; k <= 4; ++k) addParam (ParamInfo::knob ("g" + juce::String (k), "Gain " + juce::String (k), 0.0f, 2.0f, k == 1 ? 1.0f : 0.0f));
        addParam (ParamInfo::knob ("master", "Master", 0.0f, 1.5f, 1.0f));
        Abs a (panel, 14, 3);
        panel.dials = 2;
        a.text (210, 48, "MIXER", 11);
        const int ky[4] = { 160, 322, 482, 640 };
        for (int k = 0; k < 4; ++k)
        {
            const juce::String n (k + 1);
            a.knob ("g" + n, 95, ky[k], 74, kCap);
            a.in ("in" + n, 209, ky[k]);
            a.hline (148, 184, ky[k]);
        }
        a.text (209, 128, "INPUTS", 6);
        a.text (324, 90, "MASTER GAIN", 6); a.knob ("master", 324, 160, 74, kCap);
        a.text (322, 254, "MULTIPLE", 6); a.text (322, 412, "MULTIPLE", 6);
        for (int y : { 290, 357, 447, 515 }) a.hline (308, 337, y);
        a.vline (285, 312, 335); a.vline (360, 312, 335); a.vline (285, 469, 493); a.vline (360, 469, 493);
        a.in ("m1", 285, 290); a.out ("ma1", 360, 290); a.out ("ma2", 285, 357); a.out ("ma3", 360, 357);
        a.in ("m2", 285, 447); a.out ("mb1", 360, 447); a.out ("mb2", 285, 515); a.out ("mb3", 360, 515);
        a.text (322, 567, "OUTPUTS", 6);
        a.out ("pos1", 285, 606); a.out ("pos2", 360, 606); a.hline (308, 337, 606);
        a.out ("neg1", 285, 673); a.out ("neg2", 360, 673); a.hline (308, 337, 673);
        a.text (322, 628, "+", 9); a.text (322, 650, "-", 9);
        a.text (210, 712, "CP3A-M", 10);
    }
    const PanelLayout* customPanel() const override { return &panel; }
    void process (int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            float s = 0.0f;
            for (int k = 0; k < 4; ++k) s += in (k)[i] * p (k);
            s = clampv (s * p (4), -10.0f, 10.0f);   // Aussteuerungsgrenze wie am Pult
            out (0)[i] = s; out (1)[i] = s; out (2)[i] = -s; out (3)[i] = -s;
            for (int k = 0; k < 3; ++k) { out (4 + k)[i] = in (4)[i]; out (7 + k)[i] = in (5)[i]; }
        }
    }
private:
    PanelLayout panel;
};
} // namespace

void registerSystem55Modules (std::vector<ModuleType>& list)
{
    auto add = [&list] (const char* id, const char* name, auto factory)
    {
        list.push_back ({ id, name, "System 55", [factory]() { return std::unique_ptr<Module> (factory()); } });
    };
    add ("s55_osc",        "921 Oscillator",          [] { return new Osc921(); });
    add ("s55_ladder",     "904A Low Pass Filter",    [] { return new Lpf904A(); });
    add ("s55_hpf",        "904B High Pass Filter",   [] { return new Hpf904B(); });
    add ("s55_vca",        "902",                 [] { return new Vca902(); });
    add ("s55_env",        "911 Envelope",            [] { return new Env911(); });
    add ("s55_trigdelay",  "911A Dual Trigger Delay", [] { return new Delay911A(); });
    add ("s55_noise",      "903A Noise",              [] { return new Noise903A(); });
    add ("s55_cvsum",      "992 Control Voltages",    [] { return new Cv992(); });
    add ("s55_filterbank", "914 Fixed Filter Bank",   [] { return new Bank914(); });
    add ("s55_mixer",      "CP3A-M Mixer",            [] { return new MixerCp3(); });
}
} // namespace mod
