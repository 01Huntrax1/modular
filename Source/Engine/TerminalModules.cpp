/*
    Zwei silberne Module nach Bildvorlagen: Doppelfilter-Station mit zwei Huellkurven und Effekten,
    und ein Acid-Stepsequencer. Nur die Anordnung der Bedienelemente folgt den Vorlagen; Grafik,
    Namen und DSP sind eigene Umsetzungen.
*/
#include "ModuleFactory.h"
#include "Dsp.h"
#include "DspBlocks.h"
#include "FacePanel.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <vector>

namespace mod
{
namespace
{
using namespace blocks;
using panels::Face;

struct SilverMod : public Module
{
    using Module::Module;
    const PanelLayout* customPanel() const override { return &panel; }
    PanelLayout panel;
};

inline ParamInfo norm (const juce::String& id, const juce::String& name, float def) { return ParamInfo::knob (id, name, 0.0f, 1.0f, def); }
inline ParamInfo button (const juce::String& id, const juce::String& name) { return ParamInfo::choice (id, name, { "Off", "On" }, 0); }

// ================================================================ Doppelfilter-Station (26 HP)
class GrandStation : public SilverMod
{
public:
    // je Seite: Stellung, Rise, Fall, Rise-Form, Fall-Form
    enum { Mix, Type, Volume, Tap, Fever, Mode1, Mode2, Routing, Trim1, Trim2, Cut1, Cut2, Res1, Res2,
           Cyc1, Rise1, Fall1, RShape1, FShape1, Cyc2, Rise2, Fall2, RShape2, FShape2 };
    enum { IMix, IFever, IAud1, IAud2, ICv1, ICv2, IRes1, IRes2,
           ITrig1, IVoct1, IRise1, IFall1, ITrig2, IVoct2, IRise2, IFall2 };
    enum { OMono, OStereo, OBi1, OUni1, OEnd1, OBi2, OUni2, OEnd2 };

