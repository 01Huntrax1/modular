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
#include "PlayBlocks.h"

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

/** Positionen in Pixeln der Bildvorlage; k rechnet auf Panel-Koordinaten um. */
struct Img
{
    Abs a;
    float k;
    Img (PanelLayout& p, float imageWidth) : a (p, 60, 3), k (1800.0f / imageWidth) {}
    int c (int v) const { return (int) std::lround ((float) v * k); }

    void text (int x, int y, const juce::String& t, int size = 6) { a.text (c (x), c (y), t, size); }
    /** Grosser (d=29) oder kleiner schwarzer Regler mit weisser Marke, Beschriftung darueber. */
    void knob (const juce::String& id, const juce::String& t, int x, int y, int d = 29)
    {
        a.knob (id, c (x), c (y), c (d), 0, 0xfff4f4f8);
        if (t.isNotEmpty()) text (x, y - d / 2 - 7, t, d < 20 ? 5 : 6);
    }
    void lever (const juce::String& id, const juce::String& up, const juce::String& down, int x, int y, bool bottomFirst = true)
    {
        a.lever (id, c (x), c (y - 8), c (y + 8), bottomFirst);
        if (up.isNotEmpty()) text (x, y - 13, up, 5);
        if (down.isNotEmpty()) text (x, y + 13, down, 5);
    }
    void button (const juce::String& id, const juce::String& t, int x, int y, bool momentary, uint32_t cap = 0xffb8b8bc, int d = 12)
    {
        a.button (id, c (x), c (y), c (d), momentary, cap);
        if (t.isNotEmpty()) text (x, y - d / 2 - 6, t, 5);
    }
    void led (int x, int y, uint32_t colour, const juce::String& param = {}, int value = 0) { a.dot (c (x), c (y), 18, colour, param, value); }
    void in (const juce::String& id, const juce::String& t, int x, int y) { a.in (id, c (x), c (y)); text (x, y - 10, t, 5); }
    void out (const juce::String& id, const juce::String& t, int x, int y) { a.out (id, c (x), c (y)); text (x, y - 10, t, 5); }
    void name (const juce::String& n, const juce::String& sub) { a.text (250, 728, n, 16); a.text (600, 728, sub, 7); }
    void patchBay (int x, int width) { a.vline (c (x), 20, 740); text ((x + width) / 2, 7, "IN / OUT", 7); }
};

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

        addParam (ParamInfo::knob ("lforate", "Rate", 0.1f, 350.0f, 3.0f, "Hz", 8.0f));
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
        addParam (ParamInfo::knob ("cutoff", "Cutoff", 20.0f, 20000.0f, 900.0f, "Hz", 800.0f));
        addParam (ParamInfo::knob ("res", "Reso", 0.0f, 1.0f, 0.3f));
        addParam (ParamInfo::knob ("vcfamt", "Mod", 0.0f, 1.0f, 0.4f));
        addParam (ParamInfo::choice ("vcfsrc", "Source", { "EG", "LFO" }, 0));
        addParam (ParamInfo::choice ("vcfpol", "Polarity", { "+", "-" }, 0));
        addParam (ParamInfo::choice ("vcfmode", "Mode", { "LP", "HP" }, 0));
        addParam (ParamInfo::knob ("attack", "Attack", 0.00125f, 3.0f, 0.003f, "s", 0.3f));
        addParam (ParamInfo::knob ("decay", "Decay", 0.00125f, 7.0f, 0.4f, "s", 0.5f));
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

    int panelState (const juce::String& key) const override
    {
        return key == "@step" ? step : -1;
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
            lfoPh += (double) clampv (p (LfoRate) * std::exp2 (in (ILfoRate)[i]), 0.01f, 600.0f) / sampleRate;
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
    Img g (panel, 545.0f);
    auto& a = g.a;
    g.name ("MAMA-32", "SEMI-MODULAR MONO SYNTH");
    g.knob ("freq", "FREQUENCY", 38, 31); g.lever ("wave", "PULSE", "SAW", 92, 31);
    g.knob ("pw", "PULSE WIDTH", 141, 31); g.knob ("mixvco", "MIX", 195, 31);
    g.knob ("cutoff", "CUTOFF", 258, 31); g.knob ("res", "RESONANCE", 322, 31);
    g.lever ("vcamode", "DRONE", "EG", 366, 31); g.knob ("volume", "VOLUME", 406, 31);
    g.knob ("glide", "GLIDE", 38, 84); g.lever ("modsrc", "EG", "LFO", 92, 87);
    g.knob ("modamt", "VCO MOD AMOUNT", 143, 84); g.lever ("moddest", "PWM", "PITCH", 198, 87);
    g.lever ("vcfmode", "HIGH PASS", "LOW PASS", 248, 87); g.lever ("vcfsrc", "EG", "LFO", 301, 87, false);
    g.knob ("vcfamt", "VCF MOD AMOUNT", 352, 84); g.lever ("vcfpol", "+", "-", 406, 87, false);
    g.knob ("tempo", "TEMPO / SWING", 73, 138); g.knob ("lforate", "LFO RATE", 143, 138);
    g.lever ("lfowave", "SQUARE", "TRI", 197, 139); g.knob ("attack", "ATTACK", 248, 138);
    g.button ("sustain", "SUSTAIN", 300, 139, false);
    g.knob ("decay", "DECAY", 352, 138); g.knob ("mixnoise", "NOISE LEVEL", 406, 138);
    g.button ("run", "RUN / STOP", 101, 199, false);
    g.knob ("length", "LENGTH", 29, 199, 16); g.knob ("gatelen", "GATE LEN", 55, 199, 16); g.knob ("swing", "SWING", 77, 199, 16);
    for (int i = 0; i < kSteps; ++i)
    {
        const juce::String n (i + 1);
        const int x = 222 + (i % 8) * 29, y = i < 8 ? 185 : 212;
        g.led (x - 10, y - 9, 0xffff5348, "@step", i);
        g.knob ("s" + n, "", x, y, 16);
        g.text (x, y - 12, n, 5);
    }
    // MIDI-Buchse ist nur Zierde (MIDI kommt vom Host)
    for (int i = 0; i < 5; ++i) g.led (15 + i * 4, 172 - (i == 2 ? 4 : (i % 4 == 0 ? 0 : 3)), 0xff77777c);
    g.text (21, 158, "MIDI IN", 5);

    g.patchBay (434, 545);
    const int x1 = 453, x2 = 477, x3 = 501, x4 = 525;
    g.in ("mixext", "EXT AUDIO", x1, 28); g.in ("mixvco", "MIX VCO", x2, 28); g.in ("vca", "VCA CV", x3, 28); g.out ("out", "VCA", x4, 28);
    g.out ("noise", "NOISE", x1, 51); g.in ("cutoff", "VCF CUTOFF", x2, 51); g.in ("res", "VCF RES", x3, 51); g.out ("vcf", "VCF", x4, 51);
    g.in ("pitch", "1V/OCT", x1, 74); g.in ("linfm", "LIN FM", x2, 74); g.out ("vco", "SAW", x3, 74); g.out ("pulse", "PULSE", x4, 74);
    g.in ("expfm", "VCO MOD", x1, 97); g.in ("lforate", "LFO RATE", x2, 97); g.out ("lfotri", "LFO TRI", x3, 97); g.out ("lfosq", "LFO SQ", x4, 97);
    g.in ("pwm", "PWM", x1, 120); g.out ("mix", "VC MIX", x4, 120);
    g.in ("gate", "GATE", x1, 143); g.out ("eg", "EG", x2, 143);
    g.in ("clock", "TEMPO", x1, 166); g.in ("run", "RUN/STOP", x2, 166); g.in ("reset", "RESET", x3, 166); g.out ("pitch", "KB", x4, 166);
    g.out ("gate", "GATE", x4, 189);
    juce::ignoreUnused (a);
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

        addParam (ParamInfo::knob ("tempo", "Tempo", 10.0f, 10000.0f, 110.0f, "bpm", 180.0f));
        addParam (ParamInfo::knob ("seqpitch", "Seq Pitch", 0.0f, 1.0f, 0.5f));
        addParam (ParamInfo::toggle ("run", "Run", true));
        addParam (ParamInfo::toggle ("trigger", "Trigger", false));
        addParam (ParamInfo::knob ("v1freq", "Freq", -60.0f, 60.0f, -12.0f, "st"));
        addParam (ParamInfo::knob ("v1eg", "EG Amt", 0.0f, 1.0f, 0.4f));
        addParam (ParamInfo::choice ("v1wave", "Wave", { "Tri", "Saw", "Sq" }, 0));
        addParam (ParamInfo::knob ("v2freq", "Freq", -60.0f, 60.0f, -5.0f, "st"));
        addParam (ParamInfo::knob ("v2eg", "EG Amt", 0.0f, 1.0f, 0.3f));
        addParam (ParamInfo::choice ("v2wave", "Wave", { "Tri", "Saw", "Sq" }, 1));
        addParam (ParamInfo::knob ("vcodecay", "VCO Decay", 0.005f, 3.0f, 0.15f, "s", 0.3f));
        addParam (ParamInfo::knob ("fm12", "FM 1>2", 0.0f, 1.0f, 0.0f));
        addParam (ParamInfo::toggle ("sync", "Sync", false));
        addParam (ParamInfo::knob ("mixv1", "VCO 1", 0.0f, 1.0f, 0.8f));
        addParam (ParamInfo::knob ("mixv2", "VCO 2", 0.0f, 1.0f, 0.5f));
        addParam (ParamInfo::knob ("mixnoise", "Noise", 0.0f, 1.0f, 0.1f));
        addParam (ParamInfo::knob ("volume", "Volume", 0.0f, 1.0f, 0.8f));
        addParam (ParamInfo::knob ("cutoff", "Cutoff", 20.0f, 20000.0f, 1500.0f, "Hz", 800.0f));
        addParam (ParamInfo::knob ("res", "Reso", 0.0f, 1.0f, 0.3f));
        addParam (ParamInfo::knob ("vcfamt", "Mod", 0.0f, 1.0f, 0.4f));
        addParam (ParamInfo::knob ("vcfdecay", "Decay", 0.01f, 10.0f, 0.2f, "s", 0.5f));
        addParam (ParamInfo::choice ("vcfmode", "Mode", { "LP", "HP" }, 0));
        addParam (ParamInfo::knob ("vcaattack", "Attack", 0.001f, 0.1f, 0.001f, "s", 0.01f));
        addParam (ParamInfo::knob ("vcadecay", "Decay", 0.01f, 3.0f, 0.3f, "s", 0.3f));
        static const int pitches[kSteps] = { 0, 0, 7, 0, 5, 0, 12, 3 };
        static const float vels[kSteps] = { 1.0f, 0.5f, 0.8f, 0.5f, 1.0f, 0.4f, 0.7f, 0.6f };
        for (int i = 0; i < kSteps; ++i)
            addParam (ParamInfo::knob ("p" + juce::String (i + 1), "P" + juce::String (i + 1), -60.0f, 60.0f, (float) pitches[i], "st", 0.0f, 1.0f));
        for (int i = 0; i < kSteps; ++i)
            addParam (ParamInfo::knob ("v" + juce::String (i + 1), "V" + juce::String (i + 1), 0.0f, 1.0f, vels[i]));

        addParam (ParamInfo::knob ("noisevcf", "Noise VCF", 0.0f, 1.0f, 0.0f));
        addParam (ParamInfo::toggle ("advance", "Advance", false));
        noiseVcfIdx = findParam ("noisevcf");
        advanceIdx = findParam ("advance");

        buildPanel();
    }

    int panelState (const juce::String& key) const override
    {
        return key == "@step" ? step : -1;
    }

    const PanelLayout* customPanel() const override { return &panel; }

    void reset() override
    {
        edAdv = {};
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
            if (edAdv.rising (p (advanceIdx))) fire = true;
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

            const float fc = clampv (p (Cutoff) * std::exp2 (eF * p (VcfAmt) * 5.0f + in (ICutoff)[i] * 2.0f
                                                             + noise * p (noiseVcfIdx) * 3.0f), 15.0f, 0.45f * sr);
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
    int noiseVcfIdx = 0, advanceIdx = 0;
    EdgeDetector edAdv;
};

