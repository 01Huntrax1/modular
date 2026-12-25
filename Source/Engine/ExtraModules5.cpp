/*
    Weitere Module (Paket 5): Studio-Module, Ost-Filter, Zweifach-Bausteine und Effekte.
    Nur die Anordnung der Bedienelemente folgt Vorbildern; Grafik, Namen und DSP sind eigene Näherungen.
*/
#include "ModuleFactory.h"
#include "AnalogWaves.h"
#include "PanelHelpers.h"
#include "PlayBlocks.h"

#include <array>

namespace mod
{
namespace
{
using namespace blocks;
using namespace panels;

constexpr uint32_t kDark = 0xff1c1c20, kSilver = 0xffd9dade, kWhite = 0xfff2f2f4, kYellow = 0xffd8a81e, kGreen = 0xff3c8a3a, kBlue = 0xff1d55a5;

struct Mod5 : public Module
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
    void sec (const char* id, const char* name, float def) { kn (id, name, 0.001f, 10.0f, def, "s", 0.3f); }
    void sw (const char* id, const char* name, juce::StringArray items, int def = 0) { addParam (ParamInfo::choice (id, name, items, def)); }
    void ins (std::initializer_list<const char*> ids) { for (auto* i : ids) addInput (i, juce::String (i).toUpperCase()); }
    void outs (std::initializer_list<const char*> ids) { for (auto* i : ids) addOutput (i, juce::String (i).toUpperCase()); }
    int sel (int i) const { return (int) std::lround (p (i)); }
    float cv (int i, int s) const { return in (i)[s]; }
    float cv (int i, int s, float normal) const { return isConnected (i) ? in (i)[s] : normal; }
};

/** Rechnet Koordinaten aus der Bildvorlage (360 px hoch) in Frontplatten-Koordinaten um. */
struct Shot
{
    Abs a;
    float x0;
    Shot (PanelLayout& p, int hp, int theme, float left) : a (p, hp, theme), x0 (left) { p.dials = 2; }

    int X (float x) const { return (int) std::lround ((x - x0) * 2.111f); }
    static int Y (float y) { return (int) std::lround (y * 2.111f); }

    void knob (const char* id, float x, float y, int d, uint32_t cap = kDark, uint32_t ptr = kWhite) { a.knob (id, X (x), Y (y), Y ((float) d), cap, ptr); }
    void rot (const char* id, float x, float y, int d, uint32_t cap = kDark) { a.rotary (id, X (x), Y (y), Y ((float) d), cap); }
    void lever (const char* id, float x, float y0, float y1, bool bottomFirst = false) { a.lever (id, X (x), Y (y0), Y (y1), bottomFirst); }
    void slide (const char* id, float xa, float xb, float y) { a.slide (id, X (xa), X (xb), Y (y)); }
    void button (const char* id, float x, float y, int d, uint32_t cap) { a.button (id, X (x), Y (y), Y ((float) d), false, cap); }
    void in (const char* id, float x, float y) { a.in (id, X (x), Y (y)); }
    void out (const char* id, float x, float y) { a.out (id, X (x), Y (y)); }
    void text (float x, float y, const char* t, int size = 6) { a.text (X (x), Y (y), t, size); }
    void hline (float xa, float xb, float y) { a.hline (X (xa), X (xb), Y (y)); }
    void vline (float x, float ya, float yb) { a.vline (X (x), Y (ya), Y (yb)); }
    void frame (float xa, float ya, float xb, float yb) { a.frame (X (xa), Y (ya), X (xb), Y (yb)); }
    void poly (std::initializer_list<float> v)
    {
        std::vector<float> out;
        bool isX = true;
        for (float c : v) { out.push_back ((float) (isX ? X (c) : Y (c)) * 0.5f); isX = ! isX; }
        a.p.strokes.push_back (std::move (out));
    }
};

struct DcBlock
{
    float x1 = 0.0f, y1 = 0.0f;
    float process (float x) { y1 = x - x1 + 0.995f * y1; x1 = x; return y1; }
    void reset() { x1 = y1 = 0.0f; }
};

// ================================================================ Mini-Oszillator
class MiniOsc : public Mod5
{
public:
    MiniOsc() : Mod5 ("x_mini_vco")
    {
        ins ({ "pitch", "mod1", "mod2" }); outs ({ "out" });
        sw ("range", "Range", { "LO", "32'", "16'", "8'", "4'", "2'" }, 3);
        sw ("wave", "Waveform", { "Triangle", "Shark", "Saw", "Square", "Wide Pulse", "Narrow Pulse" }, 2);
        kn ("freq", "Frequency", -7.0f, 7.0f, 0.0f, "st");
        bi ("amt1", "Mod 1 Amount"); bi ("amt2", "Mod 2 Amount");

        Shot s (panel, 12, 3, 95.0f);
        s.text (180, 18, "MINI OSCILLATOR", 9);
        s.text (142, 42, "RANGE"); s.rot ("range", 142, 87, 44);
        s.text (226, 42, "WAVEFORM"); s.rot ("wave", 226, 87, 44);
        s.text (222, 122, "FREQUENCY"); s.knob ("freq", 225, 162, 46, kSilver, kDark);
        s.text (142, 144, "PITCH CV"); s.in ("pitch", 142, 165);
        s.text (146, 199, "EXTERNAL MODULATION");
        s.in ("mod1", 121, 235); s.knob ("amt1", 166, 235, 26, kSilver, kDark);
        s.in ("mod2", 121, 290); s.knob ("amt2", 166, 290, 26, kSilver, kDark);
        s.text (219, 291, "SIGNAL OUT"); s.out ("out", 219, 317);
    }
    void reset() override { v.reset(); }
    void process (int n) override
    {
        const int r = sel (1 - 1), w = sel (1);
        const float oct = r == 0 ? -7.0f : (float) (r - 3);
        for (int i = 0; i < n; ++i)
        {
            const float o = cv (0, i) + oct + p (2) / 12.0f + cv (1, i) * p (3) + cv (2, i) * p (4);
            float sn, t, saw, q;
            v.tick (octToHz (o), sampleRate, w == 4 ? 0.3f : w == 5 ? 0.12f : 0.5f, false, sn, t, saw, q);
            out (0)[i] = (w == 0 ? t : w == 1 ? 0.5f * (t + saw) : w == 2 ? saw : q) * 0.9f;
        }
    }
    Vco v;
};

// ================================================================ Mini-VCA
class MiniVca : public Mod5
{
public:
    MiniVca() : Mod5 ("x_mini_vca")
    {
        ins ({ "fixed", "var", "in" }); outs ({ "out" });
        kn ("volt", "Fixed Voltage", -5.0f, 5.0f, 0.0f);
        bi ("amt", "Variable Amount", 1.0f);

        Shot s (panel, 6, 3, 138.0f);
        s.text (180, 16, "MINI", 8); s.text (180, 28, "VCA", 8);
        s.text (180, 50, "FIXED VOLTAGE", 5); s.knob ("volt", 180, 95, 34, kSilver, kDark);
        s.text (180, 142, "FIXED MOD", 5); s.in ("fixed", 180, 165);
        s.text (180, 193, "VARIABLE MOD", 5); s.in ("var", 159, 228); s.knob ("amt", 200, 228, 24, kSilver, kDark);
        s.text (158, 294, "IN"); s.in ("in", 158, 319); s.text (201, 294, "OUT"); s.out ("out", 201, 319);
    }
    void process (int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            const float g = clampv (p (0) / 5.0f + cv (0, i) + cv (1, i) * p (1), 0.0f, 1.5f);
            out (0)[i] = cv (2, i) * g;
        }
    }
};

