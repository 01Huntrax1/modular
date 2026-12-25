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
           Cyc1, Rise1, Fall1, RShape1, FShape1, Cyc2, Rise2, Fall2, RShape2, FShape2,
           Fever2, Vol1, Pan1, Vol2, Pan2 };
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
        addParam (ParamInfo::choice ("type", "Effect", { "Hall", "Shimmer", "Room", "Plate", "Spring", "Ping Pong", "Tape Echo", "Chorus" }, 0));
        addParam (norm ("volume", "Volume", 0.8f));
        addParam (button ("tap", "Tap"));
        addParam (norm ("fever", "Fever", 0.4f));
        const juce::StringArray types { "Ladder", "Diode", "Vactrol", "Vactrol Res", "SV Lowpass", "SV Highpass", "SV Bandpass", "Comb" };
        addParam (ParamInfo::choice ("mode1", "Filter A", types, 0));
        addParam (ParamInfo::choice ("mode2", "Filter B", types, 4));
        addParam (ParamInfo::choice ("routing", "Routing", { "Parallel", "Stereo", "Serial" }, 0));
        addParam (norm ("trim1", "Trim A", 0.0f)); addParam (norm ("trim2", "Trim B", 0.0f));
        for (int s = 1; s <= 2; ++s)
            addParam (ParamInfo::knob ("cut" + juce::String (s), "Cutoff " + juce::String (s), 20.0f, 16000.0f, s == 1 ? 1200.0f : 2400.0f, "Hz", 900.0f));
        for (int s = 1; s <= 2; ++s) addParam (norm ("res" + juce::String (s), "Resonance " + juce::String (s), 0.3f));
        for (int s = 1; s <= 2; ++s)
        {
            const juce::String n (s);
            addParam (ParamInfo::choice ("cycle" + n, "Envelope " + n, { "Cycle", "AD", "ASR" }, 1));
            addParam (ParamInfo::knob ("rise" + n, "Rise " + n, 0.001f, 10.0f, 0.01f, "s", 0.25f));
            addParam (ParamInfo::knob ("fall" + n, "Fall " + n, 0.001f, 10.0f, 0.4f, "s", 0.4f));
            addParam (ParamInfo::knob ("rshape" + n, "Rise Curve " + n, -1.0f, 1.0f, 0.0f));
            addParam (ParamInfo::knob ("fshape" + n, "Fall Curve " + n, -1.0f, 1.0f, 0.0f));
        }
        addParam (norm ("fever2", "Fever (zweite Funktion)", 0.4f));
        addParam (norm ("vol1", "Volume A", 0.7f)); addParam (ParamInfo::knob ("pan1", "Pan A", -1.0f, 1.0f, -0.6f));
        addParam (norm ("vol2", "Volume B", 0.7f)); addParam (ParamInfo::knob ("pan2", "Pan B", -1.0f, 1.0f, 0.6f));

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
        knob ("pan1", 372, 236, 36); g.text (372, 268, "pan A", 5); knob ("vol1", 372, 300, 36); g.text (372, 332, "vol A", 5);
        knob ("pan2", 744, 194, 36); g.text (744, 226, "pan B", 5); knob ("vol2", 744, 260, 36); g.text (744, 292, "vol B", 5);
        knob ("fever2", 906, 192, 38); g.text (906, 229, "fever 2", 5);
        g.line ({ 556, 225, 584, 275, 528, 275, 556, 225 }); g.button ("routing", 556, 260, 28, false, 0xffd8d8dc);
        g.led (556, 300, "routing", 1, 0xffff5040); g.led (556, 300, "routing", 2, 0xff48d048);
        g.text (556, 320, "routing", 5);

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
            g.a.slide ("cycle" + n, g.u (248 + dx), g.u (310 + dx), g.u (384));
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
        for (int f = 0; f < 2; ++f)
            for (int i = 0; i < 4; ++i)
            {
                const float x = (f == 0 ? 411.0f : 596.0f) + 35.5f * (float) i;
                const juce::String key = juce::String (f == 0 ? "@a" : "@b") + juce::String (i);
                g.disc (x, 740, 28, 0xff6d5a18);
                g.led (x, 740, key, 1, 0xffffd02a);   // hell: I bis IV
                g.led (x, 740, key, 2, 0xffa0801c);   // gedimmt: V bis VIII
                g.text (x, 710, roman[i + 4], 6); g.text (x, 772, roman[i], 6);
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
        for (auto& c : comb) c.assign ((size_t) (sr * 0.05) + 4, 0.0f);
        reset();
    }
    void reset() override
    {
        for (auto& d : delay) std::fill (d.begin(), d.end(), 0.0f);
        for (auto& c : comb) std::fill (c.begin(), c.end(), 0.0f);
        for (auto& f : filt) f = {};
        for (auto& e : env) e = {};
        write = combWrite = 0; lfo = 0.0; sinceTap = 0; tapped = 0.0f; edTap = {}; lastType = -1;
        time = 0.0f; damp[0] = damp[1] = 0.0f; shim = 0.0; showEffect = 0;
    }
    int panelState (const juce::String& key) const override
    {
        if (key.startsWith ("@env")) return lamp[key == "@env2" ? 1 : 0].load();
        const int f = key[1] == 'b' ? 1 : 0, i = key.substring (2).getIntValue();
        const int type = shown[f].load();
        return type == i ? 1 : (type == i + 4 ? 2 : 0);
    }

    void process (int n) override
    {
        const float sr = (float) sampleRate;
        const int type = (int) p (Type);
        const int routing = (int) p (Routing);
        const bool stereo = routing == 1, serial = routing == 2;
        for (int i = 0; i < n; ++i)
        {
            // Huellkurven
            for (int s = 0; s < 2; ++s)
            {
                auto& e = env[s];
                const int par = s == 0 ? Cyc1 : Cyc2, ib = ITrig1 + s * 4, ob = OBi1 + s * 3;
                const int mode = (int) p (par);   // 0 Cycle, 1 AD, 2 ASR
                const float speed = std::exp2 (in (ib + 1)[i]);
                // Mit gesteckter CV wird der Formregler zum Abschwaecher fuer die Zeit
                const bool riseCv = isConnected (ib + 2), fallCv = isConnected (ib + 3);
                const float rm = riseCv ? std::exp2 (in (ib + 2)[i] * p (par + 3) * 8.0f) : 1.0f;
                const float fm = fallCv ? std::exp2 (in (ib + 3)[i] * p (par + 4) * 8.0f) : 1.0f;
                const float rise = clampv (p (par + 1) * rm / speed, 0.0002f, 30.0f);
                const float fall = clampv (p (par + 2) * fm / speed, 0.0002f, 30.0f);
                const float gate = in (ib)[i];
                if (e.edge.rising (gate)) e.stage = 1;
                if (mode == 0 && e.stage == 0) e.stage = 1;
                float end = 0.0f;
                if (e.stage == 1)
                {
                    e.pos += 1.0f / (rise * sr);
                    if (e.pos >= 1.0f) { e.pos = 1.0f; e.stage = mode == 2 ? 2 : 3; }
                }
                else if (e.stage == 2) { if (gate < 0.5f) e.stage = 3; }
                else if (e.stage == 3)
                {
                    e.pos -= 1.0f / (fall * sr);
                    if (e.pos <= 0.0f) { e.pos = 0.0f; e.stage = 0; e.pulse = (int) (0.001f * sr); }
                }
                if (e.pulse > 0) { --e.pulse; end = 1.0f; }
                const bool falling = e.stage == 3;
                const float shape = (falling ? fallCv : riseCv) ? 0.0f : p (par + (falling ? 4 : 3));
                e.value = std::pow (e.pos, std::exp2 (falling ? -shape * 2.0f : shape * 2.0f));
                out (ob)[i] = e.value * 2.0f - 1.0f;
                out (ob + 1)[i] = e.value;
                out (ob + 2)[i] = end;
            }

            // Filter A und B
            float ch[2];
            for (int c = 0; c < 2; ++c)
            {
                float x = isConnected (IAud1 + c) ? in (IAud1 + c)[i] : 0.0f;
                if (c == 1 && ! isConnected (IAud2) && ! serial) x = in (IAud1)[i];
                const float trim = p (Trim1 + c);
                x = std::tanh (x * (1.0f + 9.0f * trim * trim));
                if (serial && c == 1) x = ch[0];
                const int k = stereo ? 0 : c;   // Stereo: die Regler von A gelten fuer beide
                const float cv = in (ICv1 + k)[i];
                ch[c] = filter (c, (int) p (Mode1 + k), x, p (Cut1 + k), cv, p (Res1 + k), sr);
                if (isConnected (IRes1 + c)) ch[c] *= clampv (in (IRes1 + c)[i], 0.0f, 1.0f);
            }
            if (++combWrite >= (int) comb[0].size()) combWrite = 0;

            // Lautstaerke (ueber 70 % verzerrt) und Panorama
            float l = 0.0f, r = 0.0f, mono = 0.0f;
            for (int c = serial ? 1 : 0; c < 2; ++c)
            {
                const float v = p (c == 0 ? Vol1 : Vol2);
                const float y = std::tanh (ch[c] * v * 1.3f);
                const float angle = (p (c == 0 ? Pan1 : Pan2) + 1.0f) * 0.25f * kPi;
                l += y * std::cos (angle);
                r += y * std::sin (angle);
                mono += y * 0.7f;
            }

            // Effekte
            ++sinceTap;
            if (edTap.rising (p (Tap)))
            {
                const float secs = (float) sinceTap / sr;
                if (secs > 0.05f && secs < 1.9f) tapped = secs;
                sinceTap = 0;
            }
            if (type != lastType) { if (lastType >= 0) showEffect = (int) (1.2f * sr); lastType = type; }
            if (showEffect > 0) --showEffect;

            const float fever = clampv (p (Fever) + in (IFever)[i], 0.0f, 1.0f);
            const float wet = clampv (p (Mix) + in (IMix)[i], 0.0f, 1.0f);
            float wl = 0.0f, wr = 0.0f;
            effect (type, l, r, fever, p (Fever2), sr, wl, wr);

            const float vol = p (Volume) * p (Volume) * 1.4f;
            const float yr = (r + (wr - r) * wet) * vol;
            // Mono Out: ohne Panorama
            out (OMono)[i] = std::tanh ((mono + (0.5f * (wl + wr) - mono) * wet) * vol);
            out (OStereo)[i] = std::tanh (yr);
        }
        for (int c = 0; c < 2; ++c)
            shown[c].store (showEffect > 0 ? (int) p (Type) : (int) p (Mode1 + (stereo ? 0 : c)));
        for (int s = 0; s < 2; ++s) lamp[s].store (env[s].value > 0.55f ? 1 : (env[s].stage != 0 ? -1 : 0));
    }