void DrummerSynth::buildPanel()
{
    Img g (panel, 545.0f);
    g.name ("DFM DRUMMER", "SEMI-MODULAR PERCUSSION SYNTH");
    g.knob ("vcodecay", "VCO DECAY", 29, 38); g.knob ("seqpitch", "SEQ PITCH", 71, 43, 18);
    g.knob ("v1eg", "VCO 1 EG AMT", 105, 38); g.knob ("v1freq", "VCO 1 FREQUENCY", 157, 38, 36);
    g.text (205, 24, "VCO 1 WAVE", 5); g.a.rotary ("v1wave", g.c (205), g.c (40), g.c (15));
    g.knob ("mixv1", "VCO 1 LEVEL", 237, 36, 16); g.knob ("mixnoise", "NOISE LEVEL", 237, 69, 16); g.knob ("mixv2", "VCO 2 LEVEL", 237, 102, 16);
    g.lever ("vcfmode", "HP", "LP", 271, 40);
    g.knob ("cutoff", "CUTOFF", 309, 38); g.knob ("res", "RESONANCE", 356, 38);
    g.knob ("vcaattack", "VCA ATTACK", 399, 43, 18); g.knob ("volume", "VOLUME", 423 + 14, 38);
    g.knob ("fm12", "1>2 FM AMOUNT", 29, 100); g.button ("sync", "HARD SYNC", 71, 102, false);
    g.knob ("v2eg", "VCO 2 EG AMT", 105, 100); g.knob ("v2freq", "VCO 2 FREQUENCY", 157, 100, 36);
    g.text (205, 86, "VCO 2 WAVE", 5); g.a.rotary ("v2wave", g.c (205), g.c (102), g.c (15));
    g.knob ("vcfdecay", "VCF DECAY", 277, 100); g.knob ("vcfamt", "VCF EG AMT", 325, 100);
    g.knob ("noisevcf", "NOISE / VCF MOD", 379, 100); g.knob ("vcadecay", "VCA DECAY", 437, 100);
    g.button ("trigger", "TRIGGER", 31, 160, false, 0xffb8b8bc, 16);
    g.knob ("tempo", "TEMPO", 77, 160);
    g.button ("run", "RUN / STOP", 35, 198, false, 0xffd9473a, 16);
    g.button ("advance", "ADVANCE", 96, 198, true, 0xffb8b8bc, 14);
    g.text (128, 157, "PITCH", 5); g.text (128, 196, "VELOCITY", 5);
    for (int i = 0; i < kSteps; ++i)
    {
        const juce::String n (i + 1);
        const int x = 149 + i * 41;
        g.text (x, 137, n, 8);
        g.knob ("p" + n, "", x, 157, 18);
        g.led (x, 176, 0xffff5348, "@step", i);
        g.knob ("v" + n, "", x, 196, 18);
    }
    g.patchBay (466, 545);
    const int x1 = 481, x2 = 505, x3 = 529;
    g.in ("trig", "TRIGGER", x1, 28); g.in ("vca", "VCA CV", x2, 28); g.out ("out", "VCA", x3, 28);
    g.in ("reset", "RESET", x1, 52); g.in ("decay", "VCA DECAY", x2, 52); g.out ("noise", "NOISE", x3, 52);
    g.in ("ext", "EXT AUDIO", x1, 76); g.in ("cutoff", "CUTOFF", x2, 76); g.out ("vcf", "VCF", x3, 76);
    g.in ("v1", "VCO 1 CV", x1, 100); g.in ("v2", "VCO 2 CV", x2, 100); g.out ("v1", "VCO 1", x3, 100);
    g.out ("v2", "VCO 2", x3, 124); g.out ("vel", "VELOCITY", x3, 148);
    g.out ("trigout", "TRIGGER", x3, 172); g.out ("seqpitch", "PITCH", x3, 196);
}