    GrandStation() : SilverMod ("x_grand")
    {
        addInput ("mixcv", "Dry/Wet CV"); addInput ("fevercv", "Fever CV");
        addInput ("audio1", "Audio 1"); addInput ("audio2", "Audio 2");
        addInput ("vcf1cv", "VCF 1 CV"); addInput ("vcf2cv", "VCF 2 CV");
        addInput ("vca1", "Reso/VCA 1 CV"); addInput ("vca2", "Reso/VCA 2 CV");
        for (int s = 1; s <= 2; ++s)
        {
            const juce::String n (s);
            addInput ("trig" + n, "Trig/Gate " + n); addInput ("voct" + n, "1V/Oct " + n);
            addInput ("risecv" + n, "Rise CV " + n); addInput ("fallcv" + n, "Fall CV " + n);
        }
        addOutput ("mono", "Mono Out"); addOutput ("stereo", "Stereo (rechts)");
        for (int s = 1; s <= 2; ++s)
        {
            const juce::String n (s);
            addOutput ("bi" + n, "Env " + n + " +/-5"); addOutput ("uni" + n, "Env " + n + " 0..5"); addOutput ("end" + n, "End " + n);
        }

        addParam (norm ("mix", "Pressure (Dry/Wet)", 0.25f));
        addParam (ParamInfo::choice ("type", "Effect", { "Delay", "Ping Pong", "Chorus", "Flanger", "Reverb", "Drive", "Crush", "Tremolo" }, 0));
        addParam (norm ("volume", "Volume", 0.8f));
        addParam (button ("tap", "Tap"));
        addParam (norm ("fever", "Fever", 0.4f));
        addParam (ParamInfo::choice ("mode1", "Mode 1", { "Lowpass", "Bandpass", "Highpass", "Notch" }, 0));
        addParam (ParamInfo::choice ("mode2", "Mode 2", { "Lowpass", "Bandpass", "Highpass", "Notch" }, 0));
        addParam (ParamInfo::choice ("routing", "Routing", { "Parallel", "Serial" }, 0));
        addParam (norm ("trim1", "Trim 1", 0.6f)); addParam (norm ("trim2", "Trim 2", 0.6f));
        for (int s = 1; s <= 2; ++s)
            addParam (ParamInfo::knob ("cut" + juce::String (s), "Cutoff " + juce::String (s), 20.0f, 16000.0f, s == 1 ? 1200.0f : 2400.0f, "Hz", 900.0f));
        for (int s = 1; s <= 2; ++s) addParam (norm ("res" + juce::String (s), "Resonance " + juce::String (s), 0.3f));
        for (int s = 1; s <= 2; ++s)
        {
            const juce::String n (s);
            addParam (ParamInfo::choice ("cycle" + n, "Envelope " + n, { "Cycle", "ASR", "AD" }, 2));
            addParam (ParamInfo::knob ("rise" + n, "Rise " + n, 0.0005f, 10.0f, 0.01f, "s", 0.25f));
            addParam (ParamInfo::knob ("fall" + n, "Fall " + n, 0.0005f, 10.0f, 0.4f, "s", 0.4f));
            addParam (ParamInfo::knob ("rshape" + n, "Rise Curve " + n, -1.0f, 1.0f, 0.0f));
            addParam (ParamInfo::knob ("fshape" + n, "Fall Curve " + n, -1.0f, 1.0f, 0.0f));
        }

        Face g (panel, 26, 2, 1111.0f, 1080.0f);
        g.text (556, 24, "GRAND STATION", 17);
        auto knob = [&g] (const juce::String& id, float x, float y, float d)
        {
            for (int k = 0; k < 6; ++k)   // Strahlen um den Knopf
            {
                const float ang = -2.3f + 0.92f * (float) k;
                g.line ({ x + std::sin (ang) * d * 0.52f, y - std::cos (ang) * d * 0.52f, x + std::sin (ang) * d * 0.68f, y - std::cos (ang) * d * 0.68f });
            }
            g.cap (id, x, y, d);
        };

        g.text (90, 87, "dry/wet cv", 7); g.in ("mixcv", 93, 130); g.line ({ 118, 135, 165, 135 });
        g.text (212, 58, "PRESSURE", 9); knob ("mix", 205, 124, 100);
        g.text (325, 77, "TYPE", 9); g.cycle ("type", 324, 135, 82);
        g.text (322, 196, "FX", 6);
        g.text (441, 83, "mono out", 7); g.out ("mono", 445, 132);
        g.text (556, 58, "VOLUME", 9); knob ("volume", 560, 126, 102);
        g.text (672, 83, "stereo out", 7); g.out ("stereo", 676, 132);
        g.text (790, 76, "TAP", 9); g.button ("tap", 788, 135, 82, true);
        g.text (906, 58, "FEVER", 9); knob ("fever", 914, 124, 100);
        g.text (1022, 86, "fever cv", 7); g.in ("fevercv", 1020, 132); g.line ({ 955, 135, 995, 135 });

        g.text (464, 201, "MODE 1", 9); g.cycle ("mode1", 463, 259, 82);
        g.text (650, 201, "MODE 2", 9); g.cycle ("mode2", 647, 259, 82);
        const char* modes[4] = { "LP", "BP", "HP", "N" };
        for (int i = 0; i < 4; ++i)
        {
            const float dx = 26.0f * (float) i - 39.0f;
            g.led (463 + dx, 312, "mode1", i, 0xffffa020); g.led (647 + dx, 312, "mode2", i, 0xffffa020);
            g.text (463 + dx, 330, modes[i], 5); g.text (647 + dx, 330, modes[i], 5);
        }
        g.line ({ 556, 225, 584, 275, 528, 275, 556, 225 }); g.button ("routing", 556, 260, 28, false, 0xffd8d8dc);
        g.text (556, 312, "routing", 6);

        for (int s = 0; s < 2; ++s)
        {
            const juce::String n (s + 1);
            const float dx = s == 0 ? 0.0f : 742.0f;
            g.disc (93 + dx, 257, 76, Face::black); g.out ("bi" + n, 93 + dx, 257);
            g.disc (277 + dx, 257, 76, Face::black); g.out ("uni" + n, 277 + dx, 257);
            g.text (185 + dx, 248, "envelope", 7); g.text (185 + dx, 269, "outputs", 7);
            g.text (140 + dx, 321, "-5..+5v", 6); g.text (232 + dx, 321, "0..+5v", 6);
            g.led (92 + dx, 321, "@env" + n, -1, 0xffff5040); g.led (277 + dx, 321, "@env" + n, 1, 0xff48d048);
            g.in ("trig" + n, 94 + dx, 384); g.text (94 + dx, 442, "trig/gate", 7); g.text (88 + dx, 462, "/reset", 7);
            g.text (205 + dx, 384, "cycle", 7); g.text (345 + dx, 384, "ASR", 7); g.text (277 + dx, 452, "AD", 7);
            g.lever ("cycle" + n, 278 + dx, 350, 420, false);
            g.text (40 + dx, 509, "1v/", 7); g.text (38 + dx, 531, "oct", 7); g.in ("voct" + n, 94 + dx, 520);
            g.disc (279 + dx, 522, 76, Face::black); g.out ("end" + n, 279 + dx, 522);
            g.text (198 + dx, 509, "end of", 7); g.text (198 + dx, 531, "stage", 7);
            knob ("rise" + n, 88 + dx, 650, 100); knob ("fall" + n, 279 + dx, 650, 100);
            g.text (92 + dx, 742, "RISE", 10); g.text (281 + dx, 742, "FALL", 10);
            knob ("rshape" + n, 88 + dx, 840, 100); knob ("fshape" + n, 279 + dx, 840, 100);
            g.text (48 + dx, 920, "- log", 6); g.text (139 + dx, 920, "+ exp", 6);
            g.text (236 + dx, 920, "- exp", 6); g.text (325 + dx, 920, "+ log", 6);
            g.line ({ 93 + dx, 892, 93 + dx, 940 }); g.line ({ 280 + dx, 892, 280 + dx, 940 });
            g.in ("risecv" + n, 91 + dx, 966); g.in ("fallcv" + n, 279 + dx, 966);
            g.text (153 + dx, 958, "rise", 7); g.text (153 + dx, 977, "cv", 7);
            g.text (217 + dx, 958, "fall", 7); g.text (217 + dx, 977, "cv", 7);
        }

        g.in ("audio1", 460, 384); g.text (462, 442, "audio 1 in", 8);
        g.in ("audio2", 644, 384); g.text (648, 442, "audio 2 in", 8);
        knob ("trim1", 743, 330, 48); g.text (743, 366, "trim 1", 6);
        knob ("trim2", 743, 401, 48); g.text (743, 440, "trim 2", 6);
        g.text (408, 510, "vcf 1", 7); g.text (408, 531, "cv", 7); g.in ("vcf1cv", 461, 521);
        g.text (582, 510, "vcf 2", 7); g.text (582, 531, "cv", 7); g.in ("vcf2cv", 648, 521);
        g.text (478, 580, "CUTOFF", 9); knob ("cut1", 465, 650, 100);
        g.text (664, 580, "CUTOFF", 9); knob ("cut2", 655, 650, 100);
        const char* roman[8] = { "I", "II", "III", "IV", "V", "VI", "VII", "VIII" };
        for (int i = 0; i < 8; ++i)
        {
            const float x = i < 4 ? 411.0f + 35.5f * (float) i : 596.0f + 35.5f * (float) (i - 4);
            g.disc (x, 740, 28, 0xff6d5a18); g.led (x, 740, "type", i, 0xffffd02a);
            g.text (x, 770, roman[i], 6);
        }
        knob ("res1", 465, 840, 100); knob ("res2", 653, 840, 100);
        g.text (475, 913, "RESONANCE", 8); g.text (663, 913, "RESONANCE", 8);
        g.text (390, 958, "reso 1", 6); g.text (388, 977, "/vca cv", 6); g.in ("vca1", 461, 966);
        g.text (726, 958, "reso 2", 6); g.text (728, 977, "/vca cv", 6); g.in ("vca2", 648, 966);
        g.text (556, 1056, "DUAL FILTER TERMINAL", 9);
    }

