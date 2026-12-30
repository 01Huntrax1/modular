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

/** Startpatch des Effekt-Plugins: Eingang direkt auf den Ausgang. */
void buildEffect (Patch& p)
{
    p.clear();
    Builder b { p };
    const int in = b.add ("audioin", c0, r0);
    const int out = b.add ("output", c4, r0);
    b.wire (in, "l", out, "l");
    b.wire (in, "r", out, "r");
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
    b.set (lad, "fixed", 4.0f);
    b.set (lad, "regen", 0.45f);
    b.set (vca, "fixed", 0.0f);
    b.set (env, "t1", 0.005f);
    b.set (env, "t2", 0.35f);
    b.set (env, "esus", 0.15f);
    b.set (env, "t3", 0.25f);

    b.wire (midi, "pitch", osc, "fcv1");
    b.wire (midi, "gate", env, "gate");
    b.wire (osc, "saw", lad, "in");
    b.wire (env, "env", lad, "cv1");
    b.wire (lad, "out", vca, "in1");
    b.wire (env, "env", vca, "cv1");
    b.wire (vca, "out2", out, "l");
    b.wire (vca, "out2", out, "r");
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
        { "West Coast Pluck", buildWestCoast },
        { "Semi-Modular Bass", buildNeutron },
        { "System 55 Bass", buildSystem55 },
        { "Mama-32 Sequence", buildMama },
        { "DFM Drummer Groove", buildDrummer },
        { "Subharmonix Polyrhythm", buildSubharmonix },
        { "Labyrinx Generative", buildLabyrinx },
        { "Spectravoice Filter Bank", buildSpectravoice },
        { "Effekt: Audio durchschleifen", buildEffect }
    };
    return presets;
}
} // namespace mod
