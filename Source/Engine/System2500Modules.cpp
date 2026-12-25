/*
    "System 2500": Module mit den Bedienelementen und Breiten der Vorbilder (1004, 1003, 1005, 1006, 1027).
    Eigene Implementierung.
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

constexpr uint32_t kSilver = 0xffd9d9dd, kRed = 0xffd8252c, kGreen = 0xff25a447, kYellow = 0xfff2b01e, kCyan = 0xff1fb5cf, kTan = 0xffc2a495;

// ---------------------------------------------------------------- 1004 VCO (16 HP)
class Vco1004 : public Module
{
public:
    enum P { Coarse, Fine, Mode, Enable, Sine, Tri, Saw, Square, Pulse, Pw, Fm1, Fm2, Pwm };
    Vco1004() : Module ("s2500_vco")
    {
        addInput ("kybd", "Kybd In"); addInput ("fm1", "FM 1 In"); addInput ("fm2", "FM 2 In"); addInput ("pwm", "PWM In");
        addOutput ("out1", "Out 1"); addOutput ("out2", "Out 2");
        addParam (ParamInfo::knob ("coarse", "Coarse", -4.0f, 6.0f, 0.0f, "oct"));
        addParam (ParamInfo::knob ("fine", "Fine", -1.0f, 1.0f, 0.0f, "oct"));
        addParam (ParamInfo::choice ("mode", "Range", { "Low", "High" }, 1));
        addParam (ParamInfo::choice ("enable", "Enable", { "Off", "On" }, 1));
        const juce::StringArray w { "Off", "On", "Inv" };
        addParam (ParamInfo::choice ("sine", "Sine", w, 0));
        addParam (ParamInfo::choice ("tri", "Triangle", w, 0));
        addParam (ParamInfo::choice ("saw", "Saw", w, 1));
        addParam (ParamInfo::choice ("sq", "Square", w, 0));
        addParam (ParamInfo::choice ("pulse", "Pulse", w, 0));
        addParam (ParamInfo::knob ("pw", "PW", 0.05f, 0.95f, 0.5f));
        addParam (ParamInfo::knob ("fm1", "FM 1", 0.0f, 1.0f, 0.0f));
        addParam (ParamInfo::knob ("fm2", "FM 2", 0.0f, 1.0f, 0.0f));
        addParam (ParamInfo::knob ("pwm", "PWM", 0.0f, 1.0f, 0.0f));
        Abs a (panel, 16, 2);
        panel.dials = 1;
        a.text (240, 34, "OSCILLATOR", 9); a.text (240, 56, "MODULE 1004", 9);
        a.knob ("coarse", 127, 142, 112, kSilver); a.knob ("fine", 352, 142, 84, kSilver);
        a.text (127, 243, "COARSE", 7); a.text (240, 243, "FREQUENCY", 7); a.text (352, 243, "FINE", 7);
        a.text (44, 282, "OFF", 6); a.slide ("enable", 66, 110, 282); a.text (130, 282, "ON", 6); a.text (88, 306, "ENABLE", 7);
        a.text (342, 282, "LOW", 6); a.slide ("mode", 366, 412, 282); a.text (438, 282, "HIGH", 6); a.text (390, 306, "RANGE", 7);
        a.knob ("pw", 89, 388, 66, kSilver); a.knob ("fm2", 239, 388, 66, kGreen);
        a.text (89, 438, "PW", 7); a.text (239, 438, "FM 2", 7);
        a.knob ("pwm", 89, 538, 66, kRed); a.knob ("fm1", 239, 538, 66, kYellow);
        a.text (89, 588, "PWM", 7); a.text (239, 588, "FM 1", 7);
        a.vline (312, 325, 618); a.hline (312, 470, 325); a.hline (312, 470, 618);
        const char* ids[5] = { "sine", "tri", "pulse", "saw", "sq" };
        const char* names[5] = { "SIN", "TRI", "PUL", "SAW", "SQR" };
        for (int k = 0; k < 5; ++k)
        {
            a.rotary (ids[k], 388, 352 + k * 60, 36, kSilver);
            a.text (440, 352 + k * 60, names[k], 7);
        }
        const char* jacks[4] = { "kybd", "fm1", "fm2", "pwm" };
        const char* jn[6] = { "KYBD", "FM 1", "FM 2", "PWM", "OUT", "OUT" };
        const int jx[6] = { 50, 124, 199, 275, 350, 425 };
        for (int k = 0; k < 6; ++k) a.text (jx[k], 636, jn[k], 7);
        for (int k = 0; k < 4; ++k) a.in (jacks[k], jx[k], 672);
        a.out ("out1", jx[4], 672); a.out ("out2", jx[5], 672);
        a.text (240, 742, "2500", 10);
    }
    const PanelLayout* customPanel() const override { return &panel; }
    void reset() override { v.reset(); }
    void process (int n) override
    {
        const float base = p (Coarse) + p (Fine) + (p (Mode) > 0.5f ? 0.0f : -9.0f);   // LFO 0,03-32 Hz, Audio bis 16 kHz
        auto sg = [this] (int k) { const int m = (int) p (k); return m == 0 ? 0.0f : (m == 1 ? 1.0f : -1.0f); };
        const float ws[5] = { sg (Sine), sg (Tri), sg (Saw), sg (Square), sg (Pulse) };
        const bool en = p (Enable) > 0.5f;
        for (int i = 0; i < n; ++i)
        {
            float s, t, w, q;
            const float cv = in (0)[i] + in (1)[i] * p (Fm1) * 2.0f + in (2)[i] * p (Fm2) * 2.0f;
            v.tick (octToHz (base + cv), sampleRate, p (Pw) + in (3)[i] * p (Pwm) * 0.4f, false, s, t, w, q);
            const float ph = (float) v.ph, dt = (float) clampv (octToHz (base + cv) / sampleRate, 0.0, 0.45);
            s = waves::arpSine (t, ph);
            w = waves::arpSaw (w);
            float half = ph + 0.5f; if (half >= 1.0f) half -= 1.0f;
            const float sqr = (ph < 0.5f ? 1.0f : -1.0f) + polyBlep (ph, dt) - polyBlep (half, dt);
            float o = ws[0] * s + ws[1] * t + ws[2] * w + ws[3] * sqr + ws[4] * q;
            // mehrere Wellen ergeben ihren Mittelwert
            int active = 0;
            for (float g : ws) active += g != 0.0f ? 1 : 0;
            o = en && active > 0 ? o / (float) active : 0.0f;
            out (0)[i] = o; out (1)[i] = o;
        }
    }
private:
    PanelLayout panel; Vco v;
};

// ---------------------------------------------------------------- 1003 Envelope (16 HP)
class Env1003 : public Module
{
public:
    Env1003() : Module ("s2500_env")
    {
        addInput ("gate", "Gate In"); addInput ("trig", "Trig In");
        addOutput ("l", "Out L"); addOutput ("r", "Out R");
        addOutput ("lneg", "Out L -"); addOutput ("rneg", "Out R -");
        addParam (ParamInfo::knob ("a", "Attack", 0.001f, 10.0f, 0.01f, "s", 0.5f));
        addParam (ParamInfo::knob ("id", "Init Dec", 0.005f, 10.0f, 0.3f, "s", 0.8f));
        addParam (ParamInfo::knob ("s", "Sustain", 0.0f, 1.0f, 0.6f));
        addParam (ParamInfo::knob ("fd", "Final", 0.005f, 10.0f, 0.3f, "s", 0.8f));
        addParam (ParamInfo::choice ("mode", "Trigger Mode", { "Single", "Multiple" }, 1));
        addParam (ParamInfo::choice ("manual", "Manual Gate", { "Off", "On" }, 0));
        addParam (ParamInfo::knob ("a2", "Attack", 0.001f, 10.0f, 0.01f, "s", 0.5f));
        addParam (ParamInfo::knob ("id2", "Init Dec", 0.005f, 10.0f, 0.3f, "s", 0.8f));
        addParam (ParamInfo::knob ("s2", "Sustain", 0.0f, 1.0f, 0.6f));
        addParam (ParamInfo::knob ("fd2", "Final", 0.005f, 10.0f, 0.3f, "s", 0.8f));
        addParam (ParamInfo::choice ("mode2", "Trigger Mode R", { "Single", "Multiple" }, 1));
        addParam (ParamInfo::choice ("manual2", "Manual Gate R", { "Off", "On" }, 0));
        Abs a (panel, 16, 2);
        panel.dials = 1;
        a.text (240, 34, "DUAL ENVELOPE GENERATOR", 9); a.text (240, 56, "MODULE 1003", 9);
        const char* ids[4] = { "a", "id", "s", "fd" };
        const char* names[4] = { "ATTACK TIME", "INITIAL DECAY", "SUSTAIN LEVEL", "FINAL DECAY" };
        const int ky[4] = { 90, 195, 301, 407 };
        for (int k = 0; k < 4; ++k)
        {
            a.knob (ids[k], 116, ky[k], 68, kSilver); a.knob (juce::String (ids[k]) + "2", 358, ky[k], 68, kSilver);
            a.text (40, ky[k], "L", 8); a.text (436, ky[k], "R", 8);
            a.text (238, ky[k] + 36, names[k], 7);
        }
        a.text (118, 478, "SINGLE", 6); a.lever ("mode", 118, 490, 532); a.text (118, 546, "MULTIPLE", 6);
        a.text (358, 478, "SINGLE", 6); a.lever ("mode2", 358, 490, 532); a.text (358, 546, "MULTIPLE", 6);
        a.text (238, 512, "TRIGGER MODES", 7);
        a.button ("manual", 118, 587, 40, false); a.button ("manual2", 358, 587, 40, false);
        a.text (238, 587, "MANUAL GATES", 7);
        a.text (51, 636, "GATE", 7); a.text (123, 636, "TRIG", 7); a.text (238, 636, "- OUT L +", 7); a.text (388, 636, "- OUT R +", 7);
        a.in ("gate", 51, 672); a.in ("trig", 123, 672);
        a.out ("lneg", 200, 672); a.out ("l", 275, 672); a.out ("rneg", 350, 672); a.out ("r", 426, 672);
        a.text (240, 742, "2500", 10);
    }
    const PanelLayout* customPanel() const override { return &panel; }
    void reset() override { e.reset(); e2.reset(); ed = {}; gap = gap2 = 0; }
    void process (int n) override
    {
        const bool multi = p (4) > 0.5f, multi2 = p (10) > 0.5f, trigP = isConnected (1);
        for (int i = 0; i < n; ++i)
        {
            if (trigP && ed.rising (in (1)[i]))
            {
                if (multi) gap = (int) (0.002 * sampleRate);
                if (multi2) gap2 = (int) (0.002 * sampleRate);
            }
            float g = (p (5) > 0.5f || in (0)[i] > 0.5f) ? 1.0f : 0.0f;
            float g2 = (p (11) > 0.5f || in (0)[i] > 0.5f) ? 1.0f : 0.0f;
            if (gap > 0) { --gap; g = 0.0f; }
            if (gap2 > 0) { --gap2; g2 = 0.0f; }
            const float v = e.process (g, p (0), p (1), p (2), p (3), 0.0f, sampleRate);
            const float w = e2.process (g2, p (6), p (7), p (8), p (9), 0.0f, sampleRate);
            out (0)[i] = v; out (1)[i] = w; out (2)[i] = -v; out (3)[i] = -w;
        }
    }
private:
    PanelLayout panel; Adsr e, e2; EdgeDetector ed; int gap = 0, gap2 = 0;
};

// ---------------------------------------------------------------- 1005 Modulator Amplifier (16 HP)
class ModAmp1005 : public Module
{
public:
    ModAmp1005() : Module ("s2500_modamp")
    {
        addInput ("ina", "In A"); addInput ("inb", "In B"); addInput ("cv", "CV In");
        addInput ("modin", "Mod In"); addInput ("gate", "Gate In"); addInput ("unmod", "Unmod In");
        addOutput ("cva", "Tune CV A"); addOutput ("cvb", "Ratio CV B"); addOutput ("out", "Out");
        addParam (ParamInfo::knob ("ampgain", "Amp", 0.0f, 1.0f, 1.0f));
        addParam (ParamInfo::knob ("unmodgain", "Unmod", 0.0f, 1.0f, 1.0f));
        addParam (ParamInfo::knob ("ratio", "Ratio", 0.0f, 4.0f, 1.0f));
        addParam (ParamInfo::knob ("tune", "Tune", -1.0f, 1.0f, 0.0f));
        addParam (ParamInfo::knob ("lvla", "In A", 0.0f, 1.0f, 1.0f));
        addParam (ParamInfo::knob ("lvlb", "In B", 0.0f, 1.0f, 1.0f));
        addParam (ParamInfo::choice ("mode", "Amp Mode", { "Exp", "Lin" }, 0));
        addParam (ParamInfo::choice ("unmodbtn", "Unmod", { "Off", "On" }, 1));
        addParam (ParamInfo::choice ("modbtn", "Mod", { "Off", "On" }, 0));
        Abs a (panel, 16, 2);
        panel.dials = 1;
        a.text (240, 34, "MODAMP", 9); a.text (240, 56, "MODULE 1005", 9);
        a.knob ("ampgain", 236, 138, 112, kSilver); a.text (236, 208, "AMPLIFIER GAIN", 7);
        a.knob ("unmodgain", 87, 222, 66, kSilver); a.text (87, 278, "UNMOD", 7); a.text (87, 293, "GAIN", 7);
        a.text (185, 246, "BAL", 7); a.text (185, 260, "MOD", 7); a.text (262, 253, "VCA", 7);
        a.text (340, 229, "EXP", 6); a.slide ("mode", 364, 412, 229); a.text (438, 229, "LIN", 6);
        a.text (388, 253, "AMPLIFIER", 6); a.text (388, 268, "CONTROL MODE", 6);
        a.text (100, 350, "UNMOD", 7); a.button ("unmodbtn", 164, 350, 64, false, 0xfff2f2f4);
        a.text (260, 350, "MOD", 7); a.button ("modbtn", 312, 350, 64, false, 0xfff2f2f4);
        a.knob ("lvlb", 426, 390, 66, kRed); a.text (426, 440, "IN B", 7);
        a.knob ("lvla", 426, 540, 66, kYellow); a.text (426, 590, "IN A", 7);
        a.knob ("ratio", 87, 462, 66, kSilver); a.knob ("tune", 239, 462, 66, kSilver);
        a.text (87, 512, "RATIO", 7); a.text (239, 512, "TUNE", 7);
        a.text (51, 562, "IN B", 7); a.in ("inb", 51, 598);
        a.text (276, 562, "CV IN", 7); a.in ("cv", 276, 598); a.text (351, 562, "MOD", 7); a.in ("modin", 351, 598);
        const char* jn[6] = { "IN A", "CV A", "CV B", "GATE", "UNMOD", "OUT" };
        const int jx[6] = { 51, 126, 201, 276, 351, 426 };
        for (int k = 0; k < 6; ++k) a.text (jx[k], 636, jn[k], 7);
        a.in ("ina", jx[0], 672); a.out ("cva", jx[1], 672); a.out ("cvb", jx[2], 672);
        a.in ("gate", jx[3], 672); a.in ("unmod", jx[4], 672); a.out ("out", jx[5], 672);
        a.text (240, 742, "2500", 10);
    }
    const PanelLayout* customPanel() const override { return &panel; }
    void reset() override { modOn = false; lastMod = lastUnmod = -1; edMod = edUnmod = {}; }
    void process (int n) override
    {
        const bool ex = p (6) < 0.5f, gateP = isConnected (4), cvP = isConnected (2);
        // MOD / UNMOD wirken wie Taster: die letzte Betaetigung gilt
        const int mb = (int) p (8), ub = (int) p (7);
        if (mb != lastMod)   { modOn = mb > 0; lastMod = mb; lastUnmod = ub; }
        if (ub != lastUnmod) { modOn = ub == 0; lastUnmod = ub; }
        for (int i = 0; i < n; ++i)
        {
            if (edMod.rising (in (3)[i]))   modOn = true;
            if (edUnmod.rising (in (5)[i])) modOn = false;
            const bool md = gateP ? in (4)[i] > 0.5f : modOn;
            const float a = in (0)[i] * p (4), b = in (1)[i] * p (5);
            // Stimmspannungen fuer zwei VCOs: Tune und Tune plus Ratio (nur im Mod-Betrieb)
            out (0)[i] = md ? p (3) : 0.0f;
            out (1)[i] = md ? p (3) + p (2) : 0.0f;
            float g = clampv (cvP ? in (2)[i] : 1.0f, 0.0f, 2.0f);
            if (ex) g *= g;
            out (2)[i] = (md ? a * b : a * p (1)) * g * p (0);
        }
    }
private:
    PanelLayout panel; EdgeDetector edMod, edUnmod; bool modOn = false; int lastMod = -1, lastUnmod = -1;
};

// ---------------------------------------------------------------- 1006 Filter / Amplifier (16 HP)
class FiltAmp1006 : public Module
{
public:
    FiltAmp1006() : Module ("s2500_filtamp")
    {
        addInput ("ina", "In A"); addInput ("inb", "In B"); addInput ("kybd", "Kybd");
        addInput ("cv1", "CV 1"); addInput ("cv2", "CV 2");
        addOutput ("out", "Out");
        addParam (ParamInfo::knob ("filter", "Filter", 20.0f, 20000.0f, 2000.0f, "Hz", 1000.0f));
        addParam (ParamInfo::knob ("res", "Res", 0.0f, 1.0f, 0.2f));
        addParam (ParamInfo::knob ("amp", "Amp", 0.0f, 1.0f, 0.0f));
        addParam (ParamInfo::knob ("kbd", "Kbd", 0.0f, 1.0f, 0.0f));
        addParam (ParamInfo::knob ("lvla", "In A", 0.0f, 1.0f, 1.0f));
        addParam (ParamInfo::knob ("lvlb", "In B", 0.0f, 1.0f, 0.0f));
        addParam (ParamInfo::knob ("c1f", "C1>VCF", -1.0f, 1.0f, 0.0f));
        addParam (ParamInfo::knob ("c2f", "C2>VCF", -1.0f, 1.0f, 0.0f));
        addParam (ParamInfo::knob ("c1a", "C1>VCA", 0.0f, 1.0f, 1.0f));
        addParam (ParamInfo::knob ("c2a", "C2>VCA", 0.0f, 1.0f, 0.0f));
        addParam (ParamInfo::choice ("mode", "VCA Response", { "Exp", "Lin" }, 0));
        Abs a (panel, 16, 2);
        panel.dials = 1;
        a.text (240, 34, "FILTAMP", 9); a.text (240, 56, "MODULE 1006", 9);
        a.knob ("filter", 87, 138, 104, kSilver); a.knob ("res", 237, 138, 74, kSilver); a.knob ("amp", 387, 138, 104, kSilver);
        a.text (87, 208, "FILTER", 7); a.text (237, 193, "FILTER", 7); a.text (237, 208, "RESONANCE", 7); a.text (387, 208, "AMPLIFIER GAIN", 7);
        a.knob ("kbd", 87, 297, 74, kGreen); a.text (87, 348, "KYBD", 7);
        a.text (190, 297, "VCF", 7); a.text (264, 297, "VCA", 7);
        a.text (338, 297, "EXP", 6); a.slide ("mode", 362, 412, 297); a.text (438, 297, "LIN", 6);
        a.text (388, 322, "AMPLIFIER", 6); a.text (388, 337, "CONTROL MODE", 6);
        a.knob ("lvlb", 87, 432, 74, kYellow); a.knob ("c2f", 237, 432, 74, kYellow); a.knob ("c2a", 387, 432, 74, kCyan);
        a.text (87, 482, "IN B", 7); a.text (237, 482, "CV 2", 7); a.text (387, 482, "CV 2", 7);
        a.knob ("lvla", 87, 567, 74, kRed); a.knob ("c1f", 237, 567, 74, kRed); a.knob ("c1a", 387, 567, 74, kGreen);
        a.text (87, 617, "IN A", 7); a.text (237, 617, "CV 1", 7); a.text (387, 617, "CV 1", 7);
        const char* ids[5] = { "ina", "inb", "kybd", "cv1", "cv2" };
        const char* jn[6] = { "IN A", "IN B", "KYBD", "CV 1", "CV 2", "OUT" };
        const int jx[6] = { 50, 125, 200, 275, 350, 425 };
        for (int k = 0; k < 6; ++k) a.text (jx[k], 640, jn[k], 7);
        for (int k = 0; k < 5; ++k) a.in (ids[k], jx[k], 672);
        a.out ("out", jx[5], 672);
        a.text (240, 742, "2500", 10);
    }
    const PanelLayout* customPanel() const override { return &panel; }
    void reset() override { lad.reset(); }
    void process (int n) override
    {
        const bool ex = p (10) < 0.5f, cv1P = isConnected (3);
        for (int i = 0; i < n; ++i)
        {
            const float x = in (0)[i] * p (4) + in (1)[i] * p (5);
            const float oct = in (2)[i] * p (3) + in (3)[i] * p (6) * 3.0f + in (4)[i] * p (7) * 3.0f;
            const float fc = clampv (p (0) * std::exp2 (oct), 20.0f, 0.45f * (float) sampleRate);
            const float y = lad.process (x, fc, p (1) * 1.1f, 1.0f, sampleRate);
            float g = p (2) + (cv1P ? in (3)[i] * p (8) : p (8)) + in (4)[i] * p (9);
            g = clampv (g, 0.0f, 2.0f);
            if (ex) g *= g;
            out (0)[i] = y * g;
        }
    }
private:
    PanelLayout panel; Ladder lad;
};

// ---------------------------------------------------------------- 1027 Sequencer (24 HP)
class Seq1027 : public Module
{
public:
    enum P { Rate, Width, Range, Ext, Run, Rows = 5 };
    Seq1027() : Module ("s2500_seq")
    {
        addInput ("step", "Step"); addInput ("reset", "Reset"); addInput ("on", "On");
        addInput ("off", "Off"); addInput ("ratecv", "Rate"); addInput ("widthcv", "Width");
        addOutput ("a", "A"); addOutput ("b", "B"); addOutput ("c", "C"); addOutput ("clk", "Clk");
        for (int s = 1; s <= 8; ++s) addOutput ("g" + juce::String (s), juce::String (s));
        addParam (ParamInfo::knob ("rate", "Rate", 0.0f, 1.0f, 0.5f));
        addParam (ParamInfo::knob ("width", "Width", 0.05f, 0.95f, 0.5f));
        addParam (ParamInfo::choice ("range", "Low / High", { "Low", "High" }, 0));
        addParam (ParamInfo::choice ("ext", "Int / Ext", { "Int", "Ext" }, 0));
        addParam (ParamInfo::choice ("run", "On / Off", { "Off", "On" }, 1));
        static const int pa[8] = { 0, 3, 7, 10, 12, 10, 7, 3 };
        for (int r = 0; r < 3; ++r)
            for (int s = 1; s <= 8; ++s)
                addParam (ParamInfo::knob (juce::String ("abc")[r] + juce::String (s), juce::String ("ABC")[r] + juce::String (s),
                                           -12.0f, 24.0f, r == 0 ? (float) pa[s - 1] : 0.0f, "st", 0.0f, 1.0f));
        addParam (ParamInfo::choice ("stepbtn", "Step", { "Off", "On" }, 0));
        addParam (ParamInfo::choice ("resetbtn", "Reset", { "Off", "On" }, 0));
        Abs a (panel, 32, 2);
        panel.dials = 1;
        a.text (480, 18, "CLOCKED SEQUENTIAL CONTROL", 9); a.text (480, 40, "MODULE 1027", 9);
        a.knob ("rate", 88, 140, 104, kSilver); a.text (88, 226, "RATE", 7);
        a.text (38, 248, "LOW", 6); a.slide ("range", 64, 112, 248); a.text (140, 248, "HIGH", 6);
        a.knob ("width", 88, 383, 104, kSilver); a.text (88, 468, "% PULSE WIDTH", 7);
        a.text (40, 492, "INT", 6); a.slide ("ext", 64, 112, 492); a.text (138, 492, "EXT", 6);
        a.button ("run", 88, 560, 72, false, 0xfff2f2f4); a.text (88, 608, "ON / OFF", 7);
        a.vline (168, 55, 618); a.hline (10, 168, 618);
        const int ry[8] = { 98, 166, 233, 301, 368, 436, 504, 572 };
        const uint32_t cols[3] = { kTan, kGreen, kYellow };
        const char* rows = "abc";
        for (int s = 0; s < 8; ++s)
        {
            a.hline (185, 860, ry[s]);
            for (int r = 0; r < 3; ++r)
                a.knob (juce::String::charToString (rows[r]) + juce::String (s + 1), (s % 2 == 0 ? 370 : 256) + r * 226, ry[s], 66, cols[r]);
            a.text (872, ry[s] - 8, juce::String (s + 1), 7);
            a.out ("g" + juce::String (s + 1), 915, ry[s]);
        }
        a.text (915, 46, "POSITION", 6); a.text (915, 60, "GATES", 6);
        a.button ("stepbtn", 52, 672, 40, true); a.button ("resetbtn", 126, 672, 40, true);
        const char* jn[12] = { "STEP", "RESET", "STEP", "RESET", "ON", "OFF", "RATE", "WIDTH", "CH A", "CH B", "CH C", "CLK OUT" };
        const int jx[12] = { 52, 126, 201, 276, 351, 426, 501, 576, 651, 727, 802, 877 };
        for (int k = 0; k < 12; ++k) a.text (jx[k], 636, jn[k], 7);
        const char* ins[6] = { "step", "reset", "on", "off", "ratecv", "widthcv" };
        for (int k = 0; k < 6; ++k) a.in (ins[k], jx[k + 2], 672);
        a.out ("a", jx[8], 672); a.out ("b", jx[9], 672); a.out ("c", jx[10], 672); a.out ("clk", jx[11], 672);
        a.text (480, 742, "2500", 10);
    }
    const PanelLayout* customPanel() const override { return &panel; }
    void reset() override { pos = 7; acc = 1.0; edStep = edReset = edOn = edOff = {}; running = true; }
    void process (int n) override
    {
        const bool extWidth = p (Ext) > 0.5f;        // Ext: Pulsbreite nur ueber die Buchse
        const double hz = p (Range) > 0.5f ? 2.0 * std::pow (100.0, (double) p (Rate)) : 0.1 * std::pow (40.0, (double) p (Rate));
        for (int i = 0; i < n; ++i)
        {
            if (edOn.rising (in (2)[i])) running = true;
            if (edOff.rising (in (3)[i])) running = false;
            const bool run = running && p (Run) > 0.5f;
            bool fire = edStep.rising (in (0)[i]);
            if (edStepBtn.rising (p (Rows + 24))) fire = true;
            if (edResetBtn.rising (p (Rows + 25))) { pos = 0; acc = 0.0; phase = 0.0; }
            if (edReset.rising (in (1)[i])) { pos = 0; acc = 0.0; phase = 0.0; }
            if (run)
            {
                acc += hz * std::exp2 ((double) in (4)[i]) / sampleRate;
                if (acc >= 1.0) { acc -= 1.0; fire = true; }
            }
            if (fire) { pos = (pos + 1) % 8; phase = 0.0; }
            const double period = 1.0 / std::max (1e-3, hz * std::exp2 ((double) in (4)[i]));
            phase += 1.0 / sampleRate;
            const float w = clampv (extWidth ? (isConnected (5) ? in (5)[i] : 0.5f) : p (Width), 0.05f, 0.95f);
            const bool gateOn = run && phase < period * w;
            out (0)[i] = p (Rows + pos) / 12.0f;
            out (1)[i] = p (Rows + 8 + pos) / 12.0f;
            out (2)[i] = p (Rows + 16 + pos) / 12.0f;
            out (3)[i] = gateOn ? 1.0f : 0.0f;
            for (int s = 0; s < 8; ++s) out (4 + s)[i] = (gateOn && s == pos) ? 1.0f : 0.0f;
        }
    }
private:
    PanelLayout panel; EdgeDetector edStep, edReset, edOn, edOff, edStepBtn, edResetBtn;
    int pos = 7; double acc = 1.0, phase = 1.0; bool running = true;
};
} // namespace

void registerSystem2500Modules (std::vector<ModuleType>& list)
{
    auto add = [&list] (const char* id, const char* name, auto factory)
    {
        list.push_back ({ id, name, "System 2500", [factory]() { return std::unique_ptr<Module> (factory()); } });
    };
    add ("s2500_vco",     "1004 Dual-Mode VCO",        [] { return new Vco1004(); });
    add ("s2500_env",     "1003 Envelope Generator",   [] { return new Env1003(); });
    add ("s2500_modamp",  "1005 Modulator Amplifier",  [] { return new ModAmp1005(); });
    add ("s2500_filtamp", "1006 Filter / Amplifier",   [] { return new FiltAmp1006(); });
    add ("s2500_seq",     "1027 Sequencer",            [] { return new Seq1027(); });
}
} // namespace mod