// ===========================================================================
// Subharmonix: polyrhythmischer Synth mit Subharmonischen
/** Quantisierung wie beim Vorbild: gleichstufig oder rein gestimmt, chromatisch oder diatonisch (0 = aus). */
inline float quantiseHarmonic (float st, int mode)
{
    if (mode == 0) return st;
    static const float ratio[12] = { 1.0f, 16.0f / 15.0f, 9.0f / 8.0f, 6.0f / 5.0f, 5.0f / 4.0f, 4.0f / 3.0f,
                                     45.0f / 32.0f, 3.0f / 2.0f, 8.0f / 5.0f, 5.0f / 3.0f, 9.0f / 5.0f, 15.0f / 8.0f };
    const float note = quantiseSemis (st, (mode == 2 || mode == 4) ? 2 : 1);
    if (mode < 3) return note;
    const int n = (int) std::lround (note);
    const int oct = (int) std::floor ((float) n / 12.0f);
    return 12.0f * ((float) oct + std::log2 (ratio[n - oct * 12]));
}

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

        addParam (ParamInfo::knob ("tempo", "Tempo", 10.0f, 1500.0f, 100.0f, "bpm", 150.0f));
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
        addParam (ParamInfo::knob ("cutoff", "Cutoff", 20.0f, 20000.0f, 1800.0f, "Hz", 900.0f));
        addParam (ParamInfo::knob ("res", "Reso", 0.0f, 1.0f, 0.3f));
        addParam (ParamInfo::knob ("vcfamt", "EG Amt", 0.0f, 1.0f, 0.4f));
        addParam (ParamInfo::knob ("vcfa", "VCF A", 0.001f, 10.0f, 0.002f, "s", 0.2f));
        addParam (ParamInfo::knob ("vcfd", "VCF D", 0.005f, 10.0f, 0.4f, "s", 0.4f));
        addParam (ParamInfo::knob ("vcaa", "VCA A", 0.001f, 10.0f, 0.002f, "s", 0.2f));
        addParam (ParamInfo::knob ("vcad", "VCA D", 0.005f, 10.0f, 0.5f, "s", 0.4f));
        addParam (ParamInfo::knob ("level", "Level", 0.0f, 1.0f, 0.8f));
        addParam (ParamInfo::choice ("quant", "Quantize", { "Off", "12-ET", "8-ET", "12-JI", "8-JI" }, 1));
        static const int s1[4] = { 0, 7, 3, 10 }, s2[4] = { 0, 5, 7, 12 };
        for (int i = 0; i < 4; ++i) addParam (ParamInfo::knob ("a" + juce::String (i + 1), "A" + juce::String (i + 1), -12.0f, 24.0f, (float) s1[i], "st", 0.0f, 1.0f));
        for (int i = 0; i < 4; ++i) addParam (ParamInfo::knob ("b" + juce::String (i + 1), "B" + juce::String (i + 1), -12.0f, 24.0f, (float) s2[i], "st", 0.0f, 1.0f));
        static const int divs[4] = { 4, 3, 6, 8 };
        for (int i = 0; i < 4; ++i) addParam (ParamInfo::knob ("div" + juce::String (i + 1), "R" + juce::String (i + 1), 1.0f, 16.0f, (float) divs[i], "", 0.0f, 1.0f));
        static const int asg[4] = { 3, 4, 0, 0 };
        for (int i = 0; i < 4; ++i)
            addParam (ParamInfo::choice ("asg" + juce::String (i + 1), "Asg " + juce::String (i + 1),
                                         { "EG", "S1", "S2", "E+1", "E+2", "1+2", "All" }, asg[i]));

        addParam (ParamInfo::choice ("wave1", "Wave 1", { "Saw", "Square" }, 0));
        addParam (ParamInfo::choice ("wave2", "Wave 2", { "Saw", "Square" }, 0));
        addParam (ParamInfo::toggle ("play", "Play", true));
        for (auto* id : { "rstbtn", "trigbtn", "trigbtn2", "nextbtn" })
            addParam (ParamInfo::toggle (id, id, false));
        extraIdx = findParam ("wave1");

        buildPanel();
    }

    int panelState (const juce::String& key) const override
    {
        return key == "@seqa" ? seq[0] : key == "@seqb" ? seq[1] : -1;
    }

    const PanelLayout* customPanel() const override { return &panel; }

    void reset() override
    {
        for (auto& o : osc) o.reset();
        subPh[0] = subPh[1] = subPh[2] = subPh[3] = 0.0;
        lad.reset(); clk.reset(); eVcf.reset(); eVca.reset(); edReset = {};
        beat = -1; seq[0] = seq[1] = 0;
        for (auto& c : counter) c = 0;
        for (auto& e : edKey) e = {};
    }

    void process (int n) override
    {
        const bool extClock = isConnected (IClock);
        const float sr = (float) sampleRate;
        const int quant = (int) p (Quant);

        for (int i = 0; i < n; ++i)
        {
            if (edKey[0].rising (p (extraIdx + 3))) { beat = -1; seq[0] = seq[1] = 0; }
            if (edReset.rising (in (IReset)[i])) { beat = -1; seq[0] = seq[1] = 0; for (auto& c : counter) c = 0; }
            const bool fire = clk.tick (extClock, in (IClock)[i], p (Tempo), 2.0f, 0.0f, p (extraIdx + 2) > 0.5f, sampleRate);
            bool trigEg = edKey[1].rising (p (extraIdx + 4));
            if (edKey[2].rising (p (extraIdx + 5))) trigEg = true;
            if (edKey[3].rising (p (extraIdx + 6))) { seq[0] = (seq[0] + 1) % 4; seq[1] = (seq[1] + 1) % 4; }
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

            const float st1 = quantiseHarmonic (p (Seq1 + seq[0]), quant);
            const float st2 = quantiseHarmonic (p (Seq2 + seq[1]), quant);
            out (OSeq1)[i] = st1 / 12.0f;
            out (OSeq2)[i] = st2 / 12.0f;
            for (int r = 0; r < 4; ++r) out (ORhy1 + r)[i] = rhy[r];

            // VCO 1 / VCO 2 (Saege) und je zwei Subharmonische (Rechteck bei f / n)
            const float fa = octToHz (p (V1Freq) / 12.0f + st1 / 12.0f + in (IV1)[i]);
            const float fb = octToHz (p (V2Freq) / 12.0f + st2 / 12.0f + in (IV2)[i]);
            float s, t, w1, sq1, w2, sq2;
            osc[0].tick (fa, sampleRate, 0.5f, false, s, t, w1, sq1);
            osc[1].tick (fb, sampleRate, 0.5f, false, s, t, w2, sq2);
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
            if (p (extraIdx) > 0.5f) w1 = sq1 * 0.8f;
            if (p (extraIdx + 1) > 0.5f) w2 = sq2 * 0.8f;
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
    int extraIdx = 0;
    EdgeDetector edKey[4];
};

void Subharmonix::buildPanel()
{
    Img g (panel, 545.0f);
    auto& a = g.a;
    g.name ("SUBHARMONIX", "SEMI-MODULAR POLYRHYTHMIC SYNTH");
    g.text (58, 9, "SEQUENCER 1"); g.text (58, 55, "SEQUENCER 2"); g.text (58, 102, "POLYRHYTHM");
    for (int i = 0; i < 4; ++i)
    {
        const juce::String n (i + 1);
        const int x = 18 + i * 27;
        g.knob ("a" + n, "STEP " + n, x, 29, 16); g.led (x, 45, 0xffff5348, "@seqa", i);
        g.knob ("b" + n, "STEP " + n, x, 76, 16); g.led (x, 92, 0xffff5348, "@seqb", i);
        g.knob ("div" + n, "RHYTHM " + n, x, 125, 20);
        g.text (x, 143, "ASSIGN", 5); a.rotary ("asg" + n, g.c (x), g.c (159), g.c (14), 0xffd9473a);
    }
    g.knob ("tempo", "TEMPO", 40, 196);
    g.button ("rstbtn", "RESET", 82, 180, true); g.button ("trigbtn", "EG", 100, 180, true, 0xffd9473a);
    g.button ("nextbtn", "NEXT", 118, 180, true);
    g.button ("play", "PLAY", 82, 207, false, 0xffd9473a); g.button ("trigbtn2", "TRIGGER", 110, 207, true);
    g.text (217, 10, "OSCILLATORS", 9);
    g.knob ("v1freq", "VCO 1 FREQ", 180, 37, 34); g.knob ("v2freq", "VCO 2 FREQ", 254, 37, 34);
    g.lever ("wave1", "SQUARE", "SAW", 146, 42); g.lever ("wave2", "SQUARE", "SAW", 288, 42);
    g.knob ("sub1", "SUB 1 FREQ", 161, 88, 24); g.knob ("sub2", "SUB 2 FREQ", 197, 88, 24);
    g.knob ("sub3", "SUB 1 FREQ", 237, 88, 24); g.knob ("sub4", "SUB 2 FREQ", 273, 88, 24);
    g.knob ("mixv1", "VCO 1 LEVEL", 180, 143, 22); g.knob ("mixv2", "VCO 2 LEVEL", 254, 143, 22);
    g.text (217, 134, "QUANTIZE", 5); a.rotary ("quant", g.c (217), g.c (150), g.c (15));
    g.knob ("mixs1", "SUB 1 LEVEL", 161, 189, 22); g.knob ("mixs2", "SUB 2 LEVEL", 197, 189, 22);
    g.knob ("mixs3", "SUB 1 LEVEL", 237, 189, 22); g.knob ("mixs4", "SUB 2 LEVEL", 273, 189, 22);
    g.knob ("cutoff", "CUTOFF", 341, 32); g.knob ("level", "VOLUME", 392, 32);
    g.knob ("res", "RESONANCE", 341, 82); g.knob ("vcfamt", "VCF EG AMT", 392, 82);
    g.knob ("vcfa", "VCF ATTACK", 341, 134); g.knob ("vcfd", "VCF DECAY", 392, 134);
    g.knob ("vcaa", "VCA ATTACK", 341, 186); g.knob ("vcad", "VCA DECAY", 392, 186);
    g.patchBay (419, 545);
    const int x1 = 438, x2 = 465, x3 = 492, x4 = 525;
    g.in ("v1", "VCO 1", x1, 29); g.out ("v1", "VCO 1", x2, 29); g.in ("vca", "VCA CV", x4, 29);
    g.out ("seq1", "SEQ 1", x1, 53); g.out ("mix", "MIX", x2, 53); g.out ("out", "VCA", x4, 53);
    g.in ("v2", "VCO 2", x1, 77); g.out ("v2", "VCO 2", x2, 77); g.in ("cutoff", "CUTOFF", x4, 77);
    g.out ("seq2", "SEQ 2", x1, 101);
    g.in ("reset", "RESET", x2, 125);
    g.out ("rhy1", "RHYTHM 1", x1, 155); g.out ("rhy2", "RHYTHM 2", x2, 155); g.out ("rhy3", "RHYTHM 3", x3, 155); g.out ("rhy4", "RHYTHM 4", x4, 155);
    g.in ("clock", "CLOCK", x2, 189);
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
        addInput ("pwm", "PWM");
        addInput ("trig", "Trigger");
        for (int i = 0; i < kBands; ++i) addInput ("cv" + juce::String (i + 1), "VCA CV " + juce::String (i + 1));
        for (int i = 0; i < kBands; ++i) addOutput ("env" + juce::String (i + 1), "Env " + juce::String (i + 1));

        addParam (ParamInfo::choice ("mode", "Mode", { "Vocoder", "Bank" }, 0));
        addParam (ParamInfo::choice ("carrier", "Carrier", { "Oscillator", "Noise", "Osc + Noise", "External" }, 0));
        addParam (ParamInfo::knob ("tune", "Tune", -60.0f, 35.0f, -12.0f, "st"));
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
        addParam (ParamInfo::knob ("pw", "Width", 0.05f, 0.95f, 0.4f));
        addParam (ParamInfo::knob ("shiftrate", "LFO Rate", 0.05f, 500.0f, 0.5f, "Hz", 5.0f));
        addParam (ParamInfo::knob ("shiftamt", "LFO Amt", 0.0f, 1.0f, 0.0f));
        addParam (ParamInfo::knob ("egdecay", "Decay", 0.001f, 6.0f, 0.6f, "s", 0.5f));
        addParam (ParamInfo::choice ("vcamode", "VCA", { "On", "EG" }, 0));
        addParam (ParamInfo::choice ("hiss", "Bands 9/10", { "Buzz", "Hiss" }, 0));
        addParam (ParamInfo::toggle ("trigbtn", "Trigger", false));
        extraIdx = findParam ("pw");

        buildPanel();
    }

    int panelState (const juce::String& key) const override
    {
        return key == "@lfo" ? (lfoPhase < 0.5 ? 1 : 0) : -1;
    }

    const PanelLayout* customPanel() const override { return &panel; }

    void reset() override
    {
        for (auto& f : ana) f.reset();
        for (auto& f : syn) f.reset();
        for (auto& e : env) e = 0.0f;
        hpN.reset(); midi.reset(); vco.reset(); pitchZ = 0.0f; uv = 0.0f;
        eg.reset(); edTrig = {}; edKey = {}; lfoPhase = 0.0;
    }

    void process (int n) override
    {
        std::array<MidiEv, 64> events;
        const int numEv = collectMidi (ctx, n, events);
        int ev = 0;

        static const float centres[kBands] = { 230, 320, 560, 830, 1200, 1700, 2300, 3200, 4500, 5400 };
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
            vco.tick (octToHz (pitchV + p (Tune) / 12.0f), sampleRate, clampv (p (extraIdx) + in (4)[i] * 0.4f, 0.05f, 0.95f), false, s, t, saw, pulse);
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
            lfoPhase += (double) p (extraIdx + 1) / sampleRate;
            lfoPhase -= std::floor (lfoPhase);
            const float lfo = 1.0f - 4.0f * std::abs ((float) lfoPhase - 0.5f);
            const float shift = std::exp2 (p (Formant) + in (IFormant)[i] + lfo * p (extraIdx + 2));
            if (edTrig.rising (in (5)[i])) eg.trig();
            if (edKey.rising (p (extraIdx + 6))) eg.trig();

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
                out (4 + b)[i] = bankMode ? 0.0f : e;
                if (isConnected (6 + b)) e = in (6 + b)[i];   // VCA CV je Band
                syn[(size_t) b].process (carrier, centres[b] * shift, q, sampleRate, lp, bp, hp);
                outSum += (bp / q) * e * p (BandBase + b);
                envSum += e;
                if (b >= 7) hiEnv += e;
                if (b >= 8 && p (extraIdx + 5) > 0.5f) outSum += noise * 0.15f * e * p (BandBase + b);
            }

            // Zischlaute: Rauschen, vom Hochband-Pegel gesteuert
            float lp, bp, hp;
            hpN.process (noise, 5000.0f, 0.7f, sampleRate, lp, bp, hp);
            const float uvAmt = bankMode ? 0.0f : hp * hiEnv * p (Unvoiced) * 0.5f;
            uv = uvAmt;
            out (OEnv)[i] = envSum / (float) kBands;
            out (OUnvoiced)[i] = uvAmt;
            const float egv = eg.tick (0.002f, p (extraIdx + 3), sampleRate);
            const float amp = p (extraIdx + 4) > 0.5f ? egv : 1.0f;
            out (OOut)[i] = std::tanh ((outSum * 2.5f + uvAmt) * p (OutLevel)) * amp;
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
    PercEnv eg;
    EdgeDetector edTrig, edKey;
    double lfoPhase = 0.0;
    int extraIdx = 0;
};

