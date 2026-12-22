/*
    Semi-modulare Desktop-Synths (Kategorie "Semi-Modular"), eigene Implementierungen mit eigenen
    Frontplatten. Vorbild sind fuenf bekannte 60-HP-Geraete; die Namen sind bewusst abgewandelt
    (Herstellernamen und Modellbezeichnungen sind Marken):

      Mama-32      monophoner Synth mit Sequencer (VCO, Mixer, Ladder-Filter, LFO, EG, Patchfeld)
      DFM Drummer  perkussiver Synth mit 8-Step-Sequencer, zwei VCOs, FM, Noise
      Subharmonix  zwei VCOs mit je zwei Subharmonischen, zwei 4-Step-Sequencer, vier Rhythmusteiler
      Spectravoice Vocoder / Filterbank mit 10 Baendern
      Labyrinx     generative Sequencer (Schieberegister) fuer zwei parallele Stimmen

    Layout: wie bei den Geraeten 60 HP breit und 3 HE hoch (900 x 380 Pixel im Rack), Bedienelemente in
    der Groesse des restlichen Racks (58-Pixel-Zellen, 3 Pixel pro Millimeter).
*/

#include "ModuleFactory.h"
#include "Dsp.h"
#include "DspBlocks.h"
#include "MidiUtil.h"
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

// ===========================================================================
// Hilfen
// ===========================================================================

/** Monophone MIDI-Notenverwaltung (letzte Taste hat Vorrang). */
struct MonoMidi
{
    std::vector<int> stack;
    int note = 60;
    bool gate = false;
    float bend = 0.0f;

    MonoMidi() { stack.reserve (128); }
    void reset() { stack.clear(); note = 60; gate = false; bend = 0.0f; }

    void handle (const MidiEv& e)
    {
        const int type = e.status & 0xF0;
        if (type == 0x90 && e.d2 > 0)
        {
            stack.erase (std::remove (stack.begin(), stack.end(), (int) e.d1), stack.end());
            stack.push_back (e.d1);
            note = e.d1;
            gate = true;
        }
        else if (type == 0x80 || (type == 0x90 && e.d2 == 0))
        {
            stack.erase (std::remove (stack.begin(), stack.end(), (int) e.d1), stack.end());
            if (stack.empty()) gate = false; else note = stack.back();
        }
        else if (type == 0xE0)
            bend = ((float) (e.d1 | (e.d2 << 7)) - 8192.0f) / 8192.0f;
        else if (type == 0xB0 && (e.d1 == 123 || e.d1 == 120))
        {
            stack.clear();
            gate = false;
        }
    }
};

/** Schrittgeber: interner Takt (BPM) oder externer Takt, mit Swing. */
struct StepClock
{
    double acc = 0.0;
    long long since = 1LL << 40;      // Samples seit dem letzten Schritt
    double period = 12000.0;
    bool odd = false;
    EdgeDetector ext;

    void reset() { acc = 1.0; since = 1LL << 40; odd = false; ext = {}; }

    /** @return true, wenn in diesem Sample ein Schritt faellig ist. */
    bool tick (bool extPatched, float extIn, float bpm, float stepsPerBeat, float swing, bool run, double sr)
    {
        bool fire = false;
        if (extPatched)
        {
            fire = ext.rising (extIn) && run;
        }
        else if (run)
        {
            const double rate = (double) bpm / 60.0 * (double) stepsPerBeat;   // Schritte pro Sekunde
            acc += rate / sr;
            const double len = odd ? 1.0 - (double) swing * 0.33 : 1.0 + (double) swing * 0.33;
            if (acc >= len) { acc -= len; fire = true; }
        }
        if (fire)
        {
            if (since < (1LL << 39)) period = 0.8 * period + 0.2 * (double) since;
            since = 0;
            odd = ! odd;
        }
        else if (since < (1LL << 39))
            ++since;
        return fire;
    }

    bool gateOn (float frac) const { return (double) since < (double) frac * period; }
};

/** Perkussive Huellkurve: linearer Anstieg, exponentieller Abfall. */
struct PercEnv
{
    float v = 0.0f;
    bool rising = false;

    void reset() { v = 0.0f; rising = false; }
    void trig() { rising = true; }

    float tick (float attack, float decay, double sr)
    {
        if (rising)
        {
            v += 1.0f / (std::max (0.0003f, attack) * (float) sr);
            if (v >= 1.0f) { v = 1.0f; rising = false; }
        }
        else
            v *= 1.0f - 4.6f / (std::max (0.003f, decay) * (float) sr);
        return v;
    }
};

/** Quantisierung einer Halbtonzahl auf eine Tonleiter (0 = aus, 1 chrom., 2 Dur, 3 Moll, 4 Pentatonik, 5 Ganzton). */
inline float quantiseSemis (float st, int scale)
{
    static const int major[] = { 0, 2, 4, 5, 7, 9, 11 };
    static const int minor[] = { 0, 2, 3, 5, 7, 8, 10 };
    static const int penta[] = { 0, 2, 4, 7, 9 };
    static const int whole[] = { 0, 2, 4, 6, 8, 10 };
    const int* tab = nullptr;
    int n = 0;
    switch (scale)
    {
        case 0: return st;
        case 1: return std::round (st);
        case 2: tab = major; n = 7; break;
        case 3: tab = minor; n = 7; break;
        case 4: tab = penta; n = 5; break;
        default: tab = whole; n = 6; break;
    }
    const int s = (int) std::lround (st);
    const int octave = floorDiv (s, 12);
    const int rem = floorMod (s, 12);
    int best = tab[0];
    int bestD = 99;
    for (int i = 0; i < n; ++i)
    {
        const int d = std::abs (tab[i] - rem);
        if (d < bestD) { bestD = d; best = tab[i]; }
    }
    if (std::abs (12 - rem) < bestD) return (float) (octave * 12 + 12);
    return (float) (octave * 12 + best);
}

// ===========================================================================
// Mama-32: monophoner Synth mit 16-Step-Sequencer
// ===========================================================================
class Mama32 : public Module
{
public:
    static constexpr int kSteps = 16;
    enum P { LfoRate, LfoWave, Glide, Freq, Pw, WaveSel, ModAmt, ModDest, ModSrc,
             MixVco, MixNoise, Cutoff, Res, VcfAmt, VcfSrc, VcfPol, VcfMode,
             Attack, Decay, Sustain, Volume, VcaMode,
             Tempo, Swing, Length, GateLen, Run, StepBase };
    enum In { IPitch, IGate, ILinFm, IExpFm, IPwm, IMixVco, IMixExt, ICutoff, IRes, IVca, ILfoRate, IClock, IRun, IReset };
    enum Out { OVco, OPulse, ONoise, OLfoTri, OLfoSq, OEg, OMix, OVcf, OPitch, OGate, OOut };

    Mama32() : Module ("mama32")
    {
        static const char* ins[] = { "pitch", "gate", "linfm", "expfm", "pwm", "mixvco", "mixext", "cutoff", "res", "vca", "lforate", "clock", "run", "reset" };
        static const char* inN[] = { "Pitch", "Gate", "Lin FM", "Exp FM", "PWM", "VCO In", "Ext In", "Cutoff", "Res", "VCA", "LFO Hz", "Clock", "Run", "Reset" };
        for (int i = 0; i < 14; ++i) addInput (ins[i], inN[i]);
        static const char* outs[] = { "vco", "pulse", "noise", "lfotri", "lfosq", "eg", "mix", "vcf", "pitch", "gate", "out" };
        static const char* outN[] = { "VCO", "Pulse", "Noise", "LFO Tri", "LFO Sq", "EG", "Mix", "VCF", "Pitch", "Gate", "Out" };
        for (int i = 0; i < 11; ++i) addOutput (outs[i], outN[i]);

        addParam (ParamInfo::knob ("lforate", "Rate", 0.05f, 60.0f, 3.0f, "Hz", 4.0f));
        addParam (ParamInfo::choice ("lfowave", "LFO", { "Triangle", "Square" }, 0));
        addParam (ParamInfo::knob ("glide", "Glide", 0.0f, 1.5f, 0.0f, "s", 0.3f));
        addParam (ParamInfo::knob ("freq", "Freq", -12.0f, 12.0f, 0.0f, "st"));
        addParam (ParamInfo::knob ("pw", "Width", 0.05f, 0.95f, 0.5f));
        addParam (ParamInfo::choice ("wave", "Wave", { "Saw", "Pulse" }, 0));
        addParam (ParamInfo::knob ("modamt", "Mod", 0.0f, 1.0f, 0.0f));
        addParam (ParamInfo::choice ("moddest", "Dest", { "Pitch", "PWM" }, 0));
        addParam (ParamInfo::choice ("modsrc", "Source", { "LFO", "EG" }, 0));
        addParam (ParamInfo::knob ("mixvco", "VCO", 0.0f, 1.0f, 0.8f));
        addParam (ParamInfo::knob ("mixnoise", "Noise", 0.0f, 1.0f, 0.0f));
        addParam (ParamInfo::knob ("cutoff", "Cutoff", 20.0f, 18000.0f, 900.0f, "Hz", 800.0f));
        addParam (ParamInfo::knob ("res", "Reso", 0.0f, 1.0f, 0.3f));
        addParam (ParamInfo::knob ("vcfamt", "Mod", 0.0f, 1.0f, 0.4f));
        addParam (ParamInfo::choice ("vcfsrc", "Source", { "EG", "LFO" }, 0));
        addParam (ParamInfo::choice ("vcfpol", "Polarity", { "+", "-" }, 0));
        addParam (ParamInfo::choice ("vcfmode", "Mode", { "LP", "HP" }, 0));
        addParam (ParamInfo::knob ("attack", "Attack", 0.001f, 5.0f, 0.003f, "s", 0.3f));
        addParam (ParamInfo::knob ("decay", "Decay", 0.005f, 8.0f, 0.4f, "s", 0.5f));
        addParam (ParamInfo::toggle ("sustain", "Sustain", false));
        addParam (ParamInfo::knob ("volume", "Volume", 0.0f, 1.0f, 0.8f));
        addParam (ParamInfo::choice ("vcamode", "VCA", { "EG", "Drone" }, 0));
        addParam (ParamInfo::knob ("tempo", "Tempo", 20.0f, 300.0f, 120.0f, "bpm", 100.0f));
        addParam (ParamInfo::knob ("swing", "Swing", 0.0f, 1.0f, 0.0f));
        addParam (ParamInfo::knob ("length", "Length", 1.0f, (float) kSteps, 16.0f, "", 0.0f, 1.0f));
        addParam (ParamInfo::knob ("gatelen", "Gate", 0.05f, 0.95f, 0.5f));
        addParam (ParamInfo::toggle ("run", "Run", false));
        static const int pattern[kSteps] = { 0, 0, 3, 0, 5, 3, 7, 5, 0, 0, 3, 0, 10, 7, 5, 3 };
        for (int i = 0; i < kSteps; ++i)
            addParam (ParamInfo::knob ("s" + juce::String (i + 1), juce::String (i + 1), -24.0f, 24.0f, (float) pattern[i], "st", 0.0f, 1.0f));

        buildPanel();
    }

