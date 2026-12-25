/*
    Sieben Module nach Bildvorlagen in Creme und Schwarz: Doppel-VCO, Doppel-Huellkurve mit MIDI,
    Multimode-Filter, LFO/Zufall/Clock, Doppel-Delay, Oberton-Stimme und wellenformender LFO.
    Nur Farbwelt und Anordnung folgen den Vorlagen; Grafik, Namen und DSP sind eigene Umsetzungen.
*/
#include "ModuleFactory.h"
#include "Dsp.h"
#include "DspBlocks.h"
#include "FacePanel.h"
#include "MidiUtil.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace mod
{
namespace
{
using namespace blocks;
using panels::Face;

struct FaceMod : public Module
{
    using Module::Module;
    const PanelLayout* customPanel() const override { return &panel; }
    PanelLayout panel;
};

inline ParamInfo norm (const juce::String& id, const juce::String& name, float def) { return ParamInfo::knob (id, name, 0.0f, 1.0f, def); }
inline ParamInfo bi (const juce::String& id, const juce::String& name, float def) { return ParamInfo::knob (id, name, -1.0f, 1.0f, def); }

// ================================================================ Doppel-VCO (22 HP)
class OmikroVco : public FaceMod
{
public:
    enum { Sub, Hold, FreqA, FreqB, FineA, FineB, ASync, SyncA, InLevel };
    enum { IIn, IPwA, ICv1A, ICv2A, IPwB, ICv1B, ICv2B };
    enum { OOut, OGate, OSync, OSineA, OTriA, OSawA, OSqA, OSineB, OTriB, OSawB, OSqB };

    OmikroVco() : FaceMod ("x_omikro")
    {
        addInput ("in", "Audio In");
        for (auto* s : { "a", "b" })
        {
            const juce::String x (s), X = x.toUpperCase();
            addInput ("pw" + x, "PW " + X); addInput ("cv1" + x, "CV1 " + X); addInput ("cv2" + x, "CV2 " + X);
        }
        addOutput ("out", "Clean / Sub Out"); addOutput ("gate", "Gate Out"); addOutput ("sync", "Sync Out");
        for (auto* s : { "a", "b" })
        {
            const juce::String x (s), X = x.toUpperCase();
            addOutput ("sine" + x, "Sine " + X); addOutput ("tri" + x, "Triangle " + X);
            addOutput ("saw" + x, "Saw " + X); addOutput ("sq" + x, "Square " + X);
        }
        addParam (norm ("sub", "Clean / Sub", 0.0f));
        addParam (norm ("hold", "Hold", 0.3f));
        addParam (ParamInfo::knob ("freqa", "A", -124.0f, 63.0f, 0.0f, "st", -24.0f));
        addParam (ParamInfo::knob ("freqb", "B", -124.0f, 63.0f, 0.0f, "st", -24.0f));
        addParam (ParamInfo::knob ("finea", "Fine A", -1.0f, 1.0f, 0.0f, "st"));
        addParam (ParamInfo::knob ("fineb", "Fine B", -1.0f, 1.0f, 0.08f, "st"));
        addParam (ParamInfo::choice ("async", "Audio Sync", { "Off", "Sync" }, 0));
        addParam (ParamInfo::choice ("synca", "Sync to A", { "Off", "Sync" }, 0));
        addParam (norm ("inlevel", "Input", 0.7f));

        Face g (panel, 22, 3, 862.0f, 1000.0f);
        g.creamTheme();
        g.text (437, 55, "OMIKRO", 24); g.text (437, 112, "- M O D U L E -", 8);
        g.arc (153, 193, 92, 0, 360, 11, Face::black);
        g.knob ("sub", 153, 193, 112); g.text (66, 90, "CLEAN", 6); g.text (242, 92, "SUB", 6);
        for (int o = 0; o < 2; ++o)
        {
            const float x = o == 0 ? 397.0f : 687.0f;
            g.arc (x, 265, 124, -135, 135, 10, Face::black); g.ticks (x, 265, 96, 116, 21);
            g.knob (o == 0 ? "freqa" : "freqb", x, 265, 184);
            g.text (x, 393, o == 0 ? "A" : "B", 17);
        }
        g.arc (145, 420, 101, -215, 35, 11, Face::black);
        g.knob ("hold", 145, 420, 124); g.text (150, 502, "HOLD", 7);
        g.knob ("finea", 309, 569, 128); g.arc (309, 569, 113, -55, 60, 11, Face::black); g.text (311, 645, "FINE", 7);
        g.knob ("fineb", 773, 565, 128); g.arc (773, 565, 113, -60, 55, 11, Face::black); g.text (769, 645, "FINE", 7);
        g.text (473, 450, "AUDIO", 7); g.text (475, 481, "SYNC", 6); g.lever ("async", 471, 514, 582, true); g.text (471, 612, "OFF", 7);
        g.text (609, 450, "SYNC", 7); g.text (609, 481, "to A", 6); g.lever ("synca", 613, 514, 582, true); g.text (609, 612, "OFF", 7);
        g.cap ("inlevel", 66, 605, 66); g.led (148, 652, "@gate", 1);
        g.line ({ 147, 540, 147, 628 }); g.line ({ 66, 642, 66, 690 }); g.line ({ 147, 672, 147, 690 });

        g.box (20, 688, 196, 908);
        const uint32_t c = Face::cream;
        g.in ("in", 62, 730); g.label (62, 783, "IN", 6, c);
        g.out ("gate", 147, 730); g.label (147, 783, "GATE", 6, c);
        g.out ("out", 62, 838); g.label (62, 891, "OUT", 6, c);
        g.out ("sync", 147, 838); g.label (147, 891, "SYNC", 6, c);

        const float x[7] = { 299, 383, 467, 551, 635, 719, 803 };
        const char* marks[7] = { "SIN", "TRI", "SAW", "SQR", "< PW", "CV", "CV" };
        g.line ({ 299, 700, 299, 674, 803, 674, 803, 700 }); g.line ({ 299, 866, 299, 900, 803, 900, 803, 866 });
        g.disc (551, 674, 38, Face::black); g.label (551, 674, "A", 7, c);
        g.disc (551, 900, 38, Face::black); g.label (551, 900, "B", 7, c);
        for (int i = 0; i < 7; ++i) g.text (x[i], 785, marks[i], 6);
        const char* id[7] = { "sine", "tri", "saw", "sq", "pw", "cv1", "cv2" };
        for (int o = 0; o < 2; ++o)
        {
            const juce::String s (o == 0 ? "a" : "b");
            for (int i = 0; i < 7; ++i)
                if (i < 4) g.out (id[i] + s, x[i], o == 0 ? 730.0f : 838.0f);
                else       g.in (id[i] + s, x[i], o == 0 ? 730.0f : 838.0f);
        }
    }

    void reset() override { a.reset(); b.reset(); sub = high = false; follow = 0.0f; holdLeft = 0; syncPulse = 0; }
    int panelState (const juce::String&) const override { return open.load() ? 1 : 0; }

    void process (int n) override
    {
        const float hold = p (Hold);
        const int holdSamples = (int) ((0.002 + 0.6 * hold * hold) * sampleRate);
        const float decay = std::exp (-1.0f / (0.01f * (float) sampleRate));
        for (int i = 0; i < n; ++i)
        {
            // Audio-Interface: Rechteckpuls, Oktave tiefer (Sub) und Gate aus dem Eingangssignal
            const float x = in (IIn)[i] * p (InLevel) * 2.0f;
            follow = std::max (std::abs (x), follow * decay);
            const float threshold = std::max (0.02f, 0.3f * follow);
            bool rose = false;
            if (! high && x > threshold) { high = true; rose = true; sub = ! sub; syncPulse = (int) (0.0005 * sampleRate) + 1; }
            else if (high && x < -threshold) high = false;
            if (follow > 0.05f) holdLeft = holdSamples; else if (holdLeft > 0) --holdLeft;
            const bool gate = holdLeft > 0;

            const float fa = octToHz ((p (FreqA) + p (FineA)) / 12.0f + in (ICv1A)[i] + in (ICv2A)[i]);
            const float fb = octToHz ((p (FreqB) + p (FineB)) / 12.0f + in (ICv1B)[i] + in (ICv2B)[i]);
            const bool ext = p (ASync) > 0.5f && rose;
            const float pa = clampv (in (IPwA)[i], -1.0f, 1.0f), pb = clampv (in (IPwB)[i], -1.0f, 1.0f);
            float sa, ta, wa, qa, sb, tb, wb, qb;
            a.tick (fa, sampleRate, 0.5f + pa * 0.45f, ext, sa, ta, wa, qa);
            b.tick (fb, sampleRate, 0.5f + pb * 0.45f, ext || (p (SyncA) > 0.5f && a.wrapped), sb, tb, wb, qb);
            qa *= clampv ((1.0f - std::abs (pa)) * 20.0f, 0.0f, 1.0f);   // an den Enden verschwindet der Puls
            qb *= clampv ((1.0f - std::abs (pb)) * 20.0f, 0.0f, 1.0f);

            const float clean = std::tanh (x);
            const float square = gate ? (sub ? 0.5f : -0.5f) : 0.0f;
            out (OOut)[i] = clean + (square - clean) * p (Sub);
            out (OGate)[i] = gate ? 1.0f : 0.0f;
            out (OSync)[i] = syncPulse > 0 ? 1.0f : 0.0f;
            if (syncPulse > 0) --syncPulse;
            out (OSineA)[i] = sa; out (OTriA)[i] = ta; out (OSawA)[i] = wa; out (OSqA)[i] = qa * 0.9f;
            out (OSineB)[i] = sb; out (OTriB)[i] = tb; out (OSawB)[i] = wb; out (OSqB)[i] = qb * 0.9f;
        }
        open.store (holdLeft > 0);
    }

private:
    Vco a, b;
    bool sub = false, high = false;
    float follow = 0.0f;
    int holdLeft = 0, syncPulse = 0;
    std::atomic<bool> open { false };
};

// ================================================================ Doppel-Huellkurve mit MIDI (22 HP)
class AlfaEnv : public FaceMod
{
public:
    enum { AtA, DeA, SuA, ReA, LevA, AtB, DeB, SuB, ReB, LevB, Glide1, Glide2, RateA, RateB };
    enum { IGateA, IGateB };
    enum { OGate, OMod, OCv1, OCv2, OEnvA, OEnvB };

    AlfaEnv() : FaceMod ("x_alfaenv")
    {
        addInput ("gatea", "Gate A"); addInput ("gateb", "Gate B");
        addOutput ("gate", "MIDI Gate"); addOutput ("mod", "Mod Wheel");
        addOutput ("cv1", "CV 1"); addOutput ("cv2", "CV 2");
        addOutput ("outa", "Out A"); addOutput ("outb", "Out B");
        for (auto* s : { "a", "b" })
        {
            const juce::String x (s), X = x.toUpperCase();
            addParam (ParamInfo::knob ("att" + x, "Attack " + X, 0.001f, 3.0f, 0.005f, "s", 0.2f));
            addParam (ParamInfo::knob ("dec" + x, "Decay " + X, 0.002f, 3.0f, 0.25f, "s", 0.3f));
            addParam (norm ("sus" + x, "Sustain " + X, 0.6f));
            addParam (ParamInfo::knob ("rel" + x, "Release " + X, 0.002f, 3.0f, 0.3f, "s", 0.3f));
            addParam (bi ("level" + x, "Level " + X, 1.0f));
        }
        addParam (norm ("glide1", "Glide 1", 0.0f));
        addParam (norm ("glide2", "Glide 2", 0.0f));
        addParam (ParamInfo::choice ("ratea", "Rate A", { "1", "2" }, 0));
        addParam (ParamInfo::choice ("rateb", "Rate B", { "1", "2" }, 0));

        Face g (panel, 22, 3, 862.0f, 1000.0f);
        g.creamTheme();
        g.text (428, 55, "ALFA", 24); g.text (428, 110, "- M O D U L E -", 8);
        const uint32_t c = Face::cream;
        g.disc (83, 160, 40, Face::black); g.label (83, 160, "A", 8, c);
        g.line ({ 80, 209, 112, 215, 140, 247, 175, 291, 225, 306, 280, 291, 340, 247, 385, 221, 430, 236, 465, 296, 495, 318, 525, 324 });
        g.line ({ 78, 203, 110, 208, 140, 240, 175, 285, 225, 300, 280, 285, 340, 240, 385, 215, 430, 230, 465, 290, 495, 312, 525, 318 });
        g.knob ("atta", 75, 295, 122); g.knob ("deca", 228, 200, 122); g.knob ("susa", 377, 297, 122); g.knob ("rela", 529, 205, 122);
        g.text (83, 227, "A", 8); g.text (228, 334, "D", 8); g.text (376, 186, "S", 8); g.text (522, 293, "R", 8);
        g.arc (716, 252, 116, -135, 135, 11, Face::black); g.knob ("levela", 716, 252, 180);
        g.text (607, 362, "-", 14); g.text (826, 362, "+", 14); g.text (720, 371, "LEVEL", 7);

        g.arc (138, 522, 116, -135, 135, 11, Face::black); g.knob ("levelb", 138, 522, 180);
        g.text (30, 624, "-", 14); g.text (249, 624, "+", 14); g.text (142, 634, "LEVEL", 7);
        g.line ({ 340, 471, 370, 476, 402, 508, 437, 553, 487, 568, 542, 553, 602, 508, 647, 483, 692, 498, 727, 558, 757, 576, 787, 581 });
        g.line ({ 340, 465, 372, 470, 402, 502, 437, 547, 487, 562, 542, 547, 602, 502, 647, 477, 692, 492, 727, 552, 757, 570, 787, 575 });
        g.knob ("attb", 341, 556, 122); g.knob ("decb", 491, 466, 122); g.knob ("susb", 641, 556, 122); g.knob ("relb", 796, 470, 122);
        g.text (345, 489, "A", 8); g.text (491, 602, "D", 8); g.text (635, 449, "S", 8); g.text (783, 547, "R", 8);
        g.disc (783, 613, 40, Face::black); g.label (783, 613, "B", 8, c);

        g.led (91, 686, "@midi", 1); g.text (91, 720, "MIDI", 6); g.text (91, 742, "INPUT", 6);
        g.disc (90, 848, 144, 0xffbdbdb8); g.disc (90, 848, 108, Face::black);   // Zierde: MIDI kommt vom Host
        for (int i = 0; i < 5; ++i) g.disc (90.0f + 34.0f * std::cos (0.785f * (float) i), 838.0f + 34.0f * std::sin (0.785f * (float) i), 14, 0xff77777c);
        g.out ("gate", 226, 718); g.text (226, 776, "GATE", 6);
        g.out ("mod", 226, 838); g.text (226, 895, "MOD", 6);
        g.text (362, 669, "GLIDE", 6);
        g.cap ("glide1", 320, 722, 66); g.cap ("glide2", 408, 722, 66);
        g.line ({ 320, 762, 320, 805 }); g.line ({ 408, 762, 408, 805 });
        g.out ("cv1", 320, 838); g.text (320, 895, "CV 1", 6);
        g.out ("cv2", 408, 838); g.text (408, 895, "CV 2", 6);
        g.box (466, 682, 842, 762); g.box (466, 798, 842, 880);
        for (int o = 0; o < 2; ++o)
        {
            const float y = o == 0 ? 722.0f : 838.0f;
            const juce::String s (o == 0 ? "a" : "b");
            g.label (485, y, o == 0 ? "A" : "B", 8, c); g.label (530, y, "1", 6, c); g.label (653, y, "2", 6, c);
            g.lever ("rate" + s, 586, y - 34, y + 34);
            g.in ("gate" + s, 718, y); g.out ("out" + s, 802, y);
        }
        g.label (583, 780, "RATE", 6, Face::black); g.label (714, 780, "GATE", 6, Face::black); g.label (801, 780, "OUT", 6, Face::black);
    }

    void reset() override { for (auto& e : env) e.reset(); held = 0; high = low = 60; pitch[0] = pitch[1] = 0.0f; wheel = 0.0f; bend = 0.0f; }
    int panelState (const juce::String&) const override { return lamp.load() ? 1 : 0; }

    void process (int n) override
    {
        std::array<MidiEv, 64> ev;
        const int count = collectMidi (ctx, n, ev);
        int e = 0;
        float coef[2];
        for (int v = 0; v < 2; ++v)
        {
            const float gl = p (Glide1 + v);
            coef[v] = gl < 0.001f ? 1.0f : 1.0f - std::exp (-1.0f / (float) (gl * gl * 0.6 * sampleRate));
        }
        for (int i = 0; i < n; ++i)
        {
            while (e < count && ev[(size_t) e].pos <= i)
            {
                const auto& m = ev[(size_t) e++];
                const int type = m.status & 0xf0;
                if (type == 0x90 && m.d2 > 0) push (m.d1);
                else if (type == 0x80 || type == 0x90) pull (m.d1);
                else if (type == 0xb0 && m.d1 == 1) wheel = (float) m.d2 / 127.0f;
                else if (type == 0xb0 && m.d1 == 123) held = 0;
                else if (type == 0xe0) bend = (float) (((m.d2 << 7) | m.d1) - 8192) / 8192.0f;   // +/- 1 Oktave
            }
            const float midiGate = held > 0 ? 1.0f : 0.0f;
            // Zweistimmig wie beim Vorbild: CV 1 = hoechste, CV 2 = tiefste gehaltene Note
            const float t1 = (float) (high - 60) / 12.0f, t2 = (float) (low - 60) / 12.0f;
            pitch[0] += (t1 - pitch[0]) * coef[0];
            pitch[1] += (t2 - pitch[1]) * coef[1];
            out (OGate)[i] = midiGate; out (OMod)[i] = wheel;
            out (OCv1)[i] = pitch[0] + bend; out (OCv2)[i] = pitch[1] + bend;

            for (int v = 0; v < 2; ++v)
            {
                const int b = v * 5;
                const float gate = isConnected (IGateA + v) ? in (IGateA + v)[i] : midiGate;
                const float speed = p (RateA + v) > 0.5f ? 5.0f : 1.0f;   // Stellung 2: langsam (bis ca. 45 s)
                const float y = env[v].process (gate, p (b + AtA) * speed, p (b + DeA) * speed, p (b + SuA), p (b + ReA) * speed, 0.0f, sampleRate);
                out (OEnvA + v)[i] = y * p (b + LevA);
            }
        }
        lamp.store (held > 0);
    }

private:
    void push (int key)
    {
        pull (key);
        if (held == (int) keys.size()) { std::copy (keys.begin() + 1, keys.end(), keys.begin()); --held; }
        keys[(size_t) held++] = key;
        update();
    }
    void pull (int key)
    {
        int w = 0;
        for (int r = 0; r < held; ++r)
            if (keys[(size_t) r] != key) keys[(size_t) w++] = keys[(size_t) r];
        held = w;
        update();
    }
    void update()
    {
        if (held > 0)
        {
            const auto range = std::minmax_element (keys.begin(), keys.begin() + held);
            low = *range.first;
            high = *range.second;
        }
    }

    Adsr env[2];
    std::array<int, 16> keys {};
    int held = 0, high = 60, low = 60;
    float pitch[2] = { 0.0f, 0.0f }, wheel = 0.0f, bend = 0.0f;
    std::atomic<bool> lamp { false };
};

// ================================================================ Multimode-Filter mit VCA (20 HP)
class LambdaFilter : public FaceMod
{
public:
    enum { Initial, Drive, Type, Reson, Cutoff, PostCut, InLevel };
    enum { IIn, ICut, IPost, IVca };

    LambdaFilter() : FaceMod ("x_lambda")
    {
        addInput ("in", "Input"); addInput ("cut", "Cutoff CV"); addInput ("post", "Post Cut CV"); addInput ("vca", "VCA CV");
        addOutput ("out", "Out");
        addParam (norm ("initial", "Initial VCA", 1.0f));
        addParam (norm ("drive", "Drive", 0.15f));
        addParam (ParamInfo::knob ("type", "Filter Type (L2 H4 L8 H8 BP NO)", 0.0f, 5.0f, 0.0f, "", 0.0f, 1.0f));
        addParam (norm ("reson", "Resonance", 0.3f));
        addParam (ParamInfo::knob ("cutoff", "Cutoff", 20.0f, 20000.0f, 1200.0f, "Hz", 900.0f));
        addParam (bi ("post", "Post Cut", 0.0f));
        addParam (norm ("inlevel", "Input", 0.8f));

        Face g (panel, 20, 3, 784.0f, 1000.0f);
        g.creamTheme();
        g.text (392, 55, "LAMBDA", 24); g.text (392, 111, "- M O D U L E -", 8);
        g.arc (101, 215, 94, -125, 100, 14, Face::black); g.knob ("initial", 101, 215, 118); g.text (103, 295, "INITIAL", 7);
        g.text (180, 338, "VCA", 9);
        g.arc (322, 291, 92, -230, 50, 14, Face::black); g.knob ("drive", 322, 291, 118); g.text (326, 368, "DRIVE", 7);
        g.arc (615, 280, 160, -105, -25, 30, Face::black); g.knob ("type", 615, 280, 196);
        g.text (470, 130, "FILTER", 9); g.text (500, 416, "TYPE", 9);
        const char* types[6] = { "L2", "H4", "L8", "H8", "BP", "NO" };
        const float tx[6] = { 628, 696, 727, 727, 700, 640 }, ty[6] = { 158, 190, 246, 318, 380, 418 };
        for (int i = 0; i < 6; ++i)
        {
            g.disc (tx[i], ty[i], 42, Face::black);
            g.label (tx[i], ty[i], types[i], 6, Face::cream);
            g.led (tx[i] - 32, ty[i], "type", i);
        }
        g.arc (128, 505, 100, -55, 115, 12, Face::black); g.knob ("reson", 100, 511, 114); g.text (112, 600, "RESON", 7);
        g.arc (390, 591, 126, -135, 135, 12, Face::black); g.ticks (390, 591, 100, 118, 17);
        g.knob ("cutoff", 390, 591, 182); g.text (389, 723, "CUT OFF", 8);
        g.line ({ 640, 440, 640, 610 }); g.disc (640, 512, 44, Face::black); g.label (640, 512, "Q", 7, Face::cream);
        g.text (577, 549, "-", 10); g.text (701, 549, "+", 10);
        g.arc (648, 665, 108, -55, 105, 12, Face::black); g.knob ("post", 645, 668, 118); g.text (645, 759, "POST CUT", 7);
        g.box (38, 752, 268, 895);
        g.label (153, 773, "I N P U T", 7, Face::cream);
        g.cap ("inlevel", 85, 843, 68); g.in ("in", 204, 843);
        g.in ("cut", 348, 843); g.text (348, 893, "CUT", 7);
        g.in ("post", 461, 843); g.text (461, 893, "POST", 7);
        g.in ("vca", 574, 843); g.text (574, 893, "VCA", 7);
        g.out ("out", 685, 843); g.text (685, 893, "OUT", 7);
    }

    void reset() override { for (auto& f : svf) f.reset(); }

    void process (int n) override
    {
        const int type = (int) std::lround (p (Type));   // L2 H4 L8 H8 BP NO
        const float res = p (Reson);
        const float drive = 1.0f + p (Drive) * p (Drive) * 8.0f;
        const float q = 0.6f + res * res * 14.0f;
        const float sr = (float) sampleRate;
        for (int i = 0; i < n; ++i)
        {
            // heisse Pegel uebersteuern schon den Eingang
            const float x = std::tanh (in (IIn)[i] * p (InLevel) * 1.5f);
            const float cut = p (Cutoff) * std::exp2 (in (ICut)[i] * 4.0f);
            const float cut2 = cut * std::exp2 ((p (PostCut) + in (IPost)[i]) * 3.0f);   // zweite Resonanzfrequenz (8 Pole)
            float lp, bp, hp, y = x;
            if (type == 0) { svf[0].process (x, cut, q, sr, lp, bp, hp); y = lp; }
            else if (type == 1)
                for (int s = 0; s < 2; ++s) { svf[s].process (y, cut, s == 0 ? q : 0.7f, sr, lp, bp, hp); y = hp; }
            else if (type == 5)
            {
                // Kerbe zwischen Tief- und Hochpass: zwei Resonanzspitzen
                float a = x, b = x;
                for (int s = 0; s < 2; ++s) { svf[s].process (a, cut, s == 0 ? q : 0.7f, sr, lp, bp, hp); a = lp; }
                for (int s = 2; s < 4; ++s) { svf[s].process (b, cut2, s == 2 ? q : 0.7f, sr, lp, bp, hp); b = hp; }
                y = 0.8f * (a + b);
            }
            else
                for (int s = 0; s < 4; ++s)
                {
                    svf[s].process (y, s < 2 ? cut : cut2, s == 0 || s == 2 ? 0.6f + res * res * 7.0f : 0.7f, sr, lp, bp, hp);
                    y = type == 2 ? lp : (type == 3 ? hp : bp);
                }
            y = std::tanh (y * drive * 0.8f) / std::sqrt (drive);
            const float amp = clampv (p (Initial) + in (IVca)[i], 0.0f, 1.0f);
            out (0)[i] = y * amp;
        }
    }

private:
    Svf svf[4];
};

// ================================================================ LFO, Sample & Hold, Clock (20 HP)
class TetaMod : public FaceMod
{
public:
    enum { WaveA, DepthA, RateA, WaveB, DepthB, RateB, Level, ClockRate, Pw, Tap };
    enum { ISh };
    enum { OLfoA, OLfoB, ONoise, OSh, OClock };

    TetaMod() : FaceMod ("x_teta")
    {
        addInput ("in", "S&H In");
        addOutput ("lfoa", "LFO A"); addOutput ("lfob", "LFO B"); addOutput ("noise", "Noise");
        addOutput ("sh", "S&H Out"); addOutput ("clock", "Clock");
        addParam (ParamInfo::choice ("wavea", "Wave A", { "Triangle", "Square" }, 0));
        addParam (norm ("deptha", "Depth A", 0.8f));
        addParam (ParamInfo::knob ("ratea", "Rate A", 0.04f, 50.0f, 2.0f, "Hz", 3.0f));
        addParam (ParamInfo::choice ("waveb", "Wave B", { "Triangle", "Square" }, 0));
        addParam (norm ("depthb", "Depth B", 0.8f));
        addParam (ParamInfo::knob ("rateb", "Rate B", 0.04f, 50.0f, 0.3f, "Hz", 3.0f));
        addParam (norm ("level", "Level", 0.8f));
        addParam (ParamInfo::knob ("clock", "Clock Time", 0.00034f, 2.0f, 0.25f, "s", 0.12f));
        addParam (ParamInfo::knob ("pw", "Pulse Width", 0.05f, 0.95f, 0.5f));
        addParam (ParamInfo::choice ("tap", "Tap", { "Off", "On" }, 0));

        Face g (panel, 20, 3, 784.0f, 1000.0f);
        g.creamTheme();
        g.text (392, 55, "THETA", 24); g.text (392, 113, "- M O D U L E -", 8);
        const uint32_t c = Face::cream;
        for (int o = 0; o < 2; ++o)
        {
            const float s = o == 0 ? 0.0f : 1.0f;
            const float lx = o == 0 ? 97.0f : 672.0f;
            const juce::String id (o == 0 ? "a" : "b");
            g.disc (o == 0 ? 37.0f : 605.0f, 172, 50, Face::black); g.label (o == 0 ? 37.0f : 605.0f, 172, "TRI", 6, c);
            g.disc (o == 0 ? 174.0f : 746.0f, 172, 50, Face::black); g.label (o == 0 ? 174.0f : 746.0f, 172, "SQR", 6, c);
            g.lever ("wave" + id, lx, 138, 206);
            g.led (o == 0 ? 173.0f : 608.0f, 225, "@lfo" + id, 1);
            const float dx = 286.0f + s * 205.0f;
            g.arc (dx + (o == 0 ? 10.0f : -10.0f), 213, 76, -70, 110, 9, Face::black);
            g.knob ("depth" + id, dx, 213, 106); g.text (dx + 5, 305, "DEPTH", 7);
            const float rx = o == 0 ? 112.0f : 671.0f;
            g.arc (rx, 368, 116, o == 0 ? -45.0f : -135.0f, o == 0 ? 135.0f : 45.0f, 11, Face::black);
            g.knob ("rate" + id, rx, 368, 168); g.text (o == 0 ? 121.0f : 668.0f, 494, "RATE", 8);
            const float bx = o == 0 ? 317.0f : 463.0f;
            g.disc (bx, 388, 92, Face::black); g.label (bx, 374, "LFO", 7, c); g.label (bx, 402, o == 0 ? "A" : "B", 8, c);
            g.out ("lfo" + id, bx, 468);
        }
        for (int i = 0; i < 34; ++i)   // Rauschbild
        {
            const float y = 552.0f + (float) i * 7.6f;
            const float l = 12.0f + (float) ((i * 37) % 23), r = 82.0f + (float) ((i * 53) % 60);
            g.line ({ l, y + (float) ((i * 7) % 9), r, y - (float) ((i * 5) % 11) });
        }
        g.arc (283, 640, 92, -130, 130, 7, Face::black); g.text (283, 570, "LEVEL", 7);
        g.knob ("level", 283, 643, 120);
        g.text (279, 752, "SAMPLE", 7); g.text (312, 783, "& HOLD", 7);
        g.out ("noise", 66, 838); g.line ({ 92, 843, 192, 843 }); g.in ("in", 221, 843); g.out ("sh", 331, 843);
        g.text (70, 894, "NOISE", 7); g.text (225, 894, "IN", 7); g.text (336, 894, "OUT", 7);
        g.disc (516, 622, 122, Face::black); g.label (516, 622, "CLOCK", 8, c); g.text (515, 712, "RATE", 7);
        g.text (682, 557, "PULSE", 6); g.knob ("pw", 686, 640, 112); g.arc (686, 640, 77, -150, 140, 8, Face::black); g.text (678, 728, "PW", 7);
        g.knob ("clock", 514, 797, 112); g.arc (514, 797, 76, -140, 130, 8, Face::black);
        g.button ("tap", 514, 894, 40, true);  g.text (514, 930, "TAP", 6);
        g.led (678, 776, "@clock", 1); g.out ("clock", 678, 843); g.text (680, 894, "OUT", 7);
    }

    void reset() override { phA = phB = phC = 0.0; held = 0.0f; sinceTap = 0; tapped = 0.0f; lastKnob = -1.0f; edTap = {}; }
    int panelState (const juce::String& key) const override
    {
        return key == "@lfoa" ? (la.load() ? 1 : 0) : key == "@lfob" ? (lb.load() ? 1 : 0) : (lc.load() ? 1 : 0);
    }

    void process (int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            // Tap-Taste: Abstand zweier Druecke bestimmt das Tempo, bis der Regler bewegt wird
            ++sinceTap;
            if (edTap.rising (p (Tap)))
            {
                const double secs = (double) sinceTap / sampleRate;
                if (secs > 0.05 && secs < 4.0) { tapped = (float) (1.0 / secs); lastKnob = getParam (ClockRate); }
                sinceTap = 0;
            }
            if (tapped > 0.0f && std::abs (getParam (ClockRate) - lastKnob) > 0.001f) tapped = 0.0f;

            auto step = [this] (double& ph, float hz) { ph += (double) hz / sampleRate; ph -= std::floor (ph); return (float) ph; };
            const float a = step (phA, p (RateA)), b = step (phB, p (RateB));
            const float before = (float) phC;
            const float cl = step (phC, tapped > 0.0f ? tapped : 1.0f / p (ClockRate));
            const float noise = rng.white();
            if (cl < before)
                held = (isConnected (ISh) ? in (ISh)[i] : noise) * p (Level);
            const float ya = p (WaveA) > 0.5f ? (a < 0.5f ? 1.0f : -1.0f) : 1.0f - 4.0f * std::abs (a - 0.5f);
            const float yb = p (WaveB) > 0.5f ? (b < 0.5f ? 1.0f : -1.0f) : 1.0f - 4.0f * std::abs (b - 0.5f);
            out (OLfoA)[i] = ya * p (DepthA);
            out (OLfoB)[i] = yb * p (DepthB);
            out (ONoise)[i] = noise * 0.8f;
            out (OSh)[i] = held;
            out (OClock)[i] = cl < p (Pw) ? 1.0f : 0.0f;
        }
        la.store (out (OLfoA)[n - 1] > 0.0f);
        lb.store (out (OLfoB)[n - 1] > 0.0f);
        lc.store (out (OClock)[n - 1] > 0.5f);
    }

private:
    double phA = 0.0, phB = 0.0, phC = 0.0;
    float held = 0.0f, tapped = 0.0f, lastKnob = -1.0f;
    int sinceTap = 0;
    EdgeDetector edTap;
    Rng rng;
    std::atomic<bool> la { false }, lb { false }, lc { false };
};

// ================================================================ Doppel-Delay (16 HP)
class DeltaEcho : public FaceMod
{
public:
    enum { FbA, FbB, Time, MixA, MixB, OffA, OffB };
    enum { IIn, ICvA, ICvB };
    enum { OWetA, OWetB, OOut };

    DeltaEcho() : FaceMod ("x_delta")
    {
        addInput ("in", "In"); addInput ("cva", "Time CV A"); addInput ("cvb", "Time CV B");
        addOutput ("weta", "Wet A"); addOutput ("wetb", "Wet B"); addOutput ("out", "Out");
        addParam (norm ("fba", "Feedback A", 0.4f));
        addParam (norm ("fbb", "Feedback B", 0.4f));
        addParam (ParamInfo::knob ("time", "Time", 0.015f, 0.5f, 0.3f, "s", 0.12f));
        addParam (norm ("mixa", "Mix A", 0.35f));
        addParam (norm ("mixb", "Mix B", 0.35f));
        addParam (bi ("offa", "Offset A", 0.0f));
        addParam (bi ("offb", "Offset B", 0.25f));

        Face g (panel, 16, 3, 630.0f, 1000.0f);
        g.creamTheme();
        g.text (315, 58, "DELTA", 24); g.text (315, 119, "- M O D U L E -", 8);
        g.arc (132, 232, 82, -105, 80, 9, Face::black); g.knob ("fba", 132, 232, 116); g.text (118, 319, "FEEDBACK", 6);
        g.arc (502, 232, 82, -80, 105, 9, Face::black); g.knob ("fbb", 502, 232, 116); g.text (513, 319, "FEEDBACK", 6);
        g.arc (315, 372, 122, -135, 135, 9, Face::black); g.ticks (315, 372, 96, 114, 17);
        g.knob ("time", 315, 372, 180); g.text (318, 502, "TIME", 8);
        const uint32_t c = Face::cream;
        g.disc (146, 369, 40, Face::black); g.label (146, 369, "A", 8, c);
        g.disc (486, 369, 40, Face::black); g.label (486, 369, "B", 8, c);
        g.arc (90, 480, 80, -40, 140, 9, Face::black); g.knob ("mixa", 77, 482, 114); g.text (84, 564, "MIX", 6);
        g.arc (542, 480, 80, -140, 40, 9, Face::black); g.knob ("mixb", 557, 482, 114); g.text (547, 564, "MIX", 6);
        g.disc (315, 608, 30, Face::black);
        g.line ({ 315, 525, 315, 608, 258, 650 }); g.line ({ 315, 608, 374, 650 }); g.text (315, 672, "OFFSET", 7);
        g.arc (184, 675, 86, 0, 360, 9, Face::black); g.knob ("offa", 184, 678, 116);
        g.arc (449, 675, 86, 0, 360, 9, Face::black); g.knob ("offb", 449, 678, 116);
        g.disc (229, 791, 40, Face::black); g.label (229, 791, "A", 8, c);
        g.disc (404, 791, 40, Face::black); g.label (404, 791, "B", 8, c);
        g.in ("in", 68, 842); g.out ("weta", 180, 842); g.in ("cva", 270, 842);
        g.line ({ 316, 795, 316, 900 });
        g.in ("cvb", 360, 842); g.out ("wetb", 449, 842); g.out ("out", 562, 842);
        g.text (68, 895, "IN", 7); g.text (182, 895, "WET", 7); g.text (270, 895, "CV", 7);
        g.text (361, 895, "CV", 7); g.text (449, 895, "WET", 7); g.text (562, 895, "OUT", 7);
    }

    void prepare (double sr) override
    {
        Module::prepare (sr);
        for (auto& d : line) d.assign ((size_t) (sr * 2.6) + 4, 0.0f);
        reset();
    }
    void reset() override
    {
        for (auto& d : line) std::fill (d.begin(), d.end(), 0.0f);
        pos = 0; tone[0] = tone[1] = 0.0f; current[0] = current[1] = 0.0f;
    }

    void process (int n) override
    {
        const int size = (int) line[0].size();
        if (size < 8) return;
        const float k = 1.0f - std::exp (-kTwoPi * 4500.0f / (float) sampleRate);
        const float glide = 1.0f - std::exp (-1.0f / (0.08f * (float) sampleRate));
        for (int i = 0; i < n; ++i)
        {
            const float x = in (IIn)[i];
            float sum = 0.0f;
            for (int c = 0; c < 2; ++c)
            {
                const float secs = clampv (p (Time) * std::exp2 (p (OffA + c) + in (ICvA + c)[i]), 0.015f, 0.5f);
                const float target = secs * (float) sampleRate;
                current[c] = current[c] <= 0.0f ? target : current[c] + (target - current[c]) * glide;
                float r = (float) pos - current[c];
                while (r < 0.0f) r += (float) size;
                const int i0 = (int) r % size, i1 = (i0 + 1) % size;
                const float wet = line[c][(size_t) i0] + (line[c][(size_t) i1] - line[c][(size_t) i0]) * (r - std::floor (r));
                tone[c] += k * (wet - tone[c]);   // dunkler werdende Wiederholungen
                line[c][(size_t) pos] = std::round (std::tanh (x + tone[c] * p (FbA + c) * 1.05f) * 1024.0f) / 1024.0f;   // Lo-Fi
                out (OWetA + c)[i] = wet;
                sum += x * (1.0f - p (MixA + c)) + wet * p (MixA + c);
            }
            out (OOut)[i] = 0.5f * sum;
            if (++pos >= size) pos = 0;
        }
    }

private:
    std::vector<float> line[2];
    int pos = 0;
    float tone[2] = { 0, 0 }, current[2] = { 0, 0 };
};

// ================================================================ Oberton-Stimme mit Filter und VCA (22 HP)
class GammaVoice : public FaceMod
{
public:
    enum { Tune, H1, H2, H3, Res, Freq, Mode, Vca, Direct };
    enum { ICvA, ICvB, IDirect, IVcaIn, IVcaCv, IFltIn, IFltCv };
    enum { ODirect, OVca, OFlt };

    GammaVoice() : FaceMod ("x_gamma")
    {
        addInput ("cva", "VCO CV A"); addInput ("cvb", "VCO CV B"); addInput ("dcv", "Direct VCA CV");
        addInput ("vin", "VCA In"); addInput ("vcv", "VCA CV"); addInput ("fin", "Filter In"); addInput ("fcv", "Filter CV");
        addOutput ("dout", "Direct Out"); addOutput ("vout", "VCA Out"); addOutput ("fout", "Filter Out");
        addParam (ParamInfo::knob ("tune", "Tune", -36.0f, 36.0f, -12.0f, "st"));
        addParam (ParamInfo::choice ("h1", "VCO 4", { "Off", "On" }, 0));
        addParam (ParamInfo::choice ("h2", "VCO 5", { "Off", "On" }, 0));
        addParam (ParamInfo::choice ("h3", "VCO 6", { "Off", "On" }, 0));
        addParam (norm ("res", "Resonance", 0.3f));
        addParam (ParamInfo::knob ("freq", "Freq", 50.0f, 12000.0f, 1500.0f, "Hz", 900.0f));
        addParam (ParamInfo::choice ("mode", "Filter", { "LP", "BP" }, 0));
        addParam (norm ("vca", "VCA", 0.8f));
        addParam (norm ("direct", "Direct", 0.8f));

        Face g (panel, 22, 3, 862.0f, 1000.0f);
        g.blackTheme();
        g.text (427, 55, "GAMMA", 24); g.text (427, 108, "- M O D U L E -", 8);
        const uint32_t sage = Face::sage, black = Face::black;
        g.arc (208, 272, 150, -135, 135, 12, sage); g.ticks (208, 272, 122, 140, 25);
        g.knob ("tune", 208, 272, 184); g.text (208, 398, "TUNE", 8);
        for (int i = 0; i < 3; ++i) g.line ({ 150.0f + 56.0f * (float) i, 420, 100.0f + 108.0f * (float) i, 490 });
        g.box (28, 520, 383, 626); g.box (80, 626, 330, 716);
        g.lever ("h1", 96, 492, 560, true); g.lever ("h2", 209, 492, 560, true); g.lever ("h3", 318, 492, 560, true);
        g.label (205, 592, "H A R M O N I C S", 8, black);
        g.in ("cva", 135, 672); g.label (207, 672, "CV", 8, black); g.in ("cvb", 281, 672);
        g.text (207, 773, "D I R E C T", 8);
        g.line ({ 96, 838, 325, 838 });
        g.in ("dcv", 93, 838); g.cap ("direct", 207, 838, 82); g.out ("dout", 325, 838);
        g.text (93, 890, "CV", 7); g.text (320, 890, "OUT", 7);
        g.arc (482, 298, 92, -60, 120, 11, sage); g.knob ("res", 482, 298, 114); g.text (480, 385, "RES", 8);
        g.arc (708, 216, 92, -65, 130, 11, sage); g.knob ("freq", 708, 216, 114); g.text (695, 316, "FREQ", 8);
        g.text (481, 436, "v", 14); g.text (481, 458, "v", 10);
        g.arc (482, 560, 62, -75, 75, 30, sage); g.label (482, 499, "BP", 8, black);
        g.lever ("mode", 482, 588, 652, false);
        g.arc (482, 678, 62, 105, 255, 30, sage); g.label (480, 739, "LP", 8, black);
        g.text (481, 762, "v", 14); g.text (481, 784, "v", 10);
        g.box (573, 494, 822, 718); g.disc (697, 494, 248, sage);
        g.disc (697, 476, 196, black);
        g.knob ("vca", 712, 470, 114); g.text (697, 558, "VCA", 8);
        g.label (613, 618, "IN", 7, black); g.label (697, 618, "CV", 7, black); g.label (780, 618, "OUT", 7, black);
        g.in ("vin", 616, 670); g.in ("vcv", 700, 670); g.out ("vout", 783, 670);
        g.text (696, 741, "^", 14);
        g.box (392, 806, 572, 866); g.label (478, 836, "FILTER", 9, black);
        g.line ({ 572, 766, 815, 766, 815, 912, 572, 912, 572, 766 });
        g.line ({ 614, 800, 614, 778, 784, 778, 784, 800 });
        g.in ("fin", 614, 838); g.in ("fcv", 700, 838); g.out ("fout", 784, 838);
        g.text (614, 890, "IN", 7); g.text (700, 890, "CV", 7); g.text (780, 890, "OUT", 7);
    }

    void reset() override { ph = { 0.0, 0.17, 0.41, 0.59, 0.73, 0.89 }; svf.reset(); }

    void process (int n) override
    {
        const float sr = (float) sampleRate;
        // Die Verstimmung der sechs Oszillatoren haengt von der Tune-Stellung ab: mal schwebend, mal FM-artig
        const float spread = 0.004f + 0.05f * std::abs (std::sin (p (Tune) * 0.21f));
        const float ratio[6] = { 1.0f, 1.0f + spread, 1.0f - 0.73f * spread,
                                 1.0f + 2.6f * spread, 1.5f + 1.9f * spread, 2.0f - 3.1f * spread };
        for (int i = 0; i < n; ++i)
        {
            const float f = octToHz (p (Tune) / 12.0f + in (ICvA)[i] + in (ICvB)[i]);
            float y = 0.0f;
            int voices = 0;
            for (int v = 0; v < 6; ++v)
            {
                const double dt = clampv ((double) (f * ratio[v]) / sampleRate, 0.0, 0.45);
                ph[(size_t) v] += dt;
                ph[(size_t) v] -= std::floor (ph[(size_t) v]);
                if (v >= 3 && p (H1 + v - 3) < 0.5f) continue;
                const float t = (float) ph[(size_t) v];
                y += 2.0f * t - 1.0f - polyBlep (t, (float) dt);
                ++voices;
            }
            y /= 0.6f + 0.7f * std::sqrt ((float) voices);

            const float direct = clampv (p (Direct) * (isConnected (IDirect) ? in (IDirect)[i] : 1.0f), 0.0f, 1.0f);
            out (ODirect)[i] = y * direct;

            const float fx = isConnected (IFltIn) ? in (IFltIn)[i] : y;   // intern verdrahtet: Quelle -> Filter -> VCA
            float lp, bp, hp;
            svf.process (fx, p (Freq) * std::exp2 (in (IFltCv)[i] * 4.0f), 0.6f + p (Res) * p (Res) * 30.0f, sr, lp, bp, hp);
            const float flt = std::tanh (p (Mode) > 0.5f ? bp : lp);
            out (OFlt)[i] = flt;

            const float vx = isConnected (IVcaIn) ? in (IVcaIn)[i] : flt;
            const float amp = clampv (p (Vca) * (isConnected (IVcaCv) ? in (IVcaCv)[i] : 1.0f), 0.0f, 1.0f);
            out (OVca)[i] = vx * amp;
        }
    }

private:
    std::array<double, 6> ph { 0.0, 0.17, 0.41, 0.59, 0.73, 0.89 };
    Svf svf;
};

// ================================================================ Wellenformender LFO mit VCA (22 HP)
class YpsiLfo : public FaceMod
{
public:
    enum { SawDir, Morph1, Morph2, Morph3, Rate, Level, Pw, VcaLevel };
    enum { ICv, IRst, IVcaIn, IVcaCv };
    enum { OMorph, OTri, ORound, OSquare, OSawUp, OSawDown, OHump, OSine, OVca };

    YpsiLfo() : FaceMod ("x_ypsi")
    {
        addInput ("cv", "Rate CV"); addInput ("rst", "Reset"); addInput ("vin", "VCA In"); addInput ("vcv", "VCA CV");
        addOutput ("out", "Out"); addOutput ("tri", "Triangle"); addOutput ("round", "Rounded"); addOutput ("sq", "Square");
        addOutput ("up", "Saw Up"); addOutput ("down", "Saw Down"); addOutput ("hump", "Humps"); addOutput ("sine", "Sine");
        addOutput ("vout", "VCA Out");
        addParam (ParamInfo::choice ("saw", "Saw", { "Up", "Down" }, 0));
        addParam (norm ("morph1", "Saw - Sine", 0.0f));
        addParam (norm ("morph2", "Humps - Rounded", 0.5f));
        addParam (norm ("morph3", "Triangle - Square", 0.5f));
        addParam (ParamInfo::knob ("rate", "Rate", 0.0167f, 1200.0f, 1.0f, "Hz", 4.0f));
        addParam (norm ("level", "Level", 0.8f));
        addParam (ParamInfo::knob ("pw", "Pulse Width", 0.05f, 0.95f, 0.5f));
        addParam (norm ("vca", "VCA", 0.8f));

        Face g (panel, 22, 3, 853.0f, 1000.0f);
        g.blackTheme();
        g.text (422, 55, "YPSILON", 24); g.text (422, 115, "- M O D U L E -", 8);
        const uint32_t sage = Face::sage, black = Face::black;
        g.arc (61, 235, 27, 0, 360, 6, sage); g.text (61, 235, "/", 9);
        g.lever ("saw", 60, 272, 340, false);
        g.arc (61, 384, 27, 0, 360, 6, sage); g.text (61, 384, "\\", 9);
        g.line ({ 95, 308, 135, 308 }); g.line ({ 295, 308, 345, 308 }); g.line ({ 505, 308, 560, 308 });
        const float mx[3] = { 210, 423, 636 }, my[3] = { 265, 235, 265 };
        for (int i = 0; i < 3; ++i)
        {
            g.arc (mx[i], my[i], 80, -110, 110, 7, sage);
            g.knob ("morph" + juce::String (i + 1), mx[i], my[i], 118);
        }
        const float bx[6] = { 162, 268, 368, 477, 579, 682 }, by[6] = { 348, 348, 316, 316, 348, 348 };
        const char* bt[6] = { "SAW", "SIN", "HMP", "RND", "TRI", "SQR" };
        for (int i = 0; i < 6; ++i)
        {
            g.disc (bx[i], by[i], 56, sage);
            g.label (bx[i], by[i], bt[i], 6, black);
        }
        g.line ({ 700, 345, 725, 345, 725, 420 });
        g.arc (739, 476, 95, -130, 130, 7, sage); g.knob ("pw", 739, 476, 118);
        g.text (676, 549, "NARROW", 6); g.text (778, 549, "WIDE", 6);
        g.arc (422, 490, 135, -140, 140, 9, sage); g.ticks (422, 490, 108, 126, 25);
        g.knob ("rate", 422, 488, 188); g.text (422, 617, "RATE", 10);
        g.disc (422, 668, 44, 0xff123840); g.led (422, 668, "@lfo", 1, 0xff35d6ee); g.arc (422, 672, 46, 110, 250, 7, sage);
        g.arc (85, 515, 86, -135, 135, 7, sage); g.knob ("level", 85, 515, 112); g.text (100, 592, "LVL", 7);
        g.line ({ 50, 595, 50, 650 });
        g.box (10, 644, 94, 766); g.label (51, 668, "OUT", 7, black);
        g.out ("out", 50, 716);
        g.text (133, 668, "TRI", 6); g.text (216, 668, "RND", 6); g.text (300, 668, "SQR", 6);
        g.out ("tri", 133, 716); g.out ("round", 216, 716); g.out ("sq", 300, 716);
        g.text (50, 790, "SAW+", 6); g.text (133, 790, "SAW-", 6); g.text (216, 790, "HMP", 6); g.text (300, 790, "SIN", 6);
        g.out ("up", 50, 838); g.out ("down", 133, 838); g.out ("hump", 216, 838); g.out ("sine", 300, 838);
        g.text (411, 792, "CV", 7); g.text (520, 792, "RST", 7); g.in ("cv", 414, 838); g.in ("rst", 522, 838);
        g.arc (715, 690, 96, -135, 135, 8, sage);
        g.knob ("vca", 723, 690, 118);
        g.box (592, 748, 838, 920);
        g.label (632, 790, "IN", 7, black); g.label (713, 790, "CV", 7, black); g.label (796, 790, "OUT", 7, black);
        g.in ("vin", 634, 840); g.in ("vcv", 716, 840); g.out ("vout", 799, 840);
        g.label (716, 912, "VCA", 8, black);
    }

    void reset() override { ph = 0.0; edRst = {}; }
    int panelState (const juce::String&) const override { return lamp.load() ? 1 : 0; }

    void process (int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            if (edRst.rising (in (IRst)[i])) ph = 0.0;
            const double hz = std::min ((double) p (Rate) * std::exp2 ((double) in (ICv)[i] * 3.0), 0.45 * sampleRate);
            ph += hz / sampleRate;
            ph -= std::floor (ph);
            const float t = (float) ph;
            const float up = 2.0f * t - 1.0f, down = -up;
            const float tri = 1.0f - 4.0f * std::abs (t - 0.5f);
            const float sine = -std::cos (kTwoPi * t);
            const float hump = 2.0f * std::abs (std::sin (kTwoPi * t)) - 1.0f;
            const float round = std::tanh (3.0f * sine);
            const float sq = t < p (Pw) ? 1.0f : -1.0f;
            const float level = p (Level);

            // Drei Ueberblendungen in Reihe: Saege-Sinus, Buckel-gerundet, Dreieck-Rechteck
            const float saw = p (SawDir) > 0.5f ? down : up;
            const float m1 = saw + (sine - saw) * p (Morph1);
            const float m2 = hump + (round - hump) * p (Morph2);
            const float m3 = tri + (sq - tri) * p (Morph3);
            const float mix = (m1 + m2 + m3) / 3.0f;

            out (OMorph)[i] = mix * level;
            out (OTri)[i] = tri; out (ORound)[i] = round; out (OSquare)[i] = sq;
            out (OSawUp)[i] = up; out (OSawDown)[i] = down; out (OHump)[i] = hump; out (OSine)[i] = sine;
            const float vx = isConnected (IVcaIn) ? in (IVcaIn)[i] : mix;
            const float amount = clampv (p (VcaLevel) + in (IVcaCv)[i], 0.0f, 1.0f);
            out (OVca)[i] = vx * (1.0f / 75.0f + (1.0f - 1.0f / 75.0f) * amount);
        }
        lamp.store (out (OTri)[n - 1] > 0.0f);
    }

private:
    double ph = 0.0;
    EdgeDetector edRst;
    std::atomic<bool> lamp { false };
};
} // namespace

void registerCreamModules (std::vector<ModuleType>& list)
{
    auto add = [&list] (const char* id, const char* name, const char* cat, auto factory)
    {
        list.push_back ({ id, name, cat, [factory]() { return std::unique_ptr<Module> (factory()); } });
    };
    add ("x_omikro", "Omikro Dual VCO", "Sources", [] { return new OmikroVco(); });
    add ("x_alfaenv", "Alfa Envelopes", "Modulation", [] { return new AlfaEnv(); });
    add ("x_lambda", "Lambda Filter", "Filters", [] { return new LambdaFilter(); });
    add ("x_teta", "Theta LFO", "Modulation", [] { return new TetaMod(); });
    add ("x_delta", "Delta Echo", "Effects", [] { return new DeltaEcho(); });
    add ("x_gamma", "Gamma Voice", "Sources", [] { return new GammaVoice(); });
    add ("x_ypsi", "Ypsilon LFO", "Modulation", [] { return new YpsiLfo(); });
}
} // namespace mod
