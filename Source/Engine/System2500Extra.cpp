/*
    "System 2500", zweiter Teil: 1033, 1036, 1047, 1050.
    Anordnung nach den Vorbildern, Grafik und DSP sind eigene Implementierungen.
*/
#include "ModuleFactory.h"
#include "Dsp.h"
#include "DspBlocks.h"
#include "PanelHelpers.h"

namespace mod
{
namespace
{
using namespace blocks;
using namespace panels;

constexpr uint32_t kSilver = 0xffd9d9dd, kRed = 0xffd8252c, kGreen = 0xff25a447, kYellow = 0xfff2b01e,
                   kCyan = 0xff1fb5cf, kTan = 0xffc2a495, kOrange = 0xfff29a12, kWhite = 0xfff2f2f4;

inline ParamInfo offOn (const juce::String& id, const juce::String& name, int def = 0)
{
    return ParamInfo::choice (id, name, { "Off", "On" }, def);
}

struct Panel25 : public Module
{
    using Module::Module;
    const PanelLayout* customPanel() const override { return &panel; }
    PanelLayout panel;
};

// ---------------------------------------------------------------- 1033 Dual Envelope mit Gate-Delay (16 HP)
class Env1033 : public Panel25
{
public:
    Env1033() : Panel25 ("s2500_envdly")
    {
        addInput ("gate", "Gate"); addInput ("trig", "Trig");
        addOutput ("lneg", "Out L -"); addOutput ("l", "Out L +"); addOutput ("rneg", "Out R -"); addOutput ("r", "Out R +");
        for (const char* s : { "", "2" })
        {
            const juce::String x (s);
            addParam (ParamInfo::knob ("dly" + x, "Gate Delay", 0.0f, 3.0f, 0.0f, "s", 0.5f));
            addParam (ParamInfo::knob ("a" + x, "Attack", 0.001f, 10.0f, 0.01f, "s", 0.5f));
            addParam (ParamInfo::knob ("id" + x, "Init Dec", 0.005f, 10.0f, 0.3f, "s", 0.8f));
            addParam (ParamInfo::knob ("s" + x, "Sustain", 0.0f, 1.0f, 0.6f));
            addParam (ParamInfo::knob ("fd" + x, "Final", 0.005f, 10.0f, 0.3f, "s", 0.8f));
            addParam (ParamInfo::choice ("mode" + x, "Trigger Mode", { "Single", "Multiple" }, 1));
            addParam (offOn ("manual" + x, "Manual Gate"));
        }
        Abs a (panel, 16, 2);
        panel.dials = 1;
        a.text (240, 24, "DUAL ENVELOPE GENERATOR", 9); a.text (240, 46, "MODULE 1033", 9);
        const char* ids[5] = { "dly", "a", "id", "s", "fd" };
        const char* names[5] = { "GATE DELAY", "ATTACK TIME", "INITIAL DECAY", "SUSTAIN LEVEL", "FINAL DECAY" };
        const int ky[5] = { 84, 193, 299, 406, 511 };
        for (int k = 0; k < 5; ++k)
        {
            a.knob (ids[k], 116, ky[k], 68, kSilver); a.knob (juce::String (ids[k]) + "2", 361, ky[k], 68, kSilver);
            a.text (40, ky[k], "L", 8); a.text (436, ky[k], "R", 8);
            a.text (238, ky[k] + 34, names[k], 7);
        }
        a.button ("manual", 52, 594, 38, false); a.button ("manual2", 426, 594, 38, false);
        a.text (163, 560, "SINGLE", 6); a.lever ("mode", 163, 574, 616); a.text (163, 630, "MULTI", 6);
        a.text (313, 560, "SINGLE", 6); a.lever ("mode2", 313, 574, 616); a.text (313, 630, "MULTI", 6);
        a.text (238, 586, "TRIGGER", 6); a.text (238, 602, "MODES", 6);
        a.text (51, 640, "GATE", 7); a.text (126, 640, "TRIG", 7); a.text (238, 640, "- OUT L +", 7); a.text (388, 640, "- OUT R +", 7);
        a.in ("gate", 51, 672); a.in ("trig", 126, 672);
        a.out ("lneg", 200, 672); a.out ("l", 276, 672); a.out ("rneg", 351, 672); a.out ("r", 426, 672);
        a.text (240, 742, "2500", 10);
    }
    void reset() override { for (auto& x : e) x.reset(); ed = {}; gap[0] = gap[1] = 0; }
    void process (int n) override
    {
        const bool trigP = isConnected (1);
        for (int i = 0; i < n; ++i)
        {
            const bool t = trigP && ed.rising (in (1)[i]);
            for (int k = 0; k < 2; ++k)
            {
                const int b = k * 7;
                if (t && p (b + 5) > 0.5f) gap[k] = (int) (0.002 * sampleRate);
                float g = (p (b + 6) > 0.5f || in (0)[i] > 0.5f) ? 1.0f : 0.0f;
                if (gap[k] > 0) { --gap[k]; g = 0.0f; }
                const float v = e[k].process (g, p (b + 1), p (b + 2), p (b + 3), p (b + 4), p (b), sampleRate);
                out (k * 2)[i] = -v; out (k * 2 + 1)[i] = v;
            }
        }
    }
private:
    Adsr e[2]; EdgeDetector ed; int gap[2] = { 0, 0 };
};

// ---------------------------------------------------------------- 1036 Dual Sample & Hold / Random (16 HP)
class SampleHold1036 : public Panel25
{
public:
    enum { PRate, PMult, PSample, PClock, PTrig, PInt, PExt, PMod, PerSide, PCross = PerSide * 2 };

