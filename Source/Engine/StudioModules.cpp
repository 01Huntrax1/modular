/*
    Vier Module nach Bildvorlagen: zweifaches Ausgangsmodul, Doppel-VCA, Doppeloszillator (258-Art)
    und Wavetable-Modul. Nur die Anordnung der Bedienelemente folgt den Vorlagen; Grafik, Namen
    und DSP sind eigene Umsetzungen.
*/
#include "ModuleFactory.h"
#include "Dsp.h"
#include "DspBlocks.h"
#include "PanelHelpers.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace mod
{
namespace
{
using namespace blocks;
using namespace panels;

constexpr uint32_t kCapWhite = 0xfff0f0f2, kCapBlue = 0xff2f7cc4, kCapRed = 0xffb8202c, kBlue = 0xff2f7cc4, kRed = 0xffc0222e;

/** Positionen in Pixeln der Bildvorlage, getrennt fuer Breite und Hoehe umgerechnet. */
struct Pic
{
    Abs a;
    float kx, ky;
    Pic (PanelLayout& p, int hp, int theme, float imageW, float imageH)
        : a (p, hp, theme), kx ((float) hp * 30.0f / imageW), ky (760.0f / imageH) {}
    int x (int v) const { return (int) std::lround ((float) v * kx); }
    int y (int v) const { return (int) std::lround ((float) v * ky); }
    int s (int v) const { return (int) std::lround ((float) v * std::min (kx, ky)); }

    void text (int X, int Y, const juce::String& t, int size = 6) { a.text (x (X), y (Y), t, size); }
    void knob (const juce::String& id, int X, int Y, int D, uint32_t cap = 0) { a.knob (id, x (X), y (Y), s (D), cap, cap == kCapWhite ? 0xff15151a : 0xfff4f4f8); }
    void in (const juce::String& id, int X, int Y) { a.in (id, x (X), y (Y)); }
    void out (const juce::String& id, int X, int Y) { a.out (id, x (X), y (Y)); }
    void led (int X, int Y, uint32_t colour, const juce::String& param = {}, int value = 0) { a.dot (x (X), y (Y), 18, colour, param, value); }
    void disc (int X, int Y, int D, uint32_t colour) { a.dot (x (X), y (Y), s (D) * 2, colour); }
    void button (const juce::String& id, int X, int Y, int D, uint32_t cap = 0xffd8d8dc) { a.button (id, x (X), y (Y), s (D), false, cap); }
};

struct StudioMod : public Module
{
    using Module::Module;
    const PanelLayout* customPanel() const override { return &panel; }
    PanelLayout panel;
};

inline ParamInfo unit (const juce::String& id, const juce::String& name, float def) { return ParamInfo::knob (id, name, 0.0f, 1.0f, def); }

// ================================================================ Zweifaches Ausgangsmodul (8 HP)
class TwinOut : public StudioMod
{
public:
    enum { Level1, Level2, Mode };

    TwinOut() : StudioMod ("x_twinout")
    {
        addInput ("l", "In 1");
        addInput ("r", "In 2");
        addOutput ("line", "Line Out");
        addParam (unit ("level1", "Level 1", 0.7f));
        addParam (unit ("level2", "Level 2", 0.7f));
        addParam (ParamInfo::choice ("mode", "Mode", { "Stereo", "Dual" }, 0));

        Pic g (panel, 8, 3, 59.0f, 233.0f);
        g.text (29, 9, "TWIN OUT", 9);
        g.text (20, 20, "LEVEL 1"); g.knob ("level1", 20, 39, 25, kCapWhite);
        g.text (47, 24, "DUAL", 5); g.a.lever ("mode", g.x (47), g.y (30), g.y (48), true); g.text (47, 54, "STEREO", 5);
        g.text (20, 63, "LEVEL 2"); g.knob ("level2", 20, 82, 25, kCapWhite);
        g.text (46, 80, "LINE OUT", 5); g.out ("line", 46, 93);
        g.text (15, 130, "1  left", 5); g.in ("l", 15, 118); g.text (15, 140, "INPUT", 5);
        g.text (15, 200, "2  right", 5); g.in ("r", 15, 188); g.text (15, 210, "INPUT", 5);
        for (int cy : { 126, 188 })   // XLR-Buchsen sind nur Zierde: Ausgang ist der Host
        {
            g.disc (41, cy, 23, 0xffb4b4ba);
            g.disc (41, cy, 18, 0xff0b0b0d);
            g.disc (37, cy - 3, 3, 0xff8a8a90); g.disc (45, cy - 3, 3, 0xff8a8a90); g.disc (41, cy + 5, 3, 0xff8a8a90);
            g.text (41, cy + 26, "OUTPUT", 5);
        }
    }

    void process (int n) override
    {
        const bool dual = p (Mode) > 0.5f;
        const float* l = in (0);
        const float* r = isConnected (1) ? in (1) : in (0);
        float* line = out (0);
        for (int i = 0; i < n; ++i)
        {
            const float a = l[i] * p (Level1) * 1.4f;
            const float b = r[i] * p (dual ? Level2 : Level1) * 1.4f;   // Stereo: ein Regler fuer beide
            const float ya = std::tanh (a), yb = std::tanh (b);
            line[i] = 0.5f * (ya + yb);
            if (ctx != nullptr && ctx->outL != nullptr && ctx->outR != nullptr)
            {
                ctx->outL[i] += ya;
                ctx->outR[i] += yb;
            }
        }
    }
};

// ================================================================ Doppel-VCA (10 HP)
class TwinVca : public StudioMod
{
public:
    enum { Level1, Level2, Boost1, Boost2, Log1, Log2 };

    TwinVca() : StudioMod ("x_twinvca")
    {
        addInput ("in1", "In 1"); addInput ("in2", "In 2");
        addInput ("cv1", "CV 1"); addInput ("cv2", "CV 2");
        addOutput ("out1", "Out 1"); addOutput ("mix", "Mix"); addOutput ("out2", "Out 2");
        addParam (unit ("level1", "Level 1", 0.0f));
        addParam (unit ("level2", "Level 2", 0.0f));
        for (auto* id : { "x4a", "x4b", "loga", "logb" })
            addParam (ParamInfo::toggle (id, id, false));

        Pic g (panel, 10, 3, 91.0f, 233.0f);
        g.text (45, 9, "TWIN VCA", 9);
        g.knob ("level1", 24, 33, 34, kCapWhite); g.knob ("level2", 67, 33, 34, kCapWhite);
        g.text (24, 57, "LEVEL"); g.text (67, 57, "LEVEL"); g.text (45, 65, "OFFSET", 5);
        g.led (34, 64, 0xff6dd36d); g.led (57, 64, 0xff6dd36d);
        g.text (45, 74, "GAIN x4");
        g.button ("x4a", 20, 87, 16); g.button ("x4b", 71, 87, 16);
        g.text (7, 87, "1", 10); g.text (84, 87, "2", 10);
        g.led (37, 86, 0xffff5348, "x4a", 1); g.led (54, 86, 0xffff5348, "x4b", 1);
        g.text (45, 102, "LOG"); g.text (45, 120, "linear", 5);
        g.button ("loga", 20, 111, 16); g.button ("logb", 71, 111, 16);
        g.led (37, 111, 0xffffb03a, "loga", 1); g.led (54, 111, 0xffffb03a, "logb", 1);
        g.text (45, 136, "INPUT"); g.in ("in1", 31, 148); g.in ("in2", 60, 148);
        g.text (13, 160, "CV IN"); g.in ("cv1", 13, 172); g.text (78, 160, "CV IN"); g.in ("cv2", 78, 172);
        g.out ("out1", 13, 204); g.out ("mix", 45, 204); g.out ("out2", 78, 204);
        g.text (13, 219, "OUT"); g.text (45, 219, "MIX"); g.text (78, 219, "OUT");
    }

    void process (int n) override
    {
        for (int c = 0; c < 2; ++c)
        {
            const float boost = p (Boost1 + c) > 0.5f ? 4.0f : 1.0f;
            const bool log = p (Log1 + c) > 0.5f;
            float* y = out (c == 0 ? 0 : 2);
            for (int i = 0; i < n; ++i)
            {
                float g = clampv (p (Level1 + c) + in (2 + c)[i], 0.0f, 1.0f);
                if (log) g = g * g * g;
                y[i] = clampv (in (c)[i] * g * boost, -2.0f, 2.0f);
            }
        }
        for (int i = 0; i < n; ++i)
            out (1)[i] = clampv (out (0)[i] + out (2)[i], -2.0f, 2.0f);
    }
};

// ================================================================ Doppeloszillator 258-Art (20 HP)
class DualOsc258 : public StudioMod
{
public:
    enum { Freq, Fine, FmAmt, CvAmt, LinAmt, Shape, kPerOsc };

    DualOsc258() : StudioMod ("x_osc258")
    {
        for (int o = 0; o < 2; ++o)
        {
            const juce::String s (o + 1);
            addInput ("fm" + s, "FM " + s); addInput ("cv" + s, "CV " + s);
            addInput ("shape" + s, "Shape CV " + s); addInput ("voct" + s, "1V/Oct " + s);
        }
        for (int o = 0; o < 2; ++o)
        {
            const juce::String s (o + 1);
            addOutput ("sine" + s, "Sine " + s); addOutput ("wave" + s, o == 0 ? "Square " + s : "Saw " + s);
        }
        for (int o = 0; o < 2; ++o)
        {
            const juce::String s (o + 1);
            addParam (ParamInfo::knob ("freq" + s, "Freq " + s, -60.0f, 60.0f, o == 0 ? 0.0f : -12.0f, "st"));
            addParam (ParamInfo::knob ("fine" + s, "Fine " + s, -3.0f, 3.0f, 0.0f, "st"));
            addParam (unit ("fmamt" + s, "FM " + s, 0.0f));
            addParam (ParamInfo::knob ("cvamt" + s, "CV " + s, -1.0f, 1.0f, 0.0f));
            addParam (ParamInfo::knob ("lin" + s, "Lin FM " + s, -1.0f, 1.0f, 0.0f));
            addParam (unit ("shape" + s, "Shape " + s, 0.5f));
        }

        Pic g (panel, 20, 2, 229.0f, 323.0f);
        g.text (114, 8, "DUAL OSCILLATOR MODEL 258", 8);
        g.text (114, 314, "WEST COAST SYNTHESIS", 7);
        for (int o = 0; o < 2; ++o)
        {
            const juce::String s (o + 1);
            const int t = o * 147;
            g.text (52, 21 + t, "INPUTS"); g.text (119, 21 + t, "1V/OCT"); g.text (193, 21 + t, "OUTPUTS");
            g.in ("fm" + s, 19, 36 + t); g.in ("cv" + s, 52, 36 + t); g.in ("shape" + s, 85, 36 + t); g.in ("voct" + s, 119, 36 + t);
            g.out ("sine" + s, 174, 36 + t); g.out ("wave" + s, 209, 36 + t);
            g.text (64, 59 + t, "FM"); g.knob ("fmamt" + s, 64, 80 + t, 30, kCapBlue);
            g.text (119, 59 + t, "FINE"); g.knob ("fine" + s, 119, 80 + t, 30, kCapBlue);
            g.text (188, 49 + t, "FREQ", 7); g.knob ("freq" + s, 188, 92 + t, 58, kCapBlue);
            g.knob ("cvamt" + s, 22, 125 + t, 30, kCapBlue); g.text (10, 144 + t, "-", 9); g.text (34, 144 + t, "+", 9);
            g.knob ("lin" + s, 64, 125 + t, 30, kCapBlue); g.text (52, 144 + t, "-", 9); g.text (76, 144 + t, "+", 9);
            g.knob ("shape" + s, 119, 125 + t, 30, kCapBlue); g.text (119, 146 + t, o == 0 ? "~  SQUARE" : "~  SAW", 6);
            g.text (163, 131 + t, "5cps", 5); g.text (215, 131 + t, "20ks", 5);
        }
        g.a.hline (20, 580, g.y (159));
    }

    void reset() override { for (auto& v : vco) v.reset(); }

    void process (int n) override
    {
        for (int o = 0; o < 2; ++o)
        {
            const int b = o * kPerOsc, ib = o * 4;
            for (int i = 0; i < n; ++i)
            {
                const float oct = (p (b + Freq) + p (b + Fine)) / 12.0f + in (ib + 1)[i] * p (b + CvAmt) * 4.0f + in (ib + 3)[i]
                                  + in (ib)[i] * p (b + FmAmt) * 2.0f;
                double f = octToHz (oct);
                f = std::max (0.0, f * (1.0 + (double) (in (ib)[i] * p (b + LinAmt)) * 2.0));
                float sine, tri, saw, sq;
                vco[o].tick (f, sampleRate, 0.5f, false, sine, tri, saw, sq);
                const float m = clampv (p (b + Shape) + in (ib + 2)[i], 0.0f, 1.0f);
                const float target = o == 0 ? sq * 0.9f : saw;
                out (o * 2)[i] = sine;
                out (o * 2 + 1)[i] = sine + (target - sine) * m;
            }
        }
    }

private:
    Vco vco[2];
};

// ================================================================ Wavetable-Modul (32 HP)
constexpr int kTables = 32, kWaves = 64, kLen = 256;

/** 32 Tabellen zu je 64 Wellen, additiv erzeugt (einmal beim ersten Modul). */
const std::vector<float>& factoryTables()
{
    static const std::vector<float> data = []
    {
        std::vector<float> d ((size_t) (kTables * kWaves * kLen), 0.0f);
        std::array<float, kLen> sine {};
        for (int i = 0; i < kLen; ++i) sine[(size_t) i] = std::sin (kTwoPi * (float) i / (float) kLen);
        for (int t = 0; t < kTables; ++t)
            for (int w = 0; w < kWaves; ++w)
            {
                const float pos = (float) w / (float) (kWaves - 1);
                float* wave = d.data() + (size_t) ((t * kWaves + w) * kLen);
                for (int h = 1; h <= 32; ++h)
                {
                    const float fh = (float) h;
                    float amp = 0.0f;
                    switch (t % 4)
                    {
                        case 0: amp = std::pow (fh, -(2.4f - 1.6f * pos)) * ((h % (1 + t / 4 % 3 + 1)) == 0 ? 0.3f : 1.0f); break;
                        case 1: { const float c = 1.0f + pos * (8.0f + (float) t * 0.5f); amp = std::exp (-(fh - c) * (fh - c) / 6.0f) + (h == 1 ? 0.5f : 0.0f); break; }
                        case 2: amp = std::abs (std::sin (fh * (0.15f + pos * (0.5f + 0.03f * (float) t)))) / fh; break;
                        default: amp = (h == 1 || h == 2 + (t / 4) || h == 3 + (int) (pos * 20.0f)) ? 0.8f / std::sqrt (fh) : 0.02f / fh; break;
                    }
                    const int phase = (t * 7 * h) % 5 == 0 ? kLen / 4 : 0;
                    for (int i = 0; i < kLen; ++i) wave[i] += amp * sine[(size_t) ((i * h + phase) % kLen)];
                }
                float peak = 1.0e-6f;
                for (int i = 0; i < kLen; ++i) peak = std::max (peak, std::abs (wave[i]));
                for (int i = 0; i < kLen; ++i) wave[i] /= peak;
            }
        return d;
    }();
    return data;
}

class WaveModule : public StudioMod
{
public:
    enum { Travel, Speed, Position, Range, Pitch, Gain1, Gain2, Gain3, Sel1, Sel2, Record, Source, Table, Spectrum, Brilliance, Keytrack, Noisy };
    enum { IGate, ICv, IIn1, IIn2, IIn3 };

    WaveModule() : StudioMod ("x_nwave")
    {
        addInput ("gate", "Gate"); addInput ("cv", "CV (1V/Oct)");
        addInput ("in1", "In 1"); addInput ("in2", "In 2"); addInput ("in3", "In 3");
        addOutput ("out", "Out");
        addParam (ParamInfo::choice ("travel", "Travel", { "Gated", "One", "Free" }, 2));
        addParam (ParamInfo::knob ("speed", "Speed", -240.0f, 240.0f, 30.0f, "BPM"));
        addParam (unit ("position", "Position", 0.0f));
        addParam (ParamInfo::choice ("range", "Range", { "-12", "0", "+12" }, 1));
        addParam (ParamInfo::knob ("pitch", "Pitch", -24.0f, 24.0f, 0.0f, "st"));
        for (int i = 1; i <= 3; ++i) addParam (ParamInfo::knob ("gain" + juce::String (i), "Gain " + juce::String (i), 0.0f, 2.0f, 1.0f));
        addParam (ParamInfo::choice ("sel1", "In 1 to", { "Tune", "Brilliance", "Travel" }, 0));
        addParam (ParamInfo::choice ("sel2", "In 2 to", { "Spectrum", "Position", "Noisy" }, 1));
        addParam (ParamInfo::toggle ("record", "Record", false));
        addParam (ParamInfo::choice ("source", "Tables", { "Classic", "User" }, 0));
        addParam (ParamInfo::knob ("table", "Wavetable", 1.0f, (float) kTables, 31.0f, "", 0.0f, 1.0f));
        addParam (ParamInfo::knob ("spectrum", "Spectrum", -1.0f, 1.0f, 0.0f));
        addParam (unit ("brilliance", "Brilliance", 1.0f));
        addParam (ParamInfo::knob ("keytrack", "Keytrack", -1.0f, 1.0f, 0.0f));
        addParam (unit ("noisy", "Noisy", 0.0f));

        user.assign ((size_t) (kWaves * kLen), 0.0f);
        const auto& f = factoryTables();
        std::copy (f.begin(), f.begin() + kWaves * kLen, user.begin());

        Pic g (panel, 32, 2, 291.0f, 231.0f);
        g.text (25, 8, "NW1", 11); g.text (75, 8, "WAVETABLE MODULE", 7);
        g.text (13, 20, "Gate"); g.in ("gate", 13, 32); g.text (13, 44, "CV"); g.in ("cv", 13, 56);
        g.text (56, 19, "Travel"); g.a.rotary ("travel", g.x (50), g.y (40), g.s (18));
        g.text (66, 30, "Gated", 5); g.text (68, 40, "One", 5); g.text (66, 50, "Free", 5);
        g.text (97, 22, "Speed"); g.knob ("speed", 97, 40, 26); g.text (83, 58, "-240 BPM", 5); g.text (116, 58, "240 BPM", 5);
        g.text (146, 14, "Position"); g.knob ("position", 146, 40, 26); g.text (146, 22, "180", 5);
        g.text (215, 18, "Tune Range"); g.a.rotary ("range", g.x (215), g.y (42), g.s (18));
        g.text (199, 30, "-12", 5); g.text (215, 28, "0", 5); g.text (232, 30, "12", 5);
        g.text (262, 58, "Pitch"); g.knob ("pitch", 262, 40, 26);
        g.text (15, 80, "In 1"); g.in ("in1", 13, 93); g.knob ("gain1", 46, 93, 22); g.text (46, 111, "Gain", 5);
        g.a.rotary ("sel1", g.x (88), g.y (93), g.s (16));
        g.text (110, 83, "Tune", 5); g.text (114, 93, "Brilliance", 5); g.text (110, 103, "Travel", 5);
        g.text (15, 127, "In 2"); g.in ("in2", 13, 140); g.knob ("gain2", 46, 140, 22); g.text (46, 158, "Gain", 5);
        g.a.rotary ("sel2", g.x (88), g.y (140), g.s (16));
        g.text (112, 130, "Spectrum", 5); g.text (112, 140, "Position", 5); g.text (110, 150, "Noisy", 5);
        g.text (15, 182, "In 3"); g.in ("in3", 13, 195); g.knob ("gain3", 46, 195, 22); g.text (46, 213, "Gain", 5);
        g.text (140, 91, "Record", 5); g.button ("record", 140, 104, 12, kCapRed); g.led (150, 96, 0xffff5348, "record", 1);
        g.a.display (g.x (160), g.y (94), g.x (188), g.y (116));
        g.text (207, 101, "Classic", 5); g.text (207, 109, "Speech", 5);
        g.a.lever ("source", g.x (140), g.y (118), g.y (134), false); g.text (155, 130, "User", 5);
        g.knob ("table", 250, 104, 54, kCapRed);
        g.knob ("spectrum", 170, 148, 26); g.text (170, 168, "Spectrum");
        g.knob ("brilliance", 215, 148, 26); g.text (215, 168, "Brilliance");
        g.text (262, 130, "USB"); g.a.plate (g.x (254), g.y (137), g.x (271), g.y (160));   // Zierde
        g.knob ("keytrack", 170, 194, 26); g.text (170, 214, "Keytrack");
        g.knob ("noisy", 215, 194, 26); g.text (215, 214, "Noisy");
        g.text (271, 180, "Out"); g.out ("out", 271, 195);
    }

    juce::String displayText() const override { return juce::String ((int) std::lround (getParam (Table))); }

    juce::String getExtraState() const override
    {
        if (! recorded) return {};
        return juce::MemoryBlock (user.data(), user.size() * sizeof (float)).toBase64Encoding();
    }
    void setExtraState (const juce::String& state) override
    {
        juce::MemoryBlock mb;
        if (state.isEmpty() || ! mb.fromBase64Encoding (state) || mb.getSize() != user.size() * sizeof (float)) return;
        std::memcpy (user.data(), mb.getData(), mb.getSize());
        recorded = true;
    }

    void reset() override { ph = 0.0; travel = 0.0; lp = 0.0f; recPos = 0; running = false; edGate = {}; edRec = {}; }

    void process (int n) override
    {
        const auto& factory = factoryTables();
        const int sel1 = (int) p (Sel1), sel2 = (int) p (Sel2), mode = (int) p (Travel);
        const float sr = (float) sampleRate;

        for (int i = 0; i < n; ++i)
        {
            const float a = in (IIn1)[i] * p (Gain1), b = in (IIn2)[i] * p (Gain2), c = in (IIn3)[i] * p (Gain3);

            // Aufnahme: 64 x 256 Samples von In 1 werden zur User-Tabelle
            if (edRec.rising (p (Record))) recPos = 0;
            if (p (Record) > 0.5f && recPos < (int) user.size())
            {
                user[(size_t) recPos++] = clampv (in (IIn1)[i], -1.0f, 1.0f);
                recorded = true;
            }

            const bool gate = in (IGate)[i] > 0.5f;
            if (edGate.rising (in (IGate)[i])) { running = true; travel = 0.0; }
            const bool move = mode == 2 || (mode == 0 && gate) || (mode == 1 && running);
            if (move)
            {
                // ein Durchlauf pro Schlag
                travel += (double) (p (Speed) + (sel1 == 2 ? a * 240.0f : 0.0f)) / 60.0 / sampleRate;
                if (mode == 1 && std::abs (travel) >= 1.0) { running = false; travel = travel < 0.0 ? -1.0 : 1.0; }
                else if (mode != 1) travel -= std::floor (travel);
            }

            const float key = in (ICv)[i];
            const float oct = key + (p (Range) - 1.0f) + p (Pitch) / 12.0f + (sel1 == 0 ? a : 0.0f);
            const float f = clampv (octToHz (oct), 0.0f, 0.45f * sr);
            ph += (double) f / sampleRate;
            ph -= std::floor (ph);

            float pos = p (Position) + (float) travel + p (Keytrack) * key * 0.25f + (sel2 == 1 ? b : 0.0f);
            if (pos < 0.0f || pos > 1.0f) { pos -= std::floor (pos * 0.5f) * 2.0f; if (pos > 1.0f) pos = 2.0f - pos; }   // hin und zurueck

            const float noisy = clampv (p (Noisy) + (sel2 == 2 ? b : 0.0f), 0.0f, 1.0f);
            const float spec = std::exp2 ((p (Spectrum) + (sel2 == 0 ? b : 0.0f) + c * 0.5f) * 1.5f);
            double rp = ph * (double) spec + (double) (rng.white() * noisy * noisy * 0.25f);
            rp -= std::floor (rp);

            const float* tab = p (Source) > 0.5f ? user.data()
                                                 : factory.data() + (size_t) ((int) juce::jlimit (0.0f, (float) (kTables - 1), p (Table) - 1.0f)) * kWaves * kLen;
            const float wf = pos * (float) (kWaves - 1);
            const int w0 = (int) wf, w1 = std::min (kWaves - 1, w0 + 1);
            const float sf = (float) rp * (float) kLen;
            const int s0 = (int) sf % kLen, s1 = (s0 + 1) % kLen;
            const float fs = sf - std::floor (sf), fw = wf - (float) w0;
            const float v0 = tab[w0 * kLen + s0] + (tab[w0 * kLen + s1] - tab[w0 * kLen + s0]) * fs;
            const float v1 = tab[w1 * kLen + s0] + (tab[w1 * kLen + s1] - tab[w1 * kLen + s0]) * fs;
            const float v = v0 + (v1 - v0) * fw;

            const float bright = clampv (p (Brilliance) + (sel1 == 1 ? a : 0.0f), 0.0f, 1.0f);
            const float fc = std::min (0.45f * sr, 80.0f * std::exp2 (bright * 8.0f));
            lp += (1.0f - std::exp (-kTwoPi * fc / sr)) * (v - lp);
            out (0)[i] = lp * 0.8f;
        }
    }

private:
    std::vector<float> user;
    bool recorded = false, running = false;
    double ph = 0.0, travel = 0.0;
    float lp = 0.0f;
    int recPos = 0;
    EdgeDetector edGate, edRec;
    Rng rng;
};
} // namespace

void registerStudioModules (std::vector<ModuleType>& list)
{
    auto add = [&list] (const char* id, const char* name, const char* cat, auto factory)
    {
        list.push_back ({ id, name, cat, [factory]() { return std::unique_ptr<Module> (factory()); } });
    };
    add ("x_twinout", "Twin Out", "Output", [] { return new TwinOut(); });
    add ("x_twinvca", "Twin VCA", "Utilities", [] { return new TwinVca(); });
    add ("x_osc258", "Dual Oscillator 258", "West Coast", [] { return new DualOsc258(); });
    add ("x_nwave", "NW1 Wavetable", "Sources", [] { return new WaveModule(); });
}
} // namespace mod