    void prepare (double sr) override
    {
        Module::prepare (sr);
        for (auto& d : delay) d.assign ((size_t) (sr * 2.0) + 4, 0.0f);
        reset();
    }
    void reset() override
    {
        for (auto& d : delay) std::fill (d.begin(), d.end(), 0.0f);
        for (auto& f : svf) f.reset();
        for (auto& e : env) e = {};
        write = 0; lfo = 0.0; sinceTap = 0; tapped = 0.0f; edTap = {}; hold[0] = hold[1] = 0.0f; holdPhase = 0.0f;
        time = 0.0f; damp[0] = damp[1] = 0.0f;
    }
    int panelState (const juce::String& key) const override { return lamp[key == "@env2" ? 1 : 0].load(); }

    void process (int n) override
    {
        const float sr = (float) sampleRate;
        const int type = (int) p (Type);
        for (int i = 0; i < n; ++i)
        {
            // Huellkurven
            for (int s = 0; s < 2; ++s)
            {
                auto& e = env[s];
                const int par = s == 0 ? Cyc1 : Cyc2, ib = ITrig1 + s * 4, ob = OBi1 + s * 3;
                const int mode = (int) p (par);
                const float speed = std::exp2 (in (ib + 1)[i]);
                const float rise = clampv (p (par + 1) * std::exp2 (in (ib + 2)[i] * 3.0f) / speed, 0.0002f, 30.0f);
                const float fall = clampv (p (par + 2) * std::exp2 (in (ib + 3)[i] * 3.0f) / speed, 0.0002f, 30.0f);
                const float gate = in (ib)[i];
                if (e.edge.rising (gate)) e.stage = 1;
                if (mode == 0 && e.stage == 0) e.stage = 1;
                float end = 0.0f;
                if (e.stage == 1)
                {
                    e.pos += 1.0f / (rise * sr);
                    if (e.pos >= 1.0f) { e.pos = 1.0f; e.stage = mode == 1 ? 2 : 3; }
                }
                else if (e.stage == 2) { if (gate < 0.5f) e.stage = 3; }
                else if (e.stage == 3)
                {
                    e.pos -= 1.0f / (fall * sr);
                    if (e.pos <= 0.0f) { e.pos = 0.0f; e.stage = 0; e.pulse = (int) (0.002f * sr); }
                }
                if (e.pulse > 0) { --e.pulse; end = 1.0f; }
                // Form: exponentiell bis logarithmisch
                const float shape = p (par + (e.stage == 3 ? 4 : 3));
                const float power = std::exp2 (e.stage == 3 ? -shape * 2.0f : shape * 2.0f);
                e.value = std::pow (e.pos, power);
                out (ob)[i] = e.value * 2.0f - 1.0f;
                out (ob + 1)[i] = e.value;
                out (ob + 2)[i] = end;
            }

            // Filter
            float ch[2];
            const bool serial = p (Routing) > 0.5f;
            for (int c = 0; c < 2; ++c)
            {
                float x = isConnected (IAud1 + c) ? in (IAud1 + c)[i] : 0.0f;
                if (c == 1 && ! isConnected (IAud2) && ! serial) x = in (IAud1)[i];
                x *= p (Trim1 + c) * 1.6f;
                if (serial && c == 1) x += ch[0];
                const float cut = p (Cut1 + c) * std::exp2 (in (ICv1 + c)[i] * 4.0f);
                const float r = p (Res1 + c);
                float lp, bp, hp;
                svf[c].process (std::tanh (x), cut, 0.6f + r * r * 18.0f, sr, lp, bp, hp);
                const int m = (int) p (Mode1 + c);
                float y = m == 0 ? lp : m == 1 ? bp : m == 2 ? hp : lp + hp;
                y = std::tanh (y * 0.8f);
                if (isConnected (IRes1 + c)) y *= clampv (in (IRes1 + c)[i], 0.0f, 1.0f);
                ch[c] = y;
            }
            float l = serial ? ch[1] : 0.7f * (ch[0] + ch[1]);
            float r = serial ? ch[1] : 0.7f * (ch[0] * 0.4f + ch[1] * 1.6f) * (isConnected (IAud2) ? 1.0f : 0.5f);

            // Effekt
            ++sinceTap;
            if (edTap.rising (p (Tap)))
            {
                const float secs = (float) sinceTap / sr;
                if (secs > 0.05f && secs < 1.9f) tapped = secs;
                sinceTap = 0;
            }
            const float fever = clampv (p (Fever) + in (IFever)[i], 0.0f, 1.0f);
            const float wet = clampv (p (Mix) + in (IMix)[i], 0.0f, 1.0f);
            float wl = l, wr = r;
            lfo += (type == 7 ? 0.5 + 15.0 * fever : 0.15 + 2.0 * fever) / sampleRate;
            lfo -= std::floor (lfo);
            const float wob = std::sin (kTwoPi * (float) lfo);
            const int size = (int) delay[0].size();
            if (size > 8)
            {
                auto read = [this, size] (int c, float samples)
                {
                    float at = (float) write - samples;
                    while (at < 0.0f) at += (float) size;
                    const int i0 = (int) at % size, i1 = (i0 + 1) % size;
                    return delay[c][(size_t) i0] + (delay[c][(size_t) i1] - delay[c][(size_t) i0]) * (at - std::floor (at));
                };
                float fbl = l, fbr = r;
                if (type <= 1)
                {
                    const float target = (tapped > 0.0f ? tapped : 0.05f + fever * 0.9f) * sr;
                    time = time <= 0.0f ? target : time + (target - time) * 0.0005f;
                    wl = read (0, time); wr = read (1, time);
                    const float fb = tapped > 0.0f ? 0.25f + 0.5f * fever : 0.45f;
                    fbl = std::tanh ((type == 1 ? 0.5f * (l + r) + wr * fb : l + wl * fb));
                    fbr = std::tanh ((type == 1 ? wl * fb : r + wr * fb));
                }
                else if (type == 2 || type == 3)
                {
                    const float base = type == 2 ? 0.014f : 0.002f, depth = type == 2 ? 0.006f : 0.0017f;
                    wl = read (0, (base + depth * wob) * sr); wr = read (1, (base - depth * wob) * sr);
                    const float fb = type == 3 ? 0.75f * fever : 0.0f;
                    fbl = l + wl * fb; fbr = r + wr * fb;
                }
                else if (type == 4)
                {
                    const float fb = 0.55f + 0.4f * fever;
                    const float a = read (0, 0.0297f * sr), b = read (0, 0.0437f * sr), c = read (1, 0.0371f * sr), d = read (1, 0.0533f * sr);
                    wl = 0.6f * (a + b); wr = 0.6f * (c + d);
                    damp[0] += 0.4f * ((a - c) * 0.5f * fb - damp[0]);
                    damp[1] += 0.4f * ((b - d) * 0.5f * fb - damp[1]);
                    fbl = l * 0.5f + damp[0] + wr * 0.3f * fb; fbr = r * 0.5f + damp[1] - wl * 0.3f * fb;
                }
                delay[0][(size_t) write] = fbl; delay[1][(size_t) write] = fbr;
                if (++write >= size) write = 0;
            }
            if (type == 5) { const float d = 1.0f + 20.0f * fever; wl = std::tanh (l * d) * 0.8f; wr = std::tanh (r * d) * 0.8f; }
            else if (type == 6)
            {
                holdPhase += 1.0f;
                if (holdPhase >= 1.0f + fever * 30.0f) { holdPhase = 0.0f; hold[0] = std::round (l * 12.0f) / 12.0f; hold[1] = std::round (r * 12.0f) / 12.0f; }
                wl = hold[0]; wr = hold[1];
            }
            else if (type == 7) { const float a = 0.5f + 0.5f * wob; wl = l * a; wr = r * (1.0f - a); }

            const float vol = p (Volume) * p (Volume) * 1.4f;
            const float yl = (l + (wl - l) * wet) * vol, yr = (r + (wr - r) * wet) * vol;
            out (OMono)[i] = std::tanh (0.5f * (yl + yr));
            out (OStereo)[i] = std::tanh (yr);
        }
        for (int s = 0; s < 2; ++s) lamp[s].store (env[s].value > 0.55f ? 1 : (env[s].stage != 0 ? -1 : 0));
    }

private:
    struct Env { float pos = 0.0f, value = 0.0f; int stage = 0, pulse = 0; EdgeDetector edge; };
    Env env[2];
    Svf svf[2];
    std::vector<float> delay[2];
    int write = 0, sinceTap = 0;
    double lfo = 0.0;
    float time = 0.0f, tapped = 0.0f, holdPhase = 0.0f;
    float hold[2] = { 0, 0 }, damp[2] = { 0, 0 };
    EdgeDetector edTap;
    std::array<std::atomic<int>, 2> lamp {};
};

// ================================================================ Acid-Stepsequencer (32 HP)
class StepAcid : public SilverMod
{
    static constexpr int kSteps = 16, kPatterns = 8;
    struct Step { int note = 0, octave = 0; bool gate = true, accent = false, slide = false; };
    struct Pattern { std::array<Step, kSteps> steps {}; int length = 16; };

public:
    enum { Tempo, Swing, PatternNo, Song, Encoder,
           Ext, BTempo, BSwing, BPattern, BSong, Clear, Paste, Copy, NudgeL, NudgeR, NudgeU, NudgeD, LenDown, LenUp,
           OctDown, OctUp, Gate, Accent, Slide, SlideTime, Detach, MuteNote, MuteBar, Run, StepL, StepR, Key0 };
    enum { IRun, IClock };
    enum { OCv, OGate, OAccent, ORun, OClock };

