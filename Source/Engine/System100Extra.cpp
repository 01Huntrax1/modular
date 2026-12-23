/*
    "System 100", zweiter Teil: 110, 131, 132, 165, 173.
    Anordnung nach den Vorbildern, Grafik und DSP sind eigene Implementierungen.
*/
#include "ModuleFactory.h"
#include "AnalogWaves.h"
#include "Dsp.h"
#include "DspBlocks.h"
#include "PanelHelpers.h"

namespace mod
{
namespace
{
using namespace blocks;
using namespace panels;

constexpr uint32_t kDark = 0xff2a2a2e, kOrange = 0xffff7a2a, kRed = 0xffe03a36;

struct Panel100 : public Module
{
    using Module::Module;
    const PanelLayout* customPanel() const override { return &panel; }
    PanelLayout panel;
};

// ---------------------------------------------------------------- 110 VCO / VCF / VCA (16 HP)
class Voice110 : public Panel100
{
public:
    enum { PPw, PWave, PRange, PPitch, PVcoM1, PVcoM2, PSig1, PSig2, PCut, PRes, PVcfM1, PVcfM2, PAmp1, PAmp2, PGain, PVcaM1, PVcaM2 };

    Voice110() : Panel100 ("s100_voice")
    {
        addInput ("pwm", "PW Mod"); addInput ("vcf1", "VCF In 1"); addInput ("vcf2", "VCF In 2");
        addInput ("vca1", "VCA In 1"); addInput ("vca2", "VCA In 2");
        addInput ("vcom1", "VCO Mod 1"); addInput ("vcom2", "VCO Mod 2");
        addInput ("vcfm1", "VCF Mod 1"); addInput ("vcfm2", "VCF Mod 2");
        addInput ("vcam1", "VCA Mod 1"); addInput ("vcam2", "VCA Mod 2");
        addOutput ("vco", "VCO Out"); addOutput ("low", "VCA Low"); addOutput ("high", "VCA High");

        auto lvl = [this] (const char* id, const char* name, float def) { addParam (ParamInfo::knob (id, name, 0.0f, 10.0f, def)); };
        addParam (ParamInfo::knob ("pw", "PW", 0.5f, 0.95f, 0.5f));
        addParam (ParamInfo::choice ("wave", "Wave", { "Tri", "Saw", "Pulse" }, 1));
        addParam (ParamInfo::choice ("range", "Range", { "32'", "16'", "8'", "4'", "2'" }, 2));
        addParam (ParamInfo::knob ("pitch", "Pitch", -1.0f, 1.0f, 0.0f, "oct"));
        lvl ("vcomod1", "Mod 1", 10.0f); lvl ("vcomod2", "Mod 2", 0.0f);
        lvl ("sig1", "Sig 1", 8.0f); lvl ("sig2", "Sig 2", 0.0f);
        lvl ("cutoff", "Cutoff", 6.0f); lvl ("res", "Res", 2.0f);
        lvl ("vcfmod1", "Mod 1", 0.0f); lvl ("vcfmod2", "Mod 2", 0.0f);
        lvl ("amp1", "Sig 1", 8.0f); lvl ("amp2", "Sig 2", 0.0f);
        lvl ("gain", "Initial Gain", 0.0f);
        lvl ("vcamod1", "Mod 1", 10.0f); lvl ("vcamod2", "Mod 2", 0.0f);

        Abs a (panel, 16, 1);

        panel.dials = 3;
        a.pill (119, 28, "VCO"); a.pill (239, 28, "VCF"); a.pill (358, 28, "VCA");
        a.vline (161, 30, 715); a.vline (317, 30, 715);
        a.text (44, 48, "PW MOD", 6); a.text (119, 48, "VCO OUT", 6);
        a.text (239, 48, "1  SIG IN  2", 6); a.text (395, 48, "1  SIG IN  2", 6);
        a.in ("pwm", 44, 86); a.out ("vco", 119, 86);
        a.in ("vcf1", 202, 86); a.in ("vcf2", 276, 86); a.in ("vca1", 358, 86); a.in ("vca2", 433, 86);
        a.knob ("pw", 44, 186, 48, kDark); a.lever ("wave", 119, 162, 210);
        a.text (146, 166, "TRI", 6); a.text (146, 186, "SAW", 6); a.text (146, 206, "PUL", 6);
        a.knob ("sig1", 202, 186, 48, kDark); a.knob ("sig2", 276, 186, 48, kDark);
        a.knob ("amp1", 358, 186, 48, kDark); a.knob ("amp2", 433, 186, 48, kDark);
        a.text (85, 256, "RANGE", 7); a.rotary ("range", 85, 329, 84, kDark);
        a.text (34, 302, "32'", 6); a.text (54, 278, "16'", 6); a.text (85, 270, "8'", 6); a.text (112, 278, "4'", 6); a.text (138, 302, "2'", 6);
        a.text (85, 392, "PITCH", 7); a.knob ("pitch", 85, 466, 92, kDark, kOrange);
        a.text (202, 270, "CUTOFF", 6); a.fader ("cutoff", 202, 290, 512, kRed);
        a.text (276, 270, "RES", 6); a.fader ("res", 276, 290, 512, kRed);
        a.text (395, 244, "VCA OUT", 6); a.out ("low", 358, 281); a.out ("high", 433, 281);
        a.text (358, 320, "LOW", 6); a.text (433, 320, "HIGH", 6);
        a.text (395, 406, "INITIAL GAIN", 6); a.knob ("gain", 395, 466, 92, kDark, kOrange);
        a.knob ("vcomod1", 44, 563, 46, kDark); a.knob ("vcomod2", 119, 563, 46, kDark);
        a.knob ("vcfmod1", 202, 563, 46, kDark); a.knob ("vcfmod2", 276, 563, 46, kDark);
        a.knob ("vcamod1", 358, 563, 46, kDark); a.knob ("vcamod2", 433, 563, 46, kDark);
        a.in ("vcom1", 44, 673); a.in ("vcom2", 119, 673); a.in ("vcfm1", 202, 673); a.in ("vcfm2", 276, 673);
        a.in ("vcam1", 358, 673); a.in ("vcam2", 433, 673);
        a.text (82, 712, "1 MOD IN 2", 6); a.text (239, 712, "1 MOD IN 2", 6); a.text (395, 712, "1 MOD IN 2", 6);
        a.text (240, 742, "110", 11);
    }
    void reset() override { v.reset(); f.reset();  coupling.reset(); }
    void process (int n) override
    {
        const float base = (float) ((int) p (PRange) - 2) + p (PPitch);
        const int wave = (int) p (PWave);
        const float cut = 20.0f * std::pow (900.0f, p (PCut) / 10.0f), res = p (PRes) / 10.0f * 1.05f;
        const bool s1 = isConnected (1), a1 = isConnected (3), pwm = isConnected (0), am1 = isConnected (9);
        for (int i = 0; i < n; ++i)
        {
            const float cv = base + in (5)[i] * p (PVcoM1) / 10.0f + in (6)[i] * p (PVcoM2) / 10.0f;
            float si, tr, sw, sq;
            v.tick (octToHz (cv), sampleRate, pwm ? 0.5f + in (0)[i] * (p (PPw) - 0.5f) : p (PPw), false, si, tr, sw, sq);
            const float raw = wave == 0 ? tr * waves::kRolandTri : (wave == 1 ? sw * waves::kRolandSaw : sq * waves::kRolandPulse);
            const float vco = coupling.process (raw, wave == 0 ? waves::kRolandTriHz : (wave == 1 ? waves::kRolandSawHz : waves::kRolandPulseHz), octToHz (cv), sampleRate);
            out (0)[i] = vco;
            const float x = (s1 ? in (1)[i] : vco) * p (PSig1) / 10.0f + in (2)[i] * p (PSig2) / 10.0f;
            const float mod = in (7)[i] * p (PVcfM1) * 0.5f + in (8)[i] * p (PVcfM2) * 0.5f;
            const float y = f.process (x, cut * std::exp2 (mod), res, 1.0f, sampleRate);
            const float z = (a1 ? in (3)[i] : y) * p (PAmp1) / 10.0f + in (4)[i] * p (PAmp2) / 10.0f;
            // ohne eigenes Kabel folgt "VCA Mod 1" dem zweiten VCF-Modulationseingang
            const float m1 = am1 ? in (9)[i] : in (8)[i];
            const float g = clampv (p (PGain) / 10.0f + m1 * p (PVcaM1) / 10.0f + in (10)[i] * p (PVcaM2) / 10.0f, 0.0f, 1.0f);
            out (1)[i] = z * g * 0.5f;
            out (2)[i] = clampv (z * g * 1.4f, -1.5f, 1.5f);
        }
    }
private:
    Vco v; Ladder f;
    waves::RolandCoupling coupling;
};

// ---------------------------------------------------------------- 131 Output Mixer (16 HP)
class Mixer131 : public Panel100
{
public:
    Mixer131() : Panel100 ("s100_outmixer")
    {
        for (int k = 1; k <= 4; ++k) addInput ("in" + juce::String (k), "In " + juce::String (k));
        addOutput ("left", "Left"); addOutput ("right", "Right"); addOutput ("mono", "Mono"); addOutput ("phones", "Phones");
        for (int k = 1; k <= 4; ++k) addParam (ParamInfo::knob ("lvl" + juce::String (k), "Level", 0.0f, 10.0f, 7.0f));
        for (int k = 1; k <= 4; ++k) addParam (ParamInfo::knob ("pan" + juce::String (k), "Pan", -1.0f, 1.0f, 0.0f));
        addParam (ParamInfo::knob ("master", "Master Volume", 0.0f, 10.0f, 7.0f));
        addParam (ParamInfo::choice ("osc", "Standard Osc", { "Off", "220", "440", "880" }, 0));
        addParam (ParamInfo::knob ("mix", "Mix Level", 0.0f, 10.0f, 3.0f));
        addParam (ParamInfo::knob ("phlvl", "Phones Level", 0.0f, 10.0f, 7.0f));

        Abs a (panel, 16, 1);

        panel.dials = 3;
        a.pill (240, 24, "OUTPUT MIXER");
        const int xs[4] = { 46, 174, 302, 429 };
        for (int k = 0; k < 4; ++k)
        {
            const juce::String s (k + 1);
            a.text (xs[k], 50, s, 8); a.in ("in" + s, xs[k], 87);
            a.fader ("lvl" + s, xs[k], 152, 300, kRed);
            a.knob ("pan" + s, xs[k], 366, 46, kDark);
        }
        a.text (110, 366, "PAN", 6); a.text (238, 366, "PAN", 6); a.text (365, 366, "PAN", 6);
        a.hline (46, 429, 412);
        a.knob ("master", 112, 491, 92, kDark, kOrange); a.text (112, 552, "MASTER VOLUME", 6);
        a.text (302, 430, "FREQ", 6); a.lever ("osc", 302, 450, 522, true);
        a.text (338, 454, "880", 6); a.text (338, 474, "440", 6); a.text (338, 494, "220", 6); a.text (338, 514, "OFF", 6);
        a.text (302, 552, "STANDARD OSC", 6);
        a.text (429, 430, "MIX LEVEL", 6); a.knob ("mix", 429, 484, 46, kDark);
        a.text (429, 530, "LEVEL", 6); a.knob ("phlvl", 429, 584, 46, kDark);
        a.out ("left", 47, 672); a.out ("right", 174, 672); a.out ("mono", 302, 672); a.out ("phones", 429, 672);
        a.text (47, 634, "LEFT", 6); a.text (174, 634, "RIGHT", 6); a.text (302, 634, "MONO OUT", 6); a.text (429, 634, "PHONES", 6);
        a.text (110, 712, "STEREO OUT", 6);
        a.text (240, 742, "131", 11);
    }
    void reset() override { ph = 0.0; }
    void process (int n) override
    {
        static const float freqs[4] = { 0.0f, 220.0f, 440.0f, 880.0f };
        const float hz = freqs[(int) p (9)];
        const float master = p (8) / 10.0f, mix = p (10) / 10.0f;
        for (int i = 0; i < n; ++i)
        {
            float l = 0.0f, r = 0.0f;
            for (int k = 0; k < 4; ++k)
            {
                const float s = in (k)[i] * p (k) / 10.0f, pan = p (4 + k);
                l += s * std::min (1.0f, 1.0f - pan);
                r += s * std::min (1.0f, 1.0f + pan);
            }
            if (hz > 0.0f)
            {
                ph += hz / sampleRate; ph -= std::floor (ph);
                const float t = std::sin (kTwoPi * (float) ph) * mix;
                l += t; r += t;
            }
            l *= master; r *= master;
            out (0)[i] = l; out (1)[i] = r; out (2)[i] = 0.5f * (l + r);
            out (3)[i] = 0.5f * (l + r) * p (11) / 10.0f;
        }
    }
private:
    double ph = 0.0;
};

// ---------------------------------------------------------------- 132 Mixer / Voltage Processor (16 HP)
class Proc132 : public Panel100
{
public:
    Proc132() : Panel100 ("s100_mixproc")
    {
        for (int m = 1; m <= 2; ++m)
            for (int k = 1; k <= 4; ++k) addInput ("m" + juce::String (m) + juce::String (k), "Mix " + juce::String (m));
        for (int m = 1; m <= 2; ++m)
        {
            const juce::String s (m);
            addOutput ("inv" + s, "Inv Out"); addOutput ("inv" + s + "b", "Inv Out");
            addOutput ("non" + s, "Non Inv Out"); addOutput ("non" + s + "b", "Non Inv Out");
        }
        addOutput ("pos", "+ Out"); addOutput ("neg", "- Out");
        for (int m = 1; m <= 2; ++m)
            for (int k = 1; k <= 4; ++k)
                addParam (ParamInfo::knob ("g" + juce::String (m) + juce::String (k), "Level", 0.0f, 10.0f, k <= 2 ? 8.0f : 0.0f));
        addParam (ParamInfo::knob ("vpos", "+10V", 0.0f, 10.0f, 5.0f));
        addParam (ParamInfo::knob ("vneg", "-10V", 0.0f, 10.0f, 5.0f));

        Abs a (panel, 16, 1);

        panel.dials = 3;
        const int xs[4] = { 43, 117, 193, 268 };
        for (int m = 0; m < 2; ++m)
        {
            const int y0 = m * 342;
            const juce::String s (m + 1);
            a.pill (150, 30 + y0, "MIXER " + s);
            a.text (150, 50 + y0, "1  SIG IN  2  SIG IN  3  SIG IN  4", 6);
            for (int k = 0; k < 4; ++k)
            {
                a.in ("m" + s + juce::String (k + 1), xs[k], 88 + y0);
                a.knob ("g" + s + juce::String (k + 1), xs[k], 178 + y0, 46, kDark);
            }
            a.text (232, 140 + y0, "+10V", 6); a.text (307, 140 + y0, "-10V", 6);
            a.hline (43, 268, 220 + y0); a.vline (43, 220 + y0, 266 + y0);
            a.hline (43, 150, 266 + y0); a.hline (80, 150, 331 + y0); a.vline (80, 290 + y0, 331 + y0); a.hline (80, 130, 290 + y0);
            a.out ("inv" + s, 193, 266 + y0); a.out ("inv" + s + "b", 268, 266 + y0);
            a.out ("non" + s, 193, 331 + y0); a.out ("non" + s + "b", 268, 331 + y0);
            a.text (316, 266 + y0, "INV", 6); a.text (316, 331 + y0, "NON INV", 6);
        }
        a.hline (10, 340, 372); a.vline (342, 20, 715);
        a.pill (403, 58, "VOLTAGE"); a.pill (403, 82, "PROCESSOR");
        a.text (410, 108, "0 ... +10V", 6); a.fader ("vpos", 403, 128, 268);
        a.out ("pos", 403, 331); a.text (403, 372, "+ OUT", 6);
        a.text (410, 418, "0 ... -10V", 6); a.fader ("vneg", 403, 444, 596);
        a.out ("neg", 403, 673); a.text (403, 712, "- OUT", 6);
        a.text (240, 742, "132", 11);
    }
    void process (int n) override
    {
        for (int m = 0; m < 2; ++m)
            for (int i = 0; i < n; ++i)
            {
                float v = 0.0f;
                for (int k = 0; k < 4; ++k)
                {
                    const int idx = m * 4 + k;
                    float x = in (idx)[i];
                    if (! isConnected (idx) && k >= 2) x = k == 2 ? 10.0f : -10.0f;
                    v += x * p (idx) / 10.0f;
                }
                out (m * 4)[i] = out (m * 4 + 1)[i] = -v;
                out (m * 4 + 2)[i] = out (m * 4 + 3)[i] = v;
            }
        for (int i = 0; i < n; ++i) { out (8)[i] = p (8); out (9)[i] = -p (9); }
    }
};

// ---------------------------------------------------------------- 165 Dual Portamento (16 HP)
class Porta165 : public Panel100
{
public:
    Porta165() : Panel100 ("s100_dualporta")
    {
        for (int k = 1; k <= 2; ++k)
        {
            const juce::String s (k);
            addInput ("cv" + s, "CV In " + s); addInput ("pcv" + s, "Porta CV " + s); addInput ("mpx" + s, "MPX " + s);
        }
        addOutput ("out1", "CV Out 1"); addOutput ("out2", "CV Out 2");
        for (int k = 1; k <= 2; ++k)
        {
            const juce::String s (k);
            addParam (ParamInfo::choice ("on" + s, "Portamento", { "On", "Off" }, 0));
            addParam (ParamInfo::knob ("init" + s, "Initial", 0.0f, 3.0f, 0.2f, "s", 0.4f));
            addParam (ParamInfo::knob ("mpxt" + s, "MPX", 0.0f, 3.0f, 0.6f, "s", 0.4f));
        }
        Abs a (panel, 16, 1);
        panel.dials = 3;
        for (int k = 0; k < 2; ++k)
        {
            const int x0 = k * 210;
            const juce::String s (k + 1);
            a.pill (132 + x0, 34, "PORTAMENTO " + s);
            a.text (80 + x0, 52, "CV IN", 6); a.in ("cv" + s, 80 + x0, 88);
            a.text (185 + x0, 52, "CV OUT", 6); a.out ("out" + s, 185 + x0, 88);
            a.text (72 + x0, 176, "ON", 6); a.slide ("on" + s, 100 + x0, 166 + x0, 176); a.text (198 + x0, 176, "OFF", 6);
            a.text (80 + x0, 232, "INITIAL", 6); a.text (185 + x0, 232, "MPX", 6);
            a.text (80 + x0, 348, "LONG", 6); a.text (185 + x0, 348, "LONG", 6);
            a.fader ("init" + s, 80 + x0, 368, 584); a.fader ("mpxt" + s, 185 + x0, 368, 584);
            a.text (80 + x0, 614, "SHORT", 6); a.text (185 + x0, 614, "SHORT", 6);
            a.in ("pcv" + s, 80 + x0, 673); a.in ("mpx" + s, 185 + x0, 673);
            a.text (80 + x0, 712, "PORTA CV", 6); a.text (185 + x0, 712, "MPX IN", 6);
        }
        a.vline (239, 40, 715);
        a.text (240, 742, "165", 11);
    }
    void reset() override { y[0] = y[1] = 0.0f; }
    void process (int n) override
    {
        for (int k = 0; k < 2; ++k)
        {
            const bool on = p (k * 3) < 0.5f;
            for (int i = 0; i < n; ++i)
            {
                const float t = (in (k * 3 + 2)[i] > 0.5f ? p (k * 3 + 2) : p (k * 3 + 1)) * std::exp2 (in (k * 3 + 1)[i]);
                y[k] = on ? slewStep (y[k], in (k * 3)[i], t / 3.0f, sampleRate) : in (k * 3)[i];
                out (k)[i] = y[k];
            }
        }
    }
private:
    float y[2] = { 0.0f, 0.0f };
};

// ---------------------------------------------------------------- 173 Quad Gate / Multiple (16 HP)
class Gates173 : public Panel100
{
public:
    Gates173() : Panel100 ("s100_gates")
    {
        for (int k = 1; k <= 4; ++k)
        {
            const juce::String s (k);
            addInput ("in" + s, "Gate In " + s); addInput ("on" + s, "Gate " + s); addInput ("off" + s, "Gate Inv " + s);
        }
        for (int k = 1; k <= 6; ++k) addInput ("a" + juce::String (k), "Multiple " + juce::String (k));
        for (int k = 1; k <= 4; ++k) addOutput ("out" + juce::String (k), "Gate Out " + juce::String (k));
        for (int k = 1; k <= 6; ++k)
            for (const char* c : { "b", "c", "d" }) addOutput (c + juce::String (k), "Multiple " + juce::String (k));

        Abs a (panel, 16, 1);

        panel.dials = 3;
        const int gx[4] = { 58, 297, 58, 297 }, gy[4] = { 82, 82, 217, 217 };
        for (int k = 0; k < 4; ++k)
        {
            const juce::String s (k + 1);
            const int x = gx[k], y = gy[k];
            a.pill (x + 61, y - 40, "GATE " + s);
            a.text (x - 34, y - 24, "IN", 6); a.in ("in" + s, x, y); a.out ("out" + s, x + 121, y); a.text (x + 155, y - 24, "OUT", 6);
            a.hline (x + 26, x + 96, y);
            a.in ("on" + s, x, y + 64); a.in ("off" + s, x + 121, y + 64);
            a.text (x + 61, y + 44, "GATE", 6); a.hline (x + 26, x + 96, y + 64);
        }
        a.vline (239, 30, 300); a.hline (10, 470, 162); a.hline (10, 470, 308);
        a.pill (239, 320, "MULTIPLE");
        const int mx[4] = { 58, 179, 297, 419 };
        for (int k = 0; k < 6; ++k)
        {
            const juce::String s (k + 1);
            const int y = 353 + k * 64;
            a.text (22, y, s, 7);
            a.in ("a" + s, mx[0], y); a.out ("b" + s, mx[1], y); a.out ("c" + s, mx[2], y); a.out ("d" + s, mx[3], y);
            a.hline (84, 153, y); a.hline (205, 271, y); a.hline (323, 393, y);
        }
        static const char* cols[4] = { "A", "B", "C", "D" };
        for (int c = 0; c < 4; ++c) a.text (mx[c], 712, cols[c], 8);
        a.text (240, 742, "173", 11);
    }
    void process (int n) override
    {
        for (int k = 0; k < 4; ++k)
        {
            const bool on = isConnected (k * 3 + 1), off = isConnected (k * 3 + 2);
            for (int i = 0; i < n; ++i)
            {
                bool open = on ? in (k * 3 + 1)[i] > 0.5f : off;
                if (off && in (k * 3 + 2)[i] > 0.5f) open = false;
                g[k] += ((open ? 1.0f : 0.0f) - g[k]) * 0.05f;   // knackfrei umschalten
                out (k)[i] = in (k * 3)[i] * g[k];
            }
        }
        for (int k = 0; k < 6; ++k)
            for (int c = 0; c < 3; ++c)
                for (int i = 0; i < n; ++i) out (4 + k * 3 + c)[i] = in (12 + k)[i];
    }
    void reset() override { g[0] = g[1] = g[2] = g[3] = 0.0f; }
private:
    float g[4] = { 0, 0, 0, 0 };
};
} // namespace

void registerSystem100ExtraModules (std::vector<ModuleType>& list)
{
    auto add = [&list] (const char* id, const char* name, auto factory)
    {
        list.push_back ({ id, name, "System 100", [factory]() { return std::unique_ptr<Module> (factory()); } });
    };
    add ("s100_voice",     "110 VCO / VCF / VCA",         [] { return new Voice110(); });
    add ("s100_outmixer",  "131 Output Mixer",            [] { return new Mixer131(); });
    add ("s100_mixproc",   "132 Mixer / Voltage Processor", [] { return new Proc132(); });
    add ("s100_dualporta", "165 Dual Portamento",         [] { return new Porta165(); });
    add ("s100_gates",     "173 Quad Gate / Multiple",    [] { return new Gates173(); });
}
} // namespace mod
