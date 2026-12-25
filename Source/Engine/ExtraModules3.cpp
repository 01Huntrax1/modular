/*
    Weitere Module (Paket 4a): zwei komplexe Oszillatoren und eine Koffer-Synth-Stimme im Westcoast-Stil.
    Nur die Anordnung der Bedienelemente folgt Vorbildern; Grafik, Namen und DSP sind eigene Näherungen.
*/
#include "ModuleFactory.h"
#include "PanelHelpers.h"
#include "PlayBlocks.h"

#include <array>
#include <vector>

namespace mod
{
namespace
{
using namespace blocks;
using namespace panels;

constexpr uint32_t kBlue = 0xff1c7fc4, kSilver = 0xffdcdde1, kDark = 0xff1a1a1e, kRed = 0xffc02830, kGreen = 0xff2f8a45;

struct PanelMod : public Module
{
    using Module::Module;
    const PanelLayout* customPanel() const override { return &panel; }
    PanelLayout panel;

    void kn (const char* id, const char* name, float lo, float hi, float def, const char* unit = "", float skew = 0.0f)
    {
        addParam (ParamInfo::knob (id, name, lo, hi, def, unit, skew));
    }
    void k01 (const char* id, const char* name, float def) { kn (id, name, 0.0f, 1.0f, def); }
    void bi (const char* id, const char* name, float def = 0.0f) { kn (id, name, -1.0f, 1.0f, def); }
    void sw (const char* id, const char* name, juce::StringArray items, int def = 0) { addParam (ParamInfo::choice (id, name, items, def)); }
    void offOn (const char* id, const char* name, int def = 0) { sw (id, name, { "Off", "On" }, def); }
    int sel (int i) const { return (int) std::lround (p (i)); }
};

inline void box (Abs& a, int x0, int x1, int y0, int y1)
{
    a.hline (x0, x1, y0); a.hline (x0, x1, y1); a.vline (x0, y0, y1); a.vline (x1, y0, y1);
}

/** Sinus mit Faltung: fold erhoeht die Obertoene, sym verschiebt (geradzahlige), order mischt eine zweite Stufe. */
inline float shapeTimbre (float s, float fold, float sym, float order)
{
    const float x = s * (1.0f + fold * 4.0f) + sym * 0.8f;
    const float a = std::sin (x * 1.5707963f);
    const float b = std::sin (a * (1.5707963f + fold * 3.0f));
    return a + (b - a) * order - std::sin (sym * 0.8f * 1.5707963f) * 0.5f;
}

/** Schlanker Hochpass gegen Gleichanteil. */
struct DcBlock
{
    float x1 = 0.0f, y1 = 0.0f;
    float process (float x) { y1 = x - x1 + 0.995f * y1; x1 = x; return y1; }
    void reset() { x1 = y1 = 0.0f; }
};

// ================================================================ Komplexer Wellenformgenerator (analog)
class ComplexWave : public PanelMod
{
public:
    enum P { Control, Range, Shape, Lock, Am, Pm, Tm, Tune220, LockGain, ModFreq, ModFine, ModFm, ModCv, Index, IdxCv,
             PriFreq, PriFine, PriFm, PriCv, Sym, Order, Timbre, TimbCv };
    enum In { IModFm, IModCv, IModKb, IIdx, ILock, IPriFm, IPriCv, IPriKb, ITimb };
    enum Out { OModTri, OModCvOut, OSigA, OSigB, OSine, OSquare, OFinalA, OFinalB };

    ComplexWave() : PanelMod ("x_cwg")
    {
        addInput ("modfm", "Mod FM"); addInput ("modcv", "Mod CV"); addInput ("modkb", "Mod Keyboard"); addInput ("idx", "Index CV");
        addInput ("lockin", "Lock In"); addInput ("prifm", "FM"); addInput ("pricv", "CV"); addInput ("prikb", "Keyboard (1V/Oct)"); addInput ("timbre", "Timbre CV");
        addOutput ("modtri", "Mod Tri"); addOutput ("modcvout", "Mod CV"); addOutput ("siga", "Mod Signal"); addOutput ("sigb", "Mod Signal 2");
        addOutput ("sine", "Sine"); addOutput ("square", "Square"); addOutput ("finala", "Final"); addOutput ("finalb", "Final 2");

        sw ("control", "Control", { "Remote", "Both", "Local" }, 1);
        sw ("range", "Range", { "Low", "High", "Autotune" }, 1);
        sw ("shape", "Waveshape", { "Saw", "Square", "Triangle" }, 2);
        offOn ("lock", "Phase Lock"); offOn ("am", "Amplitude Mod"); offOn ("pm", "Pitch Mod"); offOn ("tm", "Timbre Mod"); offOn ("tune220", "Tune 220 Hz");
        k01 ("lockgain", "Lock Gain", 0.5f);
        kn ("modfreq", "Mod Frequency", 27.5f, 7040.0f, 220.0f, "Hz", 440.0f);
        bi ("modfine", "Mod Fine"); bi ("modfmamt", "Mod FM Amount"); bi ("modcvamt", "Mod CV Amount");
        k01 ("index", "Mod Index", 0.3f); bi ("idxamt", "Index CV Amount");
        kn ("freq", "Pitch", 27.5f, 7040.0f, 261.63f, "Hz", 440.0f);
        bi ("fine", "Fine"); bi ("fmamt", "FM Amount"); bi ("cvamt", "CV Amount");
        k01 ("sym", "Symmetry", 0.0f); k01 ("order", "Order", 0.0f); k01 ("timbreknob", "Timbre", 0.0f); bi ("timbreamt", "Timbre CV Amount");
        build();
    }

    void reset() override { mo.reset(); po.reset(); lockEdge = {}; dc.reset(); }