    SampleHold1036() : Panel25 ("s2500_sh")
    {
        for (const char* s : { "a", "b" })
        {
            const juce::String x (s);
            addInput ("ext" + x, "Ext In " + x); addInput ("smp" + x, "Sample " + x); addInput ("fm" + x, "FM In " + x);
        }
        addOutput ("outa", "Out A"); addOutput ("outb", "Out B");
        for (const char* s : { "a", "b" })
        {
            const juce::String x (s);
            addParam (ParamInfo::knob ("rate" + x, "Clock Freq", 0.5f, 100.0f, 4.0f, "Hz", 10.0f));
            addParam (ParamInfo::choice ("mult" + x, "Clock Range", { "x1/10", "x1", "x10" }, 1));
            addParam (offOn ("sample" + x, "Sample"));
            addParam (ParamInfo::choice ("clock" + x, "Clock", { "On", "Off" }, 0));
            addParam (ParamInfo::choice ("trig" + x, "Trig/Gate", { "Trig", "Gate" }, 0));
            addParam (ParamInfo::knob ("int" + x, "Int Random", 0.0f, 10.0f, 10.0f));
            addParam (ParamInfo::knob ("extl" + x, "Ext Sig", 0.0f, 10.0f, 0.0f));
            addParam (ParamInfo::knob ("mod" + x, "Clock Mod", 0.0f, 10.0f, 0.0f));
        }
        addParam (ParamInfo::choice ("cross", "Clock A to B", { "On", "Off" }, 1));

        Abs a (panel, 16, 2);

        panel.dials = 1;
        a.text (240, 16, "SAMPLE & HOLD /", 9); a.text (240, 36, "RANDOM VOLTAGE", 9); a.text (240, 56, "MODULE 1036", 9);
        for (int k = 0; k < 2; ++k)
        {
            const int x0 = k * 240;
            const juce::String s (k == 0 ? "a" : "b");
            a.knob ("rate" + s, 119 + x0, 93, 72, kSilver);
            a.text (119 + x0, 142, "CLOCK FREQ (HZ)", 6);
            a.text (56 + x0, 168, "x1/10", 6); a.slide ("mult" + s, 92 + x0, 146 + x0, 168); a.text (180 + x0, 168, "x10", 6);
            a.button ("sample" + s, k == 0 ? 81 : 396, 229, 40, true);
            a.text (k == 0 ? 81 : 396, 195, "SAMPLE", 6);
            a.slide ("trig" + s, 40 + x0, 84 + x0, 358); a.text (62 + x0, 336, "TRIG / GATE", 6);
            a.knob ("int" + s, 176 + x0, 388, 68, kSilver); a.text (176 + x0, 440, "INT RANDOM", 6);
            a.knob ("extl" + s, 62 + x0, 461, 68, kYellow); a.text (62 + x0, 512, "EXT SIG", 6);
            a.knob ("mod" + s, 176 + x0, 536, 68, kGreen); a.text (176 + x0, 590, "CLOCK MOD", 6);
            a.text (43 + x0, 562, "EXT IN", 6); a.in ("ext" + s, 43 + x0, 596);
            a.text (43 + x0, 640, "SAMPLE", 6); a.in ("smp" + s, 43 + x0, 672);
            a.text (119 + x0, 640, "FM IN", 6); a.in ("fm" + s, 119 + x0, 672);
            a.text (194 + x0, 640, "OUT", 6); a.out ("out" + s, 194 + x0, 672);
        }
        a.text (161, 195, "A ON", 6); a.lever ("clocka", 161, 208, 250);
        a.text (239, 195, "A>B", 6); a.lever ("cross", 239, 208, 250);
        a.text (317, 195, "B ON", 6); a.lever ("clockb", 317, 208, 250);
        a.vline (240, 270, 715);
        a.text (240, 742, "2500", 10);
    }
    void reset() override { for (int k = 0; k < 2; ++k) { ph[k] = 0.0; hold[k] = 0.0f; open[k] = 0; smp[k] = {}; btn[k] = {}; } }
    void process (int n) override
    {
        static const float mults[3] = { 0.1f, 1.0f, 10.0f };
        const bool cross = p (PCross) < 0.5f;
        for (int i = 0; i < n; ++i)
        {
            bool clkA = false;
            for (int k = 0; k < 2; ++k)
            {
                const int b = k * PerSide, ib = k * 3;
                const double hz = p (b + PRate) * mults[(int) p (b + PMult)] * std::exp2 (in (ib + 2)[i] * p (b + PMod) / 10.0f);
                ph[k] += clampv (hz, 0.001, 2000.0) / sampleRate;
                bool tick = false;
                if (ph[k] >= 1.0) { ph[k] -= std::floor (ph[k]); tick = true; }
                tick = tick && p (b + PClock) < 0.5f;
                if (k == 0) clkA = tick;
                else if (cross) tick = tick || clkA;

                const bool edge = smp[k].rising (in (ib + 1)[i]);
                const bool press = btn[k].rising (p (b + PSample));
                const bool gate = p (b + PTrig) > 0.5f && (in (ib + 1)[i] > 0.5f || p (b + PSample) > 0.5f);
                const float src = in (ib)[i] * p (b + PExt) / 10.0f + rng.white() * p (b + PInt) / 10.0f;
                // Trig: der Abtaster oeffnet fuer rund 10 ms, Gate: solange der Impuls anliegt
                if (p (b + PTrig) < 0.5f && (edge || press)) open[k] = (int) (0.01 * sampleRate);
                if (tick || gate || open[k] > 0) hold[k] = src;
                if (open[k] > 0) --open[k];
                out (k)[i] = hold[k];
            }
        }
    }
private:
    double ph[2] = { 0.0, 0.0 }; float hold[2] = { 0.0f, 0.0f }; int open[2] = { 0, 0 }; EdgeDetector smp[2], btn[2]; Rng rng;
};

// ---------------------------------------------------------------- 1047 Multimode Filter / Resonator (16 HP)
class Resonator1047 : public Panel25
{
public:
    Resonator1047() : Panel25 ("s2500_resonator")
    {
        addInput ("in", "Input"); addInput ("fcv1", "F CV 1"); addInput ("fcv2", "F CV 2"); addInput ("qcv", "Q CV");
        addOutput ("lp", "LP"); addOutput ("hp", "HP"); addOutput ("bp", "BP"); addOutput ("notch", "Notch");
        addParam (ParamInfo::knob ("coarse", "Coarse", 31.0f, 8000.0f, 500.0f, "Hz", 500.0f));
        addParam (ParamInfo::knob ("fine", "Fine", -1.0f, 1.0f, 0.0f, "oct"));
        addParam (ParamInfo::knob ("q", "Resonance", 0.5f, 256.0f, 2.0f, "Q", 16.0f));
        addParam (ParamInfo::choice ("lim", "Resonance Mode", { "Norm", "Lim" }, 1));
        addParam (ParamInfo::knob ("notchf", "Notch Freq", -2.0f, 2.0f, 0.0f, "oct"));
        addParam (ParamInfo::knob ("f1", "F CV 1", 0.0f, 1.0f, 1.0f));
        addParam (ParamInfo::knob ("f2", "F CV 2", 0.0f, 1.0f, 0.5f));
        addParam (ParamInfo::knob ("lvl", "Input", 0.0f, 1.0f, 0.8f));
        addParam (ParamInfo::knob ("qmod", "Q CV", 0.0f, 1.0f, 0.0f));

        Abs a (panel, 16, 2);

        panel.dials = 1;
        a.text (240, 20, "MULTIMODE FILTER / RESONATOR", 8); a.text (240, 42, "MODULE 1047", 9);
        a.knob ("coarse", 239, 139, 104, kSilver); a.text (239, 210, "COARSE", 7); a.text (239, 238, "FREQUENCY", 7);
        a.knob ("fine", 88, 238, 68, kSilver); a.text (88, 292, "FINE", 7);
        a.knob ("q", 389, 238, 68, kSilver); a.text (389, 292, "RESONANCE (Q)", 6);
        a.text (168, 281, "NORM", 6); a.slide ("lim", 214, 264, 281); a.text (306, 281, "LIM", 6); a.text (239, 305, "RESONANCE", 6);
        a.knob ("f1", 88, 386, 68, kGreen); a.text (88, 440, "F CV 1", 7);
        a.knob ("f2", 239, 386, 68, kCyan); a.text (239, 440, "F CV 2", 7);
        a.knob ("notchf", 389, 386, 68, kSilver); a.text (389, 455, "NOTCH FREQ", 6);
        a.knob ("lvl", 88, 538, 68, kRed); a.text (88, 592, "INPUT", 7);
        a.knob ("qmod", 239, 538, 68, kYellow); a.text (239, 592, "Q CV", 7);
        a.text (351, 566, "NOTCH", 6); a.out ("notch", 351, 598); a.text (426, 566, "BP", 6); a.out ("bp", 426, 598);
        const char* jn[6] = { "INPUT", "F CV 1", "F CV 2", "Q CV", "LP", "HP" };
        const int jx[6] = { 51, 126, 201, 276, 351, 426 };
        for (int k = 0; k < 6; ++k) a.text (jx[k], 640, jn[k], 7);
        a.in ("in", jx[0], 673); a.in ("fcv1", jx[1], 673); a.in ("fcv2", jx[2], 673); a.in ("qcv", jx[3], 673);
        a.out ("lp", jx[4], 673); a.out ("hp", jx[5], 673);
        a.text (240, 742, "2500", 10);
    }
    void reset() override { f.reset(); }
    void process (int n) override
    {
        const bool lim = p (3) > 0.5f;
        // Mitte: Kerbe bei fc; Linksanschlag nur Hochpass, Rechtsanschlag nur Tiefpass
        const float x = clampv (p (4) * 0.5f, -1.0f, 1.0f);
        const float lpG = x < 0.0f ? (1.0f + x) * (1.0f + x) : 1.0f, hpG = x > 0.0f ? (1.0f - x) * (1.0f - x) : 1.0f;
        for (int i = 0; i < n; ++i)
        {
            const float fc = p (0) * std::exp2 (p (1) + in (1)[i] * p (5) + in (2)[i] * p (6));
            const float q = clampv (p (2) * std::exp2 (in (3)[i] * p (8) * 4.0f), 0.5f, 256.0f);
            float lp, bp, hp;
            f.process (in (0)[i] * p (7), fc, q, sampleRate, lp, bp, hp);
            auto shape = [lim] (float v) { return lim ? std::tanh (v) : clampv (v, -4.0f, 4.0f); };
            out (0)[i] = shape (lp);
            out (1)[i] = shape (hp);
            out (2)[i] = shape (bp / std::sqrt (std::max (1.0f, q * 0.25f)));
            out (3)[i] = shape (hp * hpG + lp * lpG);
        }
    }
private:
    Svf f;
};

// ---------------------------------------------------------------- 1050 Mix-Sequencer (24 HP)
class MixSeq1050 : public Panel25
{
public:
    enum { PLvl, PBtn = PLvl + 8, PLevA = PBtn + 8, PLevB, PExtEn, PGen, PRate, PMode, PCount };