// ================================================================ Mini-Mischer
class MiniMixer : public Mod5
{
public:
    MiniMixer() : Mod5 ("x_mini_mix")
    {
        ins ({ "in1", "in2", "in3", "in4" }); outs ({ "out" });
        for (int i = 1; i <= 4; ++i)
            addParam (ParamInfo::knob ("vol" + juce::String (i), "Volume " + juce::String (i), 0.0f, 1.0f, 0.7f));
        for (int i = 1; i <= 4; ++i)
            addParam (ParamInfo::choice ("on" + juce::String (i), "Channel " + juce::String (i), { "Off", "On" }, 1));

        Shot s (panel, 12, 3, 95.0f);
        s.text (180, 20, "MINI MIXER", 9); s.text (176, 36, "VOLUME");
        const char* in[4] = { "in1", "in2", "in3", "in4" }; const char* vol[4] = { "vol1", "vol2", "vol3", "vol4" };
        const char* on[4] = { "on1", "on2", "on3", "on4" }; const char* num[4] = { "1", "2", "3", "4" };
        for (int k = 0; k < 4; ++k)
        {
            const float y = 75.0f + 64.0f * (float) k;
            s.text (119, y - 24, num[k], 8); s.in (in[k], 119, y);
            s.knob (vol[k], 176, y, 34, kSilver, kDark);
            s.slide (on[k], 218, 254, y); s.text (245, y + 13, "ON");
        }
        s.text (236, 297, "OUTPUT"); s.out ("out", 236, 317);
    }
    void process (int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            float sum = 0.0f;
            for (int k = 0; k < 4; ++k)
                sum += cv (k, i) * p (k) * (float) sel (4 + k);
            out (0)[i] = std::tanh (sum * 0.8f) * 1.2f;
        }
    }
};

// ================================================================ Mini-Filter
class MiniFilter : public Mod5
{
public:
    MiniFilter() : Mod5 ("x_mini_vcf")
    {
        ins ({ "voct", "mod1", "mod2", "in" }); outs ({ "out" });
        kn ("cutoff", "Cutoff", -4.0f, 4.0f, 0.0f, "oct");
        k01 ("emph", "Emphasis", 0.3f);
        bi ("amt1", "Mod 1 Amount", 0.5f); bi ("amt2", "Mod 2 Amount");

        Shot s (panel, 12, 3, 95.0f);
        s.text (180, 18, "MINI FILTER", 9);
        s.text (143, 56, "CUTOFF FREQ"); s.knob ("cutoff", 143, 103, 46, kSilver, kDark);
        s.text (221, 56, "EMPHASIS"); s.knob ("emph", 221, 103, 34, kSilver, kDark);
        s.text (139, 155, "1V/OCT"); s.in ("voct", 139, 179);
        s.text (219, 148, "MODULATION");
        s.in ("mod1", 199, 179); s.knob ("amt1", 238, 179, 26, kSilver, kDark);
        s.in ("mod2", 199, 245); s.knob ("amt2", 238, 245, 26, kSilver, kDark);
        s.text (138, 294, "SIGNAL IN"); s.in ("in", 138, 318); s.text (227, 294, "SIGNAL OUT"); s.out ("out", 227, 318);
    }
    void reset() override { lad.reset(); }
    void process (int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            const float o = p (0) + 1.0f + cv (0, i) + (cv (1, i) * p (2) + cv (2, i) * p (3)) * 4.0f;
            out (0)[i] = lad.process (cv (3, i), octToHz (o), p (1) * 1.1f, 1.0f, sampleRate);
        }
    }
    Ladder lad;
};

// ================================================================ Ost-Filter mit "Aushungern"
class StarveFilter : public Mod5
{
public:
    StarveFilter() : Mod5 ("x_starve")
    {
        ins ({ "cutcv", "rescv", "voct", "in", "starvecv", "drivecv" }); outs ({ "out" });
        bi ("cutamt", "Cutoff CV"); bi ("resamt", "Resonance CV"); k01 ("cutoff", "Cutoff", 0.6f); k01 ("res", "Resonance", 0.4f);
        k01 ("fdrive", "Filter Drive", 0.3f);
        sw ("resp", "Response", { "LP", "BP", "HP", "Notch", "Peak" }, 0);
        k01 ("starve", "Starve", 0.0f); k01 ("adrive", "Amp Drive", 0.2f); k01 ("level", "Output Level", 0.7f);
        bi ("starveamt", "Starve CV"); bi ("driveamt", "Amp Drive CV");

        Shot s (panel, 30, 3, 14.0f);
        s.text (225, 20, "STARVE FILTER", 16);
        s.in ("cutcv", 47, 55); s.knob ("cutamt", 47, 97, 24); s.text (47, 126, "CUTOFF CV");
        s.in ("rescv", 47, 167); s.knob ("resamt", 47, 208, 24); s.text (47, 235, "RES. CV");
        s.in ("voct", 47, 265); s.text (47, 285, "1V/OCT"); s.in ("in", 47, 308); s.text (47, 332, "INPUT");
        s.knob ("cutoff", 118, 87, 38); s.text (118, 128, "CUTOFF");
        s.knob ("res", 118, 177, 38); s.text (118, 221, "RESONANCE");
        s.knob ("fdrive", 118, 275, 38); s.text (118, 320, "FILTER DRIVE");
        s.rot ("resp", 226, 128, 56); s.text (226, 177, "RESPONSE");
        s.knob ("starve", 326, 87, 38); s.text (326, 128, "STARVE");
        s.knob ("adrive", 326, 177, 38); s.text (326, 221, "AMP DRIVE");
        s.knob ("level", 326, 275, 38); s.text (326, 320, "OUTPUT LEVEL");
        s.in ("starvecv", 403, 55); s.knob ("starveamt", 403, 97, 24); s.text (403, 126, "STARVE CV");
        s.in ("drivecv", 403, 167); s.knob ("driveamt", 403, 208, 24); s.text (403, 235, "DRIVE CV");
        s.out ("out", 403, 308); s.text (403, 332, "OUTPUT");

        // Kaesten um die CV-Gruppen und ein Schaubild der Filterkurven
        s.frame (26, 40, 68, 134); s.frame (26, 153, 68, 243); s.frame (382, 40, 424, 134); s.frame (382, 153, 424, 243);
        s.poly ({ 196, 236, 196, 308, 270, 308 });
        s.poly ({ 193, 242, 196, 236, 199, 242 }); s.poly ({ 264, 305, 270, 308, 264, 311 });
        s.poly ({ 196, 264, 208, 264, 214, 261, 219, 256, 223, 264, 229, 284, 236, 306 });   // Tiefpass
        s.poly ({ 214, 306, 222, 290, 228, 262, 232, 250, 236, 262, 242, 290, 250, 306 });   // Bandpass
        s.poly ({ 228, 306, 235, 284, 241, 264, 245, 256, 250, 261, 256, 264, 268, 264 });   // Hochpass
        s.text (208, 252, "LPF", 5); s.text (232, 240, "BPF", 5); s.text (258, 252, "HPF", 5);
        s.text (233, 320, "FREQUENCY", 5);
    }
    void reset() override { f.reset(); dc.reset(); sag = 0.0f; }
    void process (int n) override
    {
        const int mode = sel (5);
        const float fall = std::exp (-1.0f / (0.06f * (float) sampleRate));
        for (int i = 0; i < n; ++i)
        {
            const float starve = clampv (p (6) + cv (4, i) * p (9), 0.0f, 1.0f);
            const float drive = clampv (p (7) + cv (5, i) * p (10), 0.0f, 1.0f);
            const float res = clampv (p (3) + cv (1, i) * p (1), 0.0f, 1.0f);
            const float x = cv (3, i) * (0.4f + p (4) * 2.6f) + rng.white() * 1.0e-4f;

            // ausgehungert: laute Passagen ziehen die Versorgung und damit die Grenzfrequenz nach unten
            sag = std::max (std::min (1.0f, std::abs (x)), sag * fall);
            const float o = p (2) * 10.0f - 5.0f + cv (2, i) + cv (0, i) * p (0) * 5.0f - starve * sag * 1.5f;

            const float damp = 2.0f * std::pow (1.0f - res, 1.2f) - 0.12f * res + starve * 0.06f;
            float lp, bp, hp;
            f.process (x, octToHz (o), damp, 1.5f * (1.0f - starve * 0.75f), 1.6f * (1.0f - starve * 0.6f), sampleRate, lp, bp, hp);
            float y = mode == 0 ? lp : mode == 1 ? bp : mode == 2 ? hp : mode == 3 ? lp + hp : lp - hp;
            // Endstufe: kleinerer Aussteuerbereich und unsymmetrische Verzerrung
            const float rail = 1.0f - starve * 0.85f;
            y = rail * std::tanh ((y * (1.0f + drive * 6.0f) + starve * 0.25f) / rail);
            out (0)[i] = dc.process (y) * p (8) * 1.3f;
        }
    }
    PolivoksCore f;
    DcBlock dc;
    Rng rng;
    float sag = 0.0f;
};