    void process (int n) override
    {
        const bool remoteOk = sel (Control) != 2, localOk = sel (Control) != 0;
        const bool low = sel (Range) == 0, lock = sel (Lock) == 1;
        const bool am = sel (Am) == 1, pm = sel (Pm) == 1, tm = sel (Tm) == 1;
        const float modBase = p (ModFreq) * std::exp2 (p (ModFine) / 12.0f) / (low ? 110.0f : 1.0f);   // Low: 0,25 bis 64 Hz
        const float priBase = (sel (Tune220) == 1 || sel (Range) == 2 ? 220.0f : p (PriFreq)) * std::exp2 (p (PriFine) / 12.0f);

        for (int i = 0; i < n; ++i)
        {
            const float kbm = remoteOk ? in (IModKb)[i] : 0.0f, kbp = remoteOk ? in (IPriKb)[i] : 0.0f;
            const float local = localOk || ! isConnected (IPriKb) ? 1.0f : 0.0f;
            const float fm = modBase * std::exp2 (kbm + in (IModCv)[i] * p (ModCv) * 3.0f) + in (IModFm)[i] * p (ModFm) * 2000.0f;
            float ms, mt, mw, mq;
            mo.tick (std::max (0.0f, fm), sampleRate, 0.5f, false, ms, mt, mw, mq);
            const float modSig = sel (Shape) == 0 ? mw : sel (Shape) == 1 ? mq : mt;
            out (OModTri)[i] = mt;
            out (OModCvOut)[i] = modSig * 0.5f + 0.5f;
            out (OSigA)[i] = modSig; out (OSigB)[i] = -modSig;

            const float idx = clampv (p (Index) + in (IIdx)[i] * p (IdxCv), 0.0f, 1.0f);
            const float base = local > 0.0f ? priBase : 261.63f;
            float f = base * std::exp2 (kbp + in (IPriCv)[i] * p (PriCv) * 3.0f + (pm ? modSig * idx * 3.0f : 0.0f));
            f += in (IPriFm)[i] * p (PriFm) * 2000.0f;

            bool sync = false;
            if (lock)
            {
                if (isConnected (ILock)) sync = lockEdge.rising (in (ILock)[i] * (0.2f + p (LockGain) * 2.0f));
                else sync = mo.wrapped;
            }
            float s, t, w, q;
            po.tick (std::max (0.0f, f), sampleRate, 0.5f, sync, s, t, w, q);
            out (OSine)[i] = s;
            out (OSquare)[i] = q;

            const float timb = clampv (p (Timbre) + in (ITimb)[i] * p (TimbCv) + (tm ? modSig * idx * 0.5f : 0.0f), 0.0f, 1.0f);
            float y = dc.process (shapeTimbre (s, timb, p (Sym), p (Order)));
            if (am) y *= 1.0f - idx * (0.5f - 0.5f * modSig);
            out (OFinalA)[i] = y;
            out (OFinalB)[i] = -y;
        }
    }

private:
    void build()
    {
        Abs a (panel, 30, 2);
        panel.dials = 1;
        a.text (458, 16, "PROGRAMMABLE COMPLEX WAVEFORM GENERATOR", 8);
        box (a, 2, 298, 32, 146); box (a, 302, 448, 32, 146); box (a, 452, 758, 32, 146); box (a, 762, 912, 32, 350);
        a.out ("modtri", 32, 72); a.out ("modcvout", 108, 70); a.out ("siga", 186, 72); a.out ("sigb", 258, 72);
        a.text (32, 106, "TRI", 6); a.text (108, 106, "C.V.", 6); a.text (222, 106, "SIGNAL", 6); a.text (150, 130, "MODULATION  OSC. OUTPUTS", 7);
        a.text (362, 54, "REM / BOTH / LOCAL", 6); a.rotary ("control", 414, 84, 40, kSilver); a.text (372, 130, "CONTROL", 7);
        a.out ("sine", 495, 70); a.out ("square", 573, 70); a.out ("finala", 650, 70); a.out ("finalb", 718, 70);
        a.text (495, 104, "SINE", 6); a.text (573, 104, "SQUARE", 6); a.text (684, 104, "FINAL", 6); a.text (604, 130, "PRINCIPAL OSC. OUTPUTS", 7);
        box (a, 2, 130, 150, 260); box (a, 134, 298, 150, 260);
        a.text (32, 184, "LOW HIGH", 6); a.rotary ("range", 88, 198, 40, kBlue); a.text (60, 244, "RANGE", 7);
        a.rotary ("shape", 254, 196, 40, kBlue); a.text (196, 186, "SAW SQR TRI", 6); a.text (208, 244, "WAVESHAPE", 7);
        box (a, 302, 448, 150, 350);
        a.text (352, 184, "PHASE LOCK", 6); a.lever ("lock", 418, 162, 202, true);
        a.text (352, 232, "AMPL. MOD", 6); a.lever ("am", 418, 214, 254, true);
        a.text (352, 280, "PITCH MOD", 6); a.lever ("pm", 418, 262, 302, true);
        a.text (352, 328, "TIMBRE MOD", 6); a.lever ("tm", 418, 312, 352, true);
        box (a, 452, 586, 150, 260); box (a, 590, 758, 150, 260);
        a.text (494, 176, "TUNE AT 220", 6); a.lever ("tune220", 551, 164, 204, true); a.text (508, 244, "AUTOTUNE", 7);
        a.in ("lockin", 632, 202); a.text (626, 168, "INPUT", 6); a.knob ("lockgain", 718, 198, 54, kBlue, kSilver); a.text (712, 160, "GAIN", 6); a.text (672, 244, "PHASE LOCK", 7);
        a.knob ("sym", 845, 132, 60, kBlue, kSilver); a.text (800, 58, "SYMMETRY", 6); a.text (784, 166, "EVEN", 6); a.text (884, 166, "ODD", 6);
        a.knob ("order", 846, 272, 60, kBlue, kSilver); a.text (822, 224, "ORDER", 6); a.text (790, 308, "LOW", 6); a.text (884, 308, "HIGH", 6);
        a.text (838, 336, "HARMONICS", 7);
        box (a, 2, 298, 264, 724); box (a, 302, 448, 354, 724); box (a, 452, 758, 264, 724); box (a, 762, 912, 354, 724);
        a.knob ("modfreq", 110, 396, 160, kBlue, kSilver); a.knob ("modfine", 250, 298, 56, kBlue, kSilver);
        a.text (110, 508, "FREQUENCY (Hz)", 7);
        a.knob ("modfmamt", 55, 594, 90, kBlue, kSilver); a.knob ("modcvamt", 175, 594, 90, kBlue, kSilver);
        a.in ("modfm", 65, 685); a.in ("modcv", 175, 685); a.in ("modkb", 255, 685);
        a.text (24, 685, "F.M.", 6); a.text (120, 700, "C.V.", 6); a.text (260, 630, "KEYBOARD", 6);
        a.knob ("index", 372, 428, 90, kBlue, kSilver); a.text (374, 508, "MOD. INDEX", 7);
        a.knob ("idxamt", 372, 594, 90, kBlue, kSilver); a.in ("idx", 372, 685); a.text (322, 685, "C.V.", 6);
        a.knob ("freq", 594, 396, 164, kBlue, kSilver); a.knob ("fine", 722, 298, 56, kBlue, kSilver);
        a.text (590, 508, "PITCH (Hz)", 7);
        a.knob ("fmamt", 515, 594, 90, kBlue, kSilver); a.knob ("cvamt", 636, 594, 90, kBlue, kSilver);
        a.in ("prifm", 524, 685); a.in ("pricv", 636, 685); a.in ("prikb", 718, 685);
        a.text (480, 685, "F.M.", 6); a.text (588, 700, "C.V.", 6); a.text (722, 630, "KEYBOARD", 6);
        a.knob ("timbreknob", 838, 428, 96, kBlue, kSilver); a.text (836, 508, "TIMBRE", 7);
        a.knob ("timbreamt", 840, 594, 96, kBlue, kSilver); a.in ("timbre", 840, 685); a.text (796, 685, "C.V.", 6);
    }