    StepAcid() : SilverMod ("x_stepacid")
    {
        addInput ("run", "Run/Stop In"); addInput ("clock", "Clock In");
        addOutput ("cv", "CV"); addOutput ("gate", "Gate"); addOutput ("accent", "Accent");
        addOutput ("runout", "Run/Stop Out"); addOutput ("clockout", "Clock Out");

        addParam (ParamInfo::knob ("tempo", "Tempo", 40.0f, 300.0f, 130.0f, "BPM", 0.0f, 1.0f));
        addParam (ParamInfo::knob ("swing", "Swing", 50.0f, 75.0f, 50.0f, "%", 0.0f, 1.0f));
        addParam (ParamInfo::knob ("pattern", "Pattern", 1.0f, 8.0f, 1.0f, "", 0.0f, 1.0f));
        addParam (ParamInfo::knob ("song", "Song (bis Pattern)", 0.0f, 8.0f, 0.0f, "", 0.0f, 1.0f));
        addParam (ParamInfo::knob ("encoder", "Encoder (gewaehlter Wert)", -100.0f, 100.0f, 0.0f, "", 0.0f, 1.0f));
        const char* ids[] = { "ext", "mtempo", "mswing", "mpattern", "msong", "clear", "paste", "copy", "nudgel", "nudger", "nudgeu", "nudged",
                              "lendown", "lenup", "octdown", "octup", "gatebtn", "accbtn", "slidebtn" };
        const char* names[] = { "Ext Clock", "Tempo", "Swing", "Pattern", "Song", "Clear", "Paste", "Copy", "Nudge Left", "Nudge Right",
                                "Transpose Up", "Transpose Down", "Length -", "Length +", "Octave -", "Octave +", "Gate", "Accent", "Slide" };
        for (int i = 0; i < 19; ++i) addParam (button (ids[i], names[i]));
        addParam (norm ("slidetime", "Slide Time", 0.3f));
        addParam (button ("detach", "Detach"));
        addParam (button ("mutenote", "Mute Note"));
        addParam (button ("mutebar", "Mute Bar"));
        addParam (button ("runbtn", "Run / Stop"));
        addParam (button ("stepl", "Step Back"));
        addParam (button ("stepr", "Step Forward"));
        const char* keys[13] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B", "C'" };
        for (int i = 0; i < 13; ++i) addParam (button ("key" + juce::String (i), juce::String ("Key ") + keys[i]));

        // Eine Acid-Linie im ersten Pattern, damit sofort etwas laeuft
        const int notes[16] = { 0, 0, 12, 0, 3, 0, 10, 0, 0, 12, 0, 7, 0, 3, 5, 10 };
        for (int i = 0; i < kSteps; ++i)
        {
            auto& s = patterns[0].steps[(size_t) i];
            s.note = notes[i] % 12; s.octave = notes[i] / 12 - 1;
            s.gate = i != 5 && i != 10; s.accent = i % 6 == 2; s.slide = i == 3 || i == 8 || i == 14;
        }

        Face g (panel, 32, 2, 1000.0f, 788.0f);
        panel.plateTop = panel.plateBottom = Face::black;
        g.label (247, 79, "STEP ACID", 17, Face::black); g.text (246, 106, "16-Step Sequencer", 6);
        const uint32_t white = 0xfff4f4f4, red = 0xffff2a20;
        auto lamp = [&g, red] (float x, float y, const juce::String& key) { g.disc (x, y, 20, 0xff6e1d18); g.led (x, y, key, 1, red); };
        auto push = [&g] (const juce::String& id, float x, float y) { g.button (id, x, y, 30, true); };
        auto tag = [&g, white] (float x0, float x1, float y, const juce::String& t)
        {
            g.box (x0, y - 11, x1, y + 11);
            g.label ((x0 + x1) * 0.5f, y, t, 7, white);
        };

        g.a.display (g.u (129), g.u (144), g.u (365), g.u (265));
        lamp (98, 178, "@ext"); g.button ("ext", 97, 222, 30, false); g.text (98, 246, "EXT", 5); g.text (99, 260, "CLOCK", 5);
        const char* mode[4] = { "TEMPO", "SWING", "PATTERN", "SONG" };
        const char* mid[4] = { "mtempo", "mswing", "mpattern", "msong" };
        for (int i = 0; i < 4; ++i)
        {
            const float y = 126.0f + 46.0f * (float) i;
            tag (412, 492, y, mode[i]); g.line ({ 412, y - 9, 401, y, 412, y + 9 });
            lamp (518, y, "@m" + juce::String (i)); push (mid[i], 562, y);
        }
        g.disc (668, 192, 96, Face::black); g.cap ("encoder", 668, 192, 76, 0xff5c5d62);
        g.text (772, 99, "CLEAR", 5); push ("clear", 772, 127);
        lamp (772, 167, "@clip"); push ("paste", 772, 207); g.text (772, 231, "PASTE", 5);
        lamp (730, 266, "@clip"); push ("copy", 772, 266); g.text (772, 290, "COPY", 5);
        g.text (888, 94, "^", 10); push ("nudgeu", 888, 126);
        g.text (815, 166, "<", 10); push ("nudgel", 845, 167); g.text (888, 166, "NUDGE", 5); push ("nudger", 932, 167); g.text (962, 166, ">", 10);
        push ("nudged", 888, 207); g.text (888, 237, "v", 10);
        g.text (818, 264, "-", 9); push ("lendown", 846, 264); g.text (888, 264, "LENGTH", 5); push ("lenup", 933, 264); g.text (962, 264, "+", 9);

        // Tastatur: 8 weisse, 5 schwarze Tasten
        g.line ({ 72, 316, 518, 316, 518, 506, 72, 506, 72, 316 });
        for (int i = 1; i < 8; ++i) g.line ({ 72.0f + 55.75f * (float) i, 316, 72.0f + 55.75f * (float) i, 506 });
        const int white8[8] = { 0, 2, 4, 5, 7, 9, 11, 12 };
        for (int i = 0; i < 8; ++i)
        {
            const float x = 98.0f + 55.8f * (float) i;
            lamp (x, 437, "@k" + juce::String (white8[i]));
            g.button ("key" + juce::String (white8[i]), x, 481, 34, true, 0xfff2f2f2);
        }
        const float bx[5] = { 127, 182, 293, 349, 404 };
        const int black5[5] = { 1, 3, 6, 8, 10 };
        for (int i = 0; i < 5; ++i)
        {
            g.box (bx[i] - 22, 316, bx[i] + 22, 410);
            lamp (bx[i], 340, "@k" + juce::String (black5[i]));
            g.button ("key" + juce::String (black5[i]), bx[i], 382, 32, true, 0xff8a8b92);
        }

        tag (572, 760, 323, "OCTAVE");
        g.text (562, 323, "<", 10); g.text (771, 323, ">", 10);
        push ("octdown", 562, 367); push ("octup", 773, 367);
        const char* octs[5] = { "-2", "-1", "0", "+1", "+2" };
        for (int i = 0; i < 5; ++i) { const float x = 606.0f + 31.0f * (float) i; g.text (x, 346, octs[i], 5); lamp (x, 370, "@o" + juce::String (i)); }
        tag (555, 781, 408, "ATTRIBUTES");
        lamp (578, 438, "@gate"); lamp (634, 438, "@acc"); lamp (690, 438, "@sl");
        push ("gatebtn", 578, 481); push ("accbtn", 634, 481); push ("slidebtn", 690, 481);
        g.cap ("slidetime", 751, 482, 46, 0xff303136);
        g.text (578, 516, "GATE", 5); g.text (635, 516, "ACCENT", 5); g.text (722, 516, "- SLIDE -", 5);
        tag (846, 929, 323, "LIVE");
        g.line ({ 846, 334, 846, 502, 929, 502, 929, 334 });
        g.text (888, 343, "DETACH", 5); g.text (888, 398, "MUTE NOTE", 5); g.text (888, 453, "MUTE BAR", 5);
        lamp (863, 370, "@detach"); g.button ("detach", 905, 370, 30, false);
        lamp (863, 425, "@mn"); g.button ("mutenote", 905, 425, 30, false);
        lamp (863, 481, "@mb"); g.button ("mutebar", 905, 481, 30, false);

        for (int i = 0; i < kSteps; ++i)
        {
            const float x = 99.0f + 37.2f * (float) i;
            lamp (x, 571, "@s" + juce::String (i));
        }
        for (int q = 0; q < 4; ++q) { const float x = 81.0f + 149.0f * (float) q; g.line ({ x, 588, x, 547, x + 140, 547 }); }
        g.text (692, 570, "<", 10); push ("stepl", 721, 571); push ("stepr", 786, 571); g.text (816, 570, ">", 10);
        tag (846, 929, 531, "RUN / STOP");
        g.line ({ 846, 542, 846, 594, 929, 594, 929, 542 });
        lamp (863, 571, "@run"); push ("runbtn", 905, 571);

        tag (75, 182, 618, "SYNC INPUT");
        g.in ("run", 99, 674); g.in ("clock", 186, 674); g.text (99, 722, "RUN / STOP", 5); g.text (186, 722, "CLOCK", 5);
        tag (532, 756, 618, "NOTE OUTPUT");
        g.out ("cv", 560, 674); g.out ("gate", 645, 674); g.out ("accent", 732, 674);
        g.text (560, 722, "CV", 5); g.text (645, 722, "GATE", 5); g.text (732, 722, "ACCENT", 5);
        tag (792, 929, 618, "SYNC OUTPUT");
        g.out ("runout", 819, 674); g.out ("clockout", 904, 674); g.text (819, 722, "RUN / STOP", 5); g.text (904, 722, "CLOCK", 5);
    }