// ================================================================ Zweifach-Huellkurve
class DualEg : public Mod5
{
public:
    DualEg() : Mod5 ("x_eg20")
    {
        ins ({ "gate1", "gate2" }); outs ({ "out1", "inv1", "out2", "inv2" });
        sec ("delay", "Delay", 0.001f); sec ("att1", "Attack 1", 0.02f); sw ("sust", "Sustain", { "Off", "On" }, 1); sec ("rel1", "Release 1", 0.3f);
        kn ("hold", "Hold", 0.001f, 20.0f, 0.001f, "s", 0.8f); sec ("att2", "Attack 2", 0.01f); sec ("dec2", "Decay 2", 0.3f); k01 ("sus2", "Sustain Level", 0.6f); sec ("rel2", "Release 2", 0.3f);

        Shot s (panel, 15, 3, 72.0f);
        s.text (180, 12, "EG-20", 9); s.text (180, 24, "ENVELOPE GENERATOR", 8);
        s.vline (181, 36, 335);
        s.in ("gate1", 155, 69); s.text (155, 94, "EG1 GATE IN");
        s.knob ("delay", 105, 122, 30); s.text (105, 150, "DELAY TIME");
        s.knob ("att1", 105, 183, 30); s.text (105, 212, "ATTACK TIME");
        s.lever ("sust", 106, 232, 258, true); s.text (106, 270, "SUSTAIN");
        s.knob ("rel1", 105, 300, 30); s.text (105, 330, "RELEASE TIME");
        s.text (155, 222, "OUT"); s.out ("out1", 155, 243); s.text (155, 277, "INV OUT"); s.out ("inv1", 155, 298);
        s.in ("gate2", 261, 69); s.text (261, 94, "EG2 GATE IN");
        s.knob ("hold", 212, 65, 30); s.text (212, 92, "HOLD TIME");
        s.knob ("att2", 212, 122, 30); s.text (212, 150, "ATTACK TIME");
        s.knob ("dec2", 212, 183, 30); s.text (212, 212, "DECAY TIME");
        s.knob ("sus2", 212, 242, 30); s.text (212, 270, "SUSTAIN LEVEL");
        s.knob ("rel2", 212, 300, 30); s.text (212, 330, "RELEASE TIME");
        s.text (261, 222, "OUT"); s.out ("out2", 261, 243); s.text (261, 277, "INV OUT"); s.out ("inv2", 261, 298);
    }
    void reset() override { e1.reset(); e2.reset(); hold = 0; }
    void process (int n) override
    {
        const bool sustain = sel (2) == 1;
        for (int i = 0; i < n; ++i)
        {
            const bool g1 = cv (0, i) > 0.5f, g2 = cv (1, i, cv (0, i)) > 0.5f;
            // ohne Sustain: Anstieg, dann sofort Ausklang
            const float a = e1.process (g1 ? 1.0f : 0.0f, p (1), p (3), sustain ? 1.0f : 0.0f, p (3), p (0), sampleRate);
            if (g2) hold = (int) (p (4) * sampleRate);
            const bool held = g2 || hold > 0;
            if (! g2 && hold > 0) --hold;
            const float b = e2.process (held ? 1.0f : 0.0f, p (5), p (6), p (7), p (8), 0.0f, sampleRate);
            out (0)[i] = a; out (1)[i] = -a; out (2)[i] = b; out (3)[i] = -b;
        }
    }
    Adsr e1, e2;
    int hold = 0;
};

// ================================================================ Tastatur-Interface
class KeyboardInterface : public Mod5
{
public:
    KeyboardInterface() : Mod5 ("x_kbd958")
    {
        ins ({ "glideen", "gcv1", "gcv2", "gcv3" });
        outs ({ "cv1", "cv2", "cv3", "gate", "velo", "bend", "mod", "sust" });
        kn ("scale", "Scale", 0.0f, 10.0f, 5.0f); kn ("rangek", "Range", 0.0f, 10.0f, 5.0f); k01 ("shape", "Glide Shape (Lin-Log)", 1.0f);
        sw ("glide", "Glide", { "Off", "On" }, 0);
        for (int i = 1; i <= 3; ++i)
            kn (i == 1 ? "g1" : i == 2 ? "g2" : "g3", "Glide Time", 0.0f, 3.0f, 0.1f, "s", 0.4f);
        sw ("trig", "Legato/Retrig", { "Legato", "Retrig" }, 0);
        sw ("prio", "Note Priority", { "High", "Low", "Last", "Trio" }, 2);

        Shot s (panel, 18, 3, 52.0f);
        s.text (180, 18, "KEYBOARD / VCO INTERFACE", 8);
        s.text (94, 42, "MIDI INPUT");
        s.knob ("scale", 155, 70, 30, kSilver, kDark); s.text (155, 36, "SCALE");
        s.knob ("rangek", 214, 70, 30, kSilver, kDark); s.text (214, 36, "RANGE");
        s.knob ("shape", 275, 70, 30); s.text (275, 42, "GLIDE SHAPE"); s.text (275, 100, "LIN          LOG", 5);
        s.hline (56, 304, 107); s.text (214, 118, "GLIDE TIMES");
        s.slide ("glide", 77, 112, 156); s.text (94, 138, "GLIDE"); s.text (94, 170, "OFF      ON");
        s.knob ("g1", 155, 155, 30, kSilver, kDark); s.knob ("g2", 214, 155, 30, kSilver, kDark); s.knob ("g3", 273, 155, 30, kSilver, kDark);
        s.text (94, 192, "GLIDE ENABLE"); s.in ("glideen", 94, 212);
        s.text (214, 192, "GLIDE CV INPUTS"); s.in ("gcv1", 155, 212); s.in ("gcv2", 214, 212); s.in ("gcv3", 273, 212);
        s.hline (56, 304, 228); s.text (214, 238, "CONTROL VOLTAGE OUTPUTS");
        s.slide ("trig", 77, 112, 244); s.text (94, 259, "LEGATO  RETRIG");
        s.text (94, 275, "NOTE PRIORITY"); s.rot ("prio", 94, 325, 42);
        s.text (155, 252, "CV1"); s.out ("cv1", 155, 270); s.text (214, 252, "CV2"); s.out ("cv2", 214, 270); s.text (273, 252, "CV3"); s.out ("cv3", 273, 270);
        const char* o[5] = { "gate", "velo", "bend", "mod", "sust" };
        const char* l[5] = { "GATE", "VELO", "BEND", "MOD", "SUST" };
        for (int k = 0; k < 5; ++k) { const float x = 155.0f + 29.6f * (float) k; s.text (x, 298, l[k]); s.out (o[k], x, 319); }
    }
    void reset() override { midi.reset(); z = { 0, 0, 0 }; velo = mw = 0.0f; sustain = false; retrig = 0; }
    void process (int n) override
    {
        std::array<MidiEv, 64> ev;
        const int num = collectMidi (ctx, n, ev);
        int e = 0;
        const float scale = p (0) / 5.0f, shift = (p (1) - 5.0f) / 5.0f * 2.0f;
        for (int i = 0; i < n; ++i)
        {
            while (e < num && ev[(size_t) e].pos <= i)
            {
                const auto& m = ev[(size_t) e++];
                midi.handle (m);
                const int type = m.status & 0xF0;
                if (type == 0x90 && m.d2 > 0) { velo = (float) m.d2 / 127.0f; if (sel (7) == 1) retrig = (int) (0.002 * sampleRate); }
                if (type == 0xB0 && m.d1 == 1) mw = (float) m.d2 / 127.0f;
                if (type == 0xB0 && m.d1 == 64) sustain = m.d2 >= 64;
            }
            std::array<int, 3> note { midi.note, midi.note, midi.note };
            if (! midi.stack.empty())
            {
                const auto mm = std::minmax_element (midi.stack.begin(), midi.stack.end());
                const int lo = *mm.first, hi = *mm.second, pr = sel (8);
                int mid = lo;
                for (int k : midi.stack) if (k > lo && k < hi) mid = k;
                if (pr == 0) note = { hi, hi, hi };
                else if (pr == 1) note = { lo, lo, lo };
                else if (pr == 3) note = { lo, mid, hi };
                held = note;
            }
            else note = held;

            const bool glide = sel (3) == 1 || cv (0, i) > 0.5f;
            for (int k = 0; k < 3; ++k)
            {
                const float target = (float) (note[(size_t) k] - 60) / 12.0f * scale + shift;
                const float t = glide ? std::max (0.0f, p (4 + k) + cv (1 + k, i) * 3.0f) : 0.0f;
                auto& v = z[(size_t) k];
                if (t < 0.001f) v = target;
                else
                {
                    const float log = slewStep (v, target, t * 0.3f, sampleRate);
                    const float step = 2.0f / (t * (float) sampleRate);
                    const float lin = v + clampv (target - v, -step, step);
                    v = lin + (log - lin) * p (2);
                }
                out (k)[i] = v;
            }
            out (3)[i] = midi.gate && retrig <= 0 ? 1.0f : 0.0f;
            if (retrig > 0) --retrig;
            out (4)[i] = velo; out (5)[i] = midi.bend; out (6)[i] = mw; out (7)[i] = sustain ? 1.0f : 0.0f;
        }
    }
    MonoMidi midi;
    std::array<float, 3> z { 0, 0, 0 };
    std::array<int, 3> held { 60, 60, 60 };
    float velo = 0.0f, mw = 0.0f;
    bool sustain = false;
    int retrig = 0;
};

