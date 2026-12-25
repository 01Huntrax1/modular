/*
    "System 55", zweiter Teil: 921A, 921B, 923, 960, 961, 962, 995, CP35, CP3A-O.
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

constexpr uint32_t kCap = 0xffc9c9ce, kRed = 0xffd8252c, kBlue = 0xff1f7fc0;

inline ParamInfo offOn (const juce::String& id, const juce::String& name, int def = 0)
{
    return ParamInfo::choice (id, name, { "Off", "On" }, def);
}

struct Panel55 : public Module
{
    using Module::Module;
    const PanelLayout* customPanel() const override { return &panel; }
    PanelLayout panel;
};

// ---------------------------------------------------------------- 921A Oscillator Driver (8 HP)
class Driver921A : public Panel55
{
public:
    Driver921A() : Panel55 ("s55_oscdriver")
    {
        addInput ("f1", "Freq CV 1"); addInput ("w1", "Width CV 1");
        addInput ("f2", "Freq CV 2"); addInput ("w2", "Width CV 2");
        addOutput ("freq", "Freq Out"); addOutput ("width", "Width Out");
        addParam (ParamInfo::knob ("freq", "Frequency", -12.0f, 12.0f, 0.0f));
        addParam (ParamInfo::choice ("mode", "Range", { "Semitone", "Octave" }, 0));
        addParam (ParamInfo::knob ("width", "Width", 0.1f, 0.9f, 0.5f));
        Abs a (panel, 8, 3);
        panel.dials = 2;
        a.text (120, 48, "OSCILLATOR DRIVER", 8); a.text (120, 68, "FREQUENCY", 7);
        a.knob ("freq", 118, 158, 100, kCap);
        a.text (44, 288, "SEMI", 6); a.slide ("mode", 82, 156, 288); a.text (195, 288, "OCTAVE", 6);
        a.text (120, 332, "WIDTH OF RECT. WAVE", 6); a.knob ("width", 118, 411, 96, kCap);
        a.text (120, 488, "CONTROL INPUTS", 6); a.text (65, 508, "FREQUENCY", 6); a.text (172, 508, "WIDTH", 6);
        a.in ("f1", 65, 541); a.in ("w1", 172, 541); a.in ("f2", 65, 606); a.in ("w2", 172, 606);
        a.text (120, 640, "CONTROL OUTPUTS TO 921B", 6);
        a.out ("freq", 65, 673); a.out ("width", 172, 673);
        a.text (120, 712, "921A", 10);
    }
    void process (int n) override
    {
        const float base = p (1) > 0.5f ? p (0) * 0.5f : p (0) / 12.0f;
        for (int i = 0; i < n; ++i)
        {
            out (0)[i] = base + in (0)[i] + in (2)[i];
            out (1)[i] = clampv (p (2) + (in (1)[i] + in (3)[i]) * 0.2f, 0.05f, 0.95f);
        }
    }
};

// ---------------------------------------------------------------- 921B Oscillator (8 HP)
class Osc921B : public Panel55
{
public:
    Osc921B() : Panel55 ("s55_oscslave")
    {
        addInput ("sync", "Sync"); addInput ("ac", "AC Mod"); addInput ("dc", "DC Mod");
        addInput ("link", "Link Freq"); addInput ("wid", "Width");
        addOutput ("sine", "Sine"); addOutput ("tri", "Tri"); addOutput ("saw", "Saw"); addOutput ("rect", "Rect");
        addOutput ("linkout", "Link Thru"); addOutput ("widout", "Width Thru");
        addParam (ParamInfo::knob ("freq", "Frequency", -24.0f, 24.0f, 0.0f, "st"));
        addParam (ParamInfo::choice ("range", "Range", { "LO", "32'", "16'", "8'", "4'", "2'" }, 3));
        addParam (ParamInfo::choice ("synctype", "Sync", { "Weak", "Off", "Strong" }, 1));
        Abs a (panel, 8, 3);
        panel.dials = 2;
        a.text (120, 48, "OSCILLATOR", 9); a.text (120, 68, "FREQUENCY", 7);
        a.knob ("freq", 118, 159, 100, kCap);
        a.text (120, 238, "RANGE", 7); a.rotary ("range", 120, 326, 96, kCap);
        a.text (30, 320, "LO", 6); a.text (50, 280, "32'", 6); a.text (96, 260, "16'", 6);
        a.text (142, 260, "8'", 6); a.text (190, 280, "4'", 6); a.text (214, 320, "2'", 6);
        a.text (42, 406, "SYNC", 6); a.lever ("synctype", 42, 430, 484, true);
        a.text (78, 432, "WEAK", 6); a.text (78, 490, "STRONG", 6);
        a.text (42, 504, "SYNC IN", 6); a.in ("sync", 42, 527);
        a.text (42, 577, "AC MOD", 6); a.in ("ac", 42, 600);
        a.text (42, 650, "DC MOD", 6); a.in ("dc", 42, 673);
        a.text (120, 428, "SIN", 6); a.out ("sine", 120, 454);
        a.text (120, 502, "TRI", 6); a.out ("tri", 120, 527);
        a.text (120, 575, "SAW", 6); a.out ("saw", 120, 600);
        a.text (120, 648, "RECT", 6); a.out ("rect", 120, 673);
        a.text (198, 404, "921A/B", 6); a.text (198, 424, "LINK FREQ", 6);
        a.in ("link", 196, 454); a.vline (196, 476, 504); a.out ("linkout", 196, 527);
        a.text (196, 575, "WIDTH", 6); a.in ("wid", 196, 600); a.vline (196, 622, 650); a.out ("widout", 196, 673);
        a.text (120, 712, "921B", 10);
    }
    void reset() override { v.reset(); sync = {}; lp = 0.0f; }
    void process (int n) override
    {
        static const float oct[6] = { -9.0f, -2.0f, -1.0f, 0.0f, 1.0f, 2.0f };
        const float base = oct[(int) p (1)] + p (0) / 12.0f;
        const int st = (int) p (2);
        const float hpK = 1.0f - std::exp (-kTwoPi * 5.0f / (float) sampleRate);
        const bool hasWidth = isConnected (4);
        for (int i = 0; i < n; ++i)
        {
            bool s = false;
            if (sync.rising (in (0)[i]) && st != 1) s = st == 2 || v.ph > 0.7;
            lp += (in (1)[i] - lp) * hpK;
            // Link folgt 1 V/Okt, AC und DC Modulate wirken linear auf die Frequenz
            const float cv = base + in (3)[i];
            const float lin = std::max (0.0f, 1.0f + (in (1)[i] - lp) + in (2)[i]);
            float si, tr, sw, sq;
            v.tick (octToHz (cv) * lin, sampleRate, hasWidth ? in (4)[i] : 0.5f, s, si, tr, sw, sq);
            const float ph = (float) v.ph;
            si = waves::moogSine (ph);
            tr = waves::moogTriangle (tr, ph);
            sw = waves::moogSaw (sw, ph);
            sq = waves::moogPulse (sq, ph, hasWidth ? in (4)[i] : 0.5f);
            out (0)[i] = si; out (1)[i] = tr; out (2)[i] = sw; out (3)[i] = sq;
            out (4)[i] = in (3)[i]; out (5)[i] = in (4)[i];
        }
    }
private:
    Vco v; EdgeDetector sync; float lp = 0.0f;
};

// ---------------------------------------------------------------- 923 Filters + Noise (8 HP)
class Filters923 : public Panel55
{
public:
    Filters923() : Panel55 ("s55_filters")
    {
        addInput ("lpin", "LP In"); addInput ("hpin", "HP In");
        addOutput ("lp", "LP Out"); addOutput ("hp", "HP Out");
        addOutput ("white1", "White"); addOutput ("white2", "White");
        addOutput ("pink1", "Pink"); addOutput ("pink2", "Pink");
        addParam (ParamInfo::knob ("lpf", "Low Pass", 0.0f, 10.0f, 7.0f));
        addParam (ParamInfo::knob ("hpf", "High Pass", 0.0f, 10.0f, 2.0f));
        Abs a (panel, 8, 3);
        panel.dials = 2;
        a.text (120, 48, "FILTERS", 9);
        a.text (120, 84, "LOW PASS", 7); a.knob ("lpf", 120, 161, 84, kCap);
        a.text (66, 232, "IN", 7); a.in ("lpin", 66, 270); a.text (172, 232, "OUT", 7); a.out ("lp", 172, 270);
        a.hline (10, 230, 310);
        a.text (120, 332, "HIGH PASS", 7); a.knob ("hpf", 120, 408, 84, kCap);
        a.text (66, 478, "IN", 7); a.in ("hpin", 66, 516); a.text (172, 478, "OUT", 7); a.out ("hp", 172, 516);
        a.hline (10, 230, 552);
        a.text (120, 566, "NOISE SOURCE", 6); a.text (120, 592, "WHITE", 6);
        a.out ("white1", 66, 606); a.out ("white2", 172, 606); a.hline (92, 146, 608);
        a.text (120, 648, "PINK", 6);
        a.out ("pink1", 66, 672); a.out ("pink2", 172, 672); a.hline (92, 146, 674);
        a.text (120, 712, "923", 10);
    }
    void reset() override { zl = zh = 0.0f; pink = {}; }
    void process (int n) override
    {
        auto coef = [this] (float k) { return 1.0f - std::exp (-kTwoPi * std::min (10.0f * std::pow (1000.0f, k / 10.0f), 0.45f * (float) sampleRate) / (float) sampleRate); };
        const float gl = coef (p (0)), gh = coef (p (1));
        for (int i = 0; i < n; ++i)
        {
            zl += (in (0)[i] - zl) * gl;
            zh += (in (1)[i] - zh) * gh;
            out (0)[i] = zl;
            out (1)[i] = in (1)[i] - zh;
            const float w = rng.white(), pk = clampv (pink.process (w), -1.0f, 1.0f);
            out (2)[i] = out (3)[i] = w * 0.8f;
            out (4)[i] = out (5)[i] = pk;
        }
    }
private:
    float zl = 0.0f, zh = 0.0f; Rng rng; Pink pink;
};

// ---------------------------------------------------------------- 995 Attenuators (8 HP)
class Atten995 : public Panel55
{
public:
    Atten995() : Panel55 ("s55_atten")
    {
        for (int k = 1; k <= 3; ++k) addInput ("in" + juce::String (k), "In " + juce::String (k));
        for (int k = 1; k <= 3; ++k) addOutput ("out" + juce::String (k), "Out " + juce::String (k));
        for (int k = 1; k <= 3; ++k) addParam (ParamInfo::knob ("att" + juce::String (k), "Atten", 0.0f, 10.0f, 7.0f));
        Abs a (panel, 8, 3);
        panel.dials = 2;
        a.text (120, 48, "ATTENUATORS", 9);
        const int ky[3] = { 158, 364, 569 }, jy3[3] = { 269, 471, 673 };
        for (int k = 0; k < 3; ++k)
        {
            const juce::String s (k + 1);
            a.knob ("att" + s, 117, ky[k], 80, kCap);
            a.text (65, jy3[k] - 36, "IN", 7); a.in ("in" + s, 65, jy3[k]);
            a.text (169, jy3[k] - 36, "OUT", 7); a.out ("out" + s, 169, jy3[k]);
        }
        a.vline (18, 269, 673);
        for (int y : jy3) a.hline (18, 42, y);
        a.text (120, 712, "995", 10);
    }
    void process (int n) override
    {
        // unbelegte Eingaenge 2 und 3 folgen dem darueberliegenden
        const float* src[3] = { in (0), isConnected (1) ? in (1) : in (0), nullptr };
        src[2] = isConnected (2) ? in (2) : src[1];
        for (int k = 0; k < 3; ++k)
            for (int i = 0; i < n; ++i) out (k)[i] = src[k][i] * p (k) / 10.0f;
    }
};

// ---------------------------------------------------------------- CP35 Attenuators, Spannungen, Multiples (21 HP)
class Cp35 : public Panel55
{
public:
    Cp35() : Panel55 ("s55_cp35")
    {
        for (int k = 1; k <= 4; ++k) addInput ("in" + juce::String (k), "In " + juce::String (k));
        addInput ("ma", "Multiple 1"); addInput ("mb", "Multiple 2");
        for (int k = 1; k <= 4; ++k) addOutput ("out" + juce::String (k), "Out " + juce::String (k));
        addOutput ("neg1", "-6V"); addOutput ("neg2", "-6V"); addOutput ("pos1", "+6V"); addOutput ("pos2", "+6V");
        for (int k = 1; k <= 3; ++k) addOutput ("ma" + juce::String (k), "Multiple 1");
        for (int k = 1; k <= 3; ++k) addOutput ("mb" + juce::String (k), "Multiple 2");
        for (int k = 1; k <= 4; ++k) addParam (ParamInfo::knob ("att" + juce::String (k), "Atten", 0.0f, 10.0f, 7.0f));
        Abs a (panel, 21, 3);
        panel.dials = 2;
        a.text (315, 48, "ATTENUATORS", 10); a.text (315, 118, "INPUTS", 7);
        const int x4[4] = { 88, 238, 388, 538 };
        for (int k = 0; k < 4; ++k)
        {
            const juce::String s (k + 1);
            a.in ("in" + s, x4[k], 165); a.vline (x4[k], 188, 226);
            a.knob ("att" + s, x4[k], 285, 88, kCap);
            a.vline (x4[k], 346, 388); a.out ("out" + s, x4[k], 410);
            if (k < 3) a.hline (x4[k] + 28, x4[k + 1] - 28, 165);
        }
        a.text (315, 374, "OUTPUTS", 7);
        a.hline (10, 620, 474);
        a.text (170, 506, "-6V", 8); a.out ("neg1", 132, 542); a.out ("neg2", 207, 542); a.hline (154, 185, 542);
        a.text (470, 506, "+6V", 8); a.out ("pos1", 432, 542); a.out ("pos2", 507, 542); a.hline (454, 485, 542);
        a.hline (10, 620, 604);
        a.text (162, 636, "MULTIPLE", 7); a.text (463, 636, "MULTIPLE", 7);
        a.in ("ma", 50, 673); a.in ("mb", 351, 673);
        for (int k = 1; k <= 3; ++k)
        {
            a.out ("ma" + juce::String (k), 50 + k * 75, 673);
            a.out ("mb" + juce::String (k), 351 + k * 75, 673);
            a.hline (50 + k * 75 - 53, 50 + k * 75 - 22, 673);
            a.hline (351 + k * 75 - 53, 351 + k * 75 - 22, 673);
        }
        a.text (315, 740, "CP35", 10);
    }
    void process (int n) override
    {
        const float* src = in (0);
        for (int k = 0; k < 4; ++k)
        {
            if (isConnected (k)) src = in (k);
            for (int i = 0; i < n; ++i) out (k)[i] = src[i] * p (k) / 10.0f;
        }
        for (int i = 0; i < n; ++i)
        {
            out (4)[i] = out (5)[i] = -6.0f;
            out (6)[i] = out (7)[i] = 6.0f;
            for (int k = 0; k < 3; ++k) { out (8 + k)[i] = in (4)[i]; out (11 + k)[i] = in (5)[i]; }
        }
    }
};

// ---------------------------------------------------------------- CP3A-O Oscillator Controller (8 HP)
class OscController : public Panel55
{
public:
    OscController() : Panel55 ("s55_oscctrl")
    {
        addInput ("ext", "Ext In");
        for (int k = 1; k <= 3; ++k) addInput ("cv" + juce::String (k), "CV " + juce::String (k));
        for (int k = 1; k <= 3; ++k) addOutput ("out" + juce::String (k), "To Osc");
        for (int k = 1; k <= 4; ++k) addParam (ParamInfo::choice ("sw" + juce::String (k), "Switch", { "+", "Off", "-" }, 0));
        addParam (ParamInfo::knob ("atten", "Attenuator", 0.0f, 10.0f, 5.0f));
        Abs a (panel, 8, 3);
        panel.dials = 2;
        a.text (120, 48, "OSCILLATOR", 8); a.text (120, 68, "CONTROLLER", 8);
        a.lever ("sw1", 68, 142, 190); a.text (96, 166, "1", 8); a.text (140, 166, "2", 8); a.lever ("sw2", 169, 142, 190);
        a.lever ("sw3", 68, 280, 328); a.text (96, 304, "3", 8); a.text (140, 304, "4", 8); a.lever ("sw4", 169, 280, 328);
        a.vline (170, 334, 386); a.text (170, 372, "ATTENUATOR", 6);
        a.text (62, 408, "EXT INPUT", 6); a.in ("ext", 68, 444); a.knob ("atten", 170, 444, 78, kCap);
        a.vline (68, 468, 514); a.hline (68, 170, 514); a.vline (170, 494, 514);
        a.text (120, 544, "CONTROL INPUTS", 6);
        const int xs[3] = { 42, 119, 196 };
        for (int k = 0; k < 3; ++k)
        {
            a.text (xs[k], 566, juce::String (k + 1), 7);
            a.in ("cv" + juce::String (k + 1), xs[k], 600);
            a.out ("out" + juce::String (k + 1), xs[k], 673);
        }
        a.text (120, 638, "FREQ. CONTROL TO OSC", 6);
        a.hline (64, 97, 673); a.hline (141, 174, 673);
        a.text (120, 712, "CP3A-O", 10);
    }
    void process (int n) override
    {
        auto sg = [this] (int k) { const int m = (int) p (k); return m == 0 ? 1.0f : (m == 1 ? 0.0f : -1.0f); };
        const float s1 = sg (0), s2 = sg (1), s3 = sg (2), s4 = sg (3), at = p (4) / 10.0f;
        for (int i = 0; i < n; ++i)
        {
            const float v = in (1)[i] * s1 + in (2)[i] * s2 + in (3)[i] * s3 + in (0)[i] * at * s4;
            out (0)[i] = out (1)[i] = out (2)[i] = v;
        }
    }
};

// ---------------------------------------------------------------- 962 Sequential Switch (8 HP)
class Switch962 : public Panel55
{
public:
    Switch962() : Panel55 ("s55_seqswitch")
    {
        for (int k = 1; k <= 3; ++k) addInput ("trig" + juce::String (k), "Trig " + juce::String (k));
        addInput ("shift", "Shift");
        for (int k = 1; k <= 3; ++k) addInput ("sig" + juce::String (k), "Sig " + juce::String (k));
        for (int k = 1; k <= 3; ++k) addOutput ("t" + juce::String (k), "Trig Out " + juce::String (k));
        addOutput ("out", "Out"); addOutput ("out2", "Out");
        for (int k = 1; k <= 3; ++k) addParam (offOn ("sel" + juce::String (k), "Select " + juce::String (k)));
        Abs a (panel, 8, 3);
        panel.dials = 2;
        a.text (120, 48, "SEQUENTIAL SWITCH", 8); a.text (120, 112, "TRIGGER OUTPUTS", 6);
        const int xs[3] = { 42, 119, 196 };
        for (int k = 0; k < 3; ++k)
        {
            const juce::String s (k + 1);
            a.out ("t" + s, xs[k], 164); a.text (xs[k], 204, s, 8);
            a.button ("sel" + s, xs[k], 271, 40, true);
            a.in ("trig" + s, xs[k], 358);
        }
        a.text (120, 320, "TRIGGER INPUTS", 6);
        a.hline (10, 230, 392);
        a.text (119, 414, "SHIFT", 6); a.in ("shift", 119, 448);
        a.text (42, 490, "SIG IN", 6);
        for (int k = 0; k < 3; ++k) { a.in ("sig" + juce::String (k + 1), 42, 526 + k * 73); a.text (76, 526 + k * 73, juce::String (k + 1), 7); }
        a.text (196, 530, "OUTPUT", 6); a.out ("out", 197, 563); a.vline (197, 586, 613); a.out ("out2", 197, 636);
        a.text (120, 712, "962", 10);
    }
    void reset() override { pos = 0; for (auto& e : ed) e = {}; for (auto& g : pg) g = {}; }
    void process (int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            int next = -1;
            for (int k = 0; k < 3; ++k)
            {
                const bool t = ed[k].rising (in (k)[i]);
                const bool b = ed[k + 4].rising (p (k));
                if (t || b) next = k;
            }
            if (ed[3].rising (in (3)[i])) next = (pos + 1) % (isConnected (6) ? 3 : 2);
            if (next >= 0) { pos = next; pg[pos].trigger (sampleRate); }
            for (int k = 0; k < 3; ++k) out (k)[i] = pg[k].process() ? 1.0f : 0.0f;
            out (3)[i] = out (4)[i] = in (4 + pos)[i];
        }
    }
private:
    EdgeDetector ed[7]; PulseGen pg[3]; int pos = 0;
};

// ---------------------------------------------------------------- 961 Interface (21 HP)
class Interface961 : public Panel55
{
public:
    Interface961() : Panel55 ("s55_interface")
    {
        addInput ("audio", "Audio In"); addInput ("s1", "S-Trig 1"); addInput ("s2", "S-Trig 2");
        for (int side = 1; side <= 2; ++side)
            for (const char* col : { "a", "b" })
                for (int k = 1; k <= 6; ++k)
                    addInput ("v" + juce::String (side) + col + juce::String (k), "V-Trig " + juce::String (side));
        addOutput ("vt1", "V-Trig Out"); addOutput ("vt2", "V-Trig Out");
        addOutput ("v1a", "V-Trig 1"); addOutput ("v1b", "V-Trig 1"); addOutput ("v2a", "V-Trig 2"); addOutput ("v2b", "V-Trig 2");
        addOutput ("so1", "S-Trig Out 1"); addOutput ("so2", "S-Trig Out 2");
        addParam (ParamInfo::knob ("sens", "Sensitivity", 0.0f, 10.0f, 5.0f));
        addParam (ParamInfo::knob ("time1", "Time 1", 0.04f, 4.0f, 0.25f, "s", 0.4f));
        addParam (ParamInfo::knob ("time2", "Time 2", 0.04f, 4.0f, 0.25f, "s", 0.4f));
        Abs a (panel, 21, 3);
        panel.dials = 2;
        a.text (315, 48, "INTERFACE", 10); a.text (314, 90, "SENSITIVITY", 6); a.knob ("sens", 314, 158, 78, kCap);
        a.text (128, 128, "AUDIO IN", 6); a.in ("audio", 128, 166);
        a.text (498, 128, "V-TRIG OUT", 6); a.out ("vt1", 459, 166); a.out ("vt2", 537, 166); a.hline (482, 514, 166);
        a.hline (10, 620, 215);
        a.vline (315, 215, 710); a.hline (10, 620, 297);
        for (int side = 0; side < 2; ++side)
        {
            const int x0 = side * 300;
            const juce::String s (side + 1);
            a.text (94 + x0, 228, "S-TRIG IN", 6); a.in ("s" + s, 94 + x0, 269);
            a.text (237 + x0, 228, "V-TRIG OUT", 6); a.out ("v" + s + "a", 199 + x0, 269); a.out ("v" + s + "b", 275 + x0, 269);
            a.hline (222 + x0, 252 + x0, 269);
            a.text (95 + x0, 310, "V-TRIG IN", 6);
            for (int k = 0; k < 6; ++k)
            {
                a.in ("v" + s + "a" + juce::String (k + 1), 57 + x0, 344 + k * 66);
                a.in ("v" + s + "b" + juce::String (k + 1), 132 + x0, 344 + k * 66);
            }
            a.text (57 + x0, 712, "A", 8); a.text (132 + x0, 712, "B", 8);
            a.text (235 + x0, 310, "TIME", 6); a.knob ("time" + s, 235 + x0, 386, 78, kCap);
            a.text (235 + x0, 470, "SWITCH-ON TIME", 6); a.text (235 + x0, 486, "B COLUMN ONLY", 6);
            a.text (235 + x0, 602, "S-TRIG OUT", 6); a.out ("so" + s, 235 + x0, 639);
        }
        a.text (315, 740, "961", 10);
    }
    void reset() override { env = 0.0f; left[0] = left[1] = 0; for (auto& e : ed) e = {}; }
    void process (int n) override
    {
        const float thr = 0.02f + (10.0f - p (0)) * 0.08f;
        const float rel = std::exp (-1.0f / (0.02f * (float) sampleRate));
        for (int i = 0; i < n; ++i)
        {
            env = std::max (std::abs (in (0)[i]), env * rel);
            out (0)[i] = out (1)[i] = env > thr ? 1.0f : 0.0f;
            out (2)[i] = out (3)[i] = in (1)[i] > 0.5f ? 1.0f : 0.0f;
            out (4)[i] = out (5)[i] = in (2)[i] > 0.5f ? 1.0f : 0.0f;
            for (int side = 0; side < 2; ++side)
            {
                const int base = 3 + side * 12;
                bool direct = false;
                float b = 0.0f;
                for (int k = 0; k < 6; ++k)
                {
                    direct = direct || in (base + k)[i] > 0.5f;
                    b = std::max (b, in (base + 6 + k)[i]);
                }
                if (ed[side].rising (b)) left[side] = (int) (p (1 + side) * sampleRate);
                out (6 + side)[i] = (direct || left[side] > 0) ? 1.0f : 0.0f;
                if (left[side] > 0) --left[side];
            }
        }
    }
private:
    float env = 0.0f; int left[2] = { 0, 0 }; EdgeDetector ed[2];
};

// ---------------------------------------------------------------- 960 Sequential Controller (56 HP)
class Seq960 : public Panel55
{
public:
    enum { PRange, PVern, POn, POff, PShift, PTiming, PMultA, PRow = PMultA + 3, PMode = PRow + 24, PSet = PMode + 9 };

    Seq960() : Panel55 ("s55_seq")
    {
        addInput ("cv", "Control In"); addInput ("oscon", "Osc On"); addInput ("oscoff", "Osc Off"); addInput ("shift", "Shift");
        for (int k = 1; k <= 9; ++k) addInput ("in" + juce::String (k), "Set " + juce::String (k));
        addOutput ("osc", "Osc Out");
        for (const char* r : { "a", "b", "c" }) { addOutput (juce::String (r) + "1", "Row Out"); addOutput (juce::String (r) + "2", "Row Out"); }
        for (int k = 1; k <= 9; ++k) addOutput ("g" + juce::String (k), "Stage " + juce::String (k));

        addParam (ParamInfo::choice ("range", "Freq Range", { "1", "2", "3", "4", "5", "6" }, 2));
        addParam (ParamInfo::knob ("vern", "Vernier", 0.0f, 10.0f, 5.0f));
        addParam (offOn ("onbtn", "Osc On")); addParam (offOn ("offbtn", "Osc Off")); addParam (offOn ("shiftbtn", "Shift"));
        addParam (offOn ("timing", "3rd Row Timing"));
        for (const char* r : { "a", "b", "c" }) addParam (ParamInfo::choice ("mult" + juce::String (r), "Range", { "X1", "X2", "X4" }, 0));
        static const float def[8] = { 0.0f, 0.5f, 1.0f, 0.25f, 0.75f, 0.5f, 1.25f, 0.0f };
        for (const char* r : { "a", "b", "c" })
            for (int k = 0; k < 8; ++k)
                addParam (ParamInfo::knob (juce::String (r) + "s" + juce::String (k + 1), "Step", 0.0f, 2.0f, def[k]));
        for (int k = 0; k < 8; ++k) addParam (ParamInfo::choice ("m" + juce::String (k + 1), "Mode", { "Skip", "Normal", "Stop" }, 1));
        addParam (ParamInfo::choice ("m9", "Mode 9", { "Skip", "Stop" }, 0));
        for (int k = 1; k <= 9; ++k) addParam (offOn ("set" + juce::String (k), "Set " + juce::String (k)));

        Abs a (panel, 56, 3);

        panel.dials = 2;
        a.text (838, 48, "SEQUENTIAL CONTROLLER", 11);
        a.text (90, 62, "OSCILLATOR", 6);
        a.hline (10, 170, 78); a.hline (10, 170, 538); a.vline (170, 78, 538); a.vline (10, 78, 538);
        a.text (90, 114, "FREQUENCY RANGE", 6); a.rotary ("range", 82, 201, 92, kCap);
        a.text (25, 194, "1", 6); a.text (36, 156, "2", 6); a.text (66, 136, "3", 6);
        a.text (100, 136, "4", 6); a.text (130, 156, "5", 6); a.text (141, 194, "6", 6);
        a.text (90, 270, "FREQ. VERNIER", 6); a.knob ("vern", 80, 339, 76, kCap);
        a.text (50, 414, "OSC ON", 6); a.text (125, 414, "OSC OFF", 6);
        a.button ("onbtn", 50, 441, 36, true); a.button ("offbtn", 125, 441, 36, true, 0xff55555a);
        a.in ("oscon", 50, 498); a.in ("oscoff", 125, 498);
        a.text (90, 564, "CONTROL INPUT", 6); a.in ("cv", 90, 599);
        a.text (90, 636, "OSC OUTPUT", 6); a.out ("osc", 90, 672);

        const int cx[8] = { 236, 386, 536, 686, 836, 986, 1136, 1287 };
        const int rowY[3] = { 154, 266, 378 };
        static const char* rows[3] = { "a", "b", "c" };
        for (int k = 0; k < 9; ++k)
        {
            const int x = k < 8 ? cx[k] : 1437;
            const juce::String s (k + 1);
            if (k < 8)
            {
                a.text (x, 80, s, 9);
                for (int r = 0; r < 3; ++r) a.knob (juce::String (rows[r]) + "s" + s, x, rowY[r], 74, kCap);
                a.text (x, 446, "NORMAL", 6); a.text (x - 46, 458, "SKIP", 6); a.text (x + 48, 458, "STOP", 6);
            }
            else
            {
                a.text (x - 34, 458, "SKIP", 6); a.text (x + 34, 458, "STOP", 6);
            }
            a.rotary ("m" + s, x, 516, 92, kCap);
            a.text (x, 586, "SET", 6); a.button ("set" + s, x, 614, 36, true);
            a.text (x - 38, 636, "IN", 6); a.in ("in" + s, x - 38, 672);
            a.text (x + 38, 636, "OUT", 6); a.out ("g" + s, x + 38, 672);
        }
        const int jyr[3] = { 166, 281, 396 }, ry[3] = { 131, 279, 426 };
        static const char* cap[3] = { "A", "B", "C" };
        for (int r = 0; r < 3; ++r)
        {
            a.text (1500, jyr[r] - 32, cap[r], 8);
            a.out (juce::String (rows[r]) + "1", 1398, jyr[r]); a.out (juce::String (rows[r]) + "2", 1473, jyr[r]);
            a.text (1552, ry[r] - 46, "X1", 6); a.text (1590, ry[r] - 58, "X2", 6); a.text (1628, ry[r] - 46, "X4", 6);
            a.rotary ("mult" + juce::String (rows[r]), 1590, ry[r], 90, kCap);
        }
        a.text (1562, 520, "OFF", 6); a.text (1614, 520, "ON", 6); a.slide ("timing", 1558, 1620, 556);
        a.text (1588, 594, "3RD ROW", 6); a.text (1588, 610, "CONTROL OF TIMING", 6);
        a.text (1560, 636, "SHIFT", 6); a.button ("shiftbtn", 1548, 672, 36, true); a.in ("shift", 1622, 672);
        a.text (838, 740, "960", 11);
    }
    void reset() override { pos = 0; phase = 0.0; running = true; for (auto& e : ed) e = {}; }

    void process (int n) override
    {
        const float baseHz = 0.2f * std::pow (2500.0f, p (PRange) / 5.0f) * std::pow (2.0f, (p (PVern) - 5.0f) / 5.0f);
        const bool timing = p (PTiming) > 0.5f;
        const float mult[3] = { (float) (1 << (int) p (PMultA)), (float) (1 << (int) p (PMultA + 1)), (float) (1 << (int) p (PMultA + 2)) };
        for (int i = 0; i < n; ++i)
        {
            if (ed[0].rising (std::max (in (1)[i], p (POn)))) running = true;
            if (ed[1].rising (std::max (in (2)[i], p (POff)))) running = false;
            bool step = ed[2].rising (std::max (in (3)[i], p (PShift)));
            for (int k = 0; k < 9; ++k)
                if (ed[3 + k].rising (std::max (in (4 + k)[i], p (PSet + k)))) { pos = k; phase = 0.0; }

            if (running)
            {
                double hz = baseHz * std::exp2 (in (0)[i]);
                if (timing && pos < 8) hz /= 0.25 + p (PRow + 16 + pos);
                phase += clampv (hz, 0.01, 2000.0) / sampleRate;
                if (phase >= 1.0) { phase -= 1.0; step = true; }
            }
            if (step) advance();

            out (0)[i] = running && phase < 0.9 ? 1.0f : 0.0f;
            for (int r = 0; r < 3; ++r)
            {
                const float v = pos < 8 ? p (PRow + r * 8 + pos) * mult[r] : 0.0f;
                out (1 + r * 2)[i] = out (2 + r * 2)[i] = v;
            }
            for (int k = 0; k < 9; ++k) out (7 + k)[i] = k == pos ? 1.0f : 0.0f;
        }
    }
private:
    int mode (int k) const
    {
        if (k < 8) return (int) p (PMode + k);                 // 0 Skip, 1 Normal, 2 Stop
        return p (PMode + 8) > 0.5f ? 2 : 0;
    }
    void advance()
    {
        for (int t = 1; t <= 9; ++t)
        {
            const int k = (pos + t) % 9;
            if (mode (k) == 0) continue;
            pos = k;
            if (mode (k) == 2) running = false;
            return;
        }
    }
    EdgeDetector ed[12]; int pos = 0; double phase = 0.0; bool running = true;
};
} // namespace

void registerSystem55ExtraModules (std::vector<ModuleType>& list)
{
    auto add = [&list] (const char* id, const char* name, auto factory)
    {
        list.push_back ({ id, name, "System 55", [factory]() { return std::unique_ptr<Module> (factory()); } });
    };
    add ("s55_oscdriver", "921A Oscillator Driver",     [] { return new Driver921A(); });
    add ("s55_oscslave",  "921B Oscillator",            [] { return new Osc921B(); });
    add ("s55_filters",   "923 Filters / Noise",        [] { return new Filters923(); });
    add ("s55_seq",       "960 Sequential Controller",  [] { return new Seq960(); });
    add ("s55_interface", "961 Interface",              [] { return new Interface961(); });
    add ("s55_seqswitch", "962 Sequential Switch",      [] { return new Switch962(); });
    add ("s55_atten",     "995 Attenuators",            [] { return new Atten995(); });
    add ("s55_cp35",      "CP35 Attenuators / Multiple",[] { return new Cp35(); });
    add ("s55_oscctrl",   "CP3A-O Oscillator Controller", [] { return new OscController(); });
}
} // namespace mod