    void reset() override
    {
        running = false; step = 0; cursor = 0; playing = 0; samplesLeft = 0.0; sinceClock = 0; period = 0.0;
        cv = 0.0f; gateLeft = 0.0; sliding = false; clockPulse = 0; prev.fill (0.0f); edClock = {}; runInput = false;
        lastEncoder = kUnset; encoderRest = 0.0f; mode = 0; showLength = 0; accentOn = false;
        updateLamps();
    }

    juce::String displayText() const override
    {
        const int v = shown.load();
        return v < 0 ? "L" + juce::String (-v).paddedLeft (' ', 2) : juce::String (v).paddedLeft (' ', 3);
    }

    int panelState (const juce::String& key) const override
    {
        const auto bits = lamps.load();
        auto bit = [bits] (int i) { return (int) ((bits >> i) & 1u); };
        const int num = key.substring (2).getIntValue();
        if (key.startsWith ("@k")) return bit (num);                 // 0..12
        if (key.startsWith ("@s") && key != "@sl") return bit (13 + num);   // 13..28
        if (key.startsWith ("@o")) return bit (29 + num);            // 29..33
        if (key.startsWith ("@m") && key != "@mn" && key != "@mb") return bit (34 + num);   // 34..37
        const char* rest[] = { "@gate", "@acc", "@sl", "@detach", "@mn", "@mb", "@run", "@ext", "@clip" };
        for (int i = 0; i < 9; ++i)
            if (key == rest[i]) return bit (38 + i);
        return 0;
    }