// ================================================================ Frequenzschieber
struct Allpass
{
    float x1 = 0, x2 = 0, y1 = 0, y2 = 0;
    float process (float x, float a)
    {
        const float y = a * a * (x + y2) - x2;
        x2 = x1; x1 = x; y2 = y1; y1 = y;
        return y;
    }
};

class FrequencyShifter : public Mod5
{
public:
    FrequencyShifter() : Mod5 ("x_fshift")
    {
        ins ({ "in", "shift1", "shift2", "regcv" }); outs ({ "mix1", "mix2", "a1", "a2", "b1", "b2" });
        bi ("amount", "Amount of Shift", 0.3f);
        sw ("scale", "Scale", { "Zero", "Exp", "5 Hz", "50 Hz", "500 Hz", "5 kHz" }, 4);
        k01 ("mixture", "Mixture A-B", 0.0f);
        kn ("squelch", "Squelch Threshold", -60.0f, 0.0f, -60.0f, "dB");
        k01 ("regen", "Regeneration", 0.0f);

        Shot s (panel, 18, 3, 53.0f);
        s.text (180, 18, "FREQUENCY SHIFTER", 8);
        s.text (147, 38, "AMOUNT OF SHIFT"); s.knob ("amount", 147, 130, 74, kSilver, kDark);
        s.text (147, 186, "LINEAR"); s.text (147, 196, "EXPONENTIAL");
        s.rot ("scale", 266, 76, 34); s.text (266, 104, "SCALE", 5);
        s.text (267, 130, "MIXTURE"); s.knob ("mixture", 267, 156, 30);
        s.text (94, 225, "SQUELCH"); s.knob ("squelch", 94, 258, 30);
        s.text (177, 225, "REGENERATION"); s.knob ("regen", 177, 258, 30);
        s.text (87, 302, "SIGNAL INPUT"); s.in ("in", 87, 324);
        s.text (158, 302, "SHIFT CONTROL"); s.in ("shift1", 142, 324); s.in ("shift2", 175, 324);
        s.text (211, 298, "REGEN CTL"); s.in ("regcv", 211, 324);
        s.text (268, 196, "MIXTURE OUT"); s.out ("mix1", 254, 216); s.out ("mix2", 283, 216);
        s.text (268, 248, "OUTPUT A"); s.out ("a1", 254, 269); s.out ("a2", 283, 269);
        s.text (268, 302, "OUTPUT B"); s.out ("b1", 254, 324); s.out ("b2", 283, 324);
    }
    void reset() override { pa = {}; pb = {}; delayed = fb = env = 0.0f; ph = 0.0; }
    void process (int n) override
    {
        static constexpr float ca[4] = { 0.6923878f, 0.9360654323f, 0.9882295227f, 0.9987488453f };
        static constexpr float cb[4] = { 0.4021921162f, 0.8561710882f, 0.9722909546f, 0.9952884791f };
        const int sc = sel (1);
        const float thresh = std::pow (10.0f, p (3) / 20.0f);
        for (int i = 0; i < n; ++i)
        {
            const float amt = clampv (p (0) + cv (1, i) + cv (2, i), -1.0f, 1.0f);
            const float hz = sc == 0 ? 0.0f : sc == 1 ? (amt < 0 ? -1.0f : 1.0f) * (std::exp2 (std::abs (amt) * 11.0f) - 1.0f)
                           : amt * (sc == 2 ? 5.0f : sc == 3 ? 50.0f : sc == 4 ? 500.0f : 5000.0f);
            float x = cv (0, i);
            env = slewStep (env, std::abs (x), std::abs (x) > env ? 0.002f : 0.08f, sampleRate);
            if (p (3) > -59.5f && env < thresh) x = 0.0f;
            x = std::tanh (x + fb * clampv (p (4) + cv (3, i), 0.0f, 1.0f) * 0.95f);

            float a = x, b = x;
            for (size_t k = 0; k < 4; ++k) { a = pa[k].process (a, ca[k]); b = pb[k].process (b, cb[k]); }
            const float re = delayed, im = b;
            delayed = a;
            ph += (double) hz / sampleRate;
            ph -= std::floor (ph);
            const float c = std::cos (kTwoPi * (float) ph), sn = std::sin (kTwoPi * (float) ph);
            const float up = re * c - im * sn, down = re * c + im * sn;
            fb = up;
            const float mix = up + (down - up) * p (2);
            out (0)[i] = mix; out (1)[i] = mix; out (2)[i] = up; out (3)[i] = up; out (4)[i] = down; out (5)[i] = down;
        }
    }
    std::array<Allpass, 4> pa {}, pb {};
    float delayed = 0.0f, fb = 0.0f, env = 0.0f;
    double ph = 0.0;
};

