/*
    Weitere Module (Paket 2): Funktionsgenerator-Paar, zwei FM-Doppeloszillatoren, Morphing-Wavetable,
    Gezeiten-Modulator, Doppelfilter. Anordnung nach Vorbildern; Grafik, Namen und DSP sind eigene.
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

constexpr uint32_t kBlack = 0xff222226, kOrange = 0xffff7a2a, kWhite = 0xfff2f2f4, kRed = 0xffd8252c;

struct PanelMod : public Module
{
    using Module::Module;
    const PanelLayout* customPanel() const override { return &panel; }
    PanelLayout panel;
};

inline float c01 (float x) { return clampv (x, 0.0f, 1.0f); }
inline ParamInfo k01 (const juce::String& id, const juce::String& name, float def) { return ParamInfo::knob (id, name, 0.0f, 1.0f, def); }
inline ParamInfo bip (const juce::String& id, const juce::String& name, float def = 0.0f) { return ParamInfo::knob (id, name, -1.0f, 1.0f, def); }
inline ParamInfo two (const juce::String& id, const juce::String& name, const char* a, const char* b, int def = 0)
{
    return ParamInfo::choice (id, name, { a, b }, def);
}
inline void box (Abs& a, int x0, int x1, int y0, int y1)
{
    a.hline (x0, x1, y0); a.hline (x0, x1, y1); a.vline (x0, y0, y1); a.vline (x1, y0, y1);
}
/** Faltet ein Signal an den Grenzen -1..1 zurueck. */
inline float fold (float x)
{
    const float t = x * 0.25f + 0.25f;
    return 1.0f - 4.0f * std::abs (t - std::floor (t) - 0.5f);
}

// ================================================================ Funktionsgenerator-Paar (20 HP)
class DualFunction : public PanelMod
{
public:
    enum { PRise1, PFall1, PResp1, PCyc1, PRise4, PFall4, PResp4, PCyc4, PAtt1, PAtt2, PAtt3, PAtt4 };

    DualFunction() : PanelMod ("x_funcpair")
    {
        for (const char* c : { "1", "4" })
        {
            const juce::String s (c);
            addInput ("sig" + s, "Signal " + s); addInput ("trig" + s, "Trig " + s);
            addInput ("risecv" + s, "Rise CV " + s); addInput ("bothcv" + s, "Both CV " + s); addInput ("fallcv" + s, "Fall CV " + s);
        }
        addInput ("sig2", "Signal 2", 1.0f); addInput ("sig3", "Signal 3", 0.5f);
        for (const char* o : { "v1", "v2", "sum", "v3", "v4", "eor", "unity1", "or", "inv", "eoc" }) addOutput (o, o);
        for (const char* c : { "1", "4" })
        {
            const juce::String s (c);
            addParam (k01 ("rise" + s, "Rise " + s, 0.25f)); addParam (k01 ("fall" + s, "Fall " + s, 0.45f));
            addParam (bip ("resp" + s, "Response " + s));
            addParam (two ("cycle" + s, "Cycle " + s, "Off", "On"));
        }
        addParam (bip ("att1", "Attenuverter 1", 1.0f)); addParam (bip ("att2", "Attenuverter 2"));
        addParam (bip ("att3", "Attenuverter 3")); addParam (bip ("att4", "Attenuverter 4", 1.0f));

        Abs a (panel, 20, 2);

        panel.dials = 1;
        a.text (300, 34, "FUNCTIONS", 16);
        a.text (46, 46, "SIGNAL 1", 6); a.text (106, 46, "TRIG", 6); a.text (191, 46, "2", 8);
        a.text (401, 46, "3", 8); a.text (473, 46, "TRIG", 6); a.text (548, 46, "SIGNAL 4", 6);
        a.in ("sig1", 46, 81); a.in ("trig1", 106, 81); a.in ("sig2", 191, 81);
        a.in ("sig3", 401, 81); a.in ("trig4", 473, 81); a.in ("sig4", 548, 81);
        a.button ("cycle1", 28, 171, 44, false, kRed); a.button ("cycle4", 572, 171, 44, false, kRed);
        a.text (28, 204, "CYCLE", 6); a.text (572, 204, "CYCLE", 6);
        a.knob ("att2", 288, 156, 64, kBlack, kRed); a.knob ("att3", 288, 281, 64, kBlack, kRed);
        a.text (240, 156, "- / +", 6); a.text (240, 281, "- / +", 6);
        a.knob ("rise1", 86, 208, 66, kBlack, kRed); a.knob ("rise4", 496, 208, 66, kBlack, kRed);
        a.text (86, 254, "RISE", 7); a.text (496, 254, "RISE", 7);
        a.in ("risecv1", 29, 338); a.in ("risecv4", 562, 338);
        a.in ("bothcv1", 51, 404); a.in ("bothcv4", 540, 404);
        a.text (92, 404, "BOTH", 6); a.text (499, 404, "BOTH", 6);
        a.knob ("fall1", 171, 331, 66, kBlack, kRed); a.knob ("fall4", 419, 331, 66, kBlack, kRed);
        a.text (171, 378, "FALL", 7); a.text (419, 378, "FALL", 7);
        a.in ("fallcv1", 73, 476); a.in ("fallcv4", 516, 476);
        a.knob ("att1", 219, 446, 66, kBlack, kRed); a.knob ("att4", 364, 446, 66, kBlack, kRed);
        a.text (219, 494, "- 1 +", 7); a.text (364, 494, "- 4 +", 7);
        a.knob ("resp1", 61, 624, 64, kBlack, kRed); a.knob ("resp4", 519, 624, 64, kBlack, kRed);
        a.text (61, 576, "LOG LIN EXP", 6); a.text (519, 576, "LOG LIN EXP", 6);
        const int tx[5] = { 164, 228, 294, 358, 431 };
        const char* o1[5] = { "v1", "v2", "sum", "v3", "v4" }; const char* n1[5] = { "1", "2", "SUM", "3", "4" };
        const char* o2[5] = { "eor", "unity1", "or", "inv", "eoc" }; const char* n2[5] = { "EOR", "UNITY 1", "OR", "INV", "EOC" };
        for (int k = 0; k < 5; ++k)
        {
            a.text (tx[k], 548, n1[k], 7); a.out (o1[k], tx[k], 583);
            a.text (tx[k], 636, n2[k], 6); a.out (o2[k], tx[k], 671);
        }
    }
    void reset() override { for (auto& g : gen) g = {}; }
    void process (int n) override
    {
        float t[2][2], curve[2];
        for (int k = 0; k < 2; ++k)
        {
            const int b = k * 4;
            t[k][0] = 0.0008f * std::pow (20000.0f, p (b));
            t[k][1] = 0.0008f * std::pow (20000.0f, p (b + 1));
            curve[k] = std::exp2 (p (b + 2) * 1.6f);
        }
        for (int i = 0; i < n; ++i)
        {
            float val[2];
            for (int k = 0; k < 2; ++k)
            {
                Gen& g = gen[k];
                const int ib = k * 5, b = k * 4;
                const float both = std::exp2 (-in (ib + 3)[i] * 2.0f);
                const float rise = 1.0f / (float) (sampleRate * t[k][0] * both * std::exp2 (in (ib + 2)[i] * 2.0f));
                const float fall = 1.0f / (float) (sampleRate * t[k][1] * both * std::exp2 (in (ib + 4)[i] * 2.0f));
                if (g.edge.rising (in (ib + 1)[i]) && g.stage != 1) g.stage = 1;
                if (g.stage == 0 && p (b + 3) > 0.5f) g.stage = 1;
                if (g.stage == 1) { g.v += rise; if (g.v >= 1.0f) { g.v = 1.0f; g.stage = 2; } }
                else if (g.stage == 2) { g.v -= fall; if (g.v <= 0.0f) { g.v = 0.0f; g.stage = 0; } }
                else
                {
                    const float target = in (ib)[i];
                    g.v = g.v < target ? std::min (target, g.v + rise) : std::max (target, g.v - fall);
                }
                val[k] = g.stage == 0 ? g.v : std::pow (c01 (g.v), curve[k]);
            }
            const float a1 = val[0] * p (PAtt1), a2 = in (10)[i] * p (PAtt2), a3 = in (11)[i] * p (PAtt3), a4 = val[1] * p (PAtt4);
            const float sum = a1 + a2 + a3 + a4;
            out (0)[i] = a1; out (1)[i] = a2; out (2)[i] = sum; out (3)[i] = a3; out (4)[i] = a4;
            out (5)[i] = gen[0].stage == 2 ? 1.0f : 0.0f;
            out (6)[i] = val[0];
            out (7)[i] = std::max ({ 0.0f, a1, a2, a3, a4 });
            out (8)[i] = -sum;
            out (9)[i] = gen[1].stage == 2 ? 0.0f : 1.0f;
        }
    }
private:
    struct Gen { float v = 0.0f; int stage = 0; EdgeDetector edge; };
    Gen gen[2];
};

