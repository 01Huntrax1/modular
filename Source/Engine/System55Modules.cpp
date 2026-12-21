/*
    "System 55": Module in Frontplatten-Breiten und mit den Bedienelementen der klassischen
    Vorbilder (921, 904A, 904B, 902, 911, 911A, 903A, 992, 914, CP3A-M). Eigene Implementierung.
*/
#include "ModuleFactory.h"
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

inline void plateRow (Pn& pn, float c0, float c1, int cy) { pn.plateCols (c0, c1, cy - 27, 38); }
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
        addParam (ParamInfo::knob ("freq", "Freq", -6.0f, 6.0f, 0.0f, "oct"));
        addParam (ParamInfo::choice ("range", "Range", { "32'", "16'", "8'", "4'", "2'", "1'" }, 2));
        addParam (ParamInfo::choice ("scale", "Scale", { "6 oct", "12 st" }, 0));
        addParam (ParamInfo::choice ("coarse", "Coarse", { "Audio", "Sub-audio" }, 0));
        addParam (ParamInfo::knob ("width", "Width", 0.05f, 0.95f, 0.5f));
        addParam (ParamInfo::knob ("clamp", "Clamp", 0.1f, 1.0f, 1.0f));
        addParam (ParamInfo::choice ("auxwave", "Aux Wave", { "Sine", "Triangle", "Saw", "Rect", "Rev Saw", "Noise" }, 1));
        addParam (ParamInfo::knob ("auxlvl", "Aux", 0.0f, 1.0f, 0.8f));

        Pn pn (panel, 14, "921", kAcc);
        pn.theme (3);
        pn.sec (30, 322, "OSCILLATOR");
        pn.knob ("freq", 0, 44); pn.knob ("width", 1, 44); pn.knob ("clamp", 2, 44); pn.knob ("auxlvl", 3, 44);
        pn.comboCols ("range", 0, 2, 92); pn.comboCols ("scale", 2, 2, 92);
        pn.comboCols ("coarse", 0, 2, 118); pn.comboCols ("auxwave", 2, 2, 118);
        pn.in ("cntrl1", 0, jy (148, 0)); pn.in ("cntrl2", 1, jy (148, 0)); pn.in ("trig", 2, jy (148, 0)); pn.in ("fcv1", 3, jy (148, 0));
        pn.in ("fcv2", 0, jy (148, 1)); pn.in ("fcv3", 1, jy (148, 1));
        pn.plateCols (0, 4, jy (148, 2) - 27, 70);
        pn.out ("sine", 0, jy (148, 2)); pn.out ("tri", 1, jy (148, 2)); pn.out ("saw", 2, jy (148, 2)); pn.out ("rect", 3, jy (148, 2));
        pn.out ("aux", 0, jy (148, 3));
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
            const float cv = in (0)[i] + in (3)[i] + in (4)[i] + in (5)[i];
            float s, t, w, q;
            v.tick (octToHz (rangeOct + fk + cv), sampleRate, p (Width) + in (1)[i] * 0.3f, false, s, t, w, q);
            const float c = clampv_;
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
        }
    }
private:
    PanelLayout panel; Vco v; EdgeDetector ed; Rng rng;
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
        addParam (ParamInfo::choice ("range", "Range", { "1 Hz-5 kHz", "4 Hz-20 kHz", "16 Hz-80 kHz" }, 1));
        addParam (ParamInfo::knob ("regen", "Regen", 0.0f, 1.0f, 0.2f));
        Pn pn (panel, 8, "904A", kAcc);
        pn.theme (3);
        pn.sec (30, 322, "VCF");
        pn.knob ("fixed", 0, 44); pn.knob ("regen", 1, 44);
        pn.comboCols ("range", 0, 2, 96);
        pn.in ("in", 0, jy (126, 0)); pn.in ("cv1", 1, jy (126, 0));
        pn.in ("cv2", 0, jy (126, 1)); pn.in ("cv3", 1, jy (126, 1));
        plateRow (pn, 0, 2, jy (126, 2)); pn.out ("out", 0.5f, jy (126, 2));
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
        Pn pn (panel, 8, "904B", kAcc);
        pn.theme (3);
        pn.sec (30, 322, "VCF");
        pn.knob ("fixed", 0, 44); pn.comboCols ("range", 0, 2, 96);
        pn.in ("in", 0, jy (126, 0)); pn.in ("cv1", 1, jy (126, 0));
        pn.in ("cv2", 0, jy (126, 1)); pn.in ("cv3", 1, jy (126, 1));
        plateRow (pn, 0, 2, jy (126, 2)); pn.out ("out", 0.5f, jy (126, 2));
    }
    const PanelLayout* customPanel() const override { return &panel; }
    void reset() override { f.reset(); }
    void process (int n) override
    {
        const float base = p (1) > 0.5f ? expMap (p (0) / 10.0f, 200.0f, 20000.0f) : expMap (p (0) / 10.0f, 20.0f, 2000.0f);
        for (int i = 0; i < n; ++i)
        {
            const float cv = in (1)[i] + in (2)[i] + in (3)[i];
            float lp, bp, hp;
            f.process (in (0)[i], clampv (base * std::exp2 (cv), 10.0f, 0.45f * (float) sampleRate), 0.7f, sampleRate, lp, bp, hp);
            out (0)[i] = hp;
        }
    }