// ================================================================ Signalprozessor
class SignalProcessor : public Mod5
{
public:
    SignalProcessor() : Mod5 ("x_esp")
    {
        ins ({ "in" }); outs ({ "amp", "bpf", "cvout", "env", "gate", "trig" });
        k01 ("level", "Signal Level", 0.3f); k01 ("high", "High Cut", 0.8f); k01 ("low", "Low Cut", 0.1f);
        k01 ("thresh", "Threshold", 0.2f); kn ("offset", "CV Offset", -5.0f, 5.0f, 0.0f, "V");

        Shot s (panel, 16, 3, 67.0f);
        s.text (180, 14, "SIGNAL PROCESSOR", 9);
        s.knob ("level", 108, 57, 32); s.text (108, 86, "SIGNAL LEVEL");
        s.knob ("high", 108, 140, 32); s.text (108, 172, "HIGH CUT FREQ");
        s.knob ("low", 108, 217, 32); s.text (108, 249, "LOW CUT FREQ");
        s.knob ("thresh", 243, 140, 32); s.text (243, 172, "THRESHOLD");
        s.knob ("offset", 244, 217, 32); s.text (244, 249, "CV OFFSET");
        s.text (156, 52, "IN"); s.in ("in", 181, 66); s.text (244, 58, "ENVELOPE FOLLOWER");
        s.text (152, 100, "AMP", 7); s.text (156, 128, "OUT"); s.out ("amp", 181, 141);
        s.text (181, 176, "BANDPASS FILTER"); s.text (156, 206, "OUT"); s.out ("bpf", 181, 218);
        s.text (181, 266, "FREQ > VOLT");
        s.out ("cvout", 103, 314); s.out ("env", 155, 314); s.out ("gate", 208, 314); s.out ("trig", 254, 314);
        s.text (103, 337, "CV OUT"); s.text (155, 337, "ENV OUT"); s.text (208, 337, "GATE OUT"); s.text (254, 337, "TRIG OUT");
        // Blockschaltbild
        s.poly ({ 181, 75, 181, 89 }); s.poly ({ 169, 89, 193, 89, 181, 112, 169, 89 }); s.poly ({ 181, 112, 181, 132 });
        s.poly ({ 181, 80, 230, 80, 230, 66 }); s.frame (208, 50, 280, 66);
        s.frame (143, 168, 219, 184); s.poly ({ 181, 151, 181, 168 }); s.poly ({ 181, 184, 181, 209 });
        s.frame (152, 258, 210, 274); s.poly ({ 181, 228, 181, 258 }); s.poly ({ 181, 274, 181, 291, 103, 291, 103, 304 });
    }
    void reset() override { hpf.reset(); lpf.reset(); zc = {}; count = 0; pitch = follow = 0.0f; gate = false; pulse = 0; }
    void process (int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            const float amped = std::tanh (cv (0, i) * (1.0f + p (0) * 20.0f));
            float l, b, h, l2, b2, h2;
            hpf.process (amped, 30.0f * std::exp2 (p (2) * 8.0f), 0.7f, sampleRate, l, b, h);
            lpf.process (h, 60.0f * std::exp2 (p (1) * 8.0f), 0.7f, sampleRate, l2, b2, h2);
            ++count;
            if (zc.rising (l2 > 0.05f ? 1.0f : 0.0f))
            {
                const float hz = (float) sampleRate / (float) std::max (1, count);
                if (hz > 20.0f && hz < 5000.0f) pitch = std::log2 (hz / kC4Hz);
                count = 0;
            }
            follow = slewStep (follow, std::abs (amped), std::abs (amped) > follow ? 0.003f : 0.12f, sampleRate);
            const bool now = follow > 0.02f + p (3) * 0.6f;
            if (now && ! gate) pulse = (int) (0.01 * sampleRate);
            gate = now;
            out (0)[i] = amped; out (1)[i] = l2; out (2)[i] = pitch + p (4);
            out (3)[i] = clampv (follow * 1.3f, 0.0f, 1.0f); out (4)[i] = gate ? 1.0f : 0.0f;
            out (5)[i] = pulse > 0 ? 1.0f : 0.0f;
            if (pulse > 0) --pulse;
        }
    }
    Svf hpf, lpf;
    EdgeDetector zc;
    int count = 0, pulse = 0;
    float pitch = 0.0f, follow = 0.0f;
    bool gate = false;
};

// ================================================================ Doppelfilter Hochpass/Tiefpass
class DualFilter20 : public Mod5
{
public:
    DualFilter20() : Mod5 ("x_vcf20")
    {
        ins ({ "hpin", "lpin", "hpfcv", "hppcv", "hpscv", "lpfcv", "lppcv", "lpscv" }); outs ({ "hp", "mix", "lp" });
        k01 ("hplvl", "HP Input Level", 0.7f); k01 ("lplvl", "LP Input Level", 0.7f); sw ("series", "Series", { "Off", "On" }, 0);
        bi ("hpfa", "HP Freq CV"); bi ("hppa", "HP Peak CV"); bi ("hpsa", "HP Sat CV");
        bi ("lpfa", "LP Freq CV"); bi ("lppa", "LP Peak CV"); bi ("lpsa", "LP Sat CV");
        k01 ("hpcut", "HP Cutoff", 0.0f); k01 ("hppeak", "HP Peak", 0.2f); k01 ("hpsat", "HP Saturation", 0.3f);
        k01 ("lpcut", "LP Cutoff", 0.69f); k01 ("lppeak", "LP Peak", 0.3f); k01 ("lpsat", "LP Saturation", 0.3f);

        Shot s (panel, 18, 3, 52.0f);
        s.text (180, 12, "VCF-20 FILTER", 9);
        s.knob ("hplvl", 81, 40, 20); s.text (81, 57, "LEVEL"); s.in ("hpin", 117, 40); s.text (117, 62, "HIGHPASS IN");
        s.button ("series", 170, 38, 22, kSilver); s.text (170, 60, "SERIES"); s.text (204, 38, "HP>LP");
        s.knob ("lplvl", 240, 40, 20); s.text (240, 57, "LEVEL"); s.in ("lpin", 277, 40); s.text (277, 62, "LOWPASS IN");
        s.vline (180, 72, 290);
        auto col = [&s] (float jx, float kx, const char* f, const char* pk, const char* st, const char* fa, const char* pa, const char* sa,
                         const char* c, const char* pe, const char* sat)
        {
            s.in (f, jx, 94); s.knob (fa, jx, 119, 18); s.text (jx, 136, "FREQ CV", 5);
            s.in (pk, jx, 166); s.knob (pa, jx, 191, 18); s.text (jx, 208, "PEAK CV", 5);
            s.in (st, jx, 238); s.knob (sa, jx, 263, 18); s.text (jx, 280, "SAT CV", 5);
            s.knob (c, kx, 101, 38); s.text (kx, 135, "CUTOFF FREQ");
            s.knob (pe, kx, 184, 30); s.text (kx, 213, "PEAK");
            s.knob (sat, kx, 255, 30); s.text (kx, 284, "SATURATION");
        };
        col (80, 135, "hpfcv", "hppcv", "hpscv", "hpfa", "hppa", "hpsa", "hpcut", "hppeak", "hpsat");
        col (208, 269, "lpfcv", "lppcv", "lpscv", "lpfa", "lppa", "lpsa", "lpcut", "lppeak", "lpsat");
        s.out ("hp", 98, 310); s.out ("mix", 178, 310); s.out ("lp", 262, 310);
        s.text (98, 334, "HIGHPASS OUT"); s.text (178, 334, "MIX OUT"); s.text (262, 334, "LP / SERIES OUT");
    }
    void reset() override { a.reset(); b.reset(); }
    void process (int n) override
    {
        const bool series = sel (2) == 1;
        for (int i = 0; i < n; ++i)
        {
            float l, bp, h, l2, bp2, h2;
            const float sa = clampv (p (11) + cv (4, i) * p (5), 0.0f, 1.0f);
            a.process (cv (0, i) * p (0) * 1.4f, 50.0f * std::exp2 (p (9) * 8.23f + cv (2, i) * p (3) * 5.0f),
                       0.6f + clampv (p (10) + cv (3, i) * p (4), 0.0f, 1.0f) * 15.0f, sampleRate, l, bp, h);
            const float yh = std::tanh (h * (1.0f + sa * 6.0f)) / (1.0f + sa);
            const float sb = clampv (p (14) + cv (7, i) * p (8), 0.0f, 1.0f);
            const float x2 = series ? yh + cv (1, i) * p (1) : cv (1, i, cv (0, i)) * p (1) * 1.4f;
            b.process (x2, 50.0f * std::exp2 (p (12) * 8.23f + cv (5, i) * p (6) * 5.0f),
                       0.6f + clampv (p (13) + cv (6, i) * p (7), 0.0f, 1.0f) * 15.0f, sampleRate, l2, bp2, h2);
            const float yl = std::tanh (l2 * (1.0f + sb * 6.0f)) / (1.0f + sb * 0.5f);
            out (0)[i] = yh; out (1)[i] = series ? yl : 0.6f * (yh + yl); out (2)[i] = yl;
        }
    }
    Svf a, b;
};