// ================================================================ FM-Doppeloszillator A (17 HP)
class DonutA : public PanelMod
{
public:
    enum { PCoarse, PFine, PRange, PFm, PType, PDisc, PDiscCv, PTrack, PTrackAmt, PDest, PBus, PBusCv, PModCoarse, PModFine, PModRange, PModFm, PShape, PModShape };

    DonutA() : PanelMod ("x_donut_a")
    {
        const char* ins[10] = { "sync", "voct", "cv", "fm", "disccv", "trackcv", "buscv", "msync", "mvoct", "mcv" };
        for (int k = 0; k < 10; ++k) addInput (ins[k], juce::String (ins[k]).toUpperCase());
        addInput ("mfm", "MOD FM");
        addOutput ("main", "Primary"); addOutput ("square", "Primary Square"); addOutput ("ring", "Ring");
        addOutput ("mod", "Modulator"); addOutput ("modsq", "Modulator Square");
        addParam (ParamInfo::knob ("coarse", "Coarse", -4.0f, 4.0f, 0.0f, "oct"));
        addParam (ParamInfo::knob ("fine", "Fine", -1.0f, 1.0f, 0.0f, "st"));
        addParam (two ("range", "Range", "Audio", "LFO"));
        addParam (bip ("fmamt", "FM"));
        addParam (two ("type", "Discontinuity Type", "Fold", "Wrap"));
        addParam (k01 ("disc", "Discontinuity", 0.0f));
        addParam (bip ("disccvamt", "Discontinuity CV", 0.5f));
        addParam (two ("track", "Tracking", "Off", "On", 1));
        addParam (ParamInfo::knob ("ratio", "Tracking Ratio", -2.0f, 3.0f, 0.0f, "oct"));
        addParam (ParamInfo::choice ("dest", "Destination", { "P.Mod", "Discon", "Track", "Amp" }, 0));
        addParam (k01 ("bus", "Modulation Bus", 0.0f));
        addParam (bip ("buscvamt", "Bus CV", 0.5f));
        addParam (ParamInfo::knob ("mcoarse", "Mod Coarse", -4.0f, 4.0f, 0.0f, "oct"));
        addParam (ParamInfo::knob ("mfine", "Mod Fine", -1.0f, 1.0f, 0.0f, "st"));
        addParam (two ("mrange", "Mod Range", "Audio", "LFO"));
        addParam (bip ("mfmamt", "Mod FM"));
        addParam (two ("shape", "Primary Shape", "Sine", "Saw"));
        addParam (two ("mshape", "Mod Shape", "Tri", "Saw"));

        Abs a (panel, 17, 2);

        panel.dials = 1;
        a.text (250, 24, "FM DONUT", 16); a.text (255, 50, "DUAL DIGITAL OSCILLATOR", 7);
        box (a, 14, 300, 66, 280); box (a, 308, 500, 80, 280);
        a.knob ("coarse", 81, 116, 118, kOrange); a.knob ("fine", 209, 106, 44, kBlack);
        a.button ("range", 209, 181, 36, false, kWhite); a.text (209, 154, "RANGE", 6);
        a.text (286, 116, "SYNC", 6); a.in ("sync", 286, 146);
        a.text (34, 204, "1V/OCT", 6); a.in ("voct", 34, 238); a.text (102, 204, "CV", 6); a.in ("cv", 102, 238);
        a.text (164, 204, "FM", 6); a.in ("fm", 164, 238); a.knob ("fmamt", 252, 231, 66, kOrange);
        a.text (157, 268, "PRIMARY FREQUENCY", 6);
        a.button ("type", 346, 111, 36, false, kWhite); a.text (346, 142, "TYPE", 6);
        a.knob ("disc", 444, 116, 92, kOrange); a.knob ("disccvamt", 356, 238, 66, kOrange);
        a.text (467, 204, "CV", 6); a.in ("disccv", 467, 238); a.text (404, 268, "WAVEFORM DISCONTINUITY", 6);
        a.button ("track", 166, 338, 36, false, kWhite); a.knob ("ratio", 239, 338, 60, kOrange);
        a.text (306, 338, "CV", 6); a.in ("trackcv", 341, 338); a.text (420, 338, "TRACKING", 7);
        box (a, 14, 196, 306, 622); box (a, 204, 500, 398, 622);
        a.text (96, 340, "DESTINATION", 6); a.rotary ("dest", 46, 444, 40, kBlack);
        a.knob ("bus", 142, 426, 90, kOrange);
        a.text (46, 520, "CV", 6); a.in ("buscv", 46, 554); a.knob ("buscvamt", 144, 561, 66, kOrange);
        a.text (105, 610, "MODULATION BUS", 6);
        a.text (231, 436, "SYNC", 6); a.in ("msync", 231, 469);
        a.knob ("mfine", 309, 419, 44, kBlack); a.button ("mrange", 326, 496, 36, false, kWhite);
        a.knob ("mcoarse", 429, 421, 118, kOrange);
        a.text (229, 520, "1V/OCT", 6); a.in ("mvoct", 229, 554); a.text (294, 520, "CV", 6); a.in ("mcv", 294, 554);
        a.text (359, 520, "FM", 6); a.in ("mfm", 359, 554); a.knob ("mfmamt", 452, 561, 66, kOrange);
        a.text (352, 610, "MODULATOR FREQUENCY", 6);
        a.button ("shape", 46, 651, 36, false, kWhite);
        a.out ("main", 122, 651); a.out ("square", 184, 651); a.out ("ring", 259, 651);
        a.out ("mod", 326, 651); a.out ("modsq", 392, 651);
        a.button ("mshape", 466, 651, 36, false, kWhite);
        a.text (153, 694, "PRIMARY OUTS", 6); a.text (259, 694, "RING", 6); a.text (359, 694, "MODULATOR OUTS", 6);
    }
    void reset() override { ph = mph = 0.0; sync = {}; msync = {}; }
    void process (int n) override
    {
        const int dest = (int) p (PDest);
        for (int i = 0; i < n; ++i)
        {
            const float bus = c01 (p (PBus) + in (6)[i] * p (PBusCv));
            const bool tracked = p (PTrack) > 0.5f;
            const float prim = p (PCoarse) + p (PFine) / 12.0f + in (1)[i] + in (2)[i];
            float mo = p (PModCoarse) + p (PModFine) / 12.0f + in (8)[i] + in (9)[i];
            if (tracked) mo += prim + p (PTrackAmt) + in (5)[i] + (dest == 2 ? bus * 2.0f : 0.0f);
            if (p (PModRange) > 0.5f) mo -= 8.0f;
            const double mf = octToHz (mo) * (1.0f + in (10)[i] * p (PModFm) * 2.0f);
            if (msync.rising (in (7)[i])) mph = 0.0;
            mph += mf / sampleRate; mph -= std::floor (mph);
            const float mt = (float) mph;
            const float mw = p (PModShape) > 0.5f ? 2.0f * mt - 1.0f : 1.0f - 4.0f * std::abs (mt - 0.5f);

            // lineare Through-Zero-FM: die Phase darf auch rueckwaerts laufen
            float lin = in (3)[i] * p (PFm) * 2.0f;
            if (dest == 0) lin += mw * bus * 6.0f;
            const float f0 = octToHz (prim - (p (PRange) > 0.5f ? 8.0f : 0.0f));
            if (sync.rising (in (0)[i])) ph = 0.0;
            ph += clampv ((double) (f0 * (1.0f + lin)) / sampleRate, -0.45, 0.45); ph -= std::floor (ph);
            const float t = (float) ph;
            float w = p (PShape) > 0.5f ? 2.0f * t - 1.0f : std::sin (kTwoPi * t);

            const float disc = c01 (p (PDisc) + in (4)[i] * p (PDiscCv) + (dest == 1 ? mw * bus : 0.0f));
            const float g = w * (1.0f + disc * 5.0f);
            w = p (PType) > 0.5f ? g - 2.0f * std::floor ((g + 1.0f) * 0.5f) : fold (g);
            if (dest == 3) w *= 1.0f - bus * (0.5f - 0.5f * mw);

            out (0)[i] = w;
            out (1)[i] = t < 0.5f ? 1.0f : -1.0f;
            out (2)[i] = w * mw;
            out (3)[i] = mw;
            out (4)[i] = mt < 0.5f ? 1.0f : -1.0f;
        }
    }
private:
    double ph = 0.0, mph = 0.0; EdgeDetector sync, msync;
};