void Spectravoice::buildPanel()
{
    Img g (panel, 549.0f);
    auto& a = g.a;
    g.name ("SPECTRAVOICE", "SEMI-MODULAR SPECTRAL PROCESSOR");
    // XLR-Buchse als Zierde, das Signal kommt ueber PROGRAM rechts
    g.text (40, 9, "PROGRAM INPUT", 6); a.dot (g.c (40), g.c (40), g.c (34), 0xff77777c); a.dot (g.c (40), g.c (40), g.c (27), 0xff09090b);
    for (int i = 0; i < 3; ++i) g.led (33 + i * 7, i == 1 ? 46 : 38, 0xffb0b0b4);
    g.knob ("sens", "GAIN LEVEL", 40, 98, 18);
    g.knob ("attack", "ATTACK", 75, 98, 16); g.knob ("release", "RELEASE", 75, 68, 16);
    g.button ("trigbtn", "TRIGGER", 38, 186, true, 0xffb8b8bc, 16);
    g.lever ("wave", "PULSE", "SAW", 89, 34);
    g.knob ("pw", "PULSE WIDTH", 160, 41); g.knob ("formant", "SPECTRAL SHIFT", 240, 41);
    g.knob ("shiftrate", "SHIFT LFO RATE", 305, 41); g.knob ("egdecay", "DECAY", 405, 41); g.knob ("outlevel", "VOLUME", 461, 41);
    g.led (367, 42, 0xffff5348, "@lfo", 1);
    g.knob ("tune", "VCO FREQ", 125, 91); g.text (178, 68, "CARRIER MIX", 6); a.rotary ("carrier", g.c (178), g.c (91), g.c (29));
    g.knob ("bandwidth", "RESONANCE", 289, 91); g.knob ("shiftamt", "SHIFT LFO AMT", 360, 91);
    g.knob ("carlevel", "CARRIER LEVEL", 225, 91, 20); g.knob ("unvoiced", "UNVOICED", 415, 91, 20);
    g.text (245, 122, "FILTER BANDS", 7);
    for (int i = 0; i < kBands; ++i)
    {
        const juce::String n (i + 1);
        const int x = 105 + i * 34;
        g.text (x, 133, n, 7);
        g.knob ("b" + n, "", x, 149, 16);
        g.in ("cv" + n, n + " VCA CV", x, 175);
        g.out ("env" + n, "ENV " + n, x, 200);
    }
    g.text (446, 74, "VCA MODE", 5); g.lever ("vcamode", "ON", "EG", 446, 96, false);
    g.text (446, 124, "BANDS 9/10", 5);
    g.lever ("hiss", "HISS", "BUZZ", 446, 147, true);
    g.lever ("mode", "VOCODER", "FILTER BANK", 446, 201, false);
    g.patchBay (476, 549);
    const int x1 = 494, x2 = 528;
    g.in ("mod", "PROGRAM", x1, 29); g.out ("out", "VCA", x2, 29);
    g.in ("car", "CARRIER", x1, 53); g.out ("carrier", "VCO", x2, 53);
    g.in ("pitch", "1V/OCT", x1, 77); g.out ("env", "ENV SUM", x2, 77);
    g.in ("pwm", "VCO PWM", x1, 101); g.out ("unvoiced", "UNVOICED", x2, 101);
    g.in ("formant", "SHIFT", x1, 125);
    g.in ("trig", "TRIGGER", x1, 149);
}