// ================================================================ Doppeloszillator
class DualOsc20 : public Mod5
{
public:
    DualOsc20() : Mod5 ("x_vco20")
    {
        ins ({ "pitch1", "sync1", "pwcv", "fcv1", "pitch2", "sync2", "fcv2" }); outs ({ "vco1", "mix", "vco2" });
        bi ("pwa", "PW CV"); bi ("fa1", "Freq CV 1"); kn ("tune", "Master Tune", -5.0f, 5.0f, 0.0f, "st");
        sw ("wave1", "Wave 1", { "Triangle", "Saw", "Pulse", "Noise" }, 1); k01 ("pw", "Pulse Width", 0.0f);
        sw ("scale1", "Scale 1", { "32'", "16'", "8'", "4'", "2'" }, 2);
        bi ("fa2", "Freq CV 2"); sw ("wave2", "Wave 2", { "Triangle", "Saw", "Square", "Pulse", "Ring" }, 1);
        kn ("pitchk", "Pitch 2", -5.0f, 5.0f, 0.08f, "st"); sw ("scale2", "Scale 2", { "32'", "16'", "8'", "4'", "2'" }, 2);

        Shot s (panel, 20, 3, 37.0f);
        s.text (180, 14, "VCO-20 DUAL OSCILLATOR", 9);
        s.text (127, 36, "OSCILLATOR 1", 7); s.text (270, 36, "OSCILLATOR 2", 7); s.vline (181, 40, 290);
        s.in ("pitch1", 61, 52); s.text (61, 72, "PITCH CV"); s.in ("sync1", 61, 101); s.text (61, 122, "HARD SYNC");
        s.in ("pwcv", 61, 156); s.knob ("pwa", 61, 185, 18); s.text (61, 202, "PW CV", 5);
        s.in ("fcv1", 61, 232); s.knob ("fa1", 61, 261, 18); s.text (61, 278, "FREQ CV", 5);
        s.knob ("tune", 61, 301, 18); s.text (61, 320, "MASTER TUNE", 5);
        s.rot ("wave1", 127, 98, 38); s.text (127, 134, "WAVE FORM");
        s.knob ("pw", 127, 175, 34); s.text (127, 207, "PW");
        s.rot ("scale1", 127, 255, 38); s.text (127, 290, "SCALE");
        s.in ("pitch2", 204, 52); s.text (204, 72, "PITCH CV"); s.in ("sync2", 204, 101); s.text (204, 122, "HARD SYNC");
        s.in ("fcv2", 204, 232); s.knob ("fa2", 204, 261, 18); s.text (204, 278, "FREQ CV", 5);
        s.rot ("wave2", 270, 98, 38); s.text (270, 134, "WAVE FORM");
        s.knob ("pitchk", 270, 175, 34); s.text (270, 207, "PITCH");
        s.rot ("scale2", 270, 255, 38); s.text (270, 290, "SCALE");
        s.out ("vco1", 126, 310); s.out ("mix", 180, 310); s.out ("vco2", 240, 310);
        s.text (126, 334, "VCO 1 OUT"); s.text (180, 334, "MIX OUT"); s.text (240, 334, "VCO 2 OUT");
    }
    void reset() override { a.reset(); b.reset(); s1 = {}; s2 = {}; }
    void process (int n) override
    {
        const int w1 = sel (3), w2 = sel (7);
        const float o1 = (float) (sel (5) - 2) + p (2) / 12.0f, o2 = (float) (sel (9) - 2) + (p (2) + p (8)) / 12.0f;
        for (int i = 0; i < n; ++i)
        {
            const float pw = 0.5f + clampv (p (4) + cv (2, i) * p (0), -1.0f, 1.0f) * 0.45f;
            float sn, t, saw, q;
            a.tick (octToHz (o1 + cv (0, i) + cv (3, i) * p (1) * 3.0f), sampleRate, pw, s1.rising (cv (1, i)), sn, t, saw, q);
            const float ya = w1 == 0 ? t : w1 == 1 ? saw : w1 == 2 ? q : rng.white();
            const float sq1 = a.ph < 0.5 ? 1.0f : -1.0f;
            b.tick (octToHz (o2 + cv (4, i, cv (0, i)) + cv (6, i) * p (6) * 3.0f), sampleRate, w2 == 3 ? 0.2f : 0.5f, s2.rising (cv (5, i)), sn, t, saw, q);
            const float yb = w2 == 0 ? t : w2 == 1 ? saw : w2 == 4 ? q * sq1 : q;
            out (0)[i] = ya * 0.9f; out (1)[i] = (ya + yb) * 0.5f; out (2)[i] = yb * 0.9f;
        }
    }
    Vco a, b;
    EdgeDetector s1, s2;
    Rng rng;
};