// ================================================================ FM-Doppeloszillator B (17 HP)
class DonutB : public PanelMod
{
public:
    enum { PCoarse, PRange, PFine, PCvAmt, PModAmt, PPreset, PStore, PFold, PMod, PFreqA, PFreqB, POnA, POnB, POnExt, PAmtA, PAmtB, PExtAmt, PBars, PSpread, PPd, PUni };

    DonutB() : PanelMod ("x_donut_b")
    {
        const char* ins[10] = { "sync", "voct", "cv", "foldcv", "modcv", "presetcv", "avoct", "afreq", "bfreq", "ext" };
        for (int k = 0; k < 10; ++k) addInput (ins[k], juce::String (ins[k]).toUpperCase());
        addOutput ("aux", "Aux"); addOutput ("mid", "Mid"); addOutput ("main", "Main");
        addParam (ParamInfo::knob ("coarse", "Coarse", -4.0f, 4.0f, -1.0f, "oct"));
        addParam (two ("rangesel", "Low Range", "Off", "On"));
        addParam (ParamInfo::knob ("fine", "Fine", -1.0f, 1.0f, 0.0f, "st"));
        addParam (bip ("cvamt", "CV", 0.0f));
        addParam (bip ("modcvamt", "Mod CV", 0.5f));
        addParam (ParamInfo::choice ("preset", "Character", { "Sine", "Saw", "Square" }, 0));
        addParam (two ("store", "Octave Down", "Off", "On"));
        addParam (k01 ("fold", "Fold", 0.1f)); addParam (k01 ("mod", "Mod", 0.3f));
        addParam (ParamInfo::knob ("freqa", "Op A Ratio", 0.25f, 12.0f, 2.0f, "x", 2.0f));
        addParam (ParamInfo::knob ("freqb", "Op B Ratio", 0.25f, 12.0f, 1.0f, "x", 2.0f));
        addParam (two ("ona", "Op A", "Off", "On", 1)); addParam (two ("onb", "Op B", "Off", "On"));
        addParam (two ("onext", "Ext", "Off", "On"));
        addParam (k01 ("amta", "Op A Level", 0.5f)); addParam (k01 ("amtb", "Op B Level", 0.5f)); addParam (k01 ("extamt", "Ext Level", 0.5f));
        addParam (k01 ("bars", "Carrier Ratio", 0.0f)); addParam (k01 ("spread", "Operator Detune", 0.0f));
        addParam (k01 ("pd", "Phase Distortion", 0.0f)); addParam (k01 ("unison", "Unison", 0.0f));

        Abs a (panel, 17, 2);

        panel.dials = 1;
        a.text (220, 20, "FM DONUT III", 14); a.text (220, 44, "PHASE DISTORTION / FM", 7);
        a.knob ("coarse", 57, 101, 100, kOrange); a.knob ("fine", 240, 136, 64, kOrange);
        a.lever ("rangesel", 165, 78, 120); a.text (165, 136, "LOW", 6);
        a.button ("store", 150, 166, 36, false, kWhite); a.text (150, 196, "-OCT", 6);
        box (a, 297, 457, 70, 140); a.text (377, 92, "A / B > MAIN", 7); a.text (377, 118, "FOLD  MOD", 7);
        a.text (40, 190, "SYNC", 6); a.in ("sync", 40, 224); a.knob ("cvamt", 137, 238, 46, kBlack);
        a.knob ("modcvamt", 235, 241, 62, kOrange);
        a.in ("presetcv", 307, 181); a.text (307, 214, "PRESET CV", 6);
        a.rotary ("preset", 460, 196, 88, kBlack);
        a.text (40, 344, "1V/OCT", 6); a.in ("voct", 40, 311); a.text (105, 344, "CV", 6); a.in ("cv", 105, 311);
        a.text (175, 310, "FOLD CV", 6); a.in ("foldcv", 175, 338); a.text (242, 310, "MOD CV", 6); a.in ("modcv", 242, 338);
        a.knob ("fold", 340, 316, 92, kOrange); a.knob ("mod", 457, 316, 92, kOrange);
        a.pill (330, 376, "FOLD"); a.pill (452, 376, "MOD");
        box (a, 8, 280, 388, 704);
        a.knob ("freqa", 70, 426, 92, kOrange); a.knob ("freqb", 215, 426, 92, kOrange);
        a.button ("ona", 42, 506, 36, false, kRed); a.text (88, 506, "OP A", 7);
        a.button ("onb", 165, 496, 36, false, kWhite); a.text (205, 496, "OP B", 7);
        a.button ("onext", 253, 496, 36, false, kBlack); a.text (253, 528, "EXT", 6);
        a.knob ("amta", 42, 561, 46, kBlack); a.knob ("amtb", 127, 554, 46, kBlack); a.knob ("extamt", 215, 554, 46, kBlack);
        a.text (30, 608, "1V/OCT", 6); a.in ("avoct", 30, 641); a.text (90, 608, "A FREQ", 6); a.in ("afreq", 90, 641);
        a.text (157, 608, "B FREQ", 6); a.in ("bfreq", 157, 641); a.text (223, 608, "EXT FM", 6); a.in ("ext", 223, 641);
        a.text (144, 690, "MODULATION OPERATORS", 6);
        const char* ids[4] = { "bars", "spread", "pd", "unison" };
        const char* names[4] = { "RATIO", "DETUNE", "PHASE D", "UNISON" };
        for (int k = 0; k < 4; ++k) { a.fader (ids[k], 300 + k * 55, 402, 594, kOrange); a.text (300 + k * 55, 616, names[k], 6); }
        a.text (290, 636, "AUX", 7); a.out ("aux", 290, 667); a.text (370, 636, "MID", 7); a.out ("mid", 370, 667);
        a.text (448, 636, "MAIN", 7); a.out ("main", 448, 667);
    }
    void reset() override { ph[0] = ph[1] = ph[2] = ph[3] = 0.0; sync = {}; }
    void process (int n) override
    {
        const int ch = (int) p (PPreset);
        for (int i = 0; i < n; ++i)
        {
            const float oct = p (PCoarse) + p (PFine) / 12.0f + in (1)[i] + in (2)[i] * (p (PCvAmt) == 0.0f ? 1.0f : p (PCvAmt))
                              + in (5)[i] * 0.5f - (p (PStore) > 0.5f ? 1.0f : 0.0f) - (p (PRange) > 0.5f ? 6.0f : 0.0f);
            const double f = octToHz (oct);
            const double det = 1.0 + p (PSpread) * 0.02;
            if (sync.rising (in (0)[i])) ph[0] = ph[3] = 0.0;
            auto adv = [this] (double& x, double hz) { x += clampv (hz / sampleRate, 0.0, 0.45); x -= std::floor (x); };
            adv (ph[1], f * p (PFreqA) * std::exp2 (in (6)[i] + in (7)[i]) * det);
            adv (ph[2], f * p (PFreqB) * std::exp2 (in (8)[i]) / det);
            const float a = p (POnA) > 0.5f ? std::sin (kTwoPi * (float) ph[1]) * p (PAmtA) : 0.0f;
            const float b = p (POnB) > 0.5f ? std::sin (kTwoPi * (float) ph[2]) * p (PAmtB) : 0.0f;
            const float e = p (POnExt) > 0.5f ? in (9)[i] * p (PExtAmt) : 0.0f;
            const float depth = c01 (p (PMod) + in (4)[i] * p (PModAmt)) * 1.2f;
            const float pm = (a + b + e) * depth;
            const double carrier = f * (1.0 + std::floor (p (PBars) * 7.0f));
            adv (ph[0], carrier);
            adv (ph[3], carrier * (1.0 + p (PUni) * 0.012));
            auto wave = [this, ch] (float t)
            {
                // Phasenverzerrung: Knickpunkt der Phase verschieben
                const float k = 0.5f - 0.47f * p (PPd);
                t -= std::floor (t);
                const float d = t < k ? 0.5f * t / k : 0.5f + 0.5f * (t - k) / (1.0f - k);
                const float s = std::sin (kTwoPi * d);
                if (ch == 0) return s;
                if (ch == 1) return (s + 0.5f * std::sin (2.0f * kTwoPi * d) + 0.33f * std::sin (3.0f * kTwoPi * d)) * 0.6f;
                return std::tanh (s * 4.0f);
            };
            float x = wave ((float) ph[0] + pm);
            if (p (PUni) > 0.001f) x = 0.6f * (x + wave ((float) ph[3] + pm));
            const float fd = c01 (p (PFold) + in (3)[i]);
            out (0)[i] = a + b;
            out (1)[i] = x;
            out (2)[i] = fold (x * (1.0f + fd * 4.0f));
        }
    }
private:
    double ph[4] {}; EdgeDetector sync;
};