private:
    PanelLayout panel; Svf f;
};

// ---------------------------------------------------------------- 902 VCA (8 HP)
class Vca902 : public Module
{
public:
    Vca902() : Module ("s55_vca")
    {
        addInput ("in1", "In 1"); addInput ("in2", "In 2");
        for (int k = 1; k <= 3; ++k) addInput ("cv" + juce::String (k), "CV " + juce::String (k));
        addOutput ("out1", "Out 1"); addOutput ("out2", "Out 2");
        addParam (ParamInfo::choice ("mode", "Response", { "Linear", "Exponential" }, 1));
        addParam (ParamInfo::knob ("fixed", "Fixed", 0.0f, 10.0f, 0.0f));
        Pn pn (panel, 8, "902", kAcc);
        pn.theme (3);
        pn.sec (30, 322, "VCA");
        pn.knob ("fixed", 0, 44); pn.comboCols ("mode", 0, 2, 96);
        pn.in ("in1", 0, jy (126, 0)); pn.in ("in2", 1, jy (126, 0));
        pn.in ("cv1", 0, jy (126, 1)); pn.in ("cv2", 1, jy (126, 1));
        pn.in ("cv3", 0, jy (126, 2));
        plateRow (pn, 0, 2, jy (126, 3)); pn.out ("out1", 0, jy (126, 3)); pn.out ("out2", 1, jy (126, 3));
    }
    const PanelLayout* customPanel() const override { return &panel; }
    void process (int n) override
    {
        const bool ex = p (0) > 0.5f;
        for (int i = 0; i < n; ++i)
        {
            float g = p (1) / 10.0f + in (2)[i] + in (3)[i] + in (4)[i];
            g = clampv (g, 0.0f, 2.0f);
            if (ex) g *= g;
            out (0)[i] = in (0)[i] * g;
            out (1)[i] = in (1)[i] * g;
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
        addParam (ParamInfo::knob ("t1", "T1", 0.001f, 10.0f, 0.01f, "s", 0.5f));
        addParam (ParamInfo::knob ("t2", "T2", 0.005f, 10.0f, 0.3f, "s", 0.8f));
        addParam (ParamInfo::knob ("esus", "E Sus", 0.0f, 1.0f, 0.6f));
        addParam (ParamInfo::knob ("t3", "T3", 0.005f, 10.0f, 0.3f, "s", 0.8f));
        Pn pn (panel, 8, "911", kAcc);
        pn.theme (3);
        pn.sec (30, 322, "ENVELOPE");
        pn.knob ("t1", 0, 44); pn.knob ("t2", 1, 44);
        pn.knob ("esus", 0, 92); pn.knob ("t3", 1, 92);
        pn.in ("gate", 0, jy (146, 0));
        plateRow (pn, 0, 2, jy (146, 1)); pn.out ("env", 0.5f, jy (146, 1));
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
        addParam (ParamInfo::choice ("coupling", "Coupling", { "Off", "Parallel", "Series" }, 0));
        Pn pn (panel, 8, "911A", kAcc);
        pn.theme (3);
        pn.sec (30, 322, "DELAY");
        pn.knob ("time1", 0, 44); pn.knob ("time2", 1, 44);
        pn.comboCols ("coupling", 0, 2, 96);
        pn.in ("trig1", 0, jy (126, 0)); pn.in ("trig2", 1, jy (126, 0));
        plateRow (pn, 0, 2, jy (126, 1)); pn.out ("out1", 0, jy (126, 1)); pn.out ("out2", 1, jy (126, 1));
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
        Pn pn (panel, 4, "903A", kAcc);
        pn.theme (3);
        pn.sec (30, 322, "NOISE");
        plateRow (pn, 0, 1, jy (60, 0)); pn.out ("white", 0, jy (60, 0));
        plateRow (pn, 0, 1, jy (60, 1)); pn.out ("pink", 0, jy (60, 1));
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
            addParam (ParamInfo::choice ("sw" + juce::String (k), "Switch " + juce::String (k), { "Off", "+", "-" }, 1));
        addParam (ParamInfo::knob ("atten", "Atten", -10.0f, 10.0f, 0.0f));
        Pn pn (panel, 8, "992", kAcc);
        pn.theme (3);
        pn.sec (30, 322, "CV");
        pn.knob ("atten", 0, 44);
        pn.comboCols ("sw1", 1, 1, 50);
        pn.comboCols ("sw2", 0, 1, 94); pn.comboCols ("sw3", 1, 1, 94);
        pn.comboCols ("sw4", 0, 1, 120);
        pn.in ("ext", 1, jy (150, 0)); pn.in ("cv1", 0, jy (150, 0));
        pn.in ("cv2", 0, jy (150, 1)); pn.in ("cv3", 1, jy (150, 1));
        pn.plateCols (0, 2, jy (150, 2) - 27, 70);
        pn.out ("out1", 0, jy (150, 2)); pn.out ("out2", 1, jy (150, 2));
        pn.out ("out3", 0, jy (150, 3));
    }
    const PanelLayout* customPanel() const override { return &panel; }
    void process (int n) override
    {
        auto sg = [this] (int k) { const int m = (int) p (k); return m == 0 ? 0.0f : (m == 1 ? 1.0f : -1.0f); };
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
        Pn pn (panel, 28, "914 FIXED FILTER BANK", kAcc, 52, 6);
        pn.theme (3);
        pn.sec (30, 322, "FILTER BANK");
        // Reihen: 125 350 1000 2800 / 175 500 1400 4000 / 250 700 2000 5600 (Index in kBands)
        static const int grid[3][4] = { { 0, 3, 6, 9 }, { 1, 4, 7, 10 }, { 2, 5, 8, 11 } };
        for (int r = 0; r < 3; ++r)
            for (int c = 0; c < 4; ++c)
                pn.knob (("b" + juce::String (grid[r][c] + 1)).toRawUTF8(), (float) (c + 1), 46 + r * 62);
        pn.knob ("lp", 0, 108); pn.knob ("hp", 5, 108);
        pn.in ("in1", 0, jy (230, 0)); pn.in ("in2", 1, jy (230, 0));
        plateRow (pn, 4, 6, jy (230, 0)); pn.out ("out1", 4, jy (230, 0)); pn.out ("out2", 5, jy (230, 0));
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
        for (int k = 1; k <= 4; ++k) addParam (ParamInfo::knob ("g" + juce::String (k), "Gain " + juce::String (k), 0.0f, 1.5f, k == 1 ? 1.0f : 0.0f));
        addParam (ParamInfo::knob ("master", "Master", 0.0f, 1.5f, 1.0f));
        Pn pn (panel, 14, "CP3A-M MIXER", kAcc);
        pn.theme (3);
        pn.sec (30, 186, "MIXER");
        for (int k = 1; k <= 4; ++k) pn.knob (("g" + juce::String (k)).toRawUTF8(), (float) (k - 1), 44);
        pn.knob ("master", 0, 88);
        for (int k = 1; k <= 4; ++k) pn.in (("in" + juce::String (k)).toRawUTF8(), (float) (k - 1), jy (134, 0));
        plateRow (pn, 0, 4, jy (134, 1));
        pn.out ("pos1", 0, jy (134, 1)); pn.out ("pos2", 1, jy (134, 1)); pn.out ("neg1", 2, jy (134, 1)); pn.out ("neg2", 3, jy (134, 1));
        pn.sec (220, 130, "MULTIPLES");
        pn.in ("m1", 0, jy (240, 0)); plateRow (pn, 1, 4, jy (240, 0));
        pn.out ("ma1", 1, jy (240, 0)); pn.out ("ma2", 2, jy (240, 0)); pn.out ("ma3", 3, jy (240, 0));
        pn.in ("m2", 0, jy (240, 1)); plateRow (pn, 1, 4, jy (240, 1));
        pn.out ("mb1", 1, jy (240, 1)); pn.out ("mb2", 2, jy (240, 1)); pn.out ("mb3", 3, jy (240, 1));
    }
    const PanelLayout* customPanel() const override { return &panel; }
    void process (int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            float s = 0.0f;
            for (int k = 0; k < 4; ++k) s += in (k)[i] * p (k);
            s *= p (4);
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