    const PanelLayout* customPanel() const override { return &panel; }

    void reset() override
    {
        vco.reset(); env.reset(); lad.reset(); hp1.reset(); hp2.reset(); midi.reset(); clk.reset();
        lfoPh = 0.0; step = -1; pitchZ = 0.0f; ctrlRun = false; edReset = {}; edRun = {};
    }

    void process (int n) override
    {
        std::array<MidiEv, 64> events;
        const int numEv = collectMidi (ctx, n, events);
        int ev = 0;

        const bool pitchPatched = isConnected (IPitch), gatePatched = isConnected (IGate);
        const bool extClock = isConnected (IClock);
        const float sr = (float) sampleRate;
        const bool lfoSquare = p (LfoWave) > 0.5f;
        const bool toPwm = p (ModDest) > 0.5f, modEg = p (ModSrc) > 0.5f;
        const bool vcfLfo = p (VcfSrc) > 0.5f;
        const float pol = p (VcfPol) > 0.5f ? -1.0f : 1.0f;
        const bool hpMode = p (VcfMode) > 0.5f;
        const bool drone = p (VcaMode) > 0.5f;
        const int len = juce::jlimit (1, kSteps, (int) std::lround (p (Length)));
        const float res = p (Res);

        for (int i = 0; i < n; ++i)
        {
            while (ev < numEv && events[(size_t) ev].pos <= i) midi.handle (events[(size_t) ev++]);

            // --- Sequencer / Transport
            if (edRun.rising (in (IRun)[i])) ctrlRun = ! ctrlRun;
            const bool run = p (Run) > 0.5f || ctrlRun;
            if (edReset.rising (in (IReset)[i])) step = -1;
            const bool fire = clk.tick (extClock, in (IClock)[i], p (Tempo), 4.0f, p (Swing), run, sampleRate);
            if (fire) { step = (step + 1) % len; }
            if (! run && ! extClock) step = -1;
            const bool seqActive = step >= 0 && (run || extClock);

            // --- Pitch & Gate
            float notePitch;
            bool gate;
            if (seqActive)
            {
                notePitch = p (StepBase + step) / 12.0f;
                gate = clk.gateOn (p (GateLen));
            }
            else
            {
                notePitch = ((float) midi.note - 60.0f) / 12.0f + midi.bend * 2.0f / 12.0f;
                gate = midi.gate;
            }
            const float pitchV = pitchPatched ? in (IPitch)[i] : (pitchZ = slewStep (pitchZ, notePitch, p (Glide), sampleRate));
            const bool gateNow = gatePatched ? in (IGate)[i] > 0.5f : gate;
            out (OPitch)[i] = pitchV;
            out (OGate)[i] = gateNow ? 1.0f : 0.0f;

            // --- LFO
            lfoPh += (double) clampv (p (LfoRate) * std::exp2 (in (ILfoRate)[i]), 0.01f, 200.0f) / sampleRate;
            lfoPh -= std::floor (lfoPh);
            const float tri = 1.0f - 4.0f * std::abs ((float) lfoPh - 0.5f);
            const float sq = lfoPh < 0.5 ? 1.0f : -1.0f;
            const float lfo = lfoSquare ? sq : tri;
            out (OLfoTri)[i] = tri;
            out (OLfoSq)[i] = sq;

            // --- EG
            const float sus = p (Sustain) > 0.5f ? 1.0f : 0.0f;
            const float e = env.process (gateNow ? 1.0f : 0.0f, p (Attack), p (Decay), sus, p (Decay), 0.0f, sampleRate);
            out (OEg)[i] = e;

            // --- VCO
            const float modSrcV = modEg ? e : lfo;
            const float pitchMod = toPwm ? 0.0f : modSrcV * p (ModAmt) * 2.0f;
            const float f = octToHz (pitchV + p (Freq) / 12.0f + pitchMod + in (IExpFm)[i] + in (ILinFm)[i] * 0.25f);
            const float pw = p (Pw) + (toPwm ? modSrcV * p (ModAmt) * 0.4f : 0.0f) + in (IPwm)[i] * 0.4f;
            float s, t, w, q;
            vco.tick (f, sampleRate, pw, false, s, t, w, q);
            out (OVco)[i] = w;
            out (OPulse)[i] = q;
            const float noise = rng.white();
            out (ONoise)[i] = noise;

            // --- Mixer
            const float vcoSel = p (WaveSel) > 0.5f ? q * 0.8f : w;
            const float mix = (vcoSel + in (IMixVco)[i]) * p (MixVco) + (noise * 0.7f + in (IMixExt)[i]) * p (MixNoise);
            out (OMix)[i] = mix;

            // --- Filter
            const float vcfMod = (vcfLfo ? lfo : e) * pol * p (VcfAmt) * 5.0f;
            const float fc = clampv (p (Cutoff) * std::exp2 (vcfMod + in (ICutoff)[i] * 2.0f), 15.0f, 0.45f * sr);
            const float rs = clampv (res + in (IRes)[i] * 0.3f, 0.0f, 1.0f);
            float filt;
            if (! hpMode) filt = lad.process (mix, fc, rs, 1.0f, sampleRate);
            else
            {
                float lp, bp, h1, h2;
                hp1.process (mix, fc, 0.7f, sampleRate, lp, bp, h1);
                hp2.process (h1, fc, 0.6f + rs * 5.0f, sampleRate, lp, bp, h2);
                filt = h2;
            }
            out (OVcf)[i] = filt;

            // --- VCA
            const float amp = isConnected (IVca) ? in (IVca)[i] : (drone ? 1.0f : e);
            out (OOut)[i] = filt * amp * p (Volume);
        }
    }

private:
    void buildPanel();

    PanelLayout panel;
    Vco vco;
    Adsr env;
    Ladder lad;
    Svf hp1, hp2;
    Rng rng;
    MonoMidi midi;
    StepClock clk;
    EdgeDetector edReset, edRun;
    double lfoPh = 0.0;
    float pitchZ = 0.0f;
    int step = -1;
    bool ctrlRun = false;
};