// ================================================================ Morphing-Wavetable (17 HP)
class MorphTable : public PanelMod
{
public:
    enum { PCoarse, PFine, PRange, PFm, PDisc, PDiscCv, PMode, PAxis, PExtCv, PGain, PX, PY, PZ, PXAmt, PYAmt, PZAmt };

    MorphTable() : PanelMod ("x_morphtable")
    {
        const char* ins[10] = { "sync", "voct", "cv", "fm", "disccv", "extcv", "extin", "x", "y", "z" };
        for (int k = 0; k < 10; ++k) addInput (ins[k], juce::String (ins[k]).toUpperCase());
        addOutput ("internal", "Internal"); addOutput ("external", "External");
        addParam (ParamInfo::knob ("coarse", "Coarse", -4.0f, 4.0f, -1.0f, "oct"));
        addParam (ParamInfo::knob ("fine", "Fine", -1.0f, 1.0f, 0.0f, "st"));
        addParam (two ("range", "Range", "Audio", "LFO"));
        addParam (bip ("fmamt", "FM"));
        addParam (k01 ("disc", "Morph Discontinuity", 0.0f));
        addParam (bip ("disccvamt", "Discontinuity CV", 0.5f));
        addParam (two ("mode", "Mode", "Smooth", "Stepped"));
        addParam (two ("axis", "Axis Select", "Off", "Invert"));
        addParam (bip ("extcvamt", "Ext CV", 0.5f));
        addParam (k01 ("gain", "Gain", 0.5f));
        addParam (k01 ("xpos", "X Wave", 0.2f)); addParam (k01 ("ypos", "Y Bank", 0.0f)); addParam (k01 ("zpos", "Z ROM", 0.0f));
        addParam (bip ("xamt", "X CV", 0.5f)); addParam (bip ("yamt", "Y CV", 0.5f)); addParam (bip ("zamt", "Z CV", 0.5f));

        Abs a (panel, 17, 2);

        panel.dials = 1;
        a.text (180, 20, "PISTON TABLE", 14); a.text (200, 44, "MORPHING WAVETABLE OSCILLATOR", 6);
        box (a, 10, 296, 62, 286); box (a, 10, 296, 296, 446); box (a, 10, 240, 456, 690);
        a.knob ("coarse", 69, 101, 112, kOrange); a.knob ("fine", 194, 101, 44, kBlack);
        a.button ("range", 259, 91, 36, false, kWhite); a.text (259, 122, "RANGE", 6);
        a.text (222, 156, "SYNC", 6); a.in ("sync", 261, 156);
        a.text (34, 210, "1V/OCT", 6); a.in ("voct", 34, 244); a.text (99, 210, "CV", 6); a.in ("cv", 99, 244);
        a.text (164, 210, "FM", 6); a.in ("fm", 164, 244); a.knob ("fmamt", 244, 241, 68, kOrange);
        a.text (153, 276, "FREQUENCY", 6);
        a.knob ("disccvamt", 51, 351, 68, kOrange); a.knob ("disc", 161, 364, 90, kOrange);
        a.button ("mode", 257, 326, 36, false, kWhite); a.text (257, 355, "MODE", 6);
        a.button ("axis", 257, 381, 36, false, kWhite); a.text (257, 410, "AXIS", 6);
        a.in ("disccv", 37, 421); a.text (160, 436, "MORPH DISCONTINUITY", 6);
        a.in ("extcv", 37, 486); a.text (80, 486, "CV", 6);
        a.knob ("extcvamt", 64, 581, 68, kOrange); a.knob ("gain", 179, 546, 98, kOrange); a.text (179, 608, "GAIN", 7);
        a.in ("extin", 51, 651); a.text (51, 684, "EXT IN", 6);
        a.out ("internal", 144, 651); a.out ("external", 211, 651); a.text (144, 684, "INTERNAL", 6); a.text (211, 684, "EXTERNAL", 6);
        box (a, 307, 497, 70, 148); a.text (402, 109, "X / Y / Z", 14);
        const char* f[3] = { "xpos", "ypos", "zpos" }; const char* kn[3] = { "xamt", "yamt", "zamt" };
        const char* j[3] = { "x", "y", "z" }; const char* names[3] = { "X WAVE", "Y BANK", "Z ROM" };
        const int sx[3] = { 339, 401, 462 }, kx[3] = { 289, 374, 449 }, jx[3] = { 314, 372, 432 };
        for (int k = 0; k < 3; ++k)
        {
            a.text (sx[k], 170, names[k], 6); a.fader (f[k], sx[k], 186, 496, kOrange);
            a.knob (kn[k], kx[k], 561, 64, kOrange); a.in (j[k], jx[k], 651); a.text (jx[k], 684, names[k], 6);
        }
    }
    void reset() override { ph = 0.0; sync = {}; }
    /** Wellenform an Stelle t (0..1) fuer die Koordinaten x, y, z (jeweils 0..1). */
    static float table (float t, float x, float y, float z)
    {
        t -= std::floor (t);
        const float s = std::sin (kTwoPi * t);
        // Y: vier Familien
        auto bank = [t, s, x] (int b)
        {
            switch (b)
            {
                case 0: return std::sin (kTwoPi * t + x * 3.0f * std::sin (2.0f * kTwoPi * t));
                case 1: return fold (s * (1.0f + x * 4.0f));
                case 2: return std::tanh ((s - std::cos (kPi * x) * 0.8f) * 8.0f);
                default: return std::sin (kTwoPi * t * (1.0f + x * 5.0f)) * (1.0f - t);
            }
        };
        const float by = y * 3.0f;
        const int b = std::min (2, (int) by);
        float v = bank (b) + (bank (b + 1) - bank (b)) * (by - (float) b);
        // Z: zunehmend quantisierte und verbogene Variante
        if (z > 0.0f)
        {
            const float steps = 3.0f + (1.0f - z) * 28.0f;
            v = v * (1.0f - z) + z * (std::round (v * steps) / steps) * (1.0f - 0.4f * z * std::abs (s));
            v += z * 0.25f * std::sin (kTwoPi * t * 3.0f);
        }
        return clampv (v, -1.0f, 1.0f);
    }
    void process (int n) override
    {
        const bool stepped = p (PMode) > 0.5f, inv = p (PAxis) > 0.5f;
        for (int i = 0; i < n; ++i)
        {
            float x = c01 (p (PX) + in (7)[i] * p (PXAmt)), y = c01 (p (PY) + in (8)[i] * p (PYAmt)), z = c01 (p (PZ) + in (9)[i] * p (PZAmt));
            if (inv) x = 1.0f - x;
            if (stepped) { x = std::round (x * 7.0f) / 7.0f; y = std::round (y * 3.0f) / 3.0f; z = std::round (z * 7.0f) / 7.0f; }
            const float disc = c01 (p (PDisc) + in (4)[i] * p (PDiscCv));
            const float oct = p (PCoarse) + p (PFine) / 12.0f + in (1)[i] + in (2)[i] - (p (PRange) > 0.5f ? 8.0f : 0.0f);
            if (sync.rising (in (0)[i])) ph = 0.0;
            ph += clampv ((double) (octToHz (oct) * (1.0f + in (3)[i] * p (PFm) * 2.0f)) / sampleRate, -0.45, 0.45); ph -= std::floor (ph);
            float v = table ((float) ph, x, y, z);
            if (disc > 0.0f) v = fold (v * (1.0f + disc * 4.0f));
            out (0)[i] = v;
            const float e = in (6)[i] * (0.2f + p (PGain) * 3.0f) + in (5)[i] * p (PExtCv);
            out (1)[i] = table (0.5f * e + 0.5f, x, y, z) * (isConnected (6) ? 1.0f : 0.0f);
        }
    }
private:
    double ph = 0.0; EdgeDetector sync;
};