private:
    struct Env { float pos = 0.0f, value = 0.0f; int stage = 0, pulse = 0; EdgeDetector edge; };
    struct Filter { Svf svf; Ladder ladder; float vac = 0.0f; };

    float filter (int c, int type, float x, float cutoff, float cv, float r, float sr)
    {
        auto& f = filt[c];
        const float top = type == 1 ? 18000.0f : (type == 2 || type == 3 ? 17000.0f : (type == 7 ? 21000.0f : 16000.0f));
        const float fc = std::min (cutoff * std::exp2 (cv * 4.0f), std::min (top, 0.45f * sr));
        float lp, bp, hp, y = 0.0f;
        if (type == 0) y = f.ladder.process (x, fc, r * 1.05f, 1.0f, sr);
        else if (type == 1)
        {
            float lp12 = 0.0f;
            const float lp24 = f.ladder.process (x, fc, r, 1.6f, sr, &lp12);
            y = 0.5f * (lp12 + lp24);   // etwa 18 dB
        }
        else if (type == 2 || type == 3)
        {
            // Vactrol: Licht reagiert traege; bei Typ 3 bestimmt der zweite Regler das Ausklingen
            const float decay = type == 2 ? 0.12f + 3.9f * r * r : 0.25f;
            const float target = clampv (std::log (fc / 20.0f) / std::log (850.0f) + 0.0f, 0.0f, 1.0f);
            const float k = 1.0f - std::exp (-1.0f / ((target > f.vac ? 0.003f : decay / 4.6f) * sr));
            f.vac += (target - f.vac) * k;
            f.svf.process (x, 20.0f * std::pow (850.0f, f.vac), type == 3 ? 0.6f + r * r * 14.0f : 0.6f, sr, lp, bp, hp);
            y = lp * std::sqrt (f.vac);
        }
        else if (type == 7)
        {
            auto& line = comb[c];
            const int size = (int) line.size();
            float at = (float) combWrite - sr / std::max (25.0f, fc);
            while (at < 0.0f) at += (float) size;
            const int i0 = (int) at % size, i1 = (i0 + 1) % size;
            const float d = line[(size_t) i0] + (line[(size_t) i1] - line[(size_t) i0]) * (at - std::floor (at));
            line[(size_t) combWrite] = std::tanh (x + d * r * 0.95f);
            y = 0.6f * (x + d);
        }
        else
        {
            // Zustandsvariabel; beim Bandpass ist der zweite Regler die Bandbreite
            const float q = type == 6 ? 0.5f + (1.0f - r) * (1.0f - r) * 8.0f : 0.6f + r * r * 16.0f;
            f.svf.process (x, fc, q, sr, lp, bp, hp);
            y = type == 4 ? lp * (1.0f + r) : (type == 5 ? hp : bp);
        }
        return std::tanh (y * 0.9f);
    }

    float readLine (int c, float samples) const
    {
        const int size = (int) delay[c].size();
        float at = (float) write - samples;
        while (at < 0.0f) at += (float) size;
        const int i0 = (int) at % size, i1 = (i0 + 1) % size;
        return delay[c][(size_t) i0] + (delay[c][(size_t) i1] - delay[c][(size_t) i0]) * (at - std::floor (at));
    }

    // 0 Hall, 1 Shimmer, 2 Room, 3 Plate, 4 Spring, 5 Ping Pong, 6 Tape Echo, 7 Chorus
    void effect (int type, float l, float r, float fever, float second, float sr, float& wl, float& wr)
    {
        if (delay[0].size() < 8) return;
        float fbl = l, fbr = r;
        if (type <= 4)
        {
            const float size = type == 2 ? 0.45f * (0.5f + fever) : (type == 3 ? 0.7f : (type == 4 ? 0.9f : 1.6f));
            const float decay = type == 2 ? 0.72f : 0.6f + 0.37f * fever;
            const float a = readLine (0, 0.0297f * size * sr), b = readLine (0, 0.0437f * size * sr);
            const float c = readLine (1, 0.0371f * size * sr), d = readLine (1, 0.0533f * size * sr);
            wl = 0.6f * (a + b); wr = 0.6f * (c + d);
            const float tone = type == 3 ? 0.75f : (type == 4 ? 0.2f : 0.4f);
            damp[0] += tone * ((a - c) * 0.5f * decay - damp[0]);
            damp[1] += tone * ((b - d) * 0.5f * decay - damp[1]);
            float il = l * 0.5f, ir = r * 0.5f;
            if (type == 1)
            {
                // Shimmer: der Nachhall wird eine Oktave hoeher zurueckgefuehrt
                shim += 1.0 / (0.08 * sampleRate);
                shim -= std::floor (shim);
                const float span = 0.08f * sr, ph = (float) shim, ph2 = ph + 0.5f - std::floor (ph + 0.5f);
                const float up = readLine (0, (1.0f - ph) * span + 2.0f) * std::sin (kPi * ph)
                               + readLine (1, (1.0f - ph2) * span + 2.0f) * std::sin (kPi * ph2);
                il += up * 0.35f * second; ir += up * 0.35f * second;
            }
            else if (type == 2) { const float mid = 0.5f * (wl + wr); wl = mid + (wl - mid) * second * 2.0f; wr = mid + (wr - mid) * second * 2.0f; }
            else { hpState[0] += 0.02f * second * second * 8.0f * (il - hpState[0]); hpState[1] += 0.02f * second * second * 8.0f * (ir - hpState[1]); il -= hpState[0]; ir -= hpState[1]; }
            fbl = std::tanh (il + damp[0] + wr * 0.3f * decay);
            fbr = std::tanh (ir + damp[1] - wl * 0.3f * decay);
        }
        else if (type == 5 || type == 6)
        {
            // Ping Pong: Fever = Rueckkopplung, zweite Funktion = Teilung. Tape: Fever = Bandtempo, zweite = Rueckkopplung
            const float base = tapped > 0.0f ? tapped : 0.375f;
            const float divisions[6] = { 0.25f, 0.375f, 0.5f, 0.75f, 1.0f, 1.5f };
            const float target = (type == 5 ? base * divisions[(int) (second * 5.99f)] : 0.05f + (1.0f - fever) * 0.9f) * sr;
            time = time <= 0.0f ? target : time + (std::min (target, 1.9f * sr) - time) * 0.0004f;
            wl = readLine (0, time); wr = readLine (1, time);
            const float fb = 0.9f * (type == 5 ? fever : second);
            if (type == 5) { fbl = std::tanh (0.5f * (l + r) + wr * fb); fbr = wl * fb; }
            else
            {
                damp[0] += 0.3f * (wl - damp[0]); damp[1] += 0.3f * (wr - damp[1]);
                fbl = std::tanh (l + damp[0] * fb); fbr = std::tanh (r + damp[1] * fb);
            }
        }
        else
        {
            lfo += (0.1 + 4.0 * fever) / sampleRate;
            lfo -= std::floor (lfo);
            const float wob = std::sin (kTwoPi * (float) lfo) * 0.008f * second;
            wl = readLine (0, (0.014f + wob) * sr); wr = readLine (1, (0.014f - wob) * sr);
        }
        delay[0][(size_t) write] = fbl; delay[1][(size_t) write] = fbr;
        if (++write >= (int) delay[0].size()) write = 0;
    }

    Env env[2];
    Filter filt[2];
    std::vector<float> delay[2], comb[2];
    int write = 0, combWrite = 0, sinceTap = 0, lastType = -1, showEffect = 0;
    double lfo = 0.0, shim = 0.0;
    float time = 0.0f, tapped = 0.0f;
    float damp[2] = { 0, 0 }, hpState[2] = { 0, 0 };
    EdgeDetector edTap;
    std::array<std::atomic<int>, 2> lamp {}, shown {};
};