    Vco mo, po;
    EdgeDetector lockEdge;
    DcBlock dc;
};

// ================================================================ Komplexer Wellenformgenerator (digital)
class DigitalWave : public PanelMod
{
public:
    enum P { Remote, Sync, Index, IdxAmt, ModType, Range, ModTrack, PriTrack, Timbre, TimbAmt, Sym, Order, Shape,
             MFreq, MFm, MCv, PFreq, PFm, PCv };
    enum In { IIdx, ITimb, ISym, IOrder, IMFm, IMCv, IShape, IPFm, IPCv };
    enum Out { OCv, OModSine, OModSquare, OPriA, OPriB };

    DigitalWave() : PanelMod ("x_dwg")
    {
        addInput ("idx", "Index CV"); addInput ("timbre", "Timbre CV"); addInput ("sym", "Symmetry CV"); addInput ("order", "High Order CV");
        addInput ("mfm", "Mod FM"); addInput ("mcv", "Mod CV (1V/Oct)"); addInput ("shape", "Waveshape CV"); addInput ("pfm", "FM"); addInput ("pcv", "CV (1V/Oct)");
        addOutput ("cv", "Mod CV"); addOutput ("modsine", "Mod Sine"); addOutput ("modsquare", "Mod Square"); addOutput ("outa", "Principal"); addOutput ("outb", "Principal Inv");

        offOn ("remote", "Remote Enable");
        sw ("sync", "Sync", { "Note On", "Hard", "Soft" }, 0);
        k01 ("index", "Mod Index", 0.2f); bi ("idxamt", "Index CV Amount");
        sw ("modtype", "Mod Type", { "Amplitude", "Timbre", "Pitch" }, 1);
        sw ("range", "Mod Range", { "Track", "High", "Low" }, 1);
        offOn ("mtrack", "Mod Keyboard"); offOn ("ptrack", "Principal Keyboard", 1);
        k01 ("timbreknob", "Timbre", 0.2f); bi ("timbreamt", "Timbre CV Amount");
        k01 ("symknob", "Symmetry", 0.0f); k01 ("orderknob", "High Order", 0.0f); k01 ("wshape", "Waveshape", 0.0f);
        kn ("mfreq", "Mod Frequency", 27.5f, 7040.0f, 110.0f, "Hz", 440.0f);
        k01 ("mfmamt", "Mod FM Amount", 0.0f); bi ("mcvamt", "Mod CV Amount", 1.0f);
        kn ("pfreq", "Frequency", 27.5f, 7040.0f, 261.63f, "Hz", 440.0f);
        k01 ("pfmamt", "FM Amount", 0.0f); bi ("pcvamt", "CV Amount", 1.0f);
        build();
    }

    void reset() override { mo.reset(); po.reset(); midi.reset(); dc.reset(); gateWas = false; }