// ================================================================ Gezeiten-Modulator (14 HP)
class Tidal : public PanelMod
{
public:
    enum { PRange, POutMode, PRamp, PFreq, PShape, PSlope, PSmooth, PShift, PASlope, PAFreq, PAVoct, PASmooth, PAShape };

    Tidal() : PanelMod ("x_tides")
    {
        const char* ins[8] = { "slopecv", "freqcv", "voct", "smoothcv", "shapecv", "shiftcv", "trig", "clock" };
        for (int k = 0; k < 8; ++k) addInput (ins[k], juce::String (ins[k]).toUpperCase());
        for (int k = 1; k <= 4; ++k) addOutput ("out" + juce::String (k), "Out " + juce::String (k));
        addParam (ParamInfo::choice ("range", "Range", { "Slow", "Medium", "Audio" }, 1));
        addParam (ParamInfo::choice ("outmode", "Output Mode", { "Shapes", "Levels", "Phases", "Ratios" }, 2));
        addParam (ParamInfo::choice ("ramp", "Ramp Mode", { "AD", "Loop", "AR" }, 1));
        addParam (ParamInfo::knob ("freq", "Frequency", -4.0f, 4.0f, 0.0f, "oct"));
        addParam (k01 ("shape", "Shape", 0.5f)); addParam (k01 ("slope", "Slope", 0.5f));
        addParam (k01 ("smooth", "Smoothness", 0.5f)); addParam (k01 ("shift", "Shift / Level", 0.75f));
        for (const char* id : { "aslope", "afreq", "avoct", "asmooth", "ashape" }) addParam (bip (id, "CV Amount", 0.5f));

        Abs a (panel, 14, 2);

        panel.dials = 1;
        a.text (170, 36, "TIDAL MODULATOR", 12);
        a.rotary ("range", 41, 100, 40, kBlack); a.rotary ("outmode", 373, 100, 40, kBlack); a.rotary ("ramp", 206, 231, 40, kBlack);
        a.text (94, 100, "RANGE", 6); a.text (318, 100, "OUTPUT", 6); a.text (206, 190, "RAMP", 6);
        a.knob ("freq", 94, 198, 108, kWhite); a.knob ("shape", 318, 198, 108, kWhite);
        a.text (94, 272, "FREQUENCY", 7); a.text (318, 272, "SHAPE", 7);
        a.knob ("slope", 66, 361, 82, kWhite); a.knob ("smooth", 206, 331, 82, kWhite); a.knob ("shift", 346, 361, 82, kWhite);
        a.text (66, 420, "SLOPE", 7); a.text (206, 394, "SMOOTHNESS", 7); a.text (346, 420, "SHIFT / LEVEL", 7);
        const char* atts[5] = { "aslope", "afreq", "avoct", "asmooth", "ashape" };
        const int ax[5] = { 53, 130, 206, 282, 358 };
        for (int k = 0; k < 5; ++k) a.knob (atts[k], ax[k], 476, 40, kBlack);
        const int jx[6] = { 41, 106, 172, 239, 311, 376 };
        const char* r1[6] = { "slopecv", "freqcv", "voct", "smoothcv", "shapecv", "shiftcv" };
        const char* n1[6] = { "SLOPE", "FM", "V/OCT", "SMOOTH", "SHAPE", "SHIFT" };
        for (int k = 0; k < 6; ++k) { a.text (jx[k], 540, n1[k], 6); a.in (r1[k], jx[k], 573); }
        a.text (41, 628, "TRIG", 6); a.in ("trig", 41, 661); a.text (106, 628, "CLOCK", 6); a.in ("clock", 106, 661);
        const int ox[4] = { 173, 241, 309, 376 };
        for (int k = 0; k < 4; ++k) { a.text (ox[k], 628, juce::String (k + 1), 7); a.out ("out" + juce::String (k + 1), ox[k], 661); }
    }
    void reset() override { ph = 0.0; running = false; trig = {}; clk = {}; since = 0; period = 0.0; for (auto& v : z) v = 0.0f; }
    void process (int n) override
    {
        static const float baseHz[3] = { 0.12f, 2.0f, 130.81f };
        const int mode = (int) p (POutMode), ramp = (int) p (PRamp), range = (int) p (PRange);
        for (int i = 0; i < n; ++i)
        {
            const bool t = trig.rising (in (6)[i]);
            ++since;
            if (clk.rising (in (7)[i])) { period = (double) since; since = 0; }
            double hz = baseHz[range] * std::exp2 (p (PFreq) + in (2)[i] * p (PAVoct) * 2.0f + in (1)[i] * p (PAFreq));
            if (isConnected (7) && period > 1.0) hz = sampleRate / period * std::exp2 (std::round (p (PFreq)));
            const float slope = clampv (p (PSlope) + in (0)[i] * p (PASlope), 0.01f, 0.99f);
            const float shape = c01 (p (PShape) + in (4)[i] * p (PAShape));
            const float smooth = c01 (p (PSmooth) + in (3)[i] * p (PASmooth));
            const float shift = c01 (p (PShift) + in (5)[i]);

            if (t) { ph = 0.0; running = true; }
            if (ramp == 1) running = true;
            if (running)
            {
                ph += clampv (hz / sampleRate, 0.0, 0.45);
                if (ramp == 2 && in (6)[i] > 0.5f && ph > slope) ph = slope;   // AR: Spitze halten
                if (ph >= 1.0)
                {
                    if (ramp == 1) ph -= std::floor (ph);
                    else { ph = 0.0; running = false; }
                }
            }
            for (int k = 0; k < 4; ++k)
            {
                double x = ph;
                float amp = 1.0f;
                if (mode == 2) { x = ph - shift * 0.25 * k; x -= std::floor (x); }
                if (mode == 3) { x = ph * (1.0 + std::floor (shift * 3.0f * (float) k)); x -= std::floor (x); }
                if (mode == 1) amp = c01 (1.0f - std::abs (shift * 3.0f - (float) k));
                float v = (float) x < slope ? (float) x / slope : (1.0f - (float) x) / (1.0f - slope);
                const float sh = mode == 0 ? c01 (shape + 0.25f * (float) k) : shape;
                v = std::pow (c01 (v), std::exp2 ((sh - 0.5f) * 4.0f));
                if (smooth > 0.5f) v = fold ((2.0f * v - 1.0f) * (1.0f + (smooth - 0.5f) * 6.0f)) * 0.5f + 0.5f;
                if (! running) v = 0.0f;
                const float a = smooth < 0.5f ? 1.0f - 0.998f * (1.0f - smooth * 2.0f) : 1.0f;
                z[k] += (v - z[k]) * a;
                const bool bipolar = ramp == 1 && range == 2;
                out (k)[i] = (bipolar ? 2.0f * z[k] - 1.0f : z[k]) * amp;
            }
        }
    }
private:
    double ph = 0.0, period = 0.0; long since = 0; bool running = false; float z[4] {}; EdgeDetector trig, clk;
};