// ===========================================================================
// Labyrinx: zwei Oszillatoren mit Wellenfalter und Filter, zwei Schieberegister-Sequencer
// ===========================================================================
class Labyrinx : public Module
{
public:
    static constexpr int kBits = 8;
    enum P { VcoFreq, Eg1Pitch, Seq1Pitch, ModFreq, Eg2Pitch, Seq2Pitch, ModFm,
             VcoLvl, RingLvl, ModLvl, NoiseLvl, NoiseTone,
             Fold, FoldEg, FoldSeq, Bias, Cutoff, CutEg, CutSeq, Res, FilterMode, Order, Blend, Volume,
             Tempo, Run, Corrupt1, Corrupt2, Range1, Range2, EgMix, Eg1Decay, Eg2Decay, Scale,
             Buf1, Buf2, Len1, Len2, Shift1, Shift2, Flip1, Flip2, ResetBtn, Chain, Advance, Trigger };
    enum In { IClock, IReset, IPitchA, IPitchB, ITrig, IFold, ICutoff, IVca, IRun, IExt };
    enum Out { OSeqA, OSeqB, OGateA, OGateB, OVcw, OVcf, OMix, OVco, OMod, ORing, ONoise, OEg1, OEg2, OClock };

    Labyrinx() : Module ("labyrinx")
    {
        static const char* ins[] = { "clock", "reset", "pitcha", "pitchb", "trig", "fold", "cutoff", "vca", "run", "ext" };
        static const char* inN[] = { "Clock", "Reset", "VCO V/Oct", "Mod V/Oct", "Trigger", "VCW Fold", "Cutoff", "VCA", "Run", "Ext In" };
        for (int i = 0; i < 10; ++i) addInput (ins[i], inN[i]);
        static const char* outs[] = { "seqa", "seqb", "gatea", "gateb", "voicea", "voiceb", "mix", "vco", "modvco", "ring", "noise", "eg1", "eg2", "clockout" };
        static const char* outN[] = { "Seq 1", "Seq 2", "Bit 1", "Bit 2", "VCW", "VCF", "VCA", "VCO", "Mod VCO", "Ring", "Noise", "EG 1", "EG 2", "Clock" };
        for (int i = 0; i < 14; ++i) addOutput (outs[i], outN[i]);

        auto k = [this] (const char* id, const char* n, float lo, float hi, float def) { addParam (ParamInfo::knob (id, n, lo, hi, def)); };
        auto sw = [this] (const char* id, const char* n, bool def = false) { addParam (ParamInfo::toggle (id, n, def)); };
        k ("vcofreq", "VCO", -36.0f, 36.0f, -12.0f); k ("eg1pitch", "EG1 Amt", -1.0f, 1.0f, 0.0f); k ("seq1pitch", "Seq1 Amt", -1.0f, 1.0f, 1.0f);
        k ("modfreq", "Mod VCO", -36.0f, 36.0f, -5.0f); k ("eg2pitch", "EG2 Amt", -1.0f, 1.0f, 0.0f); k ("seq2pitch", "Seq2 Amt", -1.0f, 1.0f, 1.0f);
        k ("modfm", "Mod>VCO FM", 0.0f, 1.0f, 0.0f);
        k ("vcolvl", "VCO Lvl", 0.0f, 1.0f, 0.8f); k ("ringlvl", "Ring Lvl", 0.0f, 1.0f, 0.0f); k ("modlvl", "Mod Lvl", 0.0f, 1.0f, 0.4f);
        k ("noiselvl", "Noise Lvl", 0.0f, 1.0f, 0.0f); k ("noisetone", "Noise Tone", 0.0f, 1.0f, 0.7f);
        k ("fold", "Fold", 0.0f, 1.0f, 0.25f); k ("foldeg", "EG1/CV", -1.0f, 1.0f, 0.3f); k ("foldseq", "Seq1", -1.0f, 1.0f, 0.0f); k ("bias", "Bias", -1.0f, 1.0f, 0.0f);
        addParam (ParamInfo::knob ("cutoff", "Cutoff", 20.0f, 18000.0f, 1400.0f, "Hz", 800.0f));
        k ("cuteg", "EG1/CV", -1.0f, 1.0f, 0.4f); k ("cutseq", "Seq2", -1.0f, 1.0f, 0.0f); k ("res", "Reso", 0.0f, 1.0f, 0.35f);
        k ("filtmode", "LP > BP", 0.0f, 1.0f, 0.0f);
        addParam (ParamInfo::choice ("order", "Order", { "VCW>VCF", "Parallel", "VCF>VCW" }, 0));
        k ("blend", "Blend", 0.0f, 1.0f, 1.0f); k ("volume", "Volume", 0.0f, 1.0f, 0.8f);
        addParam (ParamInfo::knob ("tempo", "Tempo", 20.0f, 300.0f, 105.0f, "bpm", 100.0f));
        sw ("run", "Run", true);
        k ("corrupt1", "Corrupt 1", 0.0f, 1.0f, 0.15f); k ("corrupt2", "Corrupt 2", 0.0f, 1.0f, 0.1f);
        k ("range1", "CV Range 1", 0.0f, 1.0f, 0.5f); k ("range2", "CV Range 2", 0.0f, 1.0f, 0.4f);
        k ("egmix", "EG Trig Mix", 0.0f, 1.0f, 0.5f);
        addParam (ParamInfo::knob ("eg1decay", "EG1 Decay", 0.01f, 5.0f, 0.25f, "s", 0.3f));
        addParam (ParamInfo::knob ("eg2decay", "EG2 Decay", 0.01f, 5.0f, 0.4f, "s", 0.4f));
        addParam (ParamInfo::choice ("scale", "Scale", { "Off", "Chromatic", "Major", "Minor", "Pentatonic", "Whole Tone" }, 3));
        sw ("buf1", "Buffer 1"); sw ("buf2", "Buffer 2");
        sw ("len1", "Length 1"); sw ("len2", "Length 2"); sw ("shift1", "Shift 1"); sw ("shift2", "Shift 2");
        sw ("flip1", "Flip 1"); sw ("flip2", "Flip 2"); sw ("resetbtn", "Reset"); sw ("chain", "Chain Seq"); sw ("advance", "Advance"); sw ("trigger", "Trigger");

        initSequences();
        buildPanel();
    }