    void process (int n) override
    {
        std::array<MidiEv, 64> events;
        const int numEv = collectMidi (ctx, n, events);
        int ev = 0;
        const bool remote = sel (Remote) == 1;

        for (int i = 0; i < n; ++i)
        {
            while (ev < numEv && events[(size_t) ev].pos <= i) midi.handle (events[(size_t) ev++]);
            const float kb = remote ? ((float) midi.note - 60.0f) / 12.0f + midi.bend / 6.0f : 0.0f;
            const bool newNote = remote && midi.gate && ! gateWas;
            gateWas = midi.gate;

            float fm = p (MFreq) * std::exp2 (in (IMCv)[i] * p (MCv) + (sel (ModTrack) == 1 ? kb : 0.0f));
            if (sel (Range) == 2) fm /= 110.0f;
            float fp = p (PFreq) * std::exp2 (in (IPCv)[i] * p (PCv) + (sel (PriTrack) == 1 ? kb : 0.0f));
            if (sel (Range) == 0) fm *= fp / 261.63f;
            fm += in (IMFm)[i] * p (MFm) * 2000.0f;

            float ms, mt, mw, mq;
            mo.tick (std::max (0.0f, fm), sampleRate, 0.5f, newNote && sel (Sync) == 0, ms, mt, mw, mq);
            out (OCv)[i] = ms * 0.5f + 0.5f;
            out (OModSine)[i] = ms;
            out (OModSquare)[i] = mq;

            const float idx = clampv (p (Index) + in (IIdx)[i] * p (IdxAmt), 0.0f, 1.0f);
            const int type = sel (ModType);
            if (type == 2) fp *= std::exp2 (ms * idx * 3.0f);
            fp += in (IPFm)[i] * p (PFm) * 2000.0f;
            bool sync = newNote && sel (Sync) == 0;
            if (sel (Sync) == 1) sync = mo.wrapped;
            if (sel (Sync) == 2) sync = mo.wrapped && po.ph > 0.5;
            float s, t, w, q;
            po.tick (std::max (0.0f, fp), sampleRate, 0.5f, sync, s, t, w, q);

            const float shp = clampv (p (Shape) + in (IShape)[i], 0.0f, 1.0f);
            const float wave = shp < 0.5f ? s + (t - s) * shp * 2.0f : t + (q - t) * (shp - 0.5f) * 2.0f;
            const float timb = clampv (p (Timbre) + in (ITimb)[i] * p (TimbAmt) + (type == 1 ? ms * idx * 0.6f : 0.0f), 0.0f, 1.0f);
            float y = dc.process (shapeTimbre (wave, timb, clampv (p (Sym) + in (ISym)[i], 0.0f, 1.0f),
                                               clampv (p (Order) + in (IOrder)[i], 0.0f, 1.0f)));
            if (type == 0) y *= 1.0f - idx * (0.5f - 0.5f * ms);
            out (OPriA)[i] = y;
            out (OPriB)[i] = -y;
        }
    }

private:
    void build()
    {
        Abs a (panel, 15, 2);
        panel.dials = 1;
        a.text (232, 14, "COMPLEX WAVEFORM GENERATOR", 7);
        a.out ("cv", 40, 62); a.out ("modsine", 103, 62); a.out ("modsquare", 164, 62); a.out ("outa", 358, 62); a.out ("outb", 424, 62);
        a.button ("remote", 285, 60, 44, false, kDark); a.text (236, 72, "REM", 6);
        box (a, 6, 200, 94, 160);
        a.text (74, 112, "MIDI SYNC", 6); a.rotary ("sync", 170, 126, 40, kDark);
        a.in ("idx", 40, 200); a.knob ("idxamt", 40, 282, 64, kBlue, kSilver);
        a.text (122, 174, "MODULATION INDEX", 6); a.knob ("index", 137, 263, 86, kBlue, kSilver);
        a.text (348, 112, "TIMBRE", 8);
        a.knob ("timbreknob", 271, 167, 84, kBlue, kSilver); a.knob ("timbreamt", 370, 172, 60, kBlue, kSilver); a.in ("timbre", 428, 126);
        a.knob ("symknob", 272, 272, 84, kBlue, kSilver); a.in ("sym", 295, 348); a.text (238, 354, "SYMMETRY", 6);
        a.knob ("orderknob", 390, 270, 84, kBlue, kSilver); a.in ("order", 425, 348); a.text (372, 354, "HI ORDER", 6);
        box (a, 6, 200, 322, 382);
        a.text (62, 354, "MOD TYPE", 6); a.rotary ("modtype", 170, 351, 40, kDark);
        box (a, 6, 270, 386, 724); box (a, 274, 456, 386, 724);
        a.text (58, 400, "MOD OSC", 7); a.button ("mtrack", 138, 408, 32, false, kDark);
        a.rotary ("range", 240, 418, 48, kGreen); a.text (230, 458, "RANGE", 6);
        a.knob ("mfreq", 90, 510, 108, kBlue, kSilver);
        a.text (322, 400, "PRINCIPAL OSC", 7); a.button ("ptrack", 423, 408, 32, false, kDark);
        a.knob ("pfreq", 370, 510, 108, kBlue, kSilver);
        a.knob ("mfmamt", 60, 633, 60, kBlue, kSilver); a.knob ("mcvamt", 148, 633, 60, kBlue, kSilver); a.knob ("wshape", 233, 633, 60, kBlue, kSilver);
        a.text (230, 576, "W'SHAPE", 6);
        a.in ("mfm", 62, 692); a.in ("mcv", 148, 692); a.in ("shape", 232, 692);
        a.knob ("pfmamt", 340, 633, 60, kBlue, kSilver); a.knob ("pcvamt", 423, 633, 60, kBlue, kSilver);
        a.in ("pfm", 335, 692); a.in ("pcv", 423, 692);
        a.text (26, 694, "FM", 6); a.text (112, 694, "CV", 6); a.text (300, 694, "FM", 6); a.text (388, 694, "CV", 6);
        a.text (232, 740, "WAVEFORM SOURCE  261", 7);
    }

    Vco mo, po;
    MonoMidi midi;
    DcBlock dc;
    bool gateWas = false;
};

// ================================================================ Koffer-Synth
class SuitcaseSynth : public PanelMod
{
public:
    enum P { PanelSw, Data, PageDn, PageUp, Seq1 /* ..Seq1+4 */, Att = Seq1 + 5, Sus, Dec,
             PeriodCv, Period, FreqCv, Freq, ModCvAmt, ModAmt, PitchCv, Pitch, TimbCv, Timb, L1Cv, L1, L2Cv, L2,
             Pulse1 /* ..+4 */, EnvMode = Pulse1 + 5, PulMode, ModRange, ModFine, ModType, Pol, Fine, WaveKnob, Gate2Src,
             TrigSrc, Stages, RndTrig, EnvTrig, PulTrig, ModKb, ModShape, Track, TimbShape, Gain, Gate1Mode, Gate2Mode,
             OutLevel, MonLevel, RevLevel, ChA, ChB };
    enum In { IInv, IPress, IPulse, IPitchCv, IPeriod, IFreqCv, IModCv, IPitch, ITimbCv, IL1, IL2, IAux };
    enum Out { OInv, OSeq, ORand, OEnv, OPress, OPulser, OPulserInv, OModOsc, OSeqGate, OEnvGate, OKbPitch, OKbGate, OEnvOut, OModCvOut, OMaster, OPhones };

