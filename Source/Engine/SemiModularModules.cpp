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

#include <algorithm>
#include <array>
#include <vector>

namespace mod
{
namespace
{
using namespace blocks;

// ===========================================================================
// Hilfen
// ===========================================================================

constexpr int kCell = 58;

/** Zeichnet Frontplatten-Elemente in ein PanelLayout. */
struct PanelBuilder
{
    PanelLayout& p;
    using K = PanelLayout::Item::Kind;

    static int secW (int cols) { return cols * kCell + 12; }

    void sec (int x, int y, int w, int h, const char* title) { p.sections.push_back ({ x, y, w, h, title }); }
    void knob (const char* id, int sx, int sy, int col, int row)
    {
        p.items.push_back ({ K::Param, id, sx + 6 + col * kCell, sy + 16 + row * kCell, 0 });
    }
    void wide (const char* id, int x, int y, int w) { p.items.push_back ({ K::Param, id, x, y, w }); }
    void jackIn (const char* id, int cx, int cy) { p.items.push_back ({ K::Input, id, cx, cy, 0 }); }
    void jackOut (const char* id, int cx, int cy) { p.items.push_back ({ K::Output, id, cx, cy, 0 }); }
};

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

/** Frontplatten-Farben (dunkles Panel mit Akzentfarbe). */
void darkTheme (PanelLayout& p, uint32_t accent, uint32_t top, uint32_t bottom)
{
    p.accent = accent;
    p.top = top;
    p.bottom = bottom;
    p.ink = 0xffe9e6e0;
    p.inkDim = 0xffb4b0a8;
    p.line = 0xff56534f;
    p.plateTop = 0xffd8d4cb;
    p.plateBottom = 0xffb5b0a4;
    p.plateInk = 0xff25231f;
    p.plateMain = accent;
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
    PanelBuilder b { panel };
    panel.widthHp = 60;
    panel.title = "MAMA-32";
    panel.subtitle = "SEMI-MODULAR MONO SYNTH / 16-STEP SEQUENCER";
    darkTheme (panel, 0xff4fa3d9, 0xff34373c, 0xff1b1d21);

    const int rowA = 30, rowH = 132, rowB = rowA + rowH + 6, rowC = rowB + rowH + 6;
    int x = 8;
    b.sec (x, rowA, PanelBuilder::secW (2), rowH, "LFO / GLIDE");
    b.knob ("lforate", x, rowA, 0, 0); b.knob ("glide", x, rowA, 1, 0);
    b.wide ("lfowave", x + 6, rowA + 16 + 64, 2 * kCell);
    x += PanelBuilder::secW (2) + 6;

    b.sec (x, rowA, PanelBuilder::secW (3), rowH, "VCO");
    b.knob ("freq", x, rowA, 0, 0); b.knob ("pw", x, rowA, 1, 0); b.knob ("modamt", x, rowA, 2, 0);
    b.wide ("wave", x + 6, rowA + 16 + 62, 84);
    b.wide ("moddest", x + 6 + 88, rowA + 16 + 62, 86);
    b.wide ("modsrc", x + 6, rowA + 16 + 88, 3 * kCell);
    x += PanelBuilder::secW (3) + 6;

    b.sec (x, rowA, PanelBuilder::secW (2), rowH, "MIXER");
    b.knob ("mixvco", x, rowA, 0, 0); b.knob ("mixnoise", x, rowA, 1, 0);
    x += PanelBuilder::secW (2) + 6;

    b.sec (x, rowA, PanelBuilder::secW (3), rowH, "VCF");
    b.knob ("cutoff", x, rowA, 0, 0); b.knob ("res", x, rowA, 1, 0); b.knob ("vcfamt", x, rowA, 2, 0);
    b.wide ("vcfsrc", x + 6, rowA + 16 + 62, 84);
    b.wide ("vcfpol", x + 6 + 88, rowA + 16 + 62, 86);
    b.wide ("vcfmode", x + 6, rowA + 16 + 88, 3 * kCell);
    x += PanelBuilder::secW (3) + 6;

    b.sec (x, rowA, PanelBuilder::secW (3), rowH, "EG / VCA");
    b.knob ("attack", x, rowA, 0, 0); b.knob ("decay", x, rowA, 1, 0); b.knob ("volume", x, rowA, 2, 0);
    b.wide ("sustain", x + 6, rowA + 16 + 62, kCell - 4);
    b.wide ("vcamode", x + 6 + kCell, rowA + 16 + 62, 2 * kCell - 4);

    // Reihe B: Sequencer, Transport, Patchfeld (Eingaenge)
    x = 8;
    b.sec (x, rowB, PanelBuilder::secW (8), rowH, "SEQUENCER");
    for (int i = 0; i < kSteps; ++i)
        b.knob (("s" + juce::String (i + 1)).toRawUTF8 (), x, rowB, i % 8, i / 8);
    x += PanelBuilder::secW (8) + 6;

    b.sec (x, rowB, PanelBuilder::secW (3), rowH, "TRANSPORT");
    b.knob ("tempo", x, rowB, 0, 0); b.knob ("swing", x, rowB, 1, 0); b.knob ("length", x, rowB, 2, 0);
    b.knob ("gatelen", x, rowB, 0, 1);
    b.wide ("run", x + 6 + kCell, rowB + 16 + kCell + 8, kCell - 4);
    x += PanelBuilder::secW (3) + 6;

    const int bayW = 900 - 8 - x;
    b.sec (x, rowB, bayW, rowH, "PATCH IN");
    static const char* ins[] = { "pitch", "gate", "linfm", "expfm", "pwm", "mixvco", "mixext", "cutoff", "res", "vca", "lforate", "clock", "run", "reset" };
    const int cols = 5, jx = (bayW - 12) / cols;
    for (int i = 0; i < 14; ++i)
        b.jackIn (ins[i], x + 6 + jx / 2 + (i % cols) * jx, rowB + 16 + 24 + (i / cols) * 36);

    // Reihe C: Ausgaenge
    b.sec (8, rowC, 900 - 16, 62, "PATCH OUT");
    panel.plateX = 14; panel.plateY = rowC + 18; panel.plateW = 900 - 28; panel.plateH = 40;
    static const char* outs[] = { "vco", "pulse", "noise", "lfotri", "lfosq", "eg", "mix", "vcf", "pitch", "gate", "out" };
    const int span = (900 - 28) / 11;
    for (int i = 0; i < 11; ++i)
        b.jackOut (outs[i], 14 + span / 2 + i * span, rowC + 18 + 27);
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
    PanelBuilder b { panel };
    panel.widthHp = 60;
    panel.title = "DFM DRUMMER";
    panel.subtitle = "SEMI-MODULAR PERCUSSION SYNTH / 8-STEP SEQUENCER";
    darkTheme (panel, 0xffe8963c, 0xff3a3532, 0xff1d1a18);

    const int rowA = 30, rowH = 132, rowB = rowA + rowH + 6, rowC = rowB + rowH + 6;
    int x = 8;
    b.sec (x, rowA, PanelBuilder::secW (8), rowH, "SEQUENCER  PITCH / VELOCITY");
    for (int i = 0; i < kSteps; ++i)
    {
        b.knob (("p" + juce::String (i + 1)).toRawUTF8 (), x, rowA, i, 0);
        b.knob (("v" + juce::String (i + 1)).toRawUTF8 (), x, rowA, i, 1);
    }
    x += PanelBuilder::secW (8) + 6;

    b.sec (x, rowA, PanelBuilder::secW (3), rowH, "TRANSPORT");
    b.knob ("tempo", x, rowA, 0, 0); b.knob ("seqpitch", x, rowA, 1, 0);
    b.wide ("run", x + 6, rowA + 16 + kCell + 8, kCell - 4);
    b.wide ("trigger", x + 6 + kCell, rowA + 16 + kCell + 8, kCell - 4);
    x += PanelBuilder::secW (3) + 6;

    b.sec (x, rowA, PanelBuilder::secW (3), rowH, "MIXER");
    b.knob ("mixv1", x, rowA, 0, 0); b.knob ("mixv2", x, rowA, 1, 0); b.knob ("mixnoise", x, rowA, 2, 0);
    b.knob ("volume", x, rowA, 0, 1);

    x = 8;
    b.sec (x, rowB, PanelBuilder::secW (3), rowH, "VCO 1");
    b.knob ("v1freq", x, rowB, 0, 0); b.knob ("v1eg", x, rowB, 1, 0);
    b.wide ("v1wave", x + 6, rowB + 16 + 64, 2 * kCell);
    x += PanelBuilder::secW (3) + 6;
    b.sec (x, rowB, PanelBuilder::secW (3), rowH, "VCO 2");
    b.knob ("v2freq", x, rowB, 0, 0); b.knob ("v2eg", x, rowB, 1, 0);
    b.wide ("v2wave", x + 6, rowB + 16 + 64, 2 * kCell);
    x += PanelBuilder::secW (3) + 6;
    b.sec (x, rowB, PanelBuilder::secW (2), rowH, "VCO MOD");
    b.knob ("vcodecay", x, rowB, 0, 0); b.knob ("fm12", x, rowB, 1, 0);
    b.wide ("sync", x + 6, rowB + 16 + kCell + 8, kCell - 4);
    x += PanelBuilder::secW (2) + 6;
    b.sec (x, rowB, PanelBuilder::secW (3), rowH, "VCF");
    b.knob ("cutoff", x, rowB, 0, 0); b.knob ("res", x, rowB, 1, 0); b.knob ("vcfamt", x, rowB, 2, 0);
    b.knob ("vcfdecay", x, rowB, 0, 1);
    b.wide ("vcfmode", x + 6 + kCell + 4, rowB + 16 + kCell + 20, 2 * kCell - 8);
    x += PanelBuilder::secW (3) + 6;
    b.sec (x, rowB, PanelBuilder::secW (2), rowH, "VCA");
    b.knob ("vcaattack", x, rowB, 0, 0); b.knob ("vcadecay", x, rowB, 1, 0);

    // Patchfeld
    const int inW = 8 * 48 + 12, outW = 8 * 48 + 12;
    b.sec (8, rowC, inW, 62, "PATCH IN");
    static const char* ins[] = { "trig", "reset", "v1", "v2", "cutoff", "vca", "decay", "ext" };
    for (int i = 0; i < 8; ++i) b.jackIn (ins[i], 8 + 6 + 24 + i * 48, rowC + 45);
    const int ox = 8 + inW + 6;
    b.sec (ox, rowC, outW, 62, "PATCH OUT");
    panel.plateX = ox + 6; panel.plateY = rowC + 18; panel.plateW = outW - 12; panel.plateH = 40;
    static const char* outs[] = { "seqpitch", "vel", "trigout", "v1", "v2", "noise", "vcf", "out" };
    for (int i = 0; i < 8; ++i) b.jackOut (outs[i], ox + 6 + 24 + i * 48, rowC + 45);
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
    PanelBuilder b { panel };
    panel.widthHp = 60;
    panel.title = "SUBHARMONIX";
    panel.subtitle = "POLYRHYTHMIC SUBHARMONIC SYNTH";
    darkTheme (panel, 0xffd9473a, 0xff2f2d2f, 0xff171618);

    const int rowA = 30, rowH = 132, rowB = rowA + rowH + 6, rowC = rowB + rowH + 6;
    int x = 8;
    b.sec (x, rowA, PanelBuilder::secW (3), rowH, "VCO 1");
    b.knob ("v1freq", x, rowA, 0, 0); b.knob ("sub1", x, rowA, 1, 0); b.knob ("sub2", x, rowA, 2, 0);
    x += PanelBuilder::secW (3) + 6;
    b.sec (x, rowA, PanelBuilder::secW (3), rowH, "VCO 2");
    b.knob ("v2freq", x, rowA, 0, 0); b.knob ("sub3", x, rowA, 1, 0); b.knob ("sub4", x, rowA, 2, 0);
    x += PanelBuilder::secW (3) + 6;
    b.sec (x, rowA, PanelBuilder::secW (3), rowH, "MIXER");
    b.knob ("mixv1", x, rowA, 0, 0); b.knob ("mixs1", x, rowA, 1, 0); b.knob ("mixs2", x, rowA, 2, 0);
    b.knob ("mixv2", x, rowA, 0, 1); b.knob ("mixs3", x, rowA, 1, 1); b.knob ("mixs4", x, rowA, 2, 1);
    x += PanelBuilder::secW (3) + 6;
    b.sec (x, rowA, PanelBuilder::secW (2), rowH, "VCF");
    b.knob ("cutoff", x, rowA, 0, 0); b.knob ("res", x, rowA, 1, 0); b.knob ("vcfamt", x, rowA, 0, 1);
    x += PanelBuilder::secW (2) + 6;
    b.sec (x, rowA, PanelBuilder::secW (2), rowH, "TEMPO");
    b.knob ("tempo", x, rowA, 0, 0); b.knob ("level", x, rowA, 1, 0);

    x = 8;
    b.sec (x, rowB, PanelBuilder::secW (4), rowH, "SEQUENCER 1");
    for (int i = 0; i < 4; ++i) b.knob (("a" + juce::String (i + 1)).toRawUTF8 (), x, rowB, i, 0);
    b.wide ("quant", x + 6, rowB + 16 + 70, 4 * kCell - 4);
    x += PanelBuilder::secW (4) + 6;
    b.sec (x, rowB, PanelBuilder::secW (4), rowH, "SEQUENCER 2");
    for (int i = 0; i < 4; ++i) b.knob (("b" + juce::String (i + 1)).toRawUTF8 (), x, rowB, i, 0);
    x += PanelBuilder::secW (4) + 6;
    b.sec (x, rowB, PanelBuilder::secW (4), rowH, "RHYTHM  DIVIDE / ASSIGN");
    for (int i = 0; i < 4; ++i)
    {
        b.knob (("div" + juce::String (i + 1)).toRawUTF8 (), x, rowB, i, 0);
        b.wide (("asg" + juce::String (i + 1)).toRawUTF8 (), x + 6 + i * kCell, rowB + 16 + 70, kCell - 2);
    }
    x += PanelBuilder::secW (4) + 6;
    b.sec (x, rowB, PanelBuilder::secW (2), rowH, "ENVELOPES");
    b.knob ("vcfa", x, rowB, 0, 0); b.knob ("vcfd", x, rowB, 1, 0);
    b.knob ("vcaa", x, rowB, 0, 1); b.knob ("vcad", x, rowB, 1, 1);

    const int inW = 6 * 50 + 12;
    b.sec (8, rowC, inW, 62, "PATCH IN");
    static const char* ins[] = { "clock", "reset", "v1", "v2", "cutoff", "vca" };
    for (int i = 0; i < 6; ++i) b.jackIn (ins[i], 8 + 6 + 25 + i * 50, rowC + 45);
    const int ox = 8 + inW + 6, ow = 900 - 8 - ox;
    b.sec (ox, rowC, ow, 62, "PATCH OUT");
    panel.plateX = ox + 6; panel.plateY = rowC + 18; panel.plateW = ow - 12; panel.plateH = 40;
    static const char* outs[] = { "seq1", "seq2", "rhy1", "rhy2", "rhy3", "rhy4", "v1", "v2", "mix", "out" };
    const int span = (ow - 12) / 10;
    for (int i = 0; i < 10; ++i) b.jackOut (outs[i], ox + 6 + span / 2 + i * span, rowC + 45);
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
    PanelBuilder b { panel };
    panel.widthHp = 60;
    panel.title = "SPECTRAVOICE";
    panel.subtitle = "10-BAND VOCODER / FILTER BANK";
    darkTheme (panel, 0xff8bd450, 0xff2e3330, 0xff161a17);

    const int rowA = 30, rowH = 132, rowB = rowA + rowH + 6, rowC = rowB + rowH + 6;
    int x = 8;
    b.sec (x, rowA, PanelBuilder::secW (3), rowH, "MODULATOR");
    b.knob ("sens", x, rowA, 0, 0); b.knob ("attack", x, rowA, 1, 0); b.knob ("release", x, rowA, 2, 0);
    b.knob ("unvoiced", x, rowA, 0, 1); b.knob ("bandwidth", x, rowA, 1, 1);
    x += PanelBuilder::secW (3) + 6;
    b.sec (x, rowA, PanelBuilder::secW (3), rowH, "CARRIER");
    b.knob ("tune", x, rowA, 0, 0); b.knob ("formant", x, rowA, 1, 0); b.knob ("carlevel", x, rowA, 2, 0);
    b.wide ("carrier", x + 6, rowA + 16 + kCell + 4, 3 * kCell - 6);
    b.wide ("wave", x + 6, rowA + 16 + kCell + 32, 3 * kCell - 6);
    x += PanelBuilder::secW (3) + 6;
    b.sec (x, rowA, PanelBuilder::secW (2), rowH, "OUT / MODE");
    b.knob ("outlevel", x, rowA, 0, 0);
    b.wide ("mode", x + 6, rowA + 16 + 66, 2 * kCell);

    b.sec (8, rowB, PanelBuilder::secW (10), rowH, "BAND LEVELS  120 Hz ... 6.8 kHz");
    for (int i = 0; i < kBands; ++i)
        b.knob (("b" + juce::String (i + 1)).toRawUTF8 (), 8, rowB, i, 0);

    const int inW = 4 * 70 + 12;
    b.sec (8, rowC, inW, 62, "PATCH IN");
    static const char* ins[] = { "mod", "car", "pitch", "formant" };
    for (int i = 0; i < 4; ++i) b.jackIn (ins[i], 8 + 6 + 35 + i * 70, rowC + 45);
    const int ox = 8 + inW + 6, ow = 4 * 70 + 12;
    b.sec (ox, rowC, ow, 62, "PATCH OUT");
    panel.plateX = ox + 6; panel.plateY = rowC + 18; panel.plateW = ow - 12; panel.plateH = 40;
    static const char* outs[] = { "out", "carrier", "env", "unvoiced" };
    for (int i = 0; i < 4; ++i) b.jackOut (outs[i], ox + 6 + 35 + i * 70, rowC + 45);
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
    PanelBuilder b { panel };
    panel.widthHp = 60;
    panel.title = "LABYRINX";
    panel.subtitle = "PARALLEL GENERATIVE SYNTH";
    darkTheme (panel, 0xffb57bee, 0xff332f3a, 0xff19171e);

    const int rowA = 30, rowH = 132, rowB = rowA + rowH + 6, rowC = rowB + rowH + 6;
    int x = 8;
    b.sec (x, rowA, PanelBuilder::secW (6), rowH, "GENERATOR");
    b.knob ("tempo", x, rowA, 0, 0); b.knob ("length", x, rowA, 1, 0); b.knob ("muta", x, rowA, 2, 0);
    b.knob ("mutb", x, rowA, 3, 0); b.knob ("offset", x, rowA, 4, 0); b.knob ("density", x, rowA, 5, 0);
    b.wide ("scale", x + 6, rowA + 16 + kCell + 6, 2 * kCell);
    b.knob ("range", x, rowA, 2, 1); b.knob ("root", x, rowA, 3, 1); b.knob ("shiftb", x, rowA, 4, 1);
    b.wide ("lock", x + 6 + 5 * kCell, rowA + 16 + kCell + 6, kCell - 4);
    x += PanelBuilder::secW (6) + 6;
    b.sec (x, rowA, PanelBuilder::secW (2), rowH, "MIXER");
    b.knob ("levela", x, rowA, 0, 0); b.knob ("levelb", x, rowA, 1, 0);

    x = 8;
    b.sec (x, rowB, PanelBuilder::secW (6), rowH, "VOICE A");
    b.knob ("atune", x, rowB, 0, 0); b.knob ("acut", x, rowB, 1, 0); b.knob ("ares", x, rowB, 2, 0);
    b.knob ("aenv", x, rowB, 3, 0); b.knob ("adecay", x, rowB, 4, 0);
    b.wide ("awave", x + 6, rowB + 16 + kCell + 20, 2 * kCell);
    x += PanelBuilder::secW (6) + 6;
    b.sec (x, rowB, PanelBuilder::secW (6), rowH, "VOICE B");
    b.knob ("btune", x, rowB, 0, 0); b.knob ("bcut", x, rowB, 1, 0); b.knob ("bres", x, rowB, 2, 0);
    b.knob ("benv", x, rowB, 3, 0); b.knob ("bdecay", x, rowB, 4, 0);
    b.wide ("bwave", x + 6, rowB + 16 + kCell + 20, 2 * kCell);

    const int inW = 4 * 54 + 12;
    b.sec (8, rowC, inW, 62, "PATCH IN");
    static const char* ins[] = { "clock", "reset", "pitcha", "pitchb" };
    for (int i = 0; i < 4; ++i) b.jackIn (ins[i], 8 + 6 + 27 + i * 54, rowC + 45);
    const int ox = 8 + inW + 6, ow = 7 * 54 + 12;
    b.sec (ox, rowC, ow, 62, "PATCH OUT");
    panel.plateX = ox + 6; panel.plateY = rowC + 18; panel.plateW = ow - 12; panel.plateH = 40;
    static const char* outs[] = { "seqa", "seqb", "gatea", "gateb", "voicea", "voiceb", "mix" };
    for (int i = 0; i < 7; ++i) b.jackOut (outs[i], ox + 6 + 27 + i * 54, rowC + 45);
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