void Mama32::buildPanel()
{
    panels::Abs a (panel, 60, 3);
    a.text (260, 722, "MAMA-32", 18); a.text (560, 722, "SEMI-MODULAR MONO SYNTH", 8);
    a.text (125, 33, "FREQUENCY", 7); a.knob ("freq", 125, 105, 104, 0xffd9d9de, 0xff17171b);
    a.text (465, 33, "PULSE WIDTH", 7); a.knob ("pw", 465, 105, 104, 0xffd9d9de, 0xff17171b);
    a.text (642, 38, "MIX", 7); a.knob ("mixvco", 642, 108, 100, 0xffd9d9de, 0xff17171b);
    a.text (850, 38, "CUTOFF", 7); a.knob ("cutoff", 850, 108, 100, 0xffd9d9de, 0xff17171b);
    a.text (1062, 38, "RESONANCE", 7); a.knob ("res", 1062, 108, 100, 0xffd9d9de, 0xff17171b);
    a.text (1342, 38, "VOLUME", 7); a.knob ("volume", 1342, 108, 100, 0xffd9d9de, 0xff17171b);
    a.text (125, 210, "GLIDE", 7); a.knob ("glide", 125, 280, 100, 0xffd9d9de, 0xff17171b);
    a.text (470, 213, "VCO MOD AMOUNT", 7); a.knob ("modamt", 470, 283, 100, 0xffd9d9de, 0xff17171b);
    a.text (1163, 213, "VCF MOD AMOUNT", 7); a.knob ("vcfamt", 1163, 283, 100, 0xffd9d9de, 0xff17171b);
    a.text (238, 385, "TEMPO", 7); a.knob ("tempo", 238, 455, 100, 0xffd9d9de, 0xff17171b);
    a.text (470, 385, "LFO RATE", 7); a.knob ("lforate", 470, 455, 100, 0xffd9d9de, 0xff17171b);
    a.text (818, 388, "ATTACK", 7); a.knob ("attack", 818, 458, 100, 0xffd9d9de, 0xff17171b);
    a.text (1165, 388, "DECAY", 7); a.knob ("decay", 1165, 458, 100, 0xffd9d9de, 0xff17171b);
    a.text (1340, 388, "NOISE LEVEL", 7); a.knob ("mixnoise", 1340, 458, 100, 0xffd9d9de, 0xff17171b);
    a.text (300, 66, "PULSE", 6); a.lever ("wave", 300, 80, 128, true); a.text (300, 142, "SAW", 6);
    a.text (298, 240, "EG", 6); a.lever ("modsrc", 298, 254, 302, true); a.text (298, 316, "LFO", 6);
    a.text (645, 242, "PWM", 6); a.lever ("moddest", 645, 256, 304, true); a.text (645, 318, "PITCH", 6);
    a.text (817, 242, "HIGH PASS", 6); a.lever ("vcfmode", 817, 256, 304, true); a.text (817, 318, "LOW PASS", 6);
    a.text (990, 242, "EG", 6); a.lever ("vcfsrc", 990, 256, 304, false); a.text (990, 318, "LFO", 6);
    a.text (1335, 242, "+", 6); a.lever ("vcfpol", 1335, 256, 304, false); a.text (1335, 318, "-", 6);
    a.text (645, 412, "SQUARE", 6); a.lever ("lfowave", 645, 426, 474, true); a.text (645, 488, "TRI", 6);
    a.text (1198, 68, "DRONE", 6); a.lever ("vcamode", 1198, 82, 130, true); a.text (1198, 144, "EG", 6);
    a.text (990, 414, "SUSTAIN", 6); a.button ("sustain", 990, 450, 44, false, 0xffb8b8bc);
    a.text (411, 606, "RUN / STOP", 6); a.button ("run", 411, 640, 40, false, 0xffb8b8bc);
    a.text (233, 538, "LENGTH", 6); a.knob ("length", 233, 572, 40, 0xff17171b, 0xffd9d9de);
    a.text (411, 538, "GATE LEN", 6); a.knob ("gatelen", 411, 572, 40, 0xff17171b, 0xffd9d9de);
    a.text (233, 611, "SWING", 6); a.knob ("swing", 233, 645, 40, 0xff17171b, 0xffd9d9de);
    for (int i = 0; i < kSteps; ++i)
    {
        const int x = 737 + (i % 8) * 89, y = i < 8 ? 570 : 650;
        a.text (x, y - 34, juce::String (i + 1), 6);
        a.knob ("s" + juce::String (i + 1), x, y, 40, 0xff17171b, 0xffd9d9de);
    }
    a.vline (1442, 20, 740); a.text (1618, 22, "IN / OUT", 8);
    a.text (1497, 58, "EXT AUDIO", 6); a.in ("mixext", 1497, 98);
    a.text (1578, 58, "MIX VCO", 6); a.in ("mixvco", 1578, 98);
    a.text (1659, 58, "VCA CV", 6); a.in ("vca", 1659, 98);
    a.text (1737, 58, "VCA", 6); a.out ("out", 1737, 98);
    a.text (1497, 138, "NOISE", 6); a.out ("noise", 1497, 178);
    a.text (1578, 138, "VCF CUTOFF", 6); a.in ("cutoff", 1578, 178);
    a.text (1659, 138, "VCF RES", 6); a.in ("res", 1659, 178);
    a.text (1737, 138, "VCF", 6); a.out ("vcf", 1737, 178);
    a.text (1497, 220, "1V/OCT", 6); a.in ("pitch", 1497, 260);
    a.text (1578, 220, "LIN FM", 6); a.in ("linfm", 1578, 260);
    a.text (1659, 220, "SAW", 6); a.out ("vco", 1659, 260);
    a.text (1737, 220, "PULSE", 6); a.out ("pulse", 1737, 260);
    a.text (1497, 299, "VCO MOD", 6); a.in ("expfm", 1497, 339);
    a.text (1578, 299, "LFO RATE", 6); a.in ("lforate", 1578, 339);
    a.text (1659, 299, "LFO TRI", 6); a.out ("lfotri", 1659, 339);
    a.text (1737, 299, "LFO SQ", 6); a.out ("lfosq", 1737, 339);
    a.text (1497, 378, "PWM", 6); a.in ("pwm", 1497, 418);
    a.text (1737, 378, "VC MIX", 6); a.out ("mix", 1737, 418);
    a.text (1497, 458, "GATE", 6); a.in ("gate", 1497, 498);
    a.text (1578, 458, "EG", 6); a.out ("eg", 1578, 498);
    a.text (1497, 540, "TEMPO", 6); a.in ("clock", 1497, 580);
    a.text (1578, 540, "RUN/STOP", 6); a.in ("run", 1578, 580);
    a.text (1659, 540, "RESET", 6); a.in ("reset", 1659, 580);
    a.text (1737, 540, "KB", 6); a.out ("pitch", 1737, 580);
    a.text (1737, 620, "GATE", 6); a.out ("gate", 1737, 660);
}

// ===========================================================================
// DFM Drummer: perkussiver Synth mit 8-Step-Sequencer
// ===========================================================================
class DrummerSynth : public Module
{
public:
    static constexpr int kSteps = 8;
    enum P { Tempo, SeqPitch, Run, Trigger,
             V1Freq, V1Eg, V1Wave, V2Freq, V2Eg, V2Wave, VcoDecay, Fm12, Sync,
             MixV1, MixV2, MixNoise, Volume,
             Cutoff, Res, VcfAmt, VcfDecay, VcfMode,
             VcaAttack, VcaDecay,
             PitchBase, VelBase = PitchBase + kSteps };
    enum In { ITrig, IReset, IV1, IV2, ICutoff, IVca, IDecay, IExt };
    enum Out { OSeqPitch, OVel, OTrig, OV1, OV2, ONoise, OVcf, OOut };

    DrummerSynth() : Module ("dfmdrum")
    {
        static const char* ins[] = { "trig", "reset", "v1", "v2", "cutoff", "vca", "decay", "ext" };
        static const char* inN[] = { "Trig", "Reset", "VCO 1", "VCO 2", "Cutoff", "VCA", "Decay", "Ext" };
        for (int i = 0; i < 8; ++i) addInput (ins[i], inN[i]);
        static const char* outs[] = { "seqpitch", "vel", "trigout", "v1", "v2", "noise", "vcf", "out" };
        static const char* outN[] = { "Seq Pitch", "Velocity", "Trig", "VCO 1", "VCO 2", "Noise", "VCF", "Out" };
        for (int i = 0; i < 8; ++i) addOutput (outs[i], outN[i]);

        addParam (ParamInfo::knob ("tempo", "Tempo", 20.0f, 300.0f, 110.0f, "bpm", 100.0f));
        addParam (ParamInfo::knob ("seqpitch", "Seq Pitch", 0.0f, 1.0f, 0.5f));
        addParam (ParamInfo::toggle ("run", "Run", true));
        addParam (ParamInfo::toggle ("trigger", "Trigger", false));
        addParam (ParamInfo::knob ("v1freq", "Freq", -36.0f, 36.0f, -12.0f, "st"));
        addParam (ParamInfo::knob ("v1eg", "EG Amt", 0.0f, 1.0f, 0.4f));
        addParam (ParamInfo::choice ("v1wave", "Wave", { "Tri", "Saw", "Sq" }, 0));
        addParam (ParamInfo::knob ("v2freq", "Freq", -36.0f, 36.0f, -5.0f, "st"));
        addParam (ParamInfo::knob ("v2eg", "EG Amt", 0.0f, 1.0f, 0.3f));
        addParam (ParamInfo::choice ("v2wave", "Wave", { "Tri", "Saw", "Sq" }, 1));
        addParam (ParamInfo::knob ("vcodecay", "VCO Decay", 0.005f, 3.0f, 0.15f, "s", 0.3f));
        addParam (ParamInfo::knob ("fm12", "FM 1>2", 0.0f, 1.0f, 0.0f));
        addParam (ParamInfo::toggle ("sync", "Sync", false));
        addParam (ParamInfo::knob ("mixv1", "VCO 1", 0.0f, 1.0f, 0.8f));
        addParam (ParamInfo::knob ("mixv2", "VCO 2", 0.0f, 1.0f, 0.5f));
        addParam (ParamInfo::knob ("mixnoise", "Noise", 0.0f, 1.0f, 0.1f));
        addParam (ParamInfo::knob ("volume", "Volume", 0.0f, 1.0f, 0.8f));
        addParam (ParamInfo::knob ("cutoff", "Cutoff", 20.0f, 18000.0f, 1500.0f, "Hz", 800.0f));
        addParam (ParamInfo::knob ("res", "Reso", 0.0f, 1.0f, 0.3f));
        addParam (ParamInfo::knob ("vcfamt", "Mod", 0.0f, 1.0f, 0.4f));
        addParam (ParamInfo::knob ("vcfdecay", "Decay", 0.005f, 3.0f, 0.2f, "s", 0.3f));
        addParam (ParamInfo::choice ("vcfmode", "Mode", { "LP", "HP" }, 0));
        addParam (ParamInfo::knob ("vcaattack", "Attack", 0.0003f, 0.5f, 0.001f, "s", 0.01f));
        addParam (ParamInfo::knob ("vcadecay", "Decay", 0.01f, 3.0f, 0.3f, "s", 0.3f));
        static const int pitches[kSteps] = { 0, 0, 7, 0, 5, 0, 12, 3 };
        static const float vels[kSteps] = { 1.0f, 0.5f, 0.8f, 0.5f, 1.0f, 0.4f, 0.7f, 0.6f };
        for (int i = 0; i < kSteps; ++i)
            addParam (ParamInfo::knob ("p" + juce::String (i + 1), "P" + juce::String (i + 1), -12.0f, 12.0f, (float) pitches[i], "st", 0.0f, 1.0f));
        for (int i = 0; i < kSteps; ++i)
            addParam (ParamInfo::knob ("v" + juce::String (i + 1), "V" + juce::String (i + 1), 0.0f, 1.0f, vels[i]));

        buildPanel();
    }

    const PanelLayout* customPanel() const override { return &panel; }

    void reset() override
    {
        v1.reset(); v2.reset(); lad.reset(); hp1.reset(); hp2.reset(); clk.reset(); step = -1;
        eVco.reset(); eVcf.reset(); eVca.reset(); edTrig = {}; edReset = {}; edBtn = {}; vel = 0.0f;
    }