    SuitcaseSynth() : PanelMod ("x_suitcase")
    {
        addInput ("inv", "Inverter In"); addInput ("press", "Pressure CV"); addInput ("pulse", "Pulse In"); addInput ("pitchcv", "Pitch CV (1V/Oct)");
        addInput ("periodcv", "Period CV"); addInput ("freqcv", "Mod Freq CV"); addInput ("modcv", "Mod Index CV"); addInput ("osccv", "Pitch Mod CV");
        addInput ("timbcv", "Timbre CV"); addInput ("l1cv", "Gate 1 CV"); addInput ("l2cv", "Gate 2 CV"); addInput ("aux", "Aux In");
        addOutput ("inv", "Inverter Out"); addOutput ("seq", "Sequencer"); addOutput ("rand", "Random"); addOutput ("env", "Envelope"); addOutput ("pressout", "Pressure");
        addOutput ("pulser", "Pulser"); addOutput ("pulserinv", "Pulser Inv"); addOutput ("modosc", "Mod Osc"); addOutput ("seqgate", "Seq Gate"); addOutput ("envgate", "Env Gate");
        addOutput ("kbpitch", "Keyboard Pitch"); addOutput ("kbgate", "Keyboard Gate"); addOutput ("envout", "Env Out"); addOutput ("modcvout", "Mod CV Out");
        addOutput ("master", "Master"); addOutput ("phones", "Phones");

        sw ("panel", "Program/Panel", { "Panel", "Program" }, 0);
        kn ("data", "Glide", 0.0f, 1.0f, 0.0f, "s", 0.2f);
        sw ("pagedn", "Octave Down", { "0", "1" }, 0); sw ("pageup", "Octave Up", { "0", "1" }, 0);
        const float sv[5] = { 0.2f, 0.45f, 0.25f, 0.6f, 0.75f };
        for (int i = 0; i < 5; ++i) addParam (ParamInfo::knob ("seq" + juce::String (i + 1), "Seq " + juce::String (i + 1), 0.0f, 1.0f, sv[i]));
        kn ("att", "Attack", 0.002f, 10.0f, 0.005f, "s", 0.2f); k01 ("sus", "Sustain", 0.7f); kn ("dec", "Decay", 0.002f, 10.0f, 0.4f, "s", 0.4f);
        bi ("periodamt", "Period CV Amount"); kn ("period", "Period", 0.002f, 10.0f, 0.25f, "s", 0.25f);
        bi ("freqamt", "Freq CV Amount"); kn ("mfreq", "Mod Frequency", 0.16f, 50.0f, 6.0f, "Hz", 5.0f);
        bi ("modamt", "Index CV Amount"); k01 ("modindex", "Mod Index", 0.0f);
        bi ("pitchamt", "Pitch CV Amount"); kn ("pitch", "Pitch", 55.0f, 1760.0f, 261.63f, "Hz", 311.0f);
        bi ("timbamt", "Timbre CV Amount"); k01 ("timbreknob", "Timbre", 0.3f);
        bi ("l1amt", "Gate 1 CV Amount", 1.0f); k01 ("level1", "Gate 1 Level", 0.0f);
        bi ("l2amt", "Gate 2 CV Amount", 1.0f); k01 ("level2", "Gate 2 Level", 0.0f);
        for (int i = 0; i < 5; ++i) sw (("p" + std::to_string (i + 1)).c_str(), ("Pulse " + std::to_string (i + 1)).c_str(), { "Off", "On" }, i % 2 == 0 ? 1 : 0);
        sw ("envmode", "Env Mode", { "Sustained", "Transient", "Off" }, 0);
        sw ("pulmode", "Pulser Mode", { "Triggered", "Off", "Free" }, 2);
        sw ("mrange", "Mod Range", { "High", "Mid", "Low" }, 2);
        bi ("mfine", "Mod Fine");
        sw ("mtype", "Modulation", { "Bal Ext", "AM Osc", "FM Osc" }, 1);
        sw ("pol", "Polarity", { "+", "-" }, 0);
        bi ("fine", "Fine"); k01 ("wave", "Waveform Balance", 0.5f);
        sw ("g2src", "Gate 2 Source", { "Aux", "Mod Osc" }, 0);
        sw ("trigsrc", "Sequencer Trigger", { "Keyboard", "Pulser", "Off/MIDI" }, 1);
        sw ("stages", "Stages", { "3", "4", "5" }, 2);
        sw ("rndtrig", "Random Trigger", { "Keyboard", "Pulser", "Sequencer" }, 2);
        sw ("envtrig", "Env Trigger", { "Keyboard", "Pulser", "Sequencer" }, 0);
        sw ("pultrig", "Pulser Trigger", { "Keyboard", "Self", "Sequencer" }, 1);
        offOn ("modkb", "Mod Keyboard"); sw ("mshape", "Mod Wave", { "Saw", "Square", "Triangle" }, 2);
        offOn ("track", "CV Tracking", 1); sw ("tshape", "Timbre Shape", { "Saw", "Square" }, 1);
        sw ("gain", "Aux Gain", { "Low", "High" }, 0);
        sw ("g1mode", "Gate 1 Mode", { "LPF", "Comb", "VCA" }, 1); sw ("g2mode", "Gate 2 Mode", { "LPF", "Comb", "VCA" }, 1);
        k01 ("outlevel", "Output Level", 0.7f); k01 ("monlevel", "Monitor Level", 0.7f); k01 ("revlevel", "Reverb Level", 0.15f);
        k01 ("cha", "Channel A", 0.8f); k01 ("chb", "Channel B", 0.6f);
        build();
    }

    void prepare (double sr) override
    {
        PanelMod::prepare (sr);
        const double times[4] = { 0.0297, 0.0371, 0.0411, 0.0437 };
        for (int k = 0; k < 4; ++k) comb[(size_t) k].assign ((size_t) (times[k] * sr) + 1, 0.0f);
        reset();
    }

