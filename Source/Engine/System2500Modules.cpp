/*
    "System 2500": Module mit den Bedienelementen und Breiten der Vorbilder (1004, 1003, 1005, 1006, 1027).
    Eigene Implementierung.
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

constexpr uint32_t kAcc = 0xff7fb8e8;
inline void plateRow (Pn& pn, float c0, float c1, int cy) { pn.plateCols (c0, c1, cy - 27, 38); }

// ---------------------------------------------------------------- 1004 VCO (16 HP)
class Vco1004 : public Module
{
public:
    enum P { Coarse, Fine, Mode, Enable, Sine, Tri, Saw, Square, Pulse, Pw, Fm1, Fm2, Pwm };
    Vco1004() : Module ("s2500_vco")
    {
        addInput ("kybd", "Kybd In"); addInput ("fm1", "FM 1 In"); addInput ("fm2", "FM 2 In"); addInput ("pwm", "PWM In");
        addOutput ("out1", "Out 1"); addOutput ("out2", "Out 2");
        addParam (ParamInfo::knob ("coarse", "Coarse", -5.0f, 5.0f, 0.0f, "oct"));
        addParam (ParamInfo::knob ("fine", "Fine", -1.0f, 1.0f, 0.0f, "oct"));
        addParam (ParamInfo::choice ("mode", "Range", { "Audio", "LFO" }, 0));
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
        Pn pn (panel, 16, "1004 VCO", kAcc);
        pn.theme (2);
        pn.sec (30, 322, "OSCILLATOR");
        pn.knob ("coarse", 0, 44); pn.knob ("fine", 1, 44); pn.knob ("pw", 2, 44); pn.knob ("fm1", 3, 44); pn.knob ("fm2", 4, 44);
        pn.knob ("pwm", 0, 92);
        pn.comboCols ("mode", 1, 2, 104); pn.comboCols ("enable", 3, 2, 104);
        pn.comboCols ("sine", 0, 1.667f, 140); pn.comboCols ("tri", 1.667f, 1.667f, 140); pn.comboCols ("saw", 3.333f, 1.667f, 140);
        pn.comboCols ("sq", 0, 1.667f, 168); pn.comboCols ("pulse", 1.667f, 1.667f, 168);
        for (int k = 0; k < 4; ++k) pn.in (k == 0 ? "kybd" : k == 1 ? "fm1" : k == 2 ? "fm2" : "pwm", (float) k, jy (196, 0));
        plateRow (pn, 0, 2, jy (196, 1)); pn.out ("out1", 0, jy (196, 1)); pn.out ("out2", 1, jy (196, 1));
    }
    const PanelLayout* customPanel() const override { return &panel; }
    void reset() override { v.reset(); }
    void process (int n) override
    {
        const float base = p (Coarse) + p (Fine) + (p (Mode) > 0.5f ? -7.0f : 0.0f);
        auto sg = [this] (int k) { const int m = (int) p (k); return m == 0 ? 0.0f : (m == 1 ? 1.0f : -1.0f); };
        const float ws[5] = { sg (Sine), sg (Tri), sg (Saw), sg (Square), sg (Pulse) };
        const bool en = p (Enable) > 0.5f;
        for (int i = 0; i < n; ++i)
        {
            float s, t, w, q;
            const float cv = in (0)[i] + in (1)[i] * p (Fm1) * 2.0f + in (2)[i] * p (Fm2) * 2.0f;
            v.tick (octToHz (base + cv), sampleRate, p (Pw) + in (3)[i] * p (Pwm) * 0.4f, false, s, t, w, q);
            const float sqr = v.ph < 0.5 ? 1.0f : -1.0f;
            float o = ws[0] * s + ws[1] * t + ws[2] * w + ws[3] * sqr + ws[4] * q;
            o = en ? o * 0.5f : 0.0f;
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
        addParam (ParamInfo::knob ("a", "Attack", 0.001f, 10.0f, 0.01f, "s", 0.5f));
        addParam (ParamInfo::knob ("id", "Init Dec", 0.005f, 10.0f, 0.3f, "s", 0.8f));
        addParam (ParamInfo::knob ("s", "Sustain", 0.0f, 1.0f, 0.6f));
        addParam (ParamInfo::knob ("fd", "Final", 0.005f, 10.0f, 0.3f, "s", 0.8f));
        addParam (ParamInfo::choice ("mode", "Trigger Mode", { "Single", "Multiple" }, 1));
        addParam (ParamInfo::toggle ("manual", "Manual Gate"));
        Pn pn (panel, 16, "1003 ENVELOPE", kAcc);
        pn.theme (2);
        pn.sec (30, 322, "ENVELOPE");
        pn.knob ("a", 0, 44); pn.knob ("id", 1, 44); pn.knob ("s", 2, 44); pn.knob ("fd", 3, 44);
        pn.comboCols ("mode", 0, 2.5f, 100); pn.comboCols ("manual", 2.5f, 2.5f, 100);
        pn.in ("gate", 0, jy (134, 0)); pn.in ("trig", 1, jy (134, 0));
        plateRow (pn, 0, 2, jy (134, 1)); pn.out ("l", 0, jy (134, 1)); pn.out ("r", 1, jy (134, 1));
    }
    const PanelLayout* customPanel() const override { return &panel; }
    void reset() override { e.reset(); ed = {}; gap = 0; }
    void process (int n) override
    {
        const bool multi = p (4) > 0.5f, trigP = isConnected (1);
        for (int i = 0; i < n; ++i)
        {
            if (multi && trigP && ed.rising (in (1)[i])) gap = (int) (0.002 * sampleRate);
            float g = (p (5) > 0.5f || in (0)[i] > 0.5f) ? 1.0f : 0.0f;
            if (gap > 0) { --gap; g = 0.0f; }
            const float v = e.process (g, p (0), p (1), p (2), p (3), 0.0f, sampleRate);
            out (0)[i] = v; out (1)[i] = v;
        }
    }
private:
    PanelLayout panel; Adsr e; EdgeDetector ed; int gap = 0;
};

// ---------------------------------------------------------------- 1005 Modulator Amplifier (16 HP)
class ModAmp1005 : public Module
{
public:
    ModAmp1005() : Module ("s2500_modamp")
    {
        addInput ("ina", "In A"); addInput ("inb", "In B"); addInput ("cv", "CV In");
        addInput ("modin", "Mod In"); addInput ("gate", "Gate In"); addInput ("unmod", "Unmod In");
        addOutput ("cva", "CV A Out"); addOutput ("cvb", "CV B Out"); addOutput ("out", "Out");
        addParam (ParamInfo::knob ("ampgain", "Amp", 0.0f, 1.0f, 1.0f));
        addParam (ParamInfo::knob ("unmodgain", "Unmod", 0.0f, 1.0f, 0.0f));
        addParam (ParamInfo::knob ("ratio", "Ratio", 0.0f, 4.0f, 1.0f));
        addParam (ParamInfo::knob ("tune", "Tune", -1.0f, 1.0f, 0.0f));
        addParam (ParamInfo::knob ("lvla", "In A", 0.0f, 1.0f, 1.0f));
        addParam (ParamInfo::knob ("lvlb", "In B", 0.0f, 1.0f, 0.0f));
        addParam (ParamInfo::choice ("mode", "Amp Mode", { "Linear", "Exponential" }, 1));
        addParam (ParamInfo::choice ("unmodbtn", "Unmod", { "Off", "On" }, 1));
        addParam (ParamInfo::choice ("modbtn", "Mod", { "Off", "On" }, 0));
        Pn pn (panel, 16, "1005 MODULATOR AMP", kAcc);
        pn.theme (2);
        pn.sec (30, 322, "MOD / AMP");
        pn.knob ("ampgain", 0, 44); pn.knob ("unmodgain", 1, 44); pn.knob ("ratio", 2, 44); pn.knob ("tune", 3, 44);
        pn.knob ("lvla", 0, 92); pn.knob ("lvlb", 1, 92);
        pn.comboCols ("mode", 2, 3, 104);
        pn.comboCols ("unmodbtn", 0, 2.5f, 142); pn.comboCols ("modbtn", 2.5f, 2.5f, 142);
        pn.in ("ina", 0, jy (166, 0)); pn.in ("inb", 1, jy (166, 0)); pn.in ("cv", 2, jy (166, 0));
        pn.in ("modin", 3, jy (166, 0)); pn.in ("gate", 4, jy (166, 0));
        pn.in ("unmod", 0, jy (166, 1));
        plateRow (pn, 1, 4, jy (166, 1)); pn.out ("cva", 1, jy (166, 1)); pn.out ("cvb", 2, jy (166, 1)); pn.out ("out", 3, jy (166, 1));
    }
    const PanelLayout* customPanel() const override { return &panel; }
    void process (int n) override
    {
        const bool ex = p (6) > 0.5f, un = p (7) > 0.5f, md = p (8) > 0.5f, gateP = isConnected (4), cvP = isConnected (2);
        for (int i = 0; i < n; ++i)
        {
            const float a = in (0)[i] * p (4), b = in (1)[i] * p (5);
            out (0)[i] = a; out (1)[i] = b;
            float x = a + b;
            if (md) x *= 1.0f + p (2) * in (3)[i];
            float g = cvP ? in (2)[i] + p (3) : 1.0f + p (3);
            g = clampv (g, 0.0f, 2.0f);
            if (ex) g *= g;
            if (gateP && in (4)[i] < 0.5f) g = 0.0f;
            float o = x * g * p (0);
            if (un) o += in (5)[i] * p (1);
            out (2)[i] = o;
        }
    }
private:
    PanelLayout panel;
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
        addParam (ParamInfo::choice ("mode", "VCA Response", { "Linear", "Exponential" }, 1));
        Pn pn (panel, 16, "1006 FILTER / AMP", kAcc);
        pn.theme (2);
        pn.sec (30, 322, "FILTER / AMP");
        pn.knob ("filter", 0, 44); pn.knob ("res", 1, 44); pn.knob ("amp", 2, 44); pn.knob ("kbd", 3, 44); pn.knob ("lvla", 4, 44);
        pn.knob ("lvlb", 0, 92); pn.knob ("c1f", 1, 92); pn.knob ("c2f", 2, 92); pn.knob ("c1a", 3, 92); pn.knob ("c2a", 4, 92);
        pn.comboCols ("mode", 0, 3, 142);
        pn.in ("ina", 0, jy (166, 0)); pn.in ("inb", 1, jy (166, 0)); pn.in ("kybd", 2, jy (166, 0));
        pn.in ("cv1", 3, jy (166, 0)); pn.in ("cv2", 4, jy (166, 0));
        plateRow (pn, 0, 2, jy (166, 1)); pn.out ("out", 0.5f, jy (166, 1));
    }
    const PanelLayout* customPanel() const override { return &panel; }
    void reset() override { lad.reset(); }
    void process (int n) override
    {
        const bool ex = p (10) > 0.5f, cv1P = isConnected (3);
        for (int i = 0; i < n; ++i)
        {
            const float x = in (0)[i] * p (4) + in (1)[i] * p (5);
            const float oct = in (2)[i] * p (3) + in (3)[i] * p (6) * 3.0f + in (4)[i] * p (7) * 3.0f;
            const float fc = clampv (p (0) * std::exp2 (oct), 20.0f, 0.45f * (float) sampleRate);
            const float y = lad.process (x, fc, p (1), 1.0f, sampleRate);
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
        Pn pn (panel, 32, "1027 SEQUENCER", kAcc, 36, 13);
        pn.theme (2);
        pn.sec (30, 326, "CLOCKED SEQUENTIAL CONTROL");
        pn.knob ("rate", 0, 44); pn.knob ("width", 1, 44);
        pn.comboCols ("range", 0, 3, 100); pn.comboCols ("ext", 0, 3, 128); pn.comboCols ("run", 0, 3, 156);
        const char* rows = "abc";
        for (int s = 1; s <= 8; ++s)
            for (int r = 0; r < 3; ++r)
                pn.knob ((juce::String::charToString (rows[r]) + juce::String (s)).toRawUTF8(), (float) (3 + r), 44 + (s - 1) * 35);
        plateRow (pn, 7, 9, jy (44, 0));
        pn.plateCols (7, 9, jy (44, 0) - 27, 134);
        for (int s = 1; s <= 8; ++s)
            pn.out (("g" + juce::String (s)).toRawUTF8(), (float) (7 + (s - 1) / 4), jy (44, (s - 1) % 4));
        const char* ins[6] = { "step", "reset", "on", "off", "ratecv", "widthcv" };
        for (int i = 0; i < 6; ++i) pn.in (ins[i], (float) (9 + i % 2), jy (44, i / 2));
        pn.plateCols (11, 13, jy (44, 0) - 27, 70);
        pn.out ("a", 11, jy (44, 0)); pn.out ("b", 12, jy (44, 0));
        pn.out ("c", 11, jy (44, 1)); pn.out ("clk", 12, jy (44, 1));
    }
    const PanelLayout* customPanel() const override { return &panel; }
    void reset() override { pos = 7; acc = 1.0; edStep = edReset = edOn = edOff = {}; running = true; }
    void process (int n) override
    {
        const bool extClk = p (Ext) > 0.5f;
        const double hz = p (Range) > 0.5f ? 2.0 * std::pow (100.0, (double) p (Rate)) : 0.1 * std::pow (40.0, (double) p (Rate));
        for (int i = 0; i < n; ++i)
        {
            if (edOn.rising (in (2)[i])) running = true;
            if (edOff.rising (in (3)[i])) running = false;
            const bool run = running && p (Run) > 0.5f;
            bool fire = edStep.rising (in (0)[i]);
            if (edReset.rising (in (1)[i])) { pos = 7; acc = 1.0; }
            if (run && ! extClk)
            {
                acc += hz * std::exp2 ((double) in (4)[i]) / sampleRate;
                if (acc >= 1.0) { acc -= 1.0; fire = true; }
            }
            if (fire) { pos = (pos + 1) % 8; phase = 0.0; }
            const double period = ! extClk ? 1.0 / std::max (1e-3, hz * std::exp2 ((double) in (4)[i])) : 0.1;
            phase += 1.0 / sampleRate;
            const float w = clampv (p (Width) + in (5)[i] * 0.4f, 0.05f, 0.95f);
            const bool gateOn = run && phase < period * w;
            out (0)[i] = p (Rows + pos) / 12.0f;
            out (1)[i] = p (Rows + 8 + pos) / 12.0f;
            out (2)[i] = p (Rows + 16 + pos) / 12.0f;
            out (3)[i] = gateOn ? 1.0f : 0.0f;
            for (int s = 0; s < 8; ++s) out (4 + s)[i] = (gateOn && s == pos) ? 1.0f : 0.0f;
        }
    }
private:
    PanelLayout panel; EdgeDetector edStep, edReset, edOn, edOff;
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