// ================================================================ Acid-Stepsequencer (32 HP)
class StepAcid : public SilverMod
{
    static constexpr int kSteps = 16, kPatterns = 40, kSongSlots = 16;
    struct Step { int note = 0, octave = 0; bool gate = true, accent = false, slide = false; };
    struct Pattern { std::array<Step, kSteps> steps {}; int length = 16; };

public:
    enum { Tempo, Swing, PatternNo, Ppqn, Encoder,
           Ext, BTempo, BSwing, BPattern, BSong, Clear, Save, Copy, NudgeL, NudgeR, NudgeU, NudgeD, LenDown, LenUp,
           OctDown, OctUp, Gate, Accent, Slide, SlideTime, Detach, MuteNote, MuteBar, Run, StepL, StepR, Key0 };
    enum { IRun, IClock };
    enum { OCv, OGate, OAccent, ORun, OClock };
    enum { ModeTempo, ModeSwing, ModePattern, ModeSong };

    StepAcid() : SilverMod ("x_stepacid")
    {
        addInput ("run", "Run/Stop In"); addInput ("clock", "Clock In");
        addOutput ("cv", "CV"); addOutput ("gate", "Gate"); addOutput ("accent", "Accent");
        addOutput ("runout", "Run/Stop Out"); addOutput ("clockout", "Clock Out");

        addParam (ParamInfo::knob ("tempo", "Tempo", 30.0f, 320.0f, 130.0f, "BPM", 0.0f, 1.0f));
        addParam (ParamInfo::knob ("swing", "Swing", 50.0f, 75.0f, 50.0f, "%", 0.0f, 1.0f));
        addParam (ParamInfo::knob ("pattern", "Pattern", 1.0f, (float) kPatterns, 1.0f, "", 0.0f, 1.0f));
        addParam (ParamInfo::choice ("ppqn", "Clock PPQN", { "4", "24", "48", "96" }, 0));
        addParam (ParamInfo::knob ("encoder", "Encoder (gewaehlter Wert)", -100.0f, 100.0f, 0.0f, "", 0.0f, 1.0f));
        const char* ids[] = { "ext", "mtempo", "mswing", "mpattern", "msong", "clear", "save", "copy", "nudgel", "nudger", "nudgeu", "nudged",
                              "lendown", "lenup", "octdown", "octup", "gatebtn", "accbtn", "slidebtn" };
        const char* names[] = { "Ext Clock", "Tempo", "Swing", "Pattern", "Song", "Clear", "Save", "Copy", "Nudge Left", "Nudge Right",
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
        saved = patterns;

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
        lamp (772, 167, "@unsaved"); push ("save", 772, 207); g.text (772, 231, "SAVE", 5);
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
        buttonRun = running = false; step = 0; cursor = 0; playing = 0; slot = 0; playSlot = 0;
        sinceClock = 0; period = 0.0; samplesToClock = 0.0; clockCount = 0; stepClocks = 0; barMute = false;
        cv = 0.0f; gateLeft = 0.0; sliding = false; clockPulse = 0; prev.fill (0.0f); edClock = {};
        lastEncoder = kUnset; encoderRest = 0.0f; showLength = 0; accentOn = false;
        playPattern = editParam(); fresh = true; copySource = -1; sinceStep = 0;
        updateLamps();
    }

    juce::String displayText() const override
    {
        const int v = shown.load(), kind = shownKind.load();
        const char* lead[] = { "", "E", "P", "c", "L" };
        return juce::String (lead[kind]) + juce::String (v).paddedLeft (' ', kind == 0 ? 3 : 2);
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
        const char* rest[] = { "@gate", "@acc", "@sl", "@detach", "@mn", "@mb", "@run", "@ext", "@clip", "@unsaved" };
        for (int i = 0; i < 10; ++i)
            if (key == rest[i]) return bit (38 + i);
        return 0;
    }

    juce::String getExtraState() const override
    {
        juce::String s;
        s << "m:" << mode << ";s:" << songLength;
        for (int v : song) s << "," << v;
        s << ";";
        for (int i = 0; i < kPatterns; ++i)
        {
            const auto& pat = patterns[(size_t) i];
            s << i << "=" << pat.length;
            for (const auto& st : pat.steps)
                s << "," << (st.note + 12 * ((st.octave + 2) + 5 * ((st.gate ? 1 : 0) + 2 * ((st.accent ? 1 : 0) + 2 * (st.slide ? 1 : 0)))));
            s << ";";
        }
        return s;
    }
    void setExtraState (const juce::String& state) override
    {
        for (const auto& part : juce::StringArray::fromTokens (state, ";", ""))
        {
            if (part.startsWith ("m:")) mode = juce::jlimit (0, 3, part.substring (2).getIntValue());
            else if (part.startsWith ("s:"))
            {
                const auto v = juce::StringArray::fromTokens (part.substring (2), ",", "");
                songLength = juce::jlimit (1, kSongSlots, v[0].getIntValue());
                for (int k = 0; k < kSongSlots && k + 1 < v.size(); ++k) song[(size_t) k] = juce::jlimit (0, kPatterns - 1, v[k + 1].getIntValue());
            }
            else if (part.containsChar ('='))
            {
                const int i = part.getIntValue();
                const auto v = juce::StringArray::fromTokens (part.fromFirstOccurrenceOf ("=", false, false), ",", "");
                if (i < 0 || i >= kPatterns || v.size() <= kSteps) continue;
                auto& pat = patterns[(size_t) i];
                pat.length = juce::jlimit (1, kSteps, v[0].getIntValue());
                for (int k = 0; k < kSteps; ++k)
                {
                    int x = juce::jlimit (0, 12 * 5 * 8 - 1, v[k + 1].getIntValue());
                    auto& st = pat.steps[(size_t) k];
                    st.note = x % 12; x /= 12;
                    st.octave = x % 5 - 2; x /= 5;
                    st.gate = (x & 1) != 0; st.accent = (x & 2) != 0; st.slide = (x & 4) != 0;
                }
                saved[(size_t) i] = pat;
                unsaved[(size_t) i] = false;
            }
        }
        ++version;
    }
    int getStateVersion() const override { return version.load(); }

    void process (int n) override
    {
        handleButtons();

        const bool ext = isConnected (IClock) || p (Ext) > 0.5f;
        const int clocksPerStep[4] = { 1, 6, 12, 24 };
        const int perStep = clocksPerStep[juce::jlimit (0, 3, (int) p (Ppqn))];
        const float slideK = 1.0f - std::exp (-1.0f / ((0.005f + 0.25f * p (SlideTime)) / 3.0f * (float) sampleRate));
        for (int i = 0; i < n; ++i)
        {
            // Der Taster kann ein tiefes Run-Signal ueberstimmen, ein hohes aber nicht
            setRunning (buttonRun || (isConnected (IRun) && in (IRun)[i] > 0.5f));

            // Takt: intern laeuft er auch im Stand, extern kommt er von Clock In
            bool clock = false;
            if (ext)
                clock = edClock.rising (in (IClock)[i]);
            else if (--samplesToClock <= 0.0)
            {
                clock = true;
                samplesToClock += sampleRate * 15.0 / (double) p (Tempo) / (double) perStep;
            }
            ++sinceClock;
            if (clock)
            {
                if (sinceClock > 1) period = (double) sinceClock * perStep;
                sinceClock = 0;
                clockPulse = (int) (0.002 * sampleRate) + 1;
                if (running && ++clockCount >= stepClocks) { clockCount = 0; swingWait = swingDelay(); pending = true; }
            }
            // Swing wird nach dem Takt angewandt: jeder zweite Schritt kommt spaeter
            if (pending && --swingWait <= 0.0) { pending = false; stepClocks = perStep; advance(); }
            ++sinceStep;

            cv = sliding ? cv + (target - cv) * slideK : target;
            if (gateLeft > 0.0) gateLeft -= 1.0;
            out (OCv)[i] = cv;
            out (OGate)[i] = running && gateLeft > 0.0 && ! barMute ? 1.0f : 0.0f;
            out (OAccent)[i] = running && accentOn && gateLeft > 0.0 && ! barMute ? 1.0f : 0.0f;
            out (ORun)[i] = running ? 1.0f : 0.0f;
            out (OClock)[i] = clockPulse > 0 ? 1.0f : 0.0f;
            if (clockPulse > 0) --clockPulse;
        }
        updateLamps();
    }

private:
    int editParam() const { return juce::jlimit (0, kPatterns - 1, (int) std::lround (getParam (PatternNo)) - 1); }
    bool detached() const { return getParam (Detach) > 0.5f; }
    /** Das Pattern, das die Tasten bearbeiten. */
    int editIndex() const
    {
        if (mode == ModeSong) return song[(size_t) slot];
        return running && ! detached() ? playPattern : editParam();
    }
    Pattern& editing() { return patterns[(size_t) editIndex()]; }

    double stepLength() const { return period > 0.0 ? period : sampleRate * 15.0 / (double) getParam (Tempo); }
    double swingDelay() const
    {
        const bool odd = ((playing + (fresh ? 0 : 1)) % 2) != 0;
        return odd ? ((double) getParam (Swing) - 50.0) / 50.0 * stepLength() : 0.0;
    }

    void setRunning (bool on)
    {
        if (on == running) return;
        running = on;
        if (on)
        {
            step = 0; playing = 0; playSlot = 0; fresh = true; sliding = false;
            if (! detached()) playPattern = mode == ModeSong ? song[0] : editParam();
            clockCount = 0; stepClocks = 0; pending = false;
            samplesToClock = 0.0; sinceClock = 0;
        }
        else { gateLeft = 0.0; pending = false; }
    }

    void advance()
    {
        const Step last = patterns[(size_t) playPattern].steps[(size_t) playing];
        bool newBar = fresh;
        if (fresh) fresh = false;
        else if (++step >= patterns[(size_t) playPattern].length) { step = 0; newBar = true; if (mode == ModeSong) playSlot = (playSlot + 1) % songLength; }
        if (newBar)
        {
            // Ein neu gewaehltes Pattern uebernimmt erst am Taktende
            if (! detached()) playPattern = mode == ModeSong ? song[(size_t) playSlot] : editParam();
            barMute = getParam (MuteBar) > 0.5f;
        }
        step %= patterns[(size_t) playPattern].length;
        playing = step;
        sinceStep = 0;

        // Gehaltene Taste fuellt jeden gespielten Schritt
        auto& pat = patterns[(size_t) playPattern];
        for (int k = 0; k < 13; ++k)
            if (getParam (Key0 + k) > 0.5f) writeNote (pat.steps[(size_t) playing], k, playPattern);

        const Step& s = pat.steps[(size_t) playing];
        sliding = last.slide && last.gate && gateLeft > 0.0;
        const bool audible = s.gate && getParam (MuteNote) < 0.5f;
        if (audible) { target = (float) (s.note + 12 * s.octave) / 12.0f; accentOn = s.accent; }
        // Gate etwa halbe Schrittlaenge; bei Slide bis in den naechsten Schritt
        gateLeft = audible ? stepLength() * (s.slide ? 1.6 : 0.55) : 0.0;
        if (! detached()) cursor = playing;
    }

    void touched (int index) { unsaved[(size_t) index] = true; ++version; }
    void writeNote (Step& s, int key, int index)
    {
        const int note = key % 12;
        if (s.note == note && s.gate) return;
        s.note = note;
        if (key == 12) s.octave = juce::jmin (2, s.octave + 1);
        s.gate = true;
        touched (index);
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

        if (pressed (Run)) buttonRun = ! buttonRun;
        const int modes[4] = { BTempo, BSwing, BPattern, BSong };
        for (int i = 0; i < 4; ++i)
            if (pressed (modes[i])) { mode = i; showLength = 0; ++version; }

        const float enc = getParam (Encoder);
        if (lastEncoder >= kUnset) lastEncoder = enc;   // erster Block nach dem Laden
        if (enc != lastEncoder)
        {
            const bool fine = mode == ModeTempo ? getParam (Ext) < 0.5f : mode == ModeSwing;
            encoderRest += (enc - lastEncoder) * (fine ? 1.0f : 0.125f);
            lastEncoder = enc;
            const float whole = std::trunc (encoderRest);
            if (whole != 0.0f)
            {
                encoderRest -= whole;
                if (mode == ModeSong)
                {
                    song[(size_t) slot] = juce::jlimit (0, kPatterns - 1, song[(size_t) slot] + (int) whole);
                    ++version;
                }
                else
                {
                    // Bei externem Takt stellt der Encoder unter Tempo die Aufloesung ein
                    const int which = mode == ModeTempo ? (getParam (Ext) > 0.5f ? Ppqn : Tempo) : (mode == ModeSwing ? Swing : PatternNo);
                    setParamNow (which, getParam (which) + whole);
                }
            }
            showLength = 0;
        }

        if (pressed (StepL) || pressed (StepR))
        {
            const bool forward = getParam (StepR) > 0.5f;
            if (mode == ModeSong) slot = (slot + (forward ? 1 : songLength - 1)) % songLength;
            else cursor = (cursor + (forward ? 1 : editing().length - 1)) % editing().length;
        }

        const int index = editIndex();
        auto& pat = patterns[(size_t) index];
        cursor = juce::jlimit (0, pat.length - 1, cursor);

        for (int k = 0; k < 13; ++k)
            if (pressed (Key0 + k))
            {
                // Im Lauf: erste Schritthaelfte gilt dem laufenden, zweite dem naechsten Schritt
                int at = cursor;
                if (running && ! detached() && mode != ModeSong)
                    at = (double) sinceStep < 0.5 * stepLength() ? playing : (playing + 1) % pat.length;
                writeNote (pat.steps[(size_t) at], k, index);
                if (! running)
                {
                    target = (float) (pat.steps[(size_t) at].note + 12 * pat.steps[(size_t) at].octave) / 12.0f;
                    cursor = (cursor + 1) % pat.length;
                }
            }

        auto& s = pat.steps[(size_t) cursor];
        if (pressed (OctDown)) { s.octave = juce::jmax (-2, s.octave - 1); touched (index); }
        if (pressed (OctUp))   { s.octave = juce::jmin (2, s.octave + 1); touched (index); }
        if (pressed (Gate))    { s.gate = ! s.gate; touched (index); }
        if (pressed (Accent))  { s.accent = ! s.accent; touched (index); }
        if (pressed (Slide))   { s.slide = ! s.slide; touched (index); }

        if (pressed (Save)) { saved[(size_t) index] = pat; unsaved[(size_t) index] = false; ++version; }
        if (pressed (Clear))
        {
            if (unsaved[(size_t) index]) { pat = saved[(size_t) index]; unsaved[(size_t) index] = false; }   // verwerfen
            else if (erased == index) { pat = backup; erased = -1; }                                       // zurueckholen
            else
            {
                backup = pat; erased = index;
                for (auto& st : pat.steps) st = Step { 0, 0, false, false, false };
            }
            saved[(size_t) index] = pat;
            ++version;
        }
        if (pressed (Copy))
        {
            if (copySource < 0) { copySource = index; }
            else
            {
                if (copySource != index) { pat = patterns[(size_t) copySource]; touched (index); }
                copySource = -1;
            }
        }

        const bool left = pressed (NudgeL), right = pressed (NudgeR);
        if (left || right)
        {
            if (mode == ModeSong)
                std::rotate (song.begin(), song.begin() + (left ? 1 : songLength - 1), song.begin() + songLength);
            else
                std::rotate (pat.steps.begin(), pat.steps.begin() + (left ? 1 : pat.length - 1), pat.steps.begin() + pat.length);
            if (mode == ModeSong) ++version; else touched (index);
        }
        const bool up = pressed (NudgeU), down = pressed (NudgeD);
        if (up || down)
        {
            // am hoechsten bzw. tiefsten Ton ist Schluss
            int lo = 100, hi = -100;
            for (const auto& st : pat.steps) { lo = std::min (lo, st.note + 12 * st.octave); hi = std::max (hi, st.note + 12 * st.octave); }
            if (up ? hi < 35 : lo > -24)
            {
                for (auto& st : pat.steps)
                {
                    const int v = st.note + 12 * st.octave + (up ? 1 : -1);
                    st.octave = floorDiv (v, 12);
                    st.note = floorMod (v, 12);
                }
                touched (index);
            }
        }
        const bool shorter = pressed (LenDown), longer = pressed (LenUp);
        if (shorter || longer)
        {
            if (mode == ModeSong)
            {
                songLength = juce::jlimit (1, kSongSlots, songLength + (longer ? 1 : -1));
                slot = std::min (slot, songLength - 1);
                ++version;
            }
            else { pat.length = juce::jlimit (1, kSteps, pat.length + (longer ? 1 : -1)); touched (index); }
            showLength = 1;
        }
        cursor = juce::jlimit (0, pat.length - 1, cursor);
    }

    void updateLamps()
    {
        const int index = editIndex();
        const auto& pat = patterns[(size_t) index];
        const Step& s = pat.steps[(size_t) juce::jlimit (0, kSteps - 1, cursor)];
        uint64_t bits = 0;
        auto set = [&bits] (int i, bool on) { if (on) bits |= (uint64_t) 1 << i; };
        set (s.note, s.gate);
        set (13 + (mode == ModeSong ? slot : cursor), true);
        if (running) set (13 + (mode == ModeSong ? playSlot : playing), true);
        set (29 + s.octave + 2, true);
        set (34 + mode, true);
        const bool flags[] = { s.gate, s.accent, s.slide, detached(), getParam (MuteNote) > 0.5f, getParam (MuteBar) > 0.5f,
                               running, getParam (Ext) > 0.5f || isConnected (IClock), copySource >= 0, unsaved[(size_t) index] };
        for (int i = 0; i < 10; ++i) set (38 + i, flags[i]);
        lamps.store (bits);

        int value = 0, kind = 0;
        if (showLength != 0) { value = mode == ModeSong ? songLength : pat.length; kind = 4; }
        else if (mode == ModeTempo)
        {
            const bool ext = getParam (Ext) > 0.5f || isConnected (IClock);
            const int ppqn[4] = { 4, 24, 48, 96 };
            value = ext ? ppqn[juce::jlimit (0, 3, (int) getParam (Ppqn))] : (int) std::lround (getParam (Tempo));
            kind = ext ? 3 : 0;
        }
        else if (mode == ModeSwing) value = (int) std::lround (getParam (Swing));
        else { value = index + 1; kind = running && ! detached() ? 2 : 1; }
        shown.store (value);
        shownKind.store (kind);
    }

    std::array<Pattern, kPatterns> patterns {}, saved {};
    std::array<bool, kPatterns> unsaved {};
    std::array<int, kSongSlots> song {};
    Pattern backup;
    int erased = -1, copySource = -1, songLength = 1, slot = 0, playSlot = 0, playPattern = 0;
    bool buttonRun = false, running = false, sliding = false, accentOn = false, fresh = true, pending = false, barMute = false;
    int step = 0, cursor = 0, playing = 0, mode = ModeTempo, showLength = 0, clockPulse = 0, clockCount = 0, stepClocks = 0;
    long sinceClock = 0, sinceStep = 0;
    double samplesToClock = 0.0, swingWait = 0.0, period = 0.0, gateLeft = 0.0;
    static constexpr float kUnset = 1.0e9f;
    float cv = 0.0f, target = 0.0f, lastEncoder = kUnset, encoderRest = 0.0f;
    std::array<float, Key0 + 13> prev {};
    EdgeDetector edClock;
    std::atomic<uint64_t> lamps { 0 };
    std::atomic<int> shown { 130 }, shownKind { 0 }, version { 0 };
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