    void reset() override
    {
        midi.reset(); env.reset(); mo.reset(); po.reset(); dc.reset();
        for (auto& c : comb) std::fill (c.begin(), c.end(), 0.0f);
        combPos = {}; combLp = {}; lpg1[0] = lpg1[1] = lpg2[0] = lpg2[1] = 0.0f;
        step = 0; pulPh = 1.0; pulRun = false; rnd = 0.5f; pitchZ = 0.0f;
        kbEdge = {}; pulEdge = {}; seqEdge = {}; rndEdge = {}; ptEdge = {};
    }

    void process (int n) override
    {
        std::array<MidiEv, 64> events;
        const int numEv = collectMidi (ctx, n, events);
        int ev = 0;
        const float oct = (float) (sel (PageUp) - sel (PageDn));
        const int stages = 3 + sel (Stages);
        const bool track = sel (Track) == 1;

        for (int i = 0; i < n; ++i)
        {
            while (ev < numEv && events[(size_t) ev].pos <= i) midi.handle (events[(size_t) ev++]);
            const bool kbGate = midi.gate || in (IPulse)[i] > 0.5f;
            const float kbTarget = ((float) midi.note - 60.0f) / 12.0f + midi.bend / 6.0f + oct;
            pitchZ = slewStep (pitchZ, kbTarget, p (Data), sampleRate);
            const float kbPitch = isConnected (IPitchCv) ? in (IPitchCv)[i] : pitchZ;
            const float press = isConnected (IPress) ? in (IPress)[i] : (midi.gate ? 1.0f : 0.0f);
            const bool kbHit = kbEdge.rising (kbGate ? 1.0f : 0.0f);

            // Taktgeber
            const int pm = sel (PulMode);
            const float seqV = p (Seq1 + step);
            const float period = clampv (p (Period) * std::exp2 (in (IPeriod)[i] * p (PeriodCv) * 4.0f), 0.001f, 20.0f);
            const bool seqPulse = sel (Pulse1 + step) == 1;
            const int pt = sel (PulTrig);
            const bool startPul = (pt == 0 && kbHit) || (pt == 2 && ptEdge.rising (seqGate));
            if (pm == 0 && startPul) { pulPh = 0.0; pulRun = true; }
            bool pulHit = false;
            if (pm == 2 || (pm == 0 && pulRun))
            {
                pulPh += 1.0 / ((double) period * sampleRate);
                if (pulPh >= 1.0)
                {
                    pulHit = true;
                    pulPh -= std::floor (pulPh);
                    if (pm == 0) { pulRun = pt == 1; }
                }
            }
            const float pulser = pm == 1 || (pm == 0 && ! pulRun) ? 0.0f : 1.0f - (float) pulPh;
            const bool pulGate = pulser > 0.5f;

            // Sequenzer
            const int ts = sel (TrigSrc);
            if (seqEdge.rising ((ts == 0 && kbGate) || (ts == 1 && (pulHit || (pm == 0 && pulGate))) ? 1.0f : 0.0f))
                step = (step + 1) % stages;
            step = std::min (step, stages - 1);
            seqGate = seqPulse && (ts == 1 ? pulGate : kbGate) ? 1.0f : 0.0f;

            // Zufall
            const int rt = sel (RndTrig);
            if (rndEdge.rising ((rt == 0 && kbGate) || (rt == 1 && pulGate) || (rt == 2 && seqGate > 0.5f) ? 1.0f : 0.0f))
                rnd = 0.5f + 0.5f * rng.white();

            // Huellkurve
            const int et = sel (EnvTrig), em = sel (EnvMode);
            const bool envGate = em != 2 && ((et == 0 && kbGate) || (et == 1 && pulGate) || (et == 2 && seqGate > 0.5f));
            const float e = env.process (envGate ? 1.0f : 0.0f, p (Att), p (Dec), em == 0 ? p (Sus) : 0.0f, p (Dec), 0.0f, sampleRate);

            // Modulationsoszillator
            float mf = p (Freq) * std::exp2 (p (ModFine) / 6.0f + in (IFreqCv)[i] * p (FreqCv) * 4.0f + (sel (ModKb) == 1 ? kbPitch : 0.0f));
            const int mr = sel (ModRange);
            mf *= mr == 0 ? 40.0f : mr == 1 ? 8.0f : 1.0f;
            float ms, mt, mw, mq;
            mo.tick (mf, sampleRate, 0.5f, false, ms, mt, mw, mq);
            float modSig = sel (ModShape) == 0 ? mw : sel (ModShape) == 1 ? mq : mt;
            if (sel (Pol) == 1) modSig = -modSig;
            const float index = clampv (p (ModAmt) + in (IModCv)[i] * p (ModCvAmt), 0.0f, 1.0f);
            const int mtype = sel (ModType);

            // Hauptoszillator
            float f = p (Pitch) * std::exp2 (p (Fine) / 12.0f + (track ? kbPitch : 0.0f) + in (IPitch)[i] * p (PitchCv) * 3.0f);
            if (mtype == 2) f *= std::exp2 (modSig * index * 3.0f);
            float s, t, w, q;
            po.tick (f, sampleRate, 0.5f, false, s, t, w, q);
            const float timb = clampv (p (Timb) + in (ITimbCv)[i] * p (TimbCv), 0.0f, 1.0f);
            const float other = sel (TimbShape) == 0 ? w : q;
            const float shaped = s + (other - s) * p (WaveKnob) * timb;
            float osc = dc.process (shapeTimbre (shaped, timb, 0.0f, 0.0f));
            if (mtype == 1) osc *= 1.0f - index * (0.5f - 0.5f * modSig);
            if (mtype == 0) osc += in (IAux)[i] * modSig * index;

            // Tiefpass-Gatter (ohne Kabel folgt die Huellkurve)
            const float auxIn = in (IAux)[i] * (sel (Gain) == 1 ? 4.0f : 1.0f);
            const float c1 = isConnected (IL1) ? in (IL1)[i] : e;
            const float c2 = isConnected (IL2) ? in (IL2)[i] : e;
            const float g1 = lpg (lpg1, osc, clampv (p (L1) + c1 * p (L1Cv), 0.0f, 1.0f), sel (Gate1Mode));
            const float g2 = lpg (lpg2, sel (Gate2Src) == 1 ? modSig : auxIn, clampv (p (L2) + c2 * p (L2Cv), 0.0f, 1.0f), sel (Gate2Mode));

            const float mix = g1 * p (ChA) + g2 * p (ChB);
            const float wet = reverb (mix);
            const float sum = mix + wet * p (RevLevel);

            out (OInv)[i] = -in (IInv)[i];
            out (OSeq)[i] = seqV;
            out (ORand)[i] = rnd;
            out (OEnv)[i] = e;
            out (OPress)[i] = press;
            out (OPulser)[i] = pulser;
            out (OPulserInv)[i] = 1.0f - pulser;
            out (OModOsc)[i] = modSig;
            out (OSeqGate)[i] = seqGate;
            out (OEnvGate)[i] = envGate ? 1.0f : 0.0f;
            out (OKbPitch)[i] = kbPitch;
            out (OKbGate)[i] = kbGate ? 1.0f : 0.0f;
            out (OEnvOut)[i] = e;
            out (OModCvOut)[i] = modSig * 0.5f + 0.5f;
            out (OMaster)[i] = std::tanh (sum * p (OutLevel) * 1.2f);
            out (OPhones)[i] = std::tanh (sum * p (MonLevel) * 1.2f);
        }
    }

private:
    float lpg (float (&z)[2], float x, float level, int mode)
    {
        if (mode == 2) return x * level * level;
        const float fc = 20.0f * std::pow (900.0f, level);
        const float g = 1.0f - std::exp (-kTwoPi * std::min (fc, (float) sampleRate * 0.45f) / (float) sampleRate);
        z[0] += g * (x - z[0]);
        z[1] += g * (z[0] - z[1]);
        return z[1] * (mode == 0 ? std::min (1.0f, level * 6.0f) : level);
    }