    void process (int n) override
    {
        const float sr = (float) sampleRate;
        const bool extTrig = isConnected (ITrig);
        const bool hpMode = p (VcfMode) > 0.5f;
        const bool sync = p (Sync) > 0.5f;
        const int w1 = (int) p (V1Wave), w2 = (int) p (V2Wave);

        for (int i = 0; i < n; ++i)
        {
            if (edReset.rising (in (IReset)[i])) step = -1;
            bool fire = clk.tick (extTrig, in (ITrig)[i], p (Tempo), 4.0f, 0.0f, p (Run) > 0.5f, sampleRate);
            if (edBtn.rising (p (Trigger))) fire = true;
            if (fire)
            {
                step = (step + 1) % kSteps;
                vel = p (VelBase + step);
                eVco.trig(); eVcf.trig(); eVca.trig();
                trigPulse.trigger (sampleRate);
            }
            const int st = step < 0 ? 0 : step;
            const float seqSt = p (PitchBase + st) * (p (SeqPitch) * 2.0f);
            out (OSeqPitch)[i] = seqSt / 12.0f;
            out (OVel)[i] = vel;
            out (OTrig)[i] = trigPulse.process() ? 1.0f : 0.0f;

            const float decayMul = std::exp2 (in (IDecay)[i]);
            const float eV = eVco.tick (0.0005f, p (VcoDecay) * decayMul, sampleRate);
            const float eF = eVcf.tick (0.0005f, p (VcfDecay) * decayMul, sampleRate);
            const float eA = eVca.tick (p (VcaAttack), p (VcaDecay) * decayMul, sampleRate);

            // Oszillatoren: Sequenzerhoehe und Huellkurve wirken auf die Tonhoehe
            const float base = seqSt / 12.0f;
            const float f1 = octToHz (base + p (V1Freq) / 12.0f + eV * p (V1Eg) * 3.0f + in (IV1)[i]);
            float s1, t1, saw1, q1;
            v1.tick (f1, sampleRate, 0.5f, false, s1, t1, saw1, q1);
            const float o1 = w1 == 0 ? t1 : (w1 == 1 ? saw1 : q1 * 0.8f);

            const float fm = o1 * p (Fm12) * 2.0f;
            const float f2 = octToHz (base + p (V2Freq) / 12.0f + eV * p (V2Eg) * 3.0f + in (IV2)[i] + fm);
            float s2, t2, saw2, q2;
            v2.tick (f2, sampleRate, 0.5f, sync && v1.wrapped, s2, t2, saw2, q2);
            const float o2 = w2 == 0 ? t2 : (w2 == 1 ? saw2 : q2 * 0.8f);

            const float noise = rng.white();
            out (OV1)[i] = o1;
            out (OV2)[i] = o2;
            out (ONoise)[i] = noise;

            const float mix = o1 * p (MixV1) + o2 * p (MixV2) + (noise * 0.7f + in (IExt)[i]) * p (MixNoise);

            const float fc = clampv (p (Cutoff) * std::exp2 (eF * p (VcfAmt) * 5.0f + in (ICutoff)[i] * 2.0f), 15.0f, 0.45f * sr);
            float filt;
            if (! hpMode) filt = lad.process (mix, fc, p (Res), 1.0f, sampleRate);
            else
            {
                float lp, bp, h1, h2;
                hp1.process (mix, fc, 0.7f, sampleRate, lp, bp, h1);
                hp2.process (h1, fc, 0.6f + p (Res) * 5.0f, sampleRate, lp, bp, h2);
                filt = h2;
            }
            out (OVcf)[i] = filt;

            const float amp = isConnected (IVca) ? in (IVca)[i] : eA * vel;
            out (OOut)[i] = filt * amp * p (Volume) * 1.5f;
        }
    }

private:
    void buildPanel();

    PanelLayout panel;
    Vco v1, v2;
    Ladder lad;
    Svf hp1, hp2;
    StepClock clk;
    PercEnv eVco, eVcf, eVca;
    EdgeDetector edTrig, edReset, edBtn;
    PulseGen trigPulse;
    Rng rng;
    int step = -1;
    float vel = 0.0f;
};

void DrummerSynth::buildPanel()
{
    panels::Abs a (panel, 60, 3);
    a.text (260, 722, "DFM DRUMMER", 18); a.text (560, 722, "SEMI-MODULAR PERCUSSION SYNTH", 8);
    a.text (90, 70, "VCO DECAY", 7); a.knob ("vcodecay", 90, 138, 96, 0xffd9d9de, 0xff17171b);
    a.text (348, 70, "VCO 1 EG AMOUNT", 7); a.knob ("v1eg", 348, 138, 96, 0xffd9d9de, 0xff17171b);
    a.text (520, 58, "VCO 1 FREQUENCY", 7); a.knob ("v1freq", 520, 138, 120, 0xffd9d9de, 0xff17171b);
    a.text (90, 262, "1>2 FM AMOUNT", 7); a.knob ("fm12", 90, 330, 96, 0xffd9d9de, 0xff17171b);
    a.text (348, 262, "VCO 2 EG AMOUNT", 7); a.knob ("v2eg", 348, 330, 96, 0xffd9d9de, 0xff17171b);
    a.text (520, 250, "VCO 2 FREQUENCY", 7); a.knob ("v2freq", 520, 330, 120, 0xffd9d9de, 0xff17171b);
    a.text (1017, 66, "CUTOFF", 7); a.knob ("cutoff", 1017, 136, 100, 0xffd9d9de, 0xff17171b);
    a.text (1190, 66, "RESONANCE", 7); a.knob ("res", 1190, 136, 100, 0xffd9d9de, 0xff17171b);
    a.text (1455, 66, "VOLUME", 7); a.knob ("volume", 1455, 136, 100, 0xffd9d9de, 0xff17171b);
    a.text (925, 261, "VCF DECAY", 7); a.knob ("vcfdecay", 925, 331, 100, 0xffd9d9de, 0xff17171b);
    a.text (1096, 261, "VCF EG AMOUNT", 7); a.knob ("vcfamt", 1096, 331, 100, 0xffd9d9de, 0xff17171b);
    a.text (1455, 261, "VCA DECAY", 7); a.knob ("vcadecay", 1455, 331, 100, 0xffd9d9de, 0xff17171b);
    a.text (252, 445, "TEMPO", 7); a.knob ("tempo", 252, 515, 100, 0xffd9d9de, 0xff17171b);
    a.text (228, 104, "SEQ PITCH", 6); a.knob ("seqpitch", 228, 140, 44, 0xff17171b, 0xffd9d9de);
    a.text (766, 71, "VCO 1 LEVEL", 6); a.knob ("mixv1", 766, 108, 46, 0xff17171b, 0xffd9d9de);
    a.text (766, 199, "NOISE LEVEL", 6); a.knob ("mixnoise", 766, 236, 46, 0xff17171b, 0xffd9d9de);
    a.text (766, 328, "VCO 2 LEVEL", 6); a.knob ("mixv2", 766, 365, 46, 0xff17171b, 0xffd9d9de);
    a.text (1322, 99, "VCA ATTACK", 6); a.knob ("vcaattack", 1322, 138, 50, 0xff17171b, 0xffd9d9de);
    a.text (654, 102, "VCO 1 WAVE", 6); a.rotary ("v1wave", 654, 140, 48, 0xff17171b);
    a.text (654, 292, "VCO 2 WAVE", 6); a.rotary ("v2wave", 654, 330, 48, 0xff17171b);
    a.text (884, 100, "HP", 6); a.lever ("vcfmode", 884, 114, 162, true); a.text (884, 176, "LP", 6);
    a.text (230, 296, "HARD SYNC", 6); a.button ("sync", 230, 330, 40, false, 0xffb8b8bc);
    a.text (103, 475, "TRIGGER", 6); a.button ("trigger", 103, 515, 52, false, 0xffb8b8bc);
    a.text (210, 596, "RUN / STOP", 6); a.button ("run", 210, 636, 52, false, 0xffd9473a);
    a.text (412, 498, "PITCH", 6); a.text (405, 640, "VELOCITY", 6);
    for (int i = 0; i < kSteps; ++i)
    {
        const int x = 465 + i * 141 + (i > 0 ? 1 : 0);
        a.text (x, 442, juce::String (i + 1), 9);
        a.knob ("p" + juce::String (i + 1), x, 498, 48, 0xff17171b, 0xffd9d9de);
        a.knob ("v" + juce::String (i + 1), x, 640, 48, 0xff17171b, 0xffd9d9de);
    }
    a.vline (1535, 20, 740); a.text (1650, 30, "IN / OUT", 8);
    a.text (1575, 58, "TRIGGER", 6); a.in ("trig", 1575, 98);
    a.text (1653, 58, "VCA CV", 6); a.in ("vca", 1653, 98);
    a.text (1733, 58, "VCA", 6); a.out ("out", 1733, 98);
    a.text (1575, 138, "RESET", 6); a.in ("reset", 1575, 178);
    a.text (1653, 138, "VCA DECAY", 6); a.in ("decay", 1653, 178);
    a.text (1733, 138, "NOISE", 6); a.out ("noise", 1733, 178);
    a.text (1575, 218, "EXT AUDIO", 6); a.in ("ext", 1575, 258);
    a.text (1653, 218, "CUTOFF", 6); a.in ("cutoff", 1653, 258);
    a.text (1733, 218, "VCF", 6); a.out ("vcf", 1733, 258);
    a.text (1575, 298, "VCO 1 CV", 6); a.in ("v1", 1575, 338);
    a.text (1653, 298, "VCO 2 CV", 6); a.in ("v2", 1653, 338);
    a.text (1733, 298, "VCO 1", 6); a.out ("v1", 1733, 338);
    a.text (1733, 378, "VCO 2", 6); a.out ("v2", 1733, 418);
    a.text (1733, 458, "VELOCITY", 6); a.out ("vel", 1733, 498);
    a.text (1733, 538, "TRIGGER", 6); a.out ("trigout", 1733, 578);
    a.text (1733, 620, "PITCH", 6); a.out ("seqpitch", 1733, 660);
}