    juce::String getExtraState() const override
    {
        juce::String s;
        for (const auto& pat : patterns)
        {
            s << pat.length << ":";
            for (const auto& st : pat.steps)
                s << (st.note + 12 * ((st.octave + 2) + 5 * ((st.gate ? 1 : 0) + 2 * ((st.accent ? 1 : 0) + 2 * (st.slide ? 1 : 0))))) << ",";
            s << ";";
        }
        return s;
    }
    void setExtraState (const juce::String& state) override
    {
        const auto parts = juce::StringArray::fromTokens (state, ";", "");
        for (int i = 0; i < kPatterns && i < parts.size(); ++i)
        {
            auto& pat = patterns[(size_t) i];
            const auto values = juce::StringArray::fromTokens (parts[i].fromFirstOccurrenceOf (":", false, false), ",", "");
            if (parts[i].isEmpty() || values.size() < kSteps) continue;
            pat.length = juce::jlimit (1, kSteps, parts[i].getIntValue());
            for (int k = 0; k < kSteps; ++k)
            {
                int v = juce::jlimit (0, 12 * 5 * 8 - 1, values[k].getIntValue());
                auto& st = pat.steps[(size_t) k];
                st.note = v % 12; v /= 12;
                st.octave = v % 5 - 2; v /= 5;
                st.gate = (v & 1) != 0; st.accent = (v & 2) != 0; st.slide = (v & 4) != 0;
            }
        }
        ++version;
    }
    int getStateVersion() const override { return version.load(); }