// ================================================================ 12-stufiger Phaser
class Phaser12 : public Mod5
{
public:
    Phaser12() : Mod5 ("x_phaser12")
    {
        ins ({ "rescv", "lmod", "rmod", "inl", "inr" }); outs ({ "outl", "outr" });
        const juce::StringArray st { "2", "4", "6", "8", "10", "12" };
        sw ("stages", "Phasing Stages", st, 2); k01 ("mix", "Chain-Mix", 0.5f); sw ("rstages", "Resonant Stages", st, 2);
        bi ("resa", "Res Mod"); k01 ("res", "Resonance", 0.4f);
        sw ("source", "Mod Source", { "Int", "Ext" }, 0); sw ("shape", "Shape", { "Sine", "Triangle", "Saw", "Ramp", "Square" }, 1);
        sw ("stereo", "Stereo Sweep", { "Off", "On" }, 1); bi ("offset", "Offset");
        sw ("fast", "Slow/Fast", { "Slow", "Fast" }, 0); kn ("rate", "Rate", 0.01f, 10.0f, 0.4f, "Hz", 1.0f); k01 ("amount", "Amount", 0.7f);
        bi ("lamt", "Left Mod"); bi ("ramt", "Right Mod");
        sw ("routing", "Output Routing", { "A", "B", "AB" }, 0); kn ("gain", "Gain", -10.0f, 10.0f, 0.0f, "dB");

        Shot s (panel, 26, 3, 19.0f);
        s.text (204, 16, "12 STAGE PHASER", 14);
        s.rot ("stages", 58, 66, 34); s.text (58, 93, "PHASING STAGES");
        s.knob ("mix", 129, 66, 30); s.text (129, 40, "CHAIN - MIX"); s.text (129, 93, "MIX");
        s.rot ("rstages", 190, 66, 34); s.text (190, 93, "RESONANT STAGES");
        s.text (279, 40, "RES MOD"); s.knob ("resa", 260, 70, 24); s.in ("rescv", 297, 70);
        s.knob ("res", 349, 66, 34); s.text (349, 96, "RESONANCE");
        s.hline (22, 386, 108);
        s.lever ("source", 47, 132, 158); s.text (47, 122, "INT."); s.text (47, 170, "EXT.");
        s.rot ("shape", 105, 152, 34); s.text (105, 178, "SHAPE");
        s.lever ("stereo", 47, 210, 236, true); s.text (47, 250, "STEREO"); s.text (47, 260, "SWEEP");
        s.knob ("offset", 105, 218, 32); s.text (105, 248, "OFFSET");
        s.vline (139, 112, 268);
        s.lever ("fast", 188, 140, 166, true); s.text (188, 122, "FAST"); s.text (188, 182, "SLOW");
        s.knob ("rate", 243, 152, 34); s.text (243, 182, "RATE Hz");
        s.knob ("amount", 340, 152, 34); s.text (340, 182, "AMOUNT");
        s.text (227, 208, "LEFT MOD"); s.knob ("lamt", 209, 234, 24); s.in ("lmod", 243, 234);
        s.text (338, 208, "RIGHT MOD"); s.knob ("ramt", 320, 234, 24); s.in ("rmod", 357, 234);
        s.hline (22, 386, 270);
        s.text (62, 283, "INPUT"); s.in ("inl", 47, 310); s.in ("inr", 76, 310); s.text (47, 332, "L/M"); s.text (76, 332, "R");
        s.rot ("routing", 138, 308, 32); s.text (138, 336, "OUTPUT ROUTING");
        s.knob ("gain", 245, 310, 34); s.text (245, 340, "GAIN dB");
        s.text (343, 283, "OUTPUT"); s.out ("outl", 329, 310); s.out ("outr", 358, 310); s.text (329, 332, "L"); s.text (358, 332, "R");
    }
    void reset() override { for (auto& c : ch) c = {}; ph = 0.0; }
    void process (int n) override
    {
        const int stages = 2 + 2 * sel (0), res = std::min (stages, 2 + 2 * sel (2)), shape = sel (6), route = sel (14);
        const bool ext = sel (5) == 1, stereo = sel (7) == 1;
        const float rate = p (10) * (sel (9) == 1 ? 10.0f : 1.0f);
        const float gain = std::pow (10.0f, p (15) / 20.0f);
        for (int i = 0; i < n; ++i)
        {
            ph += (double) rate / sampleRate;
            ph -= std::floor (ph);
            float y[2];
            for (int c = 0; c < 2; ++c)
            {
                float t = (float) ph + (c == 1 && stereo ? 0.25f : 0.0f);
                t -= std::floor (t);
                float m = shape == 0 ? std::sin (kTwoPi * t) : shape == 1 ? 1.0f - 4.0f * std::abs (t - 0.5f)
                        : shape == 2 ? 1.0f - 2.0f * t : shape == 3 ? 2.0f * t - 1.0f : (t < 0.5f ? 1.0f : -1.0f);
                if (ext) m = 0.0f;
                m += cv (1 + c, i, c == 1 ? cv (1, i) : 0.0f) * p (12 + c);
                const float fc = 600.0f * std::exp2 (m * p (11) * 3.0f + p (8) * 3.0f);
                const float w = std::tan (kPi * clampv (fc, 20.0f, 0.45f * (float) sampleRate) / (float) sampleRate);
                const float a = (w - 1.0f) / (w + 1.0f);
                const float x = cv (3 + c, i, c == 1 ? cv (3, i) : 0.0f);
                auto& st = ch[(size_t) c];
                const float k = clampv (p (4) + cv (0, i) * p (3), 0.0f, 1.0f) * 0.9f;
                float v = x + std::tanh (st.fb) * k, tap = 0.0f;
                for (int q = 0; q < stages; ++q)
                {
                    const float o = a * v + st.z[(size_t) q];
                    st.z[(size_t) q] = v - a * o;
                    v = o;
                    if (q == res - 1) tap = v;
                }
                st.fb = tap;
                y[c] = x + (v - x) * p (1);
            }
            const float a = y[0] * gain, b = y[1] * gain;
            // A: beide Kanaele getrennt, B: gegenphasig, AB: Summe auf beide
            out (0)[i] = route == 2 ? 0.5f * (a + b) : a;
            out (1)[i] = route == 0 ? b : route == 1 ? -b : 0.5f * (a + b);
        }
    }
    struct Chan { std::array<float, 12> z {}; float fb = 0.0f; };
    std::array<Chan, 2> ch {};
    double ph = 0.0;
};

// ================================================================ Doppeloszillator 1023
class DualOsc1023 : public Mod5
{
public:
    DualOsc1023() : Mod5 ("x_vco1023")
    {
        ins ({ "voa", "fm1a", "fm2a", "vob", "fm1b", "fm2b" }); outs ({ "outa", "outb" });
        const juce::StringArray w { "Off", "Sine", "Triangle", "Square", "Pulse", "Saw" };
        for (const char* n : { "a", "b" })
        {
            const juce::String x (n);
            const bool first = x == "a";
            addParam (ParamInfo::knob ("coarse" + x, "Coarse " + x, 31.0f, 8000.0f, first ? 261.63f : 130.81f, "Hz", 500.0f));
            addParam (ParamInfo::choice ("range" + x, "Range " + x, { "Low", "High" }, 1));
            addParam (ParamInfo::knob ("fine" + x, "Fine " + x, -1.0f, 1.0f, 0.0f, "oct"));
            addParam (ParamInfo::knob ("pw" + x, "Pulse Width " + x, 0.05f, 0.95f, 0.3f));
            addParam (ParamInfo::choice ("wave" + x, "Output " + x, w, 5));
            addParam (ParamInfo::knob ("m1" + x, "FM 1 " + x, -1.0f, 1.0f, 0.0f));
            addParam (ParamInfo::knob ("m2" + x, "FM 2 " + x, -1.0f, 1.0f, 0.0f));
        }

        Shot s (panel, 15, 2, 2.0f);
        s.text (109, 80, "DUAL OSCILLATOR 1023", 7); s.vline (108, 92, 342);
        const char* id[2][7] = { { "coarsea", "rangea", "finea", "pwa", "wavea", "m1a", "m2a" }, { "coarseb", "rangeb", "fineb", "pwb", "waveb", "m1b", "m2b" } };
        const char* jack[2][4] = { { "voa", "fm1a", "fm2a", "outa" }, { "vob", "fm1b", "fm2b", "outb" } };
        for (int k = 0; k < 2; ++k)
        {
            const float o = 107.0f * (float) k;
            s.text (54 + o, 9, "COARSE f"); s.knob (id[k][0], 54 + o, 45, 46);
            s.slide (id[k][1], 17 + o, 43 + o, 112); s.text (30 + o, 99, "LOW  HIGH", 5); s.text (30 + o, 123, "RANGE", 5);
            s.text (73 + o, 103, "FINE f"); s.knob (id[k][2], 73 + o, 145, 36);
            s.in (jack[k][0], 30 + o, 148); s.text (30 + o, 171, "1V/OCT");
            s.knob (id[k][3], 30 + o, 207, 22, kSilver, kDark); s.text (30 + o, 229, "PW");
            s.rot (id[k][4], 73 + o, 205, 32); s.text (73 + o, 230, "OUTPUT", 5);
            s.knob (id[k][5], 30 + o, 252, 22, kYellow, kDark); s.in (jack[k][1], 73 + o, 252); s.text (57 + o, 273, "FREQ MOD CV 1", 5);
            s.knob (id[k][6], 30 + o, 292, 22, kGreen, kDark); s.in (jack[k][2], 73 + o, 292); s.text (57 + o, 313, "FREQ MOD CV 2", 5);
            s.text (32 + o, 328, "OUTPUT"); s.out (jack[k][3], 73 + o, 328);
        }
    }
    void reset() override { v[0].reset(); v[1].reset(); }
    void process (int n) override
    {
        for (int k = 0; k < 2; ++k)
        {
            const int b = k * 7, w = sel (b + 4);
            const float low = sel (b + 1) == 0 ? 1.0f / 128.0f : 1.0f;
            const float base = p (b) * low * std::exp2 (p (b + 2));
            for (int i = 0; i < n; ++i)
            {
                const float pitch = cv (k * 3, i, k == 1 ? cv (0, i) : 0.0f);
                const float f = base * std::exp2 (pitch + cv (k * 3 + 1, i) * p (b + 5) * 3.0f + cv (k * 3 + 2, i) * p (b + 6) * 3.0f);
                float sn, t, saw, q;
                v[k].tick (f, sampleRate, w == 4 ? p (b + 3) : 0.5f, false, sn, t, saw, q);
                sn = waves::arpSine (t, (float) v[k].ph);
                saw = waves::arpSaw (saw);
                out (k)[i] = w == 0 ? 0.0f : w == 1 ? sn : w == 2 ? t : w == 5 ? saw : q;
            }
        }
    }
    Vco v[2];
};