    float reverb (float x)
    {
        float sum = 0.0f;
        for (size_t k = 0; k < 4; ++k)
        {
            if (comb[k].empty()) return 0.0f;
            const float y = comb[k][combPos[k]];
            combLp[k] += 0.45f * (y - combLp[k]);
            comb[k][combPos[k]] = x + combLp[k] * 0.8f;
            combPos[k] = (combPos[k] + 1) % comb[k].size();
            sum += y;
        }
        return sum * 0.25f;
    }

    void build()
    {
        Abs a (panel, 80, 2);
        panel.dials = 1;
        const uint32_t cy = 0xffe8c52a, cg = 0xff2f8a45, co = 0xffd87a1e, cb = 0xff2448a8;
        // Kopfzeile
        a.text (158, 30, "SUITCASE SYNTH", 13);
        a.text (340, 20, "CONTROL", 7); a.text (460, 20, "INVERTER", 7); a.text (618, 20, "EXT INPUTS", 7); a.text (1420, 20, "PATCH BAY", 8); a.text (2240, 20, "ENIGMATIC", 9);
        a.hline (2, 2398, 40); a.hline (2, 2070, 206); a.vline (282, 4, 206); a.vline (400, 4, 206); a.vline (518, 4, 206); a.vline (718, 4, 206); a.vline (2072, 4, 716);
        a.lever ("panel", 308, 104, 146, true); a.text (356, 108, "PROG", 6); a.text (356, 140, "PANEL", 6);
        a.in ("inv", 458, 88); a.out ("inv", 458, 160); a.text (458, 122, "IN / OUT", 6);
        a.in ("press", 578, 88); a.in ("pulse", 578, 160); a.in ("pitchcv", 670, 124);
        a.text (564, 122, "PRESSURE CV", 6); a.text (640, 190, "PULSE", 6); a.text (672, 162, "PITCH CV", 6);
        // Steckfeld
        a.out ("seq", 770, 88); a.out ("rand", 770, 160); a.in ("periodcv", 860, 124);
        a.out ("env", 950, 88); a.out ("pressout", 950, 160); a.in ("freqcv", 1040, 124);
        a.out ("pulser", 1130, 88); a.out ("pulserinv", 1130, 160); a.in ("modcv", 1218, 124);
        a.out ("modosc", 1308, 88); a.out ("seqgate", 1308, 160); a.in ("osccv", 1397, 124);
        a.out ("envgate", 1487, 88); a.out ("kbpitch", 1487, 160); a.out ("kbgate", 1576, 88); a.in ("timbcv", 1576, 160);
        a.in ("l1cv", 1668, 160); a.in ("l2cv", 2030, 160);
        a.text (826, 58, "SEQUENCER", 6); a.text (1008, 58, "ENVELOPE", 6); a.text (1176, 58, "PULSER", 6);
        a.text (770, 192, "RANDOM", 6); a.text (950, 192, "PRESSURE", 6); a.text (1308, 58, "MOD OSC", 6); a.text (1488, 58, "ENV GATE", 6); a.text (1576, 58, "KB GATE", 6);
        a.text (1308, 192, "SEQ GATE", 6); a.text (1488, 192, "KB PITCH", 6);
        a.lever ("g1mode", 1807, 148, 196); a.lever ("g2mode", 1893, 148, 196);
        a.text (1850, 132, "LPF COMB VCA", 6); a.text (1752, 170, "GATE 1", 6); a.text (1950, 170, "GATE 2", 6);
        // Seitenfeld
        a.out ("modcvout", 2163, 88); a.text (2163, 132, "MOD CV OUT", 6);
        a.knob ("outlevel", 2190, 243, 90, kRed, kSilver); a.text (2146, 314, "OUTPUT LEVEL", 6);
        a.out ("master", 2272, 214); a.out ("phones", 2358, 214); a.text (2272, 250, "MASTER", 6); a.text (2358, 250, "PHONES", 6);
        a.knob ("monlevel", 2330, 366, 80, kBlue, kSilver); a.text (2160, 362, "MONITOR LEVEL", 6);
        a.knob ("revlevel", 2228, 453, 80, kBlue, kSilver); a.text (2340, 450, "REVERB LEVEL", 6);
        a.knob ("cha", 2332, 540, 86, kBlue, kSilver); a.text (2340, 596, "CH A", 6);
        a.knob ("chb", 2180, 638, 86, kBlue, kSilver); a.text (2180, 700, "CH B", 6);
        // Fader
        a.hline (2, 2070, 482);
        a.knob ("data", 66, 272, 80, kBlue, kSilver); a.text (82, 334, "GLIDE", 6);
        a.button ("pagedn", 45, 420, 40, true, kSilver); a.button ("pageup", 116, 420, 40, true, kSilver);
        a.text (45, 454, "OCT -", 6); a.text (116, 454, "OCT +", 6);
        const int sx[5] = { 213, 290, 365, 440, 515 };
        for (int k = 0; k < 5; ++k) a.fader ("seq" + juce::String (k + 1), sx[k], 240, 465, kSilver);
        a.text (365, 222, "SEQUENCER VOLTAGE LEVELS", 6);
        a.fader ("att", 605, 240, 465, cy); a.fader ("sus", 695, 240, 465, cy); a.fader ("dec", 770, 240, 465, cy);
        a.text (605, 222, "ATT", 6); a.text (695, 222, "SUST", 6); a.text (770, 222, "DEC", 6);
        struct F { const char* cv; const char* v; const char* n; int x0, x1; uint32_t c; };
        const F fs[7] = { { "periodamt", "period", "PERIOD", 861, 951, kSilver }, { "freqamt", "mfreq", "FREQ", 1041, 1130, cg },
                          { "modamt", "modindex", "MOD", 1219, 1308, cg }, { "pitchamt", "pitch", "PITCH", 1397, 1487, kRed },
                          { "timbamt", "timbreknob", "TIMBRE", 1576, 1667, kRed }, { "l1amt", "level1", "LEVEL 1", 1757, 1848, kSilver },
                          { "l2amt", "level2", "LEVEL 2", 1938, 2029, kSilver } };
        for (const auto& f : fs)
        {
            a.fader (f.cv, f.x0, 240, 465, f.c); a.fader (f.v, f.x1, 240, 465, f.c);
            a.text (f.x0, 222, "CV", 6); a.text (f.x1, 222, f.n, 6);
        }
        for (int x : { 172, 562, 817, 997, 1176, 1355, 1532, 1714, 1894 }) a.vline (x, 208, 480);
        // Schalterfeld
        a.text (280, 492, "SEQUENTIAL VOLTAGE SOURCE", 7); a.text (690, 492, "ENVELOPE GENERATOR", 7); a.text (906, 492, "PULSER", 7);
        a.text (1175, 492, "MODULATION OSCILLATOR", 7); a.text (1532, 492, "COMPLEX OSCILLATOR", 7); a.text (1892, 492, "DUAL LOW PASS GATE", 7);
        for (int x : { 560, 817, 997, 1355, 1714 }) a.vline (x, 482, 716);
        a.hline (2, 1714, 610);
        const int px[5] = { 45, 148, 250, 362, 468 };
        a.text (280, 516, "PULSE SEQUENCE", 6);
        for (int k = 0; k < 5; ++k) { a.text (px[k] - 24, 536, juce::String (k + 1), 7); a.lever ("p" + juce::String (k + 1), px[k], 538, 584, true); }
        auto sw3 = [&a] (const char* id, const char* n, int x, int y) { a.text (x + 30, y - 44, n, 6); a.rotary (id, x, y, 44, kDark); };
        sw3 ("envmode", "MODE SELECT", 604, 560); sw3 ("pulmode", "MODE", 858, 560); sw3 ("mrange", "RANGE", 1040, 560);
        a.knob ("mfine", 1165, 558, 80, kGreen, kSilver); sw3 ("mtype", "MODULATION", 1250, 560);
        sw3 ("pol", "POL", 1397, 560); a.knob ("fine", 1495, 556, 80, kRed, kSilver); a.knob ("wave", 1666, 556, 86, kRed, kSilver);
        sw3 ("g2src", "GATE 2 SOURCE", 1921, 574);
        sw3 ("trigsrc", "TRIGGER SOURCE", 45, 668); sw3 ("stages", "STAGES", 262, 668); sw3 ("rndtrig", "RANDOM TRIG", 360, 668);
        sw3 ("envtrig", "TRIG SELECT", 604, 668); sw3 ("pultrig", "TRIG SELECT", 858, 668); sw3 ("modkb", "KEYBOARD", 1040, 668);
        sw3 ("mshape", "WAVESHAPE", 1250, 668); sw3 ("track", "CV TRACKING", 1397, 668); sw3 ("tshape", "TIMBRE", 1577, 668);
        a.in ("aux", 1760, 668); a.lever ("gain", 1850, 646, 690, true); a.out ("envout", 1985, 668);
        a.text (1760, 628, "AUX IN", 6); a.text (1850, 628, "GAIN", 6); a.text (1985, 628, "ENV OUT", 6);
    }

    MonoMidi midi;
    Adsr env;
    Vco mo, po;
    DcBlock dc;
    Rng rng;
    EdgeDetector kbEdge, pulEdge, seqEdge, rndEdge, ptEdge;
    std::array<std::vector<float>, 4> comb;
    std::array<size_t, 4> combPos {};
    std::array<float, 4> combLp {};
    float lpg1[2] = { 0, 0 }, lpg2[2] = { 0, 0 };
    int step = 0;
    double pulPh = 1.0;
    bool pulRun = false;
    float rnd = 0.5f, pitchZ = 0.0f, seqGate = 0.0f;
};
} // namespace

void registerExtraModules3 (std::vector<ModuleType>& list)
{
    auto add = [&list] (const char* id, const char* name, const char* cat, auto factory)
    {
        list.push_back ({ id, name, cat, [factory]() { return std::unique_ptr<Module> (factory()); } });
    };
    add ("x_cwg", "Complex Waveform 259", "Sources", [] { return new ComplexWave(); });
    add ("x_dwg", "Complex Waveform 261", "Sources", [] { return new DigitalWave(); });
    add ("x_suitcase", "Suitcase Synth", "Semi-Modular", [] { return new SuitcaseSynth(); });
}
} // namespace mod
