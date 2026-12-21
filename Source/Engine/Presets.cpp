#include "Presets.h"

namespace mod
{
namespace
{
/** Kleiner Helfer, damit die Presets lesbar bleiben. */
struct Builder
{
    Patch& patch;

    int add (const char* type, float x, float y) { return patch.addModule (type, x, y); }

    void set (int module, const char* param, float value) { patch.setParam (module, param, value); }

    void wire (int src, const char* out, int dst, const char* in) { patch.connect (src, out, dst, in); }
};

// Spaltenraster fuer die Positionen
constexpr float c0 = 20.0f, c1 = 230.0f, c2 = 440.0f, c3 = 650.0f, c4 = 860.0f, c5 = 1070.0f;
constexpr float r0 = 16.0f, r1 = 428.0f;

void buildEmpty (Patch& p)
{
    p.clear();
    Builder b { p };
    b.add ("output", c4, r0);
}

void buildInitSynth (Patch& p)
{
    p.clear();
    Builder b { p };
    const int midi = b.add ("midi", c0, r0);
    const int vco = b.add ("vco", c1, r0);
    const int vcf = b.add ("vcf", c2, r0);
    const int vca = b.add ("vca", c3, r0);
    const int out = b.add ("output", c4, r0);
    const int envA = b.add ("adsr", c2, r1);
    const int envF = b.add ("adsr", c1, r1);

    b.set (vco, "pw", 0.5f);
    b.set (vcf, "cutoff", 700.0f);
    b.set (vcf, "res", 0.35f);
    b.set (vcf, "cvamt", 3.0f);
    b.set (envF, "attack", 0.005f);
    b.set (envF, "decay", 0.4f);
    b.set (envF, "sustain", 0.25f);
    b.set (envA, "attack", 0.005f);
    b.set (envA, "release", 0.3f);

    b.wire (midi, "pitch", vco, "pitch");
    b.wire (midi, "gate", envA, "gate");
    b.wire (midi, "gate", envF, "gate");
    b.wire (vco, "saw", vcf, "in");
    b.wire (envF, "env", vcf, "cutoff");
    b.wire (vcf, "lp", vca, "in");
    b.wire (envA, "env", vca, "cv");
    b.wire (vca, "out", out, "l");
}

void buildFatBass (Patch& p)
{
    p.clear();
    Builder b { p };
    const int midi = b.add ("midi", c0, r0);
    const int saw = b.add ("vco", c1, r0);
    const int pulse = b.add ("vco", c1, r1);
    const int sub = b.add ("vco", c1, r1);
    const int mix = b.add ("mixer", c2, r0);
    const int lad = b.add ("ladder", c3, r0);
    const int shp = b.add ("waveshaper", c4, r0);
    const int vca = b.add ("vca", c5, r0);
    const int envA = b.add ("adsr", c3, r1);
    const int envF = b.add ("adsr", c2, r1);
    const int out = b.add ("output", c5, r1);

    b.set (pulse, "octave", -1.0f);
    b.set (pulse, "fine", 9.0f);
    b.set (pulse, "pw", 0.35f);
    b.set (sub, "octave", -2.0f);
    b.set (mix, "lvl1", 0.8f);
    b.set (mix, "lvl2", 0.6f);
    b.set (mix, "lvl3", 0.9f);
    b.set (lad, "cutoff", 220.0f);
    b.set (lad, "res", 0.45f);
    b.set (lad, "cvamt", 3.5f);
    b.set (envF, "attack", 0.002f);
    b.set (envF, "decay", 0.25f);
    b.set (envF, "sustain", 0.1f);
    b.set (envA, "attack", 0.003f);
    b.set (envA, "decay", 0.4f);
    b.set (envA, "sustain", 0.8f);
    b.set (envA, "release", 0.15f);
    b.set (shp, "drive", 0.25f);

    for (int v : { saw, pulse, sub }) b.wire (midi, "pitch", v, "pitch");
    b.wire (saw, "saw", mix, "in1");
    b.wire (pulse, "pulse", mix, "in2");
    b.wire (sub, "sine", mix, "in3");
    b.wire (midi, "gate", envA, "gate");
    b.wire (midi, "gate", envF, "gate");
    b.wire (mix, "out", lad, "in");
    b.wire (envF, "env", lad, "cutoff");
    b.wire (lad, "lp24", shp, "in");
    b.wire (shp, "out", vca, "in");
    b.wire (envA, "env", vca, "cv");
    b.wire (vca, "out", out, "l");
}

void buildSequencedPluck (Patch& p)
{
    p.clear();
    Builder b { p };
    const int clk = b.add ("clock", c0, r0);
    const int seq = b.add ("sequencer", c1, r0);
    const int vco = b.add ("vco", c2 + 60, r0);
    const int vcf = b.add ("vcf", c3 + 60, r0);
    const int vca = b.add ("vca", c4 + 60, r0);
    const int env = b.add ("adsr", c2 + 60, r1);
    const int dly = b.add ("delay", c3 + 60, r1);
    const int rev = b.add ("reverb", c4 + 60, r1);
    const int out = b.add ("output", c5 + 60, r0);

    b.set (clk, "bpm", 110.0f);
    b.set (clk, "sync", 0.0f);
    b.set (vco, "octave", 0.0f);
    b.set (vcf, "cutoff", 900.0f);
    b.set (vcf, "res", 0.4f);
    b.set (env, "attack", 0.002f);
    b.set (env, "decay", 0.22f);
    b.set (env, "sustain", 0.0f);
    b.set (env, "release", 0.2f);
    b.set (dly, "time", 340.0f);
    b.set (dly, "feedback", 0.45f);
    b.set (dly, "mix", 0.3f);
    b.set (rev, "mix", 0.25f);

    b.wire (clk, "clock", seq, "clock");
    b.wire (clk, "reset", seq, "reset");
    b.wire (seq, "pitch", vco, "pitch");
    b.wire (seq, "gate", env, "gate");
    b.wire (vco, "saw", vcf, "in");
    b.wire (env, "env", vcf, "cutoff");
    b.wire (vcf, "lp", vca, "in");
    b.wire (env, "env", vca, "cv");
    b.wire (vca, "out", dly, "in");
    b.wire (dly, "out", rev, "in");
    b.wire (rev, "l", out, "l");
    b.wire (rev, "r", out, "r");
}

void buildWobblePad (Patch& p)
{
    p.clear();
    Builder b { p };
    const int midi = b.add ("midi", c0, r0);
    const int vco1 = b.add ("vco", c1, r0);
    const int vco2 = b.add ("vco", c1, r1);
    const int mix = b.add ("mixer", c2, r0);
    const int vcf = b.add ("vcf", c3, r0);
    const int lfo = b.add ("lfo", c2, r1);
    const int env = b.add ("adsr", c3, r1);
    const int vca = b.add ("vca", c4, r0);
    const int rev = b.add ("reverb", c4, r1);
    const int out = b.add ("output", c5, r0);

    b.set (vco1, "pw", 0.4f);
    b.set (vco2, "fine", 12.0f);
    b.set (vco2, "pwmamt", 0.3f);
    b.set (mix, "lvl1", 0.7f);
    b.set (mix, "lvl2", 0.7f);
    b.set (vcf, "cutoff", 600.0f);
    b.set (vcf, "res", 0.5f);
    b.set (vcf, "cvamt", 1.5f);
    b.set (lfo, "rate", 0.35f);
    b.set (env, "attack", 1.2f);
    b.set (env, "release", 2.0f);
    b.set (env, "sustain", 0.9f);
    b.set (rev, "size", 0.85f);
    b.set (rev, "mix", 0.45f);

    for (int v : { vco1, vco2 }) b.wire (midi, "pitch", v, "pitch");
    b.wire (lfo, "tri", vco2, "pwm");
    b.wire (vco1, "saw", mix, "in1");
    b.wire (vco2, "pulse", mix, "in2");
    b.wire (mix, "out", vcf, "in");
    b.wire (lfo, "sine", vcf, "cutoff");
    b.wire (vcf, "lp", vca, "in");
    b.wire (midi, "gate", env, "gate");
    b.wire (env, "env", vca, "cv");
    b.wire (vca, "out", rev, "in");
    b.wire (rev, "l", out, "l");
    b.wire (rev, "r", out, "r");
}

void buildFmBell (Patch& p)
{
    p.clear();
    Builder b { p };
    const int midi = b.add ("midi", c0, r0);
    const int mod = b.add ("vco", c1, r0);
    const int car = b.add ("vco", c1, r1);
    const int envM = b.add ("adsr", c2, r0);
    const int envA = b.add ("adsr", c2, r1);
    const int amt = b.add ("vca", c3, r0);
    const int vca = b.add ("vca", c3, r1);
    const int rev = b.add ("reverb", c4, r0);
    const int out = b.add ("output", c5, r0);

    b.set (mod, "octave", 1.0f);
    b.set (mod, "coarse", 7.0f);
    b.set (car, "fmamt", 1.4f);
    b.set (envM, "attack", 0.001f);
    b.set (envM, "decay", 1.2f);
    b.set (envM, "sustain", 0.0f);
    b.set (envM, "release", 1.0f);
    b.set (envA, "attack", 0.001f);
    b.set (envA, "decay", 2.5f);
    b.set (envA, "sustain", 0.0f);
    b.set (envA, "release", 1.5f);
    b.set (rev, "size", 0.7f);
    b.set (rev, "mix", 0.35f);

    for (int v : { mod, car }) b.wire (midi, "pitch", v, "pitch");
    b.wire (midi, "gate", envM, "gate");
    b.wire (midi, "gate", envA, "gate");
    b.wire (mod, "sine", amt, "in");
    b.wire (envM, "env", amt, "cv");
    b.wire (amt, "out", car, "fm");
    b.wire (car, "sine", vca, "in");
    b.wire (envA, "env", vca, "cv");
    b.wire (vca, "out", rev, "in");
    b.wire (rev, "l", out, "l");
    b.wire (rev, "r", out, "r");
}

void buildAudioFx (Patch& p)
{
    p.clear();
    Builder b { p };
    const int in = b.add ("audioin", c0, r0);
    const int lfo = b.add ("lfo", c0, r1);
    const int vcf = b.add ("vcf", c1, r0);
    const int shp = b.add ("waveshaper", c2, r0);
    const int dly = b.add ("delay", c3, r0);
    const int rev = b.add ("reverb", c4, r0);
    const int out = b.add ("output", c5, r0);

    b.set (lfo, "rate", 0.25f);
    b.set (vcf, "cutoff", 1200.0f);
    b.set (vcf, "res", 0.55f);
    b.set (vcf, "cvamt", 2.0f);
    b.set (shp, "drive", 0.15f);
    b.set (dly, "time", 420.0f);
    b.set (dly, "mix", 0.3f);
    b.set (rev, "mix", 0.25f);

    b.wire (in, "l", vcf, "in");
    b.wire (lfo, "sine", vcf, "cutoff");
    b.wire (vcf, "lp", shp, "in");
    b.wire (shp, "out", dly, "in");
    b.wire (dly, "out", rev, "in");
    b.wire (rev, "l", out, "l");
    b.wire (rev, "r", out, "r");
}
void buildWestCoast (Patch& p)
{
    p.clear();
    Builder b { p };
    const int midi = b.add ("midi", c0, r0);
    const int osc = b.add ("wc_complex", c1, r0);
    const int lpg = b.add ("wc_lpg", c3, r0);
    const int fg = b.add ("wc_function", c2, r1);
    const int out = b.add ("output", c4, r0);

    b.set (osc, "ratio", 1.5f);
    b.set (osc, "fmamt", 0.25f);
    b.set (osc, "timbre", 0.55f);
    b.set (lpg, "decay", 0.35f);
    b.set (fg, "rise1", 0.002f);
    b.set (fg, "fall1", 0.6f);
    b.set (fg, "curve1", -0.7f);

    b.wire (midi, "pitch", osc, "voct");
    b.wire (midi, "gate", fg, "trig1");
    b.wire (osc, "complex", lpg, "in");
    b.wire (fg, "out1", lpg, "cv");
    b.wire (lpg, "out", out, "l");
    b.wire (lpg, "out", out, "r");
}

void buildNeutron (Patch& p)
{
    p.clear();
    Builder b { p };
    const int syn = b.add ("neutron", 20.0f, r0);
    const int out = b.add ("output", 900.0f, r0);
    b.set (syn, "cutoff", 600.0f);
    b.set (syn, "res", 0.45f);
    b.set (syn, "envamt", 3.0f);
    b.set (syn, "dmix", 0.25f);
    b.set (syn, "lfoamt", 0.3f);
    b.wire (syn, "out", out, "l");
    b.wire (syn, "out", out, "r");
}

void buildSystem55 (Patch& p)
{
    p.clear();
    Builder b { p };
    const int midi = b.add ("midi", c0, r0);
    const int osc = b.add ("s55_osc", c1, r0);
    const int lad = b.add ("s55_ladder", c2, r0);
    const int vca = b.add ("s55_vca", c3, r0);
    const int env = b.add ("s55_env", c1, r1);
    const int out = b.add ("output", c4, r0);

    b.set (osc, "range", 1.0f);
    b.set (osc, "freq", 0.0f);
    b.set (lad, "cutoff", 250.0f);
    b.set (lad, "emph", 0.45f);
    b.set (lad, "cv1", 0.35f);
    b.set (env, "t1", 0.005f);
    b.set (env, "t2", 0.35f);
    b.set (env, "sus", 0.15f);
    b.set (env, "t3", 0.25f);

    b.wire (midi, "pitch", osc, "v");
    b.wire (midi, "gate", env, "gate");
    b.wire (osc, "saw", lad, "in1");
    b.wire (env, "env", lad, "cv1");
    b.wire (lad, "out", vca, "in1");
    b.wire (env, "env", vca, "cv1");
    b.wire (vca, "out", out, "l");
    b.wire (vca, "out", out, "r");
}

/** Ein Semi-Modular-Synth direkt auf den Ausgang. */
void buildSolo (Patch& p, const char* type, const char* port, const std::vector<std::pair<const char*, float>>& params)
{
    p.clear();
    Builder b { p };
    const int syn = b.add (type, 20.0f, r0);
    const int out = b.add ("output", 940.0f, r0);
    for (auto& kv : params) b.set (syn, kv.first, kv.second);
    b.wire (syn, port, out, "l");
    b.wire (syn, port, out, "r");
}
void buildMama (Patch& p) { buildSolo (p, "mama32", "out", { { "run", 1.0f } }); }
void buildDrummer (Patch& p) { buildSolo (p, "dfmdrum", "out", {}); }
void buildSubharmonix (Patch& p) { buildSolo (p, "subharmonix", "out", {}); }
void buildLabyrinx (Patch& p) { buildSolo (p, "labyrinx", "mix", {}); }
void buildSpectravoice (Patch& p)
{
    p.clear();
    Builder b { p };
    const int midi = b.add ("midi", c0, r1);
    const int voc = b.add ("spectravoice", 20.0f, r0);
    const int out = b.add ("output", 940.0f, r0);
    b.set (voc, "mode", 1.0f);
    b.wire (midi, "pitch", voc, "pitch");
    b.wire (voc, "out", out, "l");
    b.wire (voc, "out", out, "r");
}

} // namespace

const std::vector<FactoryPreset>& factoryPresets()
{
    static const std::vector<FactoryPreset> presets = {
        { "Empty (Output only)", buildEmpty },
        { "Init Mono Synth", buildInitSynth },
        { "Fat Bass", buildFatBass },
        { "Sequenced Pluck", buildSequencedPluck },
        { "Wobble Pad", buildWobblePad },
        { "FM Bell", buildFmBell },
        { "Audio FX Chain", buildAudioFx },
        { "West Coast Pluck", buildWestCoast },
        { "Semi-Modular Bass", buildNeutron },
        { "System 55 Bass", buildSystem55 },
        { "Mama-32 Sequence", buildMama },
        { "DFM Drummer Groove", buildDrummer },
        { "Subharmonix Polyrhythm", buildSubharmonix },
        { "Labyrinx Generative", buildLabyrinx },
        { "Spectravoice Filter Bank", buildSpectravoice },
    };
    return presets;
}
} // namespace mod