// ================================================================ Doppel-Multimodefilter (18 HP)
class DualFilter : public PanelMod
{
public:
    enum { PDrive1, PRes1, PRes2, PDrive2, PDAtt1, PDAtt2, PLink, PFreq1, PFreq2, PMode1, PRoute, PMode2, PMAtt1, PF1, PR1, PRt, PR2, PF2, PMAtt2 };

    DualFilter() : PanelMod ("x_blades")
    {
        const char* ins[13] = { "modecv1", "modecv2", "drive1", "freq1", "res1", "routecv", "res2", "freq2", "drive2", "in1", "voct1", "voct2", "in2" };
        for (int k = 0; k < 13; ++k) addInput (ins[k], juce::String (ins[k]).toUpperCase());
        addOutput ("out1", "Out 1"); addOutput ("main", "Main"); addOutput ("out2", "Out 2");
        addParam (k01 ("drv1", "Drive 1", 0.2f)); addParam (k01 ("reso1", "Resonance 1", 0.3f));
        addParam (k01 ("reso2", "Resonance 2", 0.3f)); addParam (k01 ("drv2", "Drive 2", 0.2f));
        addParam (bip ("dratt1", "Drive CV 1", 0.5f)); addParam (bip ("dratt2", "Drive CV 2", 0.5f));
        addParam (two ("link", "Shift: Link", "Off", "On"));
        addParam (k01 ("cut1", "Frequency 1", 0.6f)); addParam (k01 ("cut2", "Frequency 2", 0.5f));
        addParam (k01 ("mode1", "Mode 1", 0.0f)); addParam (k01 ("route", "Routing", 0.5f)); addParam (k01 ("mode2", "Mode 2", 0.0f));
        for (const char* id : { "matt1", "fatt1", "ratt1", "rtatt", "ratt2", "fatt2", "matt2" }) addParam (bip (id, "CV Amount", 0.5f));

        Abs a (panel, 18, 2);

        panel.dials = 1;
        a.text (270, 34, "DUAL MULTIMODE FILTER", 11);
        a.knob ("drv1", 50, 121, 82, kWhite); a.knob ("reso1", 190, 111, 82, kWhite);
        a.knob ("reso2", 335, 111, 82, kWhite); a.knob ("drv2", 475, 121, 82, kWhite);
        a.text (50, 182, "DRIVE", 7); a.text (190, 174, "RESO", 7); a.text (335, 174, "RESO", 7); a.text (475, 182, "DRIVE", 7);
        a.knob ("dratt1", 50, 236, 40, kBlack); a.knob ("dratt2", 475, 236, 40, kBlack);
        a.button ("link", 265, 204, 44, false, kWhite); a.text (265, 240, "LINK", 7);
        a.knob ("cut1", 160, 256, 100, kWhite); a.knob ("cut2", 368, 256, 100, kWhite);
        a.text (160, 326, "FREQUENCY", 7); a.text (368, 326, "FREQUENCY", 7);
        a.knob ("mode1", 50, 356, 82, kWhite); a.knob ("route", 262, 356, 82, kWhite); a.knob ("mode2", 475, 356, 82, kWhite);
        a.text (50, 418, "MODE", 7); a.text (262, 418, "ROUTING", 7); a.text (475, 418, "MODE", 7);
        a.in ("modecv1", 50, 483); a.in ("modecv2", 475, 483);
        a.knob ("matt1", 50, 438, 30, kBlack); a.knob ("matt2", 475, 438, 30, kBlack);
        const char* atts[5] = { "fatt1", "ratt1", "rtatt", "ratt2", "fatt2" };
        const int ax[5] = { 122, 193, 263, 335, 406 };
        for (int k = 0; k < 5; ++k) a.knob (atts[k], ax[k], 476, 38, kBlack);
        const int jx[7] = { 50, 120, 193, 262, 335, 405, 475 };
        const char* r1[7] = { "drive1", "freq1", "res1", "routecv", "res2", "freq2", "drive2" };
        const char* n1[7] = { "DRIVE", "FREQ", "RESO", "ROUTE", "RESO", "FREQ", "DRIVE" };
        for (int k = 0; k < 7; ++k) { a.text (jx[k], 540, n1[k], 6); a.in (r1[k], jx[k], 571); }
        a.text (50, 624, "IN", 7); a.in ("in1", 50, 656); a.text (120, 624, "V/OCT", 6); a.in ("voct1", 120, 656);
        a.text (193, 624, "1", 8); a.out ("out1", 193, 656); a.text (262, 624, "MAIN", 7); a.out ("main", 262, 656);
        a.text (335, 624, "2", 8); a.out ("out2", 335, 656);
        a.text (405, 624, "V/OCT", 6); a.in ("voct2", 405, 656); a.text (475, 624, "IN", 7); a.in ("in2", 475, 656);
    }
    void reset() override { f[0].reset(); f[1].reset(); }
    void process (int n) override
    {
        const bool link = p (PLink) > 0.5f, in2Own = isConnected (12);
        for (int i = 0; i < n; ++i)
        {
            const float route = c01 (p (PRoute) + in (5)[i] * p (PRt));   // 0 seriell, 0.5 getrennt, 1 parallel
            const float cut1 = p (PFreq1) * 10.0f + in (3)[i] * p (PF1) * 4.0f + in (10)[i];
            const float cut2 = (link ? cut1 + (p (PFreq2) - 0.5f) * 6.0f : p (PFreq2) * 10.0f) + in (7)[i] * p (PF2) * 4.0f + in (11)[i];
            float y[2];
            for (int k = 0; k < 2; ++k)
            {
                float x = in (k == 0 ? 9 : 12)[i];
                if (k == 1)
                {
                    const float series = c01 (1.0f - route * 2.0f);
                    if (! in2Own) x = in (9)[i];
                    x += (y[0] - x) * series;
                }
                const float drive = 1.0f + 6.0f * c01 (p (k == 0 ? PDrive1 : PDrive2) + in (k == 0 ? 2 : 8)[i] * p (k == 0 ? PDAtt1 : PDAtt2));
                const float res = c01 (p (k == 0 ? PRes1 : PRes2) + in (k == 0 ? 4 : 6)[i] * p (k == 0 ? PR1 : PR2));
                const float mode = c01 (p (k == 0 ? PMode1 : PMode2) + in (k)[i] * p (k == 0 ? PMAtt1 : PMAtt2)) * 2.0f;
                float lp, bp, hp;
                f[k].process (std::tanh (x * drive), 16.0f * std::exp2 (k == 0 ? cut1 : cut2), 0.6f + res * res * 40.0f, sampleRate, lp, bp, hp);
                const float v = mode < 1.0f ? lp + (bp - lp) * mode : bp + (hp - bp) * (mode - 1.0f);
                y[k] = std::tanh (v);
            }
            out (0)[i] = y[0];
            out (2)[i] = y[1];
            const float par = c01 (route * 2.0f - 1.0f);
            out (1)[i] = y[1] + y[0] * par;
        }
    }
private:
    Svf f[2];
};
} // namespace

void registerExtraModules2 (std::vector<ModuleType>& list)
{
    auto add = [&list] (const char* id, const char* name, const char* cat, auto factory)
    {
        list.push_back ({ id, name, cat, [factory]() { return std::unique_ptr<Module> (factory()); } });
    };
    add ("x_funcpair",   "Dual Function Generator", "Modulation", [] { return new DualFunction(); });
    add ("x_donut_a",    "FM Donut",                "Sources",    [] { return new DonutA(); });
    add ("x_donut_b",    "FM Donut III",            "Sources",    [] { return new DonutB(); });
    add ("x_morphtable", "Piston Table",            "Sources",    [] { return new MorphTable(); });
    add ("x_tides",      "Tidal Modulator",         "Modulation", [] { return new Tidal(); });
    add ("x_blades",     "Dual Multimode Filter",   "Filters",    [] { return new DualFilter(); });
}
} // namespace mod