    const PanelLayout* customPanel() const override { return &panel; }

    int panelState (const juce::String& key) const override
    {
        // "@s<seq><bit>": 2 = aktueller Schritt, 1 = Bit gesetzt, 0 = aus
        if (key.length() != 4 || ! key.startsWith ("@s")) return -1;
        const auto& q = seq[key[2] == '2' ? 1 : 0];
        const int b = (int) (key[3] - '0');
        return b == q.pos ? 2 : (q.bit[(size_t) b] ? 1 : 0);
    }

    juce::String getExtraState() const override
    {
        juce::Array<juce::var> a;
        for (const auto& q : seq)
        {
            a.add (q.length);
            for (int i = 0; i < kBits; ++i) { a.add (q.bit[(size_t) i] ? 1 : 0); a.add (q.cv[(size_t) i]); }
        }
        return juce::JSON::toString (juce::var (a), true);
    }
    void setExtraState (const juce::String& state) override
    {
        const auto v = juce::JSON::parse (state);
        const auto* a = v.getArray();
        if (a == nullptr || a->size() != 2 * (1 + 2 * kBits)) return;
        int n = 0;
        for (auto& q : seq)
        {
            q.length = juce::jlimit (1, kBits, (int) (*a)[n++]);
            for (int i = 0; i < kBits; ++i)
            {
                q.bit[(size_t) i] = (int) (*a)[n++] != 0;
                q.cv[(size_t) i] = clampv ((float) (double) (*a)[n++], -1.0f, 1.0f);
            }
        }
    }