// ===========================================================================
// Subharmonix: polyrhythmischer Synth mit Subharmonischen
// ===========================================================================
class Subharmonix : public Module
{
public:
    enum P { Tempo, V1Freq, Sub1, Sub2, V2Freq, Sub3, Sub4,
             MixV1, MixS1, MixS2, MixV2, MixS3, MixS4,
             Cutoff, Res, VcfAmt, VcfA, VcfD, VcaA, VcaD, Level,
             Quant,
             Seq1 = 22, Seq2 = 26, Div1 = 30, Asg1 = 34 };
    enum In { IClock, IReset, IV1, IV2, ICutoff, IVca };
    enum Out { OSeq1, OSeq2, ORhy1, ORhy2, ORhy3, ORhy4, OV1, OV2, OMix, OOut };

    Subharmonix() : Module ("subharmonix")
    {
        static const char* ins[] = { "clock", "reset", "v1", "v2", "cutoff", "vca" };
        static const char* inN[] = { "Clock", "Reset", "VCO 1", "VCO 2", "Cutoff", "VCA" };
        for (int i = 0; i < 6; ++i) addInput (ins[i], inN[i]);
        static const char* outs[] = { "seq1", "seq2", "rhy1", "rhy2", "rhy3", "rhy4", "v1", "v2", "mix", "out" };
        static const char* outN[] = { "Seq 1", "Seq 2", "Rhythm 1", "Rhythm 2", "Rhythm 3", "Rhythm 4", "VCO 1", "VCO 2", "Mix", "Out" };
        for (int i = 0; i < 10; ++i) addOutput (outs[i], outN[i]);

        addParam (ParamInfo::knob ("tempo", "Tempo", 20.0f, 300.0f, 100.0f, "bpm", 100.0f));
        addParam (ParamInfo::knob ("v1freq", "Freq", -24.0f, 24.0f, -12.0f, "st"));
        addParam (ParamInfo::knob ("sub1", "Sub 1", 1.0f, 16.0f, 2.0f, "", 0.0f, 1.0f));
        addParam (ParamInfo::knob ("sub2", "Sub 2", 1.0f, 16.0f, 3.0f, "", 0.0f, 1.0f));
        addParam (ParamInfo::knob ("v2freq", "Freq", -24.0f, 24.0f, -5.0f, "st"));
        addParam (ParamInfo::knob ("sub3", "Sub 3", 1.0f, 16.0f, 2.0f, "", 0.0f, 1.0f));
        addParam (ParamInfo::knob ("sub4", "Sub 4", 1.0f, 16.0f, 4.0f, "", 0.0f, 1.0f));
        addParam (ParamInfo::knob ("mixv1", "VCO 1", 0.0f, 1.0f, 0.6f));
        addParam (ParamInfo::knob ("mixs1", "Sub 1", 0.0f, 1.0f, 0.5f));
        addParam (ParamInfo::knob ("mixs2", "Sub 2", 0.0f, 1.0f, 0.0f));
        addParam (ParamInfo::knob ("mixv2", "VCO 2", 0.0f, 1.0f, 0.5f));
        addParam (ParamInfo::knob ("mixs3", "Sub 3", 0.0f, 1.0f, 0.0f));
        addParam (ParamInfo::knob ("mixs4", "Sub 4", 0.0f, 1.0f, 0.0f));
        addParam (ParamInfo::knob ("cutoff", "Cutoff", 20.0f, 18000.0f, 1800.0f, "Hz", 900.0f));
        addParam (ParamInfo::knob ("res", "Reso", 0.0f, 1.0f, 0.3f));
        addParam (ParamInfo::knob ("vcfamt", "EG Amt", 0.0f, 1.0f, 0.4f));
        addParam (ParamInfo::knob ("vcfa", "VCF A", 0.0003f, 3.0f, 0.002f, "s", 0.05f));
        addParam (ParamInfo::knob ("vcfd", "VCF D", 0.01f, 5.0f, 0.4f, "s", 0.4f));
        addParam (ParamInfo::knob ("vcaa", "VCA A", 0.0003f, 3.0f, 0.002f, "s", 0.05f));
        addParam (ParamInfo::knob ("vcad", "VCA D", 0.01f, 5.0f, 0.5f, "s", 0.4f));
        addParam (ParamInfo::knob ("level", "Level", 0.0f, 1.0f, 0.8f));
        addParam (ParamInfo::choice ("quant", "Quantize", { "Off", "Chromatic", "Major", "Minor", "Pentatonic", "Whole Tone" }, 3));
        static const int s1[4] = { 0, 7, 3, 10 }, s2[4] = { 0, 5, 7, 12 };
        for (int i = 0; i < 4; ++i) addParam (ParamInfo::knob ("a" + juce::String (i + 1), "A" + juce::String (i + 1), -12.0f, 24.0f, (float) s1[i], "st", 0.0f, 1.0f));
        for (int i = 0; i < 4; ++i) addParam (ParamInfo::knob ("b" + juce::String (i + 1), "B" + juce::String (i + 1), -12.0f, 24.0f, (float) s2[i], "st", 0.0f, 1.0f));
        static const int divs[4] = { 4, 3, 6, 8 };
        for (int i = 0; i < 4; ++i) addParam (ParamInfo::knob ("div" + juce::String (i + 1), "R" + juce::String (i + 1), 1.0f, 16.0f, (float) divs[i], "", 0.0f, 1.0f));
        static const int asg[4] = { 3, 4, 0, 0 };
        for (int i = 0; i < 4; ++i)
            addParam (ParamInfo::choice ("asg" + juce::String (i + 1), "Asg " + juce::String (i + 1),
                                         { "EG", "S1", "S2", "E+1", "E+2", "1+2", "All" }, asg[i]));

        buildPanel();
    }

    const PanelLayout* customPanel() const override { return &panel; }

    void reset() override
    {
        for (auto& o : osc) o.reset();
        subPh[0] = subPh[1] = subPh[2] = subPh[3] = 0.0;
        lad.reset(); clk.reset(); eVcf.reset(); eVca.reset(); edReset = {};
        beat = -1; seq[0] = seq[1] = 0;
        for (auto& c : counter) c = 0;
    }

    void process (int n) override
    {
        const bool extClock = isConnected (IClock);
        const float sr = (float) sampleRate;
        const int quant = (int) p (Quant);

        for (int i = 0; i < n; ++i)
        {
            if (edReset.rising (in (IReset)[i])) { beat = -1; seq[0] = seq[1] = 0; for (auto& c : counter) c = 0; }
            const bool fire = clk.tick (extClock, in (IClock)[i], p (Tempo), 2.0f, 0.0f, true, sampleRate);
            bool trigEg = false;
            float rhy[4] = { 0, 0, 0, 0 };
            if (fire)
            {
                ++beat;
                for (int r = 0; r < 4; ++r)
                {
                    const int d = juce::jlimit (1, 16, (int) std::lround (p (Div1 + r)));
                    if (beat % d != 0) continue;
                    pulse[r].trigger (sampleRate);
                    const int a = (int) p (Asg1 + r);   // EG, S1, S2, EG+S1, EG+S2, S1+S2, All
                    if (a == 0 || a == 3 || a == 4 || a == 6) trigEg = true;
                    if (a == 1 || a == 3 || a == 5 || a == 6) seq[0] = (seq[0] + 1) % 4;
                    if (a == 2 || a == 4 || a == 5 || a == 6) seq[1] = (seq[1] + 1) % 4;
                }
            }
            if (trigEg) { eVcf.trig(); eVca.trig(); }
            for (int r = 0; r < 4; ++r) rhy[r] = pulse[r].process() ? 1.0f : 0.0f;

            const float st1 = quantiseSemis (p (Seq1 + seq[0]), quant);
            const float st2 = quantiseSemis (p (Seq2 + seq[1]), quant);
            out (OSeq1)[i] = st1 / 12.0f;
            out (OSeq2)[i] = st2 / 12.0f;
            for (int r = 0; r < 4; ++r) out (ORhy1 + r)[i] = rhy[r];

            // VCO 1 / VCO 2 (Saege) und je zwei Subharmonische (Rechteck bei f / n)
            const float fa = octToHz (p (V1Freq) / 12.0f + st1 / 12.0f + in (IV1)[i]);
            const float fb = octToHz (p (V2Freq) / 12.0f + st2 / 12.0f + in (IV2)[i]);
            float s, t, w1, q, w2;
            osc[0].tick (fa, sampleRate, 0.5f, false, s, t, w1, q);
            osc[1].tick (fb, sampleRate, 0.5f, false, s, t, w2, q);
            const float divs[4] = { p (Sub1), p (Sub2), p (Sub3), p (Sub4) };
            float sub[4];
            for (int k = 0; k < 4; ++k)
            {
                const float f = (k < 2 ? fa : fb) / std::max (1.0f, std::round (divs[k]));
                subPh[k] += (double) clampv (f, 0.01f, 0.45f * sr) / sampleRate;
                subPh[k] -= std::floor (subPh[k]);
                const float ph = (float) subPh[k];
                const float dt = clampv (f / sr, 1e-5f, 0.45f);
                sub[k] = (ph < 0.5f ? 1.0f : -1.0f) + polyBlep (ph, dt) - polyBlep (std::fmod (ph + 0.5f, 1.0f), dt);
            }
            out (OV1)[i] = w1;
            out (OV2)[i] = w2;

            const float mix = (w1 * p (MixV1) + sub[0] * p (MixS1) * 0.8f + sub[1] * p (MixS2) * 0.8f
                               + w2 * p (MixV2) + sub[2] * p (MixS3) * 0.8f + sub[3] * p (MixS4) * 0.8f) * 0.6f;
            out (OMix)[i] = mix;

            const float eF = eVcf.tick (p (VcfA), p (VcfD), sampleRate);
            const float eA = eVca.tick (p (VcaA), p (VcaD), sampleRate);
            const float fc = clampv (p (Cutoff) * std::exp2 (eF * p (VcfAmt) * 5.0f + in (ICutoff)[i] * 2.0f), 15.0f, 0.45f * sr);
            const float filt = lad.process (mix, fc, p (Res), 1.0f, sampleRate);
            const float amp = isConnected (IVca) ? in (IVca)[i] : eA;
            out (OOut)[i] = filt * amp * p (Level) * 1.6f;
        }
    }

private:
    void buildPanel();