    MixSeq1050() : Panel25 ("s2500_mixseq")
    {
        addInput ("adv", "Ext Adv");
        for (int k = 1; k <= 8; ++k) addInput ("in" + juce::String (k), "In " + juce::String (k), 1.0f);
        addOutput ("outa", "Out A"); addOutput ("outb", "Out B");
        for (int k = 1; k <= 8; ++k) addParam (ParamInfo::knob ("lvl" + juce::String (k), "Level " + juce::String (k), 0.0f, 1.0f, 0.1f * (float) ((k * 3) % 8)));
        for (int k = 1; k <= 8; ++k) addParam (offOn ("btn" + juce::String (k), "Channel " + juce::String (k)));
        addParam (ParamInfo::knob ("leva", "Level A", 0.0f, 1.0f, 1.0f));
        addParam (ParamInfo::knob ("levb", "Level B", 0.0f, 1.0f, 1.0f));
        addParam (ParamInfo::choice ("exten", "Ext Gate", { "Enable", "Disable" }, 0));
        addParam (ParamInfo::choice ("gen", "Pulse Gen", { "On", "Off", "Advance" }, 0));
        addParam (ParamInfo::knob ("rate", "Pulse Rate", 0.1f, 40.0f, 4.0f, "Hz", 4.0f));
        addParam (ParamInfo::choice ("mode", "Counter / Mixer", { "8", "4+4", "4+4 Mix" }, 0));
        addParam (ParamInfo::choice ("count", "Counter", { "Off", "2", "3", "4", "5", "6", "7", "8" }, 7));

        Abs a (panel, 24, 2);

        panel.dials = 1;
        a.text (260, 24, "MIX-SEQUENCER", 10); a.text (260, 48, "MODULE 1050", 9);
        const int ry[8] = { 99, 165, 233, 301, 369, 437, 504, 571 };
        for (int k = 0; k < 8; ++k)
        {
            const juce::String s (k + 1);
            const bool even = (k % 2) == 1;
            a.hline (90, 480, ry[k]);
            a.knob ("lvl" + s, even ? 162 : 58, ry[k], 64, k < 4 ? kOrange : kGreen);
            a.button ("btn" + s, even ? 364 : 275, ry[k], 56, false, kWhite);
            a.text ((even ? 364 : 275) + 44, ry[k] - 16, s, 7);
        }
        a.knob ("leva", 552, 99, 68, kOrange); a.text (552, 148, "LEVEL A", 6);
        a.knob ("levb", 552, 334, 68, kGreen); a.text (552, 383, "LEVEL B", 6);
        a.text (656, 64, "EXT GATE", 6); a.lever ("exten", 656, 82, 118); a.text (656, 132, "DISABLE", 6);
        a.text (552, 176, "PULSE GEN", 6); a.lever ("gen", 552, 190, 240); a.text (552, 254, "ADVANCE", 6);
        a.knob ("rate", 656, 215, 68, kTan); a.text (656, 264, "PULSE RATE", 6);
        a.text (656, 290, "8", 7); a.lever ("mode", 656, 308, 350); a.text (694, 329, "4+4", 7); a.text (656, 368, "MIX", 7);
        a.rotary ("count", 563, 471, 84, kSilver); a.text (563, 540, "COUNTER", 6);
        a.text (506, 471, "OFF", 6); a.text (516, 440, "2", 6); a.text (534, 420, "3", 6); a.text (553, 410, "4", 6);
        a.text (574, 410, "5", 6); a.text (594, 420, "6", 6); a.text (612, 440, "7", 6); a.text (620, 471, "8", 6);
        a.text (582, 562, "OUT A", 7); a.out ("outa", 582, 597); a.text (656, 562, "OUT B", 7); a.out ("outb", 656, 597);
        a.text (58, 640, "EXT ADV", 7); a.in ("adv", 58, 673);
        const int jx[8] = { 133, 208, 283, 358, 432, 507, 582, 656 };
        for (int k = 0; k < 8; ++k)
        {
            a.text (jx[k], 640, "IN " + juce::String (k + 1), 7);
            a.in ("in" + juce::String (k + 1), jx[k], 673);
        }
        a.text (360, 742, "2500", 10);
    }
    void reset() override { pos = 0; phase = 0.0; ed = {}; sw = {}; }
    void process (int n) override
    {
        const int cnt = (int) p (PCount) == 0 ? 0 : (int) p (PCount) + 1;
        const bool split = p (PMode) > 0.5f;
        for (int i = 0; i < n; ++i)
        {
            bool step = false;
            if (p (PExtEn) < 0.5f && ed.rising (in (0)[i])) step = true;
            if (sw.rising (p (PGen) > 1.5f ? 1.0f : 0.0f)) step = true;
            if (p (PGen) < 0.5f)
            {
                phase += p (PRate) / sampleRate;
                if (phase >= 1.0) { phase -= 1.0; step = true; }
            }
            const int len = split ? std::min (4, std::max (1, cnt)) : std::max (1, cnt);
            if (step) pos = (pos + 1) % len;
            if (pos >= len) pos = 0;

            float a = 0.0f, b = 0.0f;
            for (int k = 0; k < 8; ++k)
            {
                const bool seq = cnt > 0 && (split ? (k % 4) == pos : k == pos);
                if (! seq && p (PBtn + k) < 0.5f) continue;
                (k < 4 ? a : b) += in (1 + k)[i] * p (PLvl + k);
            }
            const int mode = (int) p (PMode);
            const float ga = a * p (PLevA), gb = b * p (PLevB);
            // 8: eine Reihe auf beide Ausgaenge, 4+4: getrennt, 4+4 Mix: beide Gruppen summiert
            out (0)[i] = mode == 0 ? (a + b) * p (PLevA) : (mode == 1 ? ga : ga + gb);
            out (1)[i] = mode == 0 ? (a + b) * p (PLevB) : (mode == 1 ? gb : ga + gb);
        }
    }
private:
    int pos = 0; double phase = 0.0; EdgeDetector ed, sw;
};
} // namespace

void registerSystem2500ExtraModules (std::vector<ModuleType>& list)
{
    auto add = [&list] (const char* id, const char* name, auto factory)
    {
        list.push_back ({ id, name, "System 2500", [factory]() { return std::unique_ptr<Module> (factory()); } });
    };
    add ("s2500_envdly",    "1033 Dual Delayed Envelope",  [] { return new Env1033(); });
    add ("s2500_sh",        "1036 Sample & Hold / Random", [] { return new SampleHold1036(); });
    add ("s2500_resonator", "1047 Filter / Resonator",     [] { return new Resonator1047(); });
    add ("s2500_mixseq",    "1050 Mix-Sequencer",          [] { return new MixSeq1050(); });
}
} // namespace mod