    void reset() override
    {
        vco.reset(); mod.reset(); filt.reset(); clk.reset(); eg1.reset(); eg2.reset();
        for (auto& e : ed) e = {};
        for (auto& q : seq) q.pos = -1;
        toneZ = 0.0f;
    }

    void process (int n) override
    {
        const float sr = (float) sampleRate;
        const bool extClock = isConnected (IClock);
        const int scale = (int) p (Scale);
        const int order = (int) p (Order);

        for (int i = 0; i < n; ++i)
        {
            if (ed[0].rising (in (IReset)[i]) || ed[1].rising (p (ResetBtn))) for (auto& q : seq) q.pos = -1;
            for (int s = 0; s < 2; ++s)
            {
                auto& q = seq[(size_t) s];
                if (ed[2 + s].rising (p (Len1 + s))) q.length = q.length <= 2 ? kBits : q.length - 1;
                if (ed[4 + s].rising (p (Shift1 + s))) { std::rotate (q.bit.begin(), q.bit.end() - 1, q.bit.end()); std::rotate (q.cv.begin(), q.cv.end() - 1, q.cv.end()); }
                if (ed[6 + s].rising (p (Flip1 + s))) { const int at = std::max (0, q.pos); q.bit[(size_t) at] = ! q.bit[(size_t) at]; }
            }

            const bool running = isConnected (IRun) ? in (IRun)[i] > 0.5f : p (Run) > 0.5f;
            bool fire = clk.tick (extClock, in (IClock)[i], p (Tempo), 4.0f, 0.0f, running, sampleRate);
            if (ed[8].rising (p (Advance))) fire = true;
            bool hit = ed[9].rising (in (ITrig)[i]);
            if (ed[10].rising (p (Trigger))) hit = true;
            if (fire)
            {
                const bool wrapped = step (0);
                if (p (Chain) < 0.5f || wrapped || seq[1].pos < 0) step (1);
                const bool g1 = seq[0].bit[(size_t) std::max (0, seq[0].pos)], g2 = seq[1].bit[(size_t) std::max (0, seq[1].pos)];
                if (g1) eg1.trig();
                const float m = p (EgMix);
                if ((g1 && m < 0.75f) || (g2 && m > 0.25f)) eg2.trig();
                clockPulse.trigger (sampleRate);
            }
            if (hit) { eg1.trig(); eg2.trig(); }

            const int p1 = std::max (0, seq[0].pos), p2 = std::max (0, seq[1].pos);
            const float v1 = quantiseSemis (seq[0].cv[(size_t) p1] * p (Range1) * 24.0f, scale) / 12.0f;
            const float v2 = quantiseSemis (seq[1].cv[(size_t) p2] * p (Range2) * 24.0f, scale) / 12.0f;
            const float e1 = eg1.tick (0.0008f, p (Eg1Decay), sampleRate);
            const float e2 = eg2.tick (0.0008f, p (Eg2Decay), sampleRate);
            out (OSeqA)[i] = v1;
            out (OSeqB)[i] = v2;
            out (OGateA)[i] = seq[0].pos >= 0 && seq[0].bit[(size_t) p1] ? 1.0f : 0.0f;
            out (OGateB)[i] = seq[1].pos >= 0 && seq[1].bit[(size_t) p2] ? 1.0f : 0.0f;
            out (OEg1)[i] = e1;
            out (OEg2)[i] = e2;
            out (OClock)[i] = clockPulse.process() ? 1.0f : 0.0f;

            const float fMod = octToHz (p (ModFreq) / 12.0f + p (Seq2Pitch) * v2 + p (Eg2Pitch) * e2 * 3.0f + in (IPitchB)[i]);
            float s, t, saw, sq;
            mod.tick (fMod, sampleRate, 0.5f, false, s, t, saw, sq);
            const float modOut = t;
            const float fVco = octToHz (p (VcoFreq) / 12.0f + p (Seq1Pitch) * v1 + p (Eg1Pitch) * e1 * 3.0f
                                        + in (IPitchA)[i] + modOut * p (ModFm) * 2.0f);
            float s2, t2, saw2, sq2;
            vco.tick (fVco, sampleRate, 0.5f, false, s2, t2, saw2, sq2);
            const float vcoOut = t2;
            const float ring = vcoOut * modOut;
            const float white = rng.white();
            toneZ += (0.02f + 0.98f * p (NoiseTone) * p (NoiseTone)) * (white - toneZ);
            out (OVco)[i] = vcoOut;
            out (OMod)[i] = modOut;
            out (ORing)[i] = ring;
            out (ONoise)[i] = toneZ;

            const float mix = vcoOut * p (VcoLvl) + ring * p (RingLvl) + modOut * p (ModLvl) + toneZ * p (NoiseLvl) + in (IExt)[i];

            const float foldAmt = clampv (p (Fold) + p (FoldEg) * e1 + p (FoldSeq) * v1 * 0.5f + in (IFold)[i], 0.0f, 1.0f);
            const float fc = clampv (p (Cutoff) * std::exp2 (p (CutEg) * e1 * 5.0f + p (CutSeq) * v2 * 2.0f + in (ICutoff)[i] * 2.0f), 15.0f, 0.45f * sr);
            const float res = p (Res), morph = p (FilterMode), bias = p (Bias);
            auto fold = [foldAmt, bias] (float x) { return std::sin ((x * (1.0f + foldAmt * 5.0f) + bias) * kTwoPi * 0.25f); };
            auto filter = [&] (float x)
            {
                float lp, bp, hp;
                filt.process (x, fc, 0.6f + res * res * 14.0f, sampleRate, lp, bp, hp);
                return lp + (bp - lp) * morph;
            };

            float vcw, vcf;
            if (order == 2) { vcf = filter (mix); vcw = fold (vcf); }
            else
            {
                vcw = fold (mix);
                vcf = filter (order == 0 ? vcw : mix);
            }
            const float blend = p (Blend);
            // Reihenschaltung: Blend 1 = Ende der Kette, parallel: 0 = VCW, 1 = VCF
            const float a = order == 2 ? vcf : vcw, b = order == 2 ? vcw : vcf;
            const float y = a + (b - a) * blend;
            out (OVcw)[i] = vcw;
            out (OVcf)[i] = std::tanh (vcf);
            const float amp = isConnected (IVca) ? in (IVca)[i] : e2;
            out (OMix)[i] = std::tanh (y) * amp * p (Volume) * 1.4f;
        }
    }

private:
    struct Register
    {
        std::array<bool, kBits> bit {};
        std::array<float, kBits> cv {};
        int length = kBits, pos = -1;
    };

    void initSequences()
    {
        static const int bits[2][kBits] = { { 1, 0, 1, 1, 0, 1, 0, 1 }, { 1, 0, 0, 1, 0, 0, 1, 0 } };
        static const float cvs[2][kBits] = { { 0.0f, 0.3f, 0.6f, -0.2f, 0.0f, 0.8f, -0.5f, 0.3f },
                                             { 0.0f, -0.4f, 0.2f, 0.5f, -0.6f, 0.0f, 0.7f, -0.2f } };
        for (int s = 0; s < 2; ++s)
            for (int i = 0; i < kBits; ++i) { seq[(size_t) s].bit[(size_t) i] = bits[s][i] != 0; seq[(size_t) s].cv[(size_t) i] = cvs[s][i]; }
    }