    PanelLayout panel;
    Vco osc[2];
    double subPh[4] = { 0, 0, 0, 0 };
    Ladder lad;
    StepClock clk;
    PercEnv eVcf, eVca;
    EdgeDetector edReset;
    PulseGen pulse[4];
    int beat = -1;
    int seq[2] = { 0, 0 };
    int counter[4] = { 0, 0, 0, 0 };
};

void Subharmonix::buildPanel()
{
    panels::Abs a (panel, 60, 3);
    a.text (330, 722, "SUBHARMONIX", 18); a.text (640, 722, "POLYRHYTHMIC SYNTH", 8);
    a.text (240, 36, "SEQUENCER 1", 7); a.text (240, 186, "SEQUENCER 2", 7); a.text (240, 332, "POLYRHYTHM", 7);
    a.text (793, 22, "OSCILLATORS", 10); a.hline (480, 700, 22); a.hline (890, 1105, 22); a.vline (793, 40, 180); a.vline (793, 540, 690);
    for (int i = 0; i < 4; ++i)
    {
        const int x = i == 0 ? 70 : i == 1 ? 183 : i == 2 ? 298 : 409;
        const juce::String n (i + 1);
        a.text (x, 62, "STEP " + n, 6); a.knob ("a" + n, x, 102, 50, 0xff17171b, 0xffd9d9de);
        a.text (x, 208, "STEP " + n, 6); a.knob ("b" + n, x, 248, 50, 0xff17171b, 0xffd9d9de);
        a.text (x, 352, "RHYTHM " + n, 6); a.knob ("div" + n, x, 397, 62, 0xff17171b, 0xffd9d9de);
        a.text (x, 452, "ASSIGN", 6); a.rotary ("asg" + n, x, 492, 44, 0xffd9473a);
    }
    a.text (104, 580, "TEMPO", 7); a.knob ("tempo", 104, 650, 100, 0xffd9d9de, 0xff17171b);
    a.text (628, 70, "VCO 1 FREQ", 7); a.knob ("v1freq", 628, 152, 124, 0xffd9d9de, 0xff17171b);
    a.text (958, 70, "VCO 2 FREQ", 7); a.knob ("v2freq", 958, 152, 124, 0xffd9d9de, 0xff17171b);
    a.text (548, 241, "SUB 1 FREQ", 7); a.knob ("sub1", 548, 305, 88, 0xffd9d9de, 0xff17171b);
    a.text (712, 241, "SUB 2 FREQ", 7); a.knob ("sub2", 712, 305, 88, 0xffd9d9de, 0xff17171b);
    a.text (875, 241, "SUB 1 FREQ", 7); a.knob ("sub3", 875, 305, 88, 0xffd9d9de, 0xff17171b);
    a.text (1040, 241, "SUB 2 FREQ", 7); a.knob ("sub4", 1040, 305, 88, 0xffd9d9de, 0xff17171b);
    a.text (628, 457, "VCO 1 LEVEL", 7); a.knob ("mixv1", 628, 515, 76, 0xffd9d9de, 0xff17171b);
    a.text (548, 590, "SUB 1 LEVEL", 7); a.knob ("mixs1", 548, 648, 76, 0xffd9d9de, 0xff17171b);
    a.text (712, 590, "SUB 2 LEVEL", 7); a.knob ("mixs2", 712, 648, 76, 0xffd9d9de, 0xff17171b);
    a.text (958, 457, "VCO 2 LEVEL", 7); a.knob ("mixv2", 958, 515, 76, 0xffd9d9de, 0xff17171b);
    a.text (875, 590, "SUB 1 LEVEL", 7); a.knob ("mixs3", 875, 648, 76, 0xffd9d9de, 0xff17171b);
    a.text (1040, 590, "SUB 2 LEVEL", 7); a.knob ("mixs4", 1040, 648, 76, 0xffd9d9de, 0xff17171b);
    a.text (793, 472, "QUANTIZE", 6); a.rotary ("quant", 793, 510, 48, 0xff17171b);
    a.text (1215, 26, "CUTOFF", 7); a.knob ("cutoff", 1215, 98, 104, 0xffd9d9de, 0xff17171b);
    a.text (1392, 26, "VOLUME", 7); a.knob ("level", 1392, 98, 104, 0xffd9d9de, 0xff17171b);
    a.text (1215, 208, "RESONANCE", 7); a.knob ("res", 1215, 280, 104, 0xffd9d9de, 0xff17171b);
    a.text (1392, 208, "VCF EG AMT", 7); a.knob ("vcfamt", 1392, 280, 104, 0xffd9d9de, 0xff17171b);
    a.text (1203, 393, "VCF ATTACK", 7); a.knob ("vcfa", 1203, 465, 104, 0xffd9d9de, 0xff17171b);
    a.text (1385, 393, "VCF DECAY", 7); a.knob ("vcfd", 1385, 465, 104, 0xffd9d9de, 0xff17171b);
    a.text (1203, 576, "VCA ATTACK", 7); a.knob ("vcaa", 1203, 648, 104, 0xffd9d9de, 0xff17171b);
    a.text (1385, 576, "VCA DECAY", 7); a.knob ("vcad", 1385, 648, 104, 0xffd9d9de, 0xff17171b);
    a.vline (1456, 20, 740); a.text (1610, 26, "IN / OUT", 8);
    a.text (1493, 60, "VCO 1", 6); a.in ("v1", 1493, 100);
    a.text (1573, 60, "VCO 1", 6); a.out ("v1", 1573, 100);
    a.text (1733, 60, "VCA CV", 6); a.in ("vca", 1733, 100);
    a.text (1493, 140, "SEQ 1", 6); a.out ("seq1", 1493, 180);
    a.text (1573, 140, "MIX", 6); a.out ("mix", 1573, 180);
    a.text (1733, 140, "VCA", 6); a.out ("out", 1733, 180);
    a.text (1493, 220, "VCO 2", 6); a.in ("v2", 1493, 260);
    a.text (1573, 220, "VCO 2", 6); a.out ("v2", 1573, 260);
    a.text (1733, 220, "CUTOFF", 6); a.in ("cutoff", 1733, 260);
    a.text (1493, 300, "SEQ 2", 6); a.out ("seq2", 1493, 340);
    a.text (1573, 378, "RESET", 6); a.in ("reset", 1573, 418);
    a.text (1493, 457, "RHYTHM 1", 6); a.out ("rhy1", 1493, 497);
    a.text (1573, 457, "RHYTHM 2", 6); a.out ("rhy2", 1573, 497);
    a.text (1653, 457, "RHYTHM 3", 6); a.out ("rhy3", 1653, 497);
    a.text (1733, 457, "RHYTHM 4", 6); a.out ("rhy4", 1733, 497);
    a.text (1573, 615, "CLOCK", 6); a.in ("clock", 1573, 655);
}

// ===========================================================================
// Spectravoice: Vocoder / Filterbank mit 10 Baendern
// ===========================================================================
class Spectravoice : public Module
{
public:
    static constexpr int kBands = 10;
    enum P { Mode, Carrier, Tune, Wave, Formant, Sens, Attack, Release, Unvoiced, Bandwidth, CarLevel, OutLevel, BandBase };
    enum In { IMod, ICar, IPitch, IFormant };
    enum Out { OOut, OCarrier, OEnv, OUnvoiced };

    Spectravoice() : Module ("spectravoice")
    {
        addInput ("mod", "Modulator");
        addInput ("car", "Carrier");
        addInput ("pitch", "Pitch");
        addInput ("formant", "Formant");
        addOutput ("out", "Out");
        addOutput ("carrier", "Carrier");
        addOutput ("env", "Env Sum");
        addOutput ("unvoiced", "Unvoiced");

        addParam (ParamInfo::choice ("mode", "Mode", { "Vocoder", "Bank" }, 0));
        addParam (ParamInfo::choice ("carrier", "Carrier", { "Oscillator", "Noise", "Osc + Noise", "External" }, 0));
        addParam (ParamInfo::knob ("tune", "Tune", -24.0f, 24.0f, -12.0f, "st"));
        addParam (ParamInfo::choice ("wave", "Wave", { "Saw", "Pulse" }, 0));
        addParam (ParamInfo::knob ("formant", "Formant", -1.0f, 1.0f, 0.0f, "oct"));
        addParam (ParamInfo::knob ("sens", "Sens", 0.0f, 4.0f, 1.5f));
        addParam (ParamInfo::knob ("attack", "Attack", 0.0005f, 0.2f, 0.005f, "s", 0.02f));
        addParam (ParamInfo::knob ("release", "Release", 0.002f, 1.0f, 0.08f, "s", 0.1f));
        addParam (ParamInfo::knob ("unvoiced", "Unvoiced", 0.0f, 1.0f, 0.3f));
        addParam (ParamInfo::knob ("bandwidth", "Q", 1.0f, 12.0f, 4.0f));
        addParam (ParamInfo::knob ("carlevel", "Carrier", 0.0f, 2.0f, 1.0f));
        addParam (ParamInfo::knob ("outlevel", "Out", 0.0f, 3.0f, 1.0f));
        for (int i = 0; i < kBands; ++i)
            addParam (ParamInfo::knob ("b" + juce::String (i + 1), "B" + juce::String (i + 1), 0.0f, 1.5f, 1.0f));

        buildPanel();
    }

    const PanelLayout* customPanel() const override { return &panel; }

    void reset() override
    {
        for (auto& f : ana) f.reset();
        for (auto& f : syn) f.reset();
        for (auto& e : env) e = 0.0f;
        hpN.reset(); midi.reset(); vco.reset(); pitchZ = 0.0f; uv = 0.0f;
    }