    void process (int n) override
    {
        handleButtons();

        const bool ext = isConnected (IClock) || p (Ext) > 0.5f;
        const float slideK = 1.0f - std::exp (-1.0f / ((0.005f + 0.25f * p (SlideTime)) / 3.0f * (float) sampleRate));
        for (int i = 0; i < n; ++i)
        {
            if (isConnected (IRun))
            {
                const bool high = in (IRun)[i] > 0.5f;
                if (high != runInput) { runInput = high; setRunning (high); }
            }
            ++sinceClock;
            bool tick = false;
            if (ext)
            {
                if (edClock.rising (in (IClock)[i])) { if (sinceClock > 1) period = (double) sinceClock; sinceClock = 0; tick = running; }
            }
            else if (running)
            {
                if (--samplesLeft <= 0.0)
                {
                    tick = true;
                    const double base = sampleRate * 15.0 / (double) p (Tempo);   // Sechzehntel
                    const double sw = (double) p (Swing) / 50.0;
                    samplesLeft += base * ((playing % 2 == 0) ? sw : 2.0 - sw);
                    period = base;
                }
            }
            if (tick) advance();

            cv = sliding ? cv + (target - cv) * slideK : target;
            if (gateLeft > 0.0) gateLeft -= 1.0;
            const bool muted = p (MuteBar) > 0.5f;
            out (OCv)[i] = cv;
            out (OGate)[i] = running && gateLeft > 0.0 && ! muted ? 1.0f : 0.0f;
            out (OAccent)[i] = running && accentOn && gateLeft > 0.0 && ! muted ? 1.0f : 0.0f;
            out (ORun)[i] = running ? 1.0f : 0.0f;
            out (OClock)[i] = clockPulse > 0 ? 1.0f : 0.0f;
            if (clockPulse > 0) --clockPulse;
        }
        updateLamps();
    }

private:
    int patternIndex() const
    {
        const int first = juce::jlimit (0, kPatterns - 1, (int) std::lround (getParam (PatternNo)) - 1);
        const int last = juce::jlimit (0, kPatterns, (int) std::lround (getParam (Song)));
        if (running && last > first + 1) return first + chain % (last - first);
        return first;
    }
    Pattern& current() { return patterns[(size_t) patternIndex()]; }

    void setRunning (bool on)
    {
        if (on == running) return;
        running = on;
        if (on) { step = 0; playing = 0; chain = 0; samplesLeft = 0.0; sliding = false; fresh = true; }
        else gateLeft = 0.0;
    }

    void advance()
    {
        const Step last = current().steps[(size_t) playing];
        if (fresh) fresh = false;
        else if (++step >= current().length) { step = 0; ++chain; }
        step %= current().length;
        playing = step;
        const Step& s = current().steps[(size_t) playing];
        sliding = last.slide && last.gate && gateLeft > 0.0;
        const bool audible = s.gate && p (MuteNote) < 0.5f;
        if (audible) { target = (float) (s.note + 12 * s.octave) / 12.0f; accentOn = s.accent; }
        // Gate etwa halbe Schrittlaenge; bei Slide bis in den naechsten Schritt
        const double len = period > 0.0 ? period : sampleRate * 15.0 / (double) p (Tempo);
        gateLeft = audible ? len * (s.slide ? 1.6 : 0.55) : 0.0;
        clockPulse = (int) (0.005 * sampleRate);
        if (p (Detach) < 0.5f) cursor = playing;
    }