    /** Einen Schritt weiter; Corrupt veraendert den neuen Schritt, solange der Puffer nicht gehalten wird. */
    bool step (int s)
    {
        auto& q = seq[(size_t) s];
        q.pos = (q.pos + 1) % q.length;
        const float c = p (Corrupt1 + s);
        if (p (Buf1 + s) < 0.5f && c > 0.0f)
        {
            if (rng.white() * 0.5f + 0.5f < c) q.cv[(size_t) q.pos] = rng.white();
            if (rng.white() * 0.5f + 0.5f < c * 0.5f) q.bit[(size_t) q.pos] = ! q.bit[(size_t) q.pos];
        }
        return q.pos == 0;
    }

    void buildPanel();

    PanelLayout panel;
    Vco vco, mod;
    Svf filt;
    StepClock clk;
    PercEnv eg1, eg2;
    EdgeDetector ed[11];
    PulseGen clockPulse;
    Rng rng;
    std::array<Register, 2> seq;
    float toneZ = 0.0f;
};

void Labyrinx::buildPanel()
{
    Img g (panel, 545.0f);
    auto& a = g.a;
    g.name ("LABYRINX", "PARALLEL GENERATIVE SYNTH");
    g.knob ("vcofreq", "VCO FREQUENCY", 27, 37); g.knob ("eg1pitch", "EG1 AMT", 72, 33, 15); g.knob ("seq1pitch", "SEQ1 AMT", 106, 33, 15);
    g.knob ("modfm", "MOD>VCO FM", 88, 70, 15);
    g.knob ("vcolvl", "VCO LVL", 137, 37, 16); g.knob ("noiselvl", "NOISE LVL", 164, 59, 16); g.knob ("ringlvl", "RING MOD LVL", 137, 78, 16);
    g.knob ("noisetone", "NOISE TONE", 164, 103, 16); g.knob ("modlvl", "MOD VCO LVL", 137, 119, 16);
    g.knob ("modfreq", "MOD VCO FREQUENCY", 27, 103); g.knob ("eg2pitch", "EG2 AMT", 72, 103, 15); g.knob ("seq2pitch", "SEQ2 AMT", 106, 103, 15);
    g.knob ("fold", "VCW FOLD", 206, 40); g.knob ("foldeg", "EG1/CV AMT", 243, 36, 15); g.knob ("foldseq", "SEQ1 AMT", 277, 36, 15);
    g.knob ("bias", "VCW BIAS", 324, 40); g.knob ("blend", "BLEND", 372, 40); g.knob ("volume", "VOLUME", 420, 40);
    g.knob ("cutoff", "VCF CUTOFF", 206, 110); g.knob ("cuteg", "EG1/CV AMT", 243, 106, 15); g.knob ("cutseq", "SEQ2 AMT", 277, 106, 15);
    g.text (264, 62, "ORDER", 5); g.text (264, 68, "VCW>VCF", 5); g.text (264, 90, "VCF>VCW", 5); g.text (283, 79, "PAR.", 5);
    a.rotary ("order", g.c (264), g.c (79), g.c (13));
    g.knob ("res", "RESONANCE", 324, 110); g.knob ("filtmode", "FILTER MODE", 372, 110); g.knob ("egmix", "EG TRIG MIX", 372, 176);
    g.text (371, 195, "SEQ1", 5); g.text (389, 195, "SEQ2", 5);
    a.rotary ("scale", g.c (420), g.c (108), g.c (16)); g.text (420, 92, "SCALE", 5);
    g.button ("trigger", "TRIGGER", 31, 161, true, 0xffb8b8bc, 16);
    g.button ("run", "RUN / STOP", 31, 199, false, 0xffd9473a, 16);
    g.knob ("tempo", "TEMPO", 70, 180);
    g.button ("buf1", "BUFFER", 107, 155, false); g.button ("len1", "LENGTH", 130, 155, true);
    g.button ("shift1", "BIT SHIFT", 151, 155, true); g.button ("flip1", "BIT FLIP", 172, 155, true);
    g.button ("resetbtn", "RESET", 107, 180, true); g.button ("chain", "CHAIN SEQ", 130, 180, false);
    g.button ("buf2", "BUFFER 2", 151, 180, false);
    g.button ("advance", "ADVANCE", 107, 205, true); g.button ("len2", "LENGTH", 130, 205, true);
    g.button ("shift2", "BIT SHIFT", 151, 205, true); g.button ("flip2", "BIT FLIP", 172, 205, true);
    g.knob ("corrupt1", "CORRUPT", 197, 162, 20); g.knob ("corrupt2", "CORRUPT", 197, 199, 20);
    g.text (259, 147, "BITS", 7);
    g.text (217, 161, "SEQ1", 5); g.text (217, 198, "SEQ2", 5);
    for (int i = 0; i < kBits; ++i)
    {
        const int x = 232 + i * 8;
        g.text (x, 180, juce::String (i + 1), 5);
        for (int sn = 0; sn < 2; ++sn)
        {
            const int y = sn == 0 ? 162 : 199;
            const juce::String key = "@s" + juce::String (sn + 1) + juce::String (i);
            g.led (x, y, 0xff6dd36d, key, 1);
            g.led (x, y, 0xffff5348, key, 2);
        }
    }
    g.knob ("range1", "SEQ1 CV RANGE", 319, 162, 20); g.knob ("range2", "SEQ2 CV RANGE", 319, 199, 20);
    g.knob ("eg1decay", "EG1 DECAY", 420, 162, 20); g.knob ("eg2decay", "EG2 (VCA) DECAY", 420, 199, 20);
    g.patchBay (441, 545);
    const int x1 = 456, x2 = 480, x3 = 504, x4 = 528;
    g.in ("pitcha", "VCO V/OCT", x1, 29); g.in ("pitchb", "MOD V/OCT", x2, 29); g.in ("trig", "TRIGGER", x3, 29); g.out ("mix", "VCA", x4, 29);
    g.out ("noise", "NOISE", x1, 53); g.out ("ring", "RING", x2, 53); g.out ("modvco", "MOD VCO", x3, 53); g.out ("vco", "VCO", x4, 53);
    g.in ("ext", "EXT IN", x1, 77); g.in ("fold", "FOLD", x2, 77); g.out ("voicea", "VCW", x3, 77); g.out ("voiceb", "VCF", x4, 77);
    g.in ("cutoff", "CUTOFF", x1, 101); g.in ("vca", "VCA CV", x2, 101); g.out ("eg1", "EG1", x3, 101); g.out ("eg2", "EG2", x4, 101);
    g.out ("seqa", "SEQ 1", x1, 125); g.out ("seqb", "SEQ 2", x2, 125); g.out ("gatea", "BIT 1", x3, 125); g.out ("gateb", "BIT 2", x4, 125);
    g.in ("clock", "CLOCK", x1, 149); g.in ("reset", "RESET", x2, 149); g.in ("run", "RUN", x3, 149); g.out ("clockout", "CLOCK", x4, 149);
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