    void process (int n) override
    {
        std::array<MidiEv, 64> events;
        const int numEv = collectMidi (ctx, n, events);
        int ev = 0;

        static const float centres[kBands] = { 120, 190, 300, 470, 740, 1150, 1800, 2800, 4400, 6800 };
        const float sr = (float) sampleRate;
        const bool bankMode = p (Mode) > 0.5f;
        const int car = (int) p (Carrier);
        const float q = p (Bandwidth);
        const float aA = 1.0f - std::exp (-1.0f / (p (Attack) * sr));
        const float aR = 1.0f - std::exp (-1.0f / (p (Release) * sr));

        for (int i = 0; i < n; ++i)
        {
            while (ev < numEv && events[(size_t) ev].pos <= i) midi.handle (events[(size_t) ev++]);

            const float noteP = ((float) midi.note - 60.0f) / 12.0f + midi.bend * 2.0f / 12.0f;
            const float pitchV = isConnected (IPitch) ? in (IPitch)[i] : (pitchZ = slewStep (pitchZ, noteP, 0.01f, sampleRate));
            float s, t, saw, pulse;
            vco.tick (octToHz (pitchV + p (Tune) / 12.0f), sampleRate, 0.4f, false, s, t, saw, pulse);
            const float osc = p (Wave) > 0.5f ? pulse * 0.7f : saw;
            const float noise = rng.white();

            float carrier;
            switch (car)
            {
                case 0: carrier = osc; break;
                case 1: carrier = noise * 0.6f; break;
                case 2: carrier = osc * 0.8f + noise * 0.4f; break;
                default: carrier = in (ICar)[i]; break;
            }
            carrier *= p (CarLevel);
            out (OCarrier)[i] = carrier;

            const float mod = in (IMod)[i] * p (Sens);
            const float shift = std::exp2 (p (Formant) + in (IFormant)[i]);

            float outSum = 0.0f, envSum = 0.0f, hiEnv = 0.0f;
            for (int b = 0; b < kBands; ++b)
            {
                float lp, bp, hp;
                float e = 1.0f;
                if (! bankMode)
                {
                    ana[(size_t) b].process (mod, centres[b], q, sampleRate, lp, bp, hp);
                    const float r = std::abs (bp) / q;
                    env[(size_t) b] += (r > env[(size_t) b] ? aA : aR) * (r - env[(size_t) b]);
                    e = env[(size_t) b] * 3.0f;
                }
                syn[(size_t) b].process (carrier, centres[b] * shift, q, sampleRate, lp, bp, hp);
                outSum += (bp / q) * e * p (BandBase + b);
                envSum += e;
                if (b >= 7) hiEnv += e;
            }

            // Zischlaute: Rauschen, vom Hochband-Pegel gesteuert
            float lp, bp, hp;
            hpN.process (noise, 5000.0f, 0.7f, sampleRate, lp, bp, hp);
            const float uvAmt = bankMode ? 0.0f : hp * hiEnv * p (Unvoiced) * 0.5f;
            uv = uvAmt;
            out (OEnv)[i] = envSum / (float) kBands;
            out (OUnvoiced)[i] = uvAmt;
            out (OOut)[i] = std::tanh ((outSum * 2.5f + uvAmt) * p (OutLevel));
        }
    }

private:
    void buildPanel();

    PanelLayout panel;
    std::array<Svf, kBands> ana, syn;
    std::array<float, kBands> env {};
    Svf hpN;
    Vco vco;
    MonoMidi midi;
    Rng rng;
    float pitchZ = 0.0f, uv = 0.0f;
};

void Spectravoice::buildPanel()
{
    panels::Abs a (panel, 60, 3);
    a.text (260, 722, "SPECTRAVOICE", 18); a.text (560, 722, "10-BAND SPECTRAL PROCESSOR", 8);
    a.text (533, 72, "CARRIER LEVEL", 7); a.knob ("carlevel", 533, 142, 100, 0xffd9d9de, 0xff17171b);
    a.text (838, 72, "SPECTRAL SHIFT", 7); a.knob ("formant", 838, 142, 100, 0xffd9d9de, 0xff17171b);
    a.text (1082, 72, "ATTACK", 7); a.knob ("attack", 1082, 142, 100, 0xffd9d9de, 0xff17171b);
    a.text (1322, 72, "DECAY", 7); a.knob ("release", 1322, 142, 100, 0xffd9d9de, 0xff17171b);
    a.text (1522, 72, "VOLUME", 7); a.knob ("outlevel", 1522, 142, 100, 0xffd9d9de, 0xff17171b);
    a.text (410, 228, "VCO FREQ", 7); a.knob ("tune", 410, 298, 100, 0xffd9d9de, 0xff17171b);
    a.text (958, 228, "RESONANCE", 7); a.knob ("bandwidth", 958, 298, 100, 0xffd9d9de, 0xff17171b);
    a.text (1208, 228, "UNVOICED", 7); a.knob ("unvoiced", 1208, 298, 100, 0xffd9d9de, 0xff17171b);
    a.text (652, 234, "CARRIER MIX", 6); a.rotary ("carrier", 652, 298, 100, 0xff17171b);
    a.text (120, 301, "GAIN LEVEL", 6); a.knob ("sens", 120, 340, 50, 0xff17171b, 0xffd9d9de);
    a.text (286, 104, "PULSE", 6); a.lever ("wave", 286, 118, 166, true); a.text (286, 180, "SAW", 6);
    a.text (1512, 586, "VOCODER", 6); a.lever ("mode", 1512, 600, 648, false); a.text (1512, 662, "FILTER BANK", 6);
    a.text (836, 390, "FILTER BANDS", 7);
    for (int i = 0; i < kBands; ++i)
    {
        const int x = 290 + i * 121;
        a.text (x, 424, juce::String (i + 1), 8);
        a.knob ("b" + juce::String (i + 1), x, 482, 50, 0xff17171b, 0xffd9d9de);
        a.vline (x, 530, 660);
    }
    a.vline (1600, 20, 740); a.text (1696, 28, "IN / OUT", 8);
    a.text (1657, 60, "PROGRAM", 6); a.in ("mod", 1657, 100);
    a.text (1737, 60, "VCA", 6); a.out ("out", 1737, 100);
    a.text (1657, 140, "CARRIER", 6); a.in ("car", 1657, 180);
    a.text (1737, 140, "VCO", 6); a.out ("carrier", 1737, 180);
    a.text (1657, 220, "1V/OCT", 6); a.in ("pitch", 1657, 260);
    a.text (1737, 220, "ENV SUM", 6); a.out ("env", 1737, 260);
    a.text (1737, 300, "UNVOICED", 6); a.out ("unvoiced", 1737, 340);
    a.text (1657, 540, "SHIFT", 6); a.in ("formant", 1657, 580);
}

// ===========================================================================
// Labyrinx: generative Sequencer fuer zwei parallele Stimmen
// ===========================================================================
class Labyrinx : public Module
{
public:
    static constexpr int kMax = 16;
    enum P { Tempo, Length, MutA, MutB, Offset, Range, Scale, Root, Density, Lock, ShiftB,
             AWave, ATune, ACut, ARes, AEnv, ADecay, BWave, BTune, BCut, BRes, BEnv, BDecay,
             LevelA, LevelB };
    enum In { IClock, IReset, IPitchA, IPitchB };
    enum Out { OSeqA, OSeqB, OGateA, OGateB, OVoiceA, OVoiceB, OMix };

    Labyrinx() : Module ("labyrinx")
    {
        static const char* ins[] = { "clock", "reset", "pitcha", "pitchb" };
        static const char* inN[] = { "Clock", "Reset", "Pitch A", "Pitch B" };
        for (int i = 0; i < 4; ++i) addInput (ins[i], inN[i]);
        static const char* outs[] = { "seqa", "seqb", "gatea", "gateb", "voicea", "voiceb", "mix" };
        static const char* outN[] = { "Seq A", "Seq B", "Gate A", "Gate B", "Voice A", "Voice B", "Mix" };
        for (int i = 0; i < 7; ++i) addOutput (outs[i], outN[i]);

        addParam (ParamInfo::knob ("tempo", "Tempo", 20.0f, 300.0f, 120.0f, "bpm", 100.0f));
        addParam (ParamInfo::knob ("length", "Length", 2.0f, (float) kMax, 8.0f, "", 0.0f, 1.0f));
        addParam (ParamInfo::knob ("muta", "Mutate A", 0.0f, 1.0f, 0.2f));
        addParam (ParamInfo::knob ("mutb", "Mutate B", 0.0f, 1.0f, 0.4f));
        addParam (ParamInfo::knob ("offset", "Offset B", 0.0f, 15.0f, 3.0f, "", 0.0f, 1.0f));
        addParam (ParamInfo::knob ("range", "Range", 1.0f, 36.0f, 12.0f, "st", 0.0f, 1.0f));
        addParam (ParamInfo::choice ("scale", "Scale", { "Off", "Chromatic", "Major", "Minor", "Pentatonic", "Whole Tone" }, 3));
        addParam (ParamInfo::knob ("root", "Root", -12.0f, 12.0f, 0.0f, "st", 0.0f, 1.0f));
        addParam (ParamInfo::knob ("density", "Density", 0.0f, 1.0f, 0.8f));
        addParam (ParamInfo::toggle ("lock", "Lock", false));
        addParam (ParamInfo::knob ("shiftb", "Shift B", -24.0f, 24.0f, 7.0f, "st", 0.0f, 1.0f));
        for (int v = 0; v < 2; ++v)
        {
            const juce::String id = v == 0 ? "a" : "b";
            addParam (ParamInfo::choice (id + "wave", "Wave", { "Saw", "Pulse", "Tri" }, v == 0 ? 0 : 1));
            addParam (ParamInfo::knob (id + "tune", "Tune", -24.0f, 24.0f, v == 0 ? -12.0f : 0.0f, "st"));
            addParam (ParamInfo::knob (id + "cut", "Cutoff", 20.0f, 18000.0f, v == 0 ? 900.0f : 2200.0f, "Hz", 800.0f));
            addParam (ParamInfo::knob (id + "res", "Reso", 0.0f, 1.0f, 0.3f));
            addParam (ParamInfo::knob (id + "env", "Env", 0.0f, 1.0f, 0.5f));
            addParam (ParamInfo::knob (id + "decay", "Decay", 0.02f, 4.0f, v == 0 ? 0.5f : 0.25f, "s", 0.4f));
        }
        addParam (ParamInfo::knob ("levela", "Level A", 0.0f, 1.0f, 0.7f));
        addParam (ParamInfo::knob ("levelb", "Level B", 0.0f, 1.0f, 0.6f));

        buildPanel();
    }