    void handleButtons()
    {
        auto pressed = [this] (int param)
        {
            const float now = getParam (param);
            const bool edge = now > 0.5f && prev[(size_t) param] <= 0.5f;
            prev[(size_t) param] = now;
            return edge;
        };

        if (pressed (Run)) setRunning (! running);
        const int modes[4] = { BTempo, BSwing, BPattern, BSong };
        for (int i = 0; i < 4; ++i)
            if (pressed (modes[i])) { mode = i; showLength = 0; }

        const float enc = getParam (Encoder);
        if (lastEncoder >= kUnset) lastEncoder = enc;   // erster Block nach dem Laden
        if (enc != lastEncoder)
        {
            const int targets[4] = { Tempo, Swing, PatternNo, Song };
            encoderRest += (enc - lastEncoder) * (mode < 2 ? 1.0f : 0.125f);
            lastEncoder = enc;
            const float whole = std::trunc (encoderRest);
            if (whole != 0.0f)
            {
                encoderRest -= whole;
                setParamNow (targets[mode], getParam (targets[mode]) + whole);
            }
            showLength = 0;
        }

        auto& pat = current();
        auto& s = pat.steps[(size_t) cursor];
        bool changed = false;
        if (pressed (StepL)) cursor = (cursor + pat.length - 1) % pat.length;
        if (pressed (StepR)) cursor = (cursor + 1) % pat.length;
        for (int k = 0; k < 13; ++k)
            if (pressed (Key0 + k))
            {
                s.note = k % 12;
                s.octave = juce::jlimit (-2, 2, s.octave);
                if (k == 12) s.octave = juce::jmin (2, s.octave + 1);
                s.gate = true;
                changed = true;
                if (! running) { target = (float) (s.note + 12 * s.octave) / 12.0f; cursor = (cursor + 1) % pat.length; }
            }
        if (pressed (OctDown)) { s.octave = juce::jmax (-2, s.octave - 1); changed = true; }
        if (pressed (OctUp))   { s.octave = juce::jmin (2, s.octave + 1); changed = true; }
        if (pressed (Gate))    { s.gate = ! s.gate; changed = true; }
        if (pressed (Accent))  { s.accent = ! s.accent; changed = true; }
        if (pressed (Slide))   { s.slide = ! s.slide; changed = true; }
        if (pressed (Clear))   { for (auto& st : pat.steps) st = Step { 0, 0, false, false, false }; changed = true; }
        if (pressed (Copy))    { clip = pat; hasClip = true; }
        if (pressed (Paste) && hasClip) { pat = clip; changed = true; }
        const bool left = pressed (NudgeL), right = pressed (NudgeR);
        if (left || right)
        {
            auto first = pat.steps.begin();
            std::rotate (first, first + (left ? 1 : pat.length - 1), first + pat.length);
            changed = true;
        }
        const bool up = pressed (NudgeU), down = pressed (NudgeD);
        if (up || down)
        {
            for (auto& st : pat.steps)
            {
                const int v = juce::jlimit (-24, 35, st.note + 12 * st.octave + (up ? 1 : -1));
                st.octave = floorDiv (v, 12);
                st.note = floorMod (v, 12);
            }
            changed = true;
        }
        const bool shorter = pressed (LenDown), longer = pressed (LenUp);
        if (shorter || longer)
        {
            pat.length = juce::jlimit (1, kSteps, pat.length + (longer ? 1 : -1));
            showLength = 1;
            changed = true;
        }
        cursor = juce::jlimit (0, pat.length - 1, cursor);
        if (changed) ++version;
    }

    void updateLamps()
    {
        const auto& pat = current();
        const Step& s = pat.steps[(size_t) juce::jlimit (0, kSteps - 1, cursor)];
        uint64_t bits = 0;
        auto set = [&bits] (int i, bool on) { if (on) bits |= (uint64_t) 1 << i; };
        set (s.note, s.gate);
        set (13 + cursor, true);
        if (running) set (13 + playing, true);
        set (29 + s.octave + 2, true);
        set (34 + mode, true);
        const bool flags[] = { s.gate, s.accent, s.slide, getParam (Detach) > 0.5f, getParam (MuteNote) > 0.5f,
                               getParam (MuteBar) > 0.5f, running, getParam (Ext) > 0.5f || isConnected (IClock), hasClip };
        for (int i = 0; i < 9; ++i) set (38 + i, flags[i]);
        lamps.store (bits);

        const int values[4] = { (int) std::lround (getParam (Tempo)), (int) std::lround (getParam (Swing)),
                                patternIndex() + 1, (int) std::lround (getParam (Song)) };
        shown.store (showLength != 0 ? -pat.length : values[mode]);
    }

    std::array<Pattern, kPatterns> patterns {};
    Pattern clip;
    bool hasClip = false, running = false, runInput = false, sliding = false, accentOn = false, fresh = false;
    int step = 0, cursor = 0, playing = 0, chain = 0, mode = 0, showLength = 0, clockPulse = 0;
    long sinceClock = 0;
    double samplesLeft = 0.0, period = 0.0, gateLeft = 0.0;
    static constexpr float kUnset = 1.0e9f;
    float cv = 0.0f, target = 0.0f, lastEncoder = kUnset, encoderRest = 0.0f;
    std::array<float, Key0 + 13> prev {};
    EdgeDetector edClock;
    std::atomic<uint64_t> lamps { 0 };
    std::atomic<int> shown { 130 }, version { 0 };
};
} // namespace

void registerTerminalModules (std::vector<ModuleType>& list)
{
    auto add = [&list] (const char* id, const char* name, const char* cat, auto factory)
    {
        list.push_back ({ id, name, cat, [factory]() { return std::unique_ptr<Module> (factory()); } });
    };
    add ("x_grand", "Grand Station", "Filters", [] { return new GrandStation(); });
    add ("x_stepacid", "Step Acid Sequencer", "Sequencing", [] { return new StepAcid(); });
}
} // namespace mod