// ================================================================ Dreifach-Resonanzfilter
class PeakFilter : public Mod5
{
public:
    PeakFilter() : Mod5 ("x_peakfilter")
    {
        ins ({ "in1", "in2", "keyb", "cv1", "cv2", "cv3", "rcv1", "rcv2", "rcv3" }); outs ({ "peak", "lpf", "mix" });
        kn ("trkpk", "Key Track Peaks", 0.0f, 2.0f, 1.0f); kn ("trklp", "Key Track LPF", 0.0f, 2.0f, 1.0f);
        sw ("routing", "VCF Routing", { "1+2 > Peak > LPF", "1+2 > Peak || LPF", "1 > Peak, 2 > LPF", "1 > Peak > LPF < 2" }, 0);
        k01 ("f1", "Peak 1 Freq", 0.45f); k01 ("f2", "Peak 2 Freq", 0.65f); k01 ("f3", "LPF Freq", 0.75f);
        bi ("c1", "Peak 1 CV"); bi ("c2", "Peak 2 CV"); bi ("c3", "LPF CV");
        k01 ("r1", "Peak 1 Reso", 0.6f); k01 ("r2", "Peak 2 Reso", 0.5f); k01 ("r3", "LPF Reso", 0.3f);
        bi ("q1", "Peak 1 Res CV"); bi ("q2", "Peak 2 Res CV"); bi ("q3", "LPF Res CV");

        Shot s (panel, 22, 3, 1.0f);
        panel.top = panel.bottom = 0xff174a9c;
        panel.line = 0xffbcd0f0;
        s.text (190, 14, "TRIPLE PEAK FILTER", 10);
        const char* left[6] = { "in1", "in2", "keyb", "peak", "lpf", "mix" };
        const char* ll[6] = { "IN 1", "IN 2", "KEYB TRK", "PEAK 1&2", "LPF OUT", "MIX OUT" };
        const float ly[6] = { 43, 94, 158, 208, 258, 308 };
        for (int k = 0; k < 6; ++k)
        {
            if (k < 3) s.in (left[k], 22, ly[k]); else s.out (left[k], 22, ly[k]);
            s.text (22, ly[k] + 21, ll[k]);
        }
        s.knob ("trkpk", 68, 64, 24); s.text (68, 36, "PK 1&2"); s.knob ("trklp", 122, 64, 24); s.text (122, 36, "LPF");
        s.text (95, 92, "KBD TRK (OCT/V)");
        s.rot ("routing", 172, 62, 34); s.text (172, 94, "VCF ROUTING");
        s.text (262, 36, "1+2 > PEAK > LPF", 5); s.text (262, 56, "1+2 > PEAK | LPF", 5);
        s.text (262, 72, "1 > PEAK  2 > LPF", 5); s.text (262, 92, "1 > PEAK > LPF < 2", 5);
        const float fx[3] = { 100, 173, 247 };
        const char* f[3] = { "f1", "f2", "f3" }; const char* c[3] = { "c1", "c2", "c3" }; const char* cvj[3] = { "cv1", "cv2", "cv3" };
        const char* r[3] = { "r1", "r2", "r3" }; const char* q[3] = { "q1", "q2", "q3" }; const char* rj[3] = { "rcv1", "rcv2", "rcv3" };
        const char* n[3] = { "PEAK 1", "PEAK 2", "LPF" };
        const float rx[3] = { 104, 167, 231 }, jx[3] = { 72, 150, 228 };
        for (int k = 0; k < 3; ++k)
        {
            s.text (fx[k], 120, n[k], 7); s.knob (f[k], fx[k], 156, 34);
            s.in (cvj[k], jx[k], 209); s.knob (c[k], jx[k] + 36, 209, 20); s.text (jx[k] + 36, 228, "CV", 5);
            s.text (rx[k], 250, n[k]); s.knob (r[k], rx[k], 274, 28);
            s.in (rj[k], jx[k], 323); s.knob (q[k], jx[k] + 36, 323, 20); s.text (jx[k] + 24, 343, "RES CV", 5);
        }
        s.text (173, 184, "FREQUENCY"); s.text (173, 300, "RESONANCE");
    }
    void reset() override { a.reset(); b.reset(); c.reset(); }
    void process (int n) override
    {
        const int route = sel (2);
        for (int i = 0; i < n; ++i)
        {
            const float key = cv (2, i);
            auto fc = [this, i, key] (int k)
            {
                return 20.0f * std::exp2 (p (3 + k) * 10.0f + key * p (k == 2 ? 1 : 0) + cv (3 + k, i) * p (6 + k) * 5.0f);
            };
            auto q = [this, i] (int k) { return 0.7f + clampv (p (9 + k) + cv (6 + k, i) * p (12 + k), 0.0f, 1.0f) * 18.0f; };
            const float x1 = cv (0, i), x2 = cv (1, i);
            const float pin = route <= 1 ? x1 + x2 : x1;
            float l, bp1, h, bp2, l2, h2;
            a.process (pin, fc (0), q (0), sampleRate, l, bp1, h);
            b.process (pin, fc (1), q (1), sampleRate, l2, bp2, h2);
            const float peaks = std::tanh ((bp1 / q (0) + bp2 / q (1)) * 1.6f);
            const float lin = route == 0 ? peaks : route == 1 ? x1 + x2 : route == 2 ? x2 : peaks + x2;
            float low, bp, hp;
            c.process (lin, fc (2), q (2) * 0.6f, sampleRate, low, bp, hp);
            const float lp = std::tanh (low);
            out (0)[i] = peaks; out (1)[i] = lp; out (2)[i] = route == 0 ? lp : 0.7f * (peaks + lp);
        }
    }
    Svf a, b, c;
};
} // namespace

void registerExtraModules5 (std::vector<ModuleType>& list)
{
    auto add = [&list] (const char* id, const char* name, const char* cat, auto factory)
    {
        list.push_back ({ id, name, cat, [factory]() { return std::unique_ptr<Module> (factory()); } });
    };
    add ("x_mini_vco", "Mini Oscillator", "Sources", [] { return new MiniOsc(); });
    add ("x_vco20", "VCO-20 Dual Osc", "Sources", [] { return new DualOsc20(); });
    add ("x_vco1023", "Dual Osc 1023", "Sources", [] { return new DualOsc1023(); });
    add ("x_mini_vcf", "Mini Filter", "Filters", [] { return new MiniFilter(); });
    add ("x_starve", "Starve Filter", "Filters", [] { return new StarveFilter(); });
    add ("x_vcf20", "VCF-20 Filter", "Filters", [] { return new DualFilter20(); });
    add ("x_peakfilter", "Triple Peak Filter", "Filters", [] { return new PeakFilter(); });
    add ("x_eg20", "EG-20 Envelopes", "Modulation", [] { return new DualEg(); });
    add ("x_mini_vca", "Mini VCA", "Utilities", [] { return new MiniVca(); });
    add ("x_mini_mix", "Mini Mixer", "Utilities", [] { return new MiniMixer(); });
    add ("x_kbd958", "Keyboard Interface", "Sequencing", [] { return new KeyboardInterface(); });
    add ("x_esp", "Signal Processor", "Utilities", [] { return new SignalProcessor(); });
    add ("x_fshift", "Frequency Shifter", "Effects", [] { return new FrequencyShifter(); });
    add ("x_phaser12", "12 Stage Phaser", "Effects", [] { return new Phaser12(); });
}
} // namespace mod