    const PanelLayout* customPanel() const override { return &panel; }

    void reset() override
    {
        clk.reset(); pos = -1; edReset = {};
        for (int v = 0; v < 2; ++v) { vco[v].reset(); lad[v].reset(); env[v].reset(); gateLeft[v] = 0; }
        rng = Rng();
        for (int v = 0; v < 2; ++v)
            for (int s = 0; s < kMax; ++s) reg[v][s] = 0.5f + 0.5f * rng.white();
    }

    void process (int n) override
    {
        const bool extClock = isConnected (IClock);
        const float sr = (float) sampleRate;
        const int len = juce::jlimit (2, kMax, (int) std::lround (p (Length)));
        const int scale = (int) p (Scale);

        for (int i = 0; i < n; ++i)
        {
            if (edReset.rising (in (IReset)[i])) pos = -1;
            if (clk.tick (extClock, in (IClock)[i], p (Tempo), 4.0f, 0.0f, true, sampleRate))
            {
                pos = (pos + 1) % len;
                // Mutation: mit Wahrscheinlichkeit wird die aktuelle Stufe neu gewuerfelt
                if (p (Lock) < 0.5f)
                {
                    if (0.5f + 0.5f * rng.white() < p (MutA)) reg[0][pos] = 0.5f + 0.5f * rng.white();
                    if (0.5f + 0.5f * rng.white() < p (MutB)) reg[1][pos] = 0.5f + 0.5f * rng.white();
                }
                const int posB = (pos + (int) std::lround (p (Offset))) % len;
                cur[0] = reg[0][pos];
                cur[1] = reg[1][posB];
                for (int v = 0; v < 2; ++v)
                    if (0.5f + 0.5f * rng.white() < p (Density))
                    {
                        env[v].trig();
                        gateLeft[v] = (int) (0.5 * clk.period);
                    }
            }

            float mix = 0.0f;
            for (int v = 0; v < 2; ++v)
            {
                const int b = v * 6;   // Parameter-Offset der Stimme (wave, tune, cut, res, env, decay)
                const float semis = quantiseSemis (cur[v] * p (Range) + p (Root) + (v == 1 ? p (ShiftB) : 0.0f), scale);
                const float pitchV = semis / 12.0f + (isConnected (IPitchA + v) ? in (IPitchA + v)[i] : 0.0f);
                out (v)[i] = pitchV;
                const bool g = gateLeft[v] > 0;
                if (g) --gateLeft[v];
                out (2 + v)[i] = g ? 1.0f : 0.0f;

                float s, t, saw, pulse;
                vco[v].tick (octToHz (pitchV + p (ATune + b) / 12.0f), sampleRate, 0.35f, false, s, t, saw, pulse);
                const int wv = (int) p (AWave + b);
                const float o = wv == 0 ? saw : (wv == 1 ? pulse * 0.7f : t);
                const float e = env[v].tick (0.001f, p (ADecay + b), sampleRate);
                const float fc = clampv (p (ACut + b) * std::exp2 (e * p (AEnv + b) * 5.0f), 15.0f, 0.45f * sr);
                const float f = lad[v].process (o, fc, p (ARes + b), 1.0f, sampleRate);
                const float y = f * e;
                out (4 + v)[i] = y;
                mix += y * p (v == 0 ? LevelA : LevelB);
            }
            out (OMix)[i] = mix;
        }
    }

private:
    void buildPanel();

    PanelLayout panel;
    StepClock clk;
    EdgeDetector edReset;
    Vco vco[2];
    Ladder lad[2];
    PercEnv env[2];
    Rng rng;
    float reg[2][kMax] = {};
    float cur[2] = { 0.5f, 0.5f };
    int gateLeft[2] = { 0, 0 };
    int pos = -1;
};

void Labyrinx::buildPanel()
{
    panels::Abs a (panel, 60, 3);
    a.text (260, 722, "LABYRINX", 18); a.text (560, 722, "PARALLEL GENERATIVE SYNTH", 8);
    a.text (105, 60, "VCO A FREQUENCY", 7); a.knob ("atune", 105, 142, 124, 0xffd9d9de, 0xff17171b);
    a.text (105, 282, "VCO B FREQUENCY", 7); a.knob ("btune", 105, 364, 124, 0xffd9d9de, 0xff17171b);
    a.text (245, 105, "EG1 AMT", 6); a.knob ("aenv", 245, 142, 46, 0xff17171b, 0xffd9d9de);
    a.text (297, 213, "DENSITY", 6); a.knob ("density", 297, 250, 46, 0xff17171b, 0xffd9d9de);
    a.text (245, 327, "EG2 AMT", 6); a.knob ("benv", 245, 364, 46, 0xff17171b, 0xffd9d9de);
    a.text (350, 327, "SHIFT B", 6); a.knob ("shiftb", 350, 364, 46, 0xff17171b, 0xffd9d9de);
    a.text (455, 70, "WAVE A", 6); a.rotary ("awave", 455, 108, 48, 0xff17171b);
    a.text (455, 212, "SCALE", 6); a.rotary ("scale", 455, 250, 48, 0xff17171b);
    a.text (455, 352, "WAVE B", 6); a.rotary ("bwave", 455, 390, 48, 0xff17171b);
    a.text (535, 284, "ROOT", 6); a.knob ("root", 535, 320, 44, 0xff17171b, 0xffd9d9de);
    a.text (672, 70, "CUTOFF A", 7); a.knob ("acut", 672, 142, 104, 0xffd9d9de, 0xff17171b);
    a.text (672, 296, "CUTOFF B", 7); a.knob ("bcut", 672, 368, 104, 0xffd9d9de, 0xff17171b);
    a.text (1058, 70, "LEVEL A", 7); a.knob ("levela", 1058, 142, 104, 0xffd9d9de, 0xff17171b);
    a.text (1228, 70, "LEVEL B", 7); a.knob ("levelb", 1228, 142, 104, 0xffd9d9de, 0xff17171b);
    a.text (1394, 70, "LENGTH", 7); a.knob ("length", 1394, 142, 104, 0xffd9d9de, 0xff17171b);
    a.text (1062, 296, "RESONANCE A", 7); a.knob ("ares", 1062, 368, 104, 0xffd9d9de, 0xff17171b);
    a.text (1228, 296, "RESONANCE B", 7); a.knob ("bres", 1228, 368, 104, 0xffd9d9de, 0xff17171b);
    a.text (215, 522, "TEMPO", 7); a.knob ("tempo", 215, 592, 100, 0xffd9d9de, 0xff17171b);
    a.text (645, 492, "CORRUPT A", 6); a.knob ("muta", 645, 530, 48, 0xff17171b, 0xffd9d9de);
    a.text (645, 614, "CORRUPT B", 6); a.knob ("mutb", 645, 652, 48, 0xff17171b, 0xffd9d9de);
    a.text (1055, 492, "CV RANGE", 6); a.knob ("range", 1055, 530, 48, 0xff17171b, 0xffd9d9de);
    a.text (1055, 614, "SEQ B OFFSET", 6); a.knob ("offset", 1055, 652, 48, 0xff17171b, 0xffd9d9de);
    a.text (1378, 492, "EG1 DECAY", 6); a.knob ("adecay", 1378, 530, 48, 0xff17171b, 0xffd9d9de);
    a.text (1378, 614, "EG2 DECAY", 6); a.knob ("bdecay", 1378, 652, 48, 0xff17171b, 0xffd9d9de);
    a.text (345, 494, "LOCK", 6); a.button ("lock", 345, 530, 44, false, 0xffb8b8bc);
    a.vline (1452, 20, 740); a.text (1610, 30, "IN / OUT", 8);
    a.text (1492, 62, "VCO A V/OCT", 6); a.in ("pitcha", 1492, 102);
    a.text (1650, 62, "VCO B V/OCT", 6); a.in ("pitchb", 1650, 102);
    a.text (1730, 62, "VCA", 6); a.out ("mix", 1730, 102);
    a.text (1730, 140, "VOICE A", 6); a.out ("voicea", 1730, 180);
    a.text (1730, 222, "VOICE B", 6); a.out ("voiceb", 1730, 262);
    a.text (1650, 460, "GATE A", 6); a.out ("gatea", 1650, 500);
    a.text (1730, 460, "GATE B", 6); a.out ("gateb", 1730, 500);
    a.text (1650, 540, "SEQ A", 6); a.out ("seqa", 1650, 580);
    a.text (1730, 540, "SEQ B", 6); a.out ("seqb", 1730, 580);
    a.text (1650, 618, "RESET", 6); a.in ("reset", 1650, 658);
    a.text (1730, 618, "CLOCK", 6); a.in ("clock", 1730, 658);
}
} // namespace

void registerSemiModularModules (std::vector<ModuleType>& list)
{
    auto add = [&list] (const char* id, const char* name, auto factory)
    {
        list.push_back ({ id, name, "Semi-Modular", [factory]() { return std::unique_ptr<Module> (factory()); } });
    };
    add ("mama32", "Mama-32", [] { return new Mama32(); });
    add ("dfmdrum", "DFM Drummer", [] { return new DrummerSynth(); });
    add ("subharmonix", "Subharmonix", [] { return new Subharmonix(); });
    add ("spectravoice", "Spectravoice", [] { return new Spectravoice(); });
    add ("labyrinx", "Labyrinx", [] { return new Labyrinx(); });
}
} // namespace mod
