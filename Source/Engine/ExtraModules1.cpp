/*
    Weitere Module (Paket 1): Filter/Oszillator-Paare im Ost-Stil, MIDI-Interfaces, Kick-Stimmen, Effekte.
    Nur die Anordnung der Bedienelemente folgt Vorbildern; Grafik, Namen und DSP sind eigene.
*/
#include "ModuleFactory.h"
#include "Dsp.h"
#include "DspBlocks.h"
#include "PanelHelpers.h"

#include <vector>

namespace mod
{
namespace
{
using namespace blocks;
using namespace panels;

constexpr uint32_t kBlack = 0xff222226, kOrange = 0xffff7a2a, kWhite = 0xfff2f2f4, kRed = 0xffd8252c, kBlue = 0xff1f7fc0;

struct PanelMod : public Module
{
    using Module::Module;
    const PanelLayout* customPanel() const override { return &panel; }
    PanelLayout panel;
};

inline ParamInfo k01 (const juce::String& id, const juce::String& name, float def) { return ParamInfo::knob (id, name, 0.0f, 1.0f, def); }
inline ParamInfo offOn (const juce::String& id, const juce::String& name) { return ParamInfo::choice (id, name, { "Off", "On" }, 0); }

inline void box (Abs& a, int x0, int x1, int y0, int y1)
{
    a.hline (x0, x1, y0); a.hline (x0, x1, y1); a.vline (x0, y0, y1); a.vline (x1, y0, y1);
}

// ================================================================ Polivox VCO (zwei Frontplatten)
class PolivoxVco : public PanelMod
{
public:
    enum { PCoarse, PFine, POct, PCv1, PWidth, PFm, PPwCv };

    explicit PolivoxVco (bool b) : PanelMod (b ? "x_pvco_b" : "x_pvco_a")
    {
        addInput ("cv1", "CV 1"); addInput ("cv2", "CV 2 (1V/Oct)"); addInput ("fm", "FM"); addInput ("sync", "Sync"); addInput ("pwcv", "PW CV");
        addOutput ("saw", "Saw"); addOutput ("tri", "Tri"); addOutput ("pulse", "Pulse");
        addParam (ParamInfo::knob ("coarse", "Coarse", -4.0f, 4.0f, 0.0f, "oct"));
        addParam (ParamInfo::knob ("fine", "Fine", -1.0f, 1.0f, 0.0f, "st"));
        addParam (ParamInfo::choice ("oct", "Octave", { "+1", "0", "-1" }, 1));
        addParam (ParamInfo::knob ("cv1amt", "CV 1 Amount", -1.0f, 1.0f, 0.0f));
        addParam (k01 ("width", "Pulse Width", 0.5f));
        addParam (ParamInfo::knob ("fmamt", "FM Amount", 0.0f, 1.0f, 0.0f));
        addParam (ParamInfo::knob ("pwamt", "PW CV Amount", -1.0f, 1.0f, 0.0f));

        Abs a (panel, 12, 2);

        panel.dials = 1;
        a.text (180, 46, b ? "POLIVOX - VCO II" : "POLIVOX VCO", 14);
        const int d = b ? -10 : 0;
        a.knob ("coarse", b ? 80 : 85, 154 + d / 2, 108, kBlack, kOrange); a.text (90, 232, "COARSE TUNE", 7);
        a.knob ("fine", 233, 134 + d / 2, b ? 50 : 64, kBlack, kOrange); a.text (233, 190, "FINE", 7);
        a.lever ("oct", 320, 108, 160); a.text (346, 110, "+1", 6); a.text (346, 158, "-1", 6); a.text (320, 190, "OCTAVE", 6);
        a.knob ("cv1amt", 286, b ? 262 : 264, 64, kBlack, kOrange);
        a.text (44, b ? 248 : 296, "CV I", 7); a.in ("cv1", 44, b ? 279 : 326); a.hline (68, 220, b ? 279 : 290);
        a.text (44, 356, "CV II", 7); a.in ("cv2", 44, b ? 376 : 384);
        a.knob ("width", 288, 384, 90, kBlack, kOrange); a.text (290, 446, "PULSE WIDTH", 7);
        a.text (44, b ? 508 : 510, b ? "PW MOD" : "FM", 7); a.in ("fm", 44, 476);
        a.knob ("fmamt", 286, b ? 506 : 501, 62, kBlack, kOrange); a.hline (68, 250, 476);
        a.text (44, 572, "SYNC", 7); a.in ("sync", 44, 540);
        a.knob ("pwamt", b ? 134 : 145, 572, 62, kBlack, kOrange);
        a.in ("pwcv", 285, 586); a.text (285, 620, "PW CV", 7);
        box (a, 30, 330, 640, 708);
        a.out ("saw", 75, 667); a.out ("tri", 175, 667); a.out ("pulse", 278, 667);
        a.text (75, 695, "SAW", 6); a.text (175, 695, "TRI", 6); a.text (278, 695, "PULSE", 6);
        a.text (180, 738, "OSCILLATOR", 8);
    }
    void reset() override { v.reset(); sync = {}; }
    void process (int n) override
    {
        const float base = p (PCoarse) + p (PFine) / 12.0f + (float) (1 - (int) p (POct));
        // bei Variante B moduliert die dritte Buchse die Pulsbreite statt der Frequenz
        const bool pwmJack = typeId == "x_pvco_b";
        for (int i = 0; i < n; ++i)
        {
            const float fm = in (2)[i] * p (PFm);
            float cv = base + in (0)[i] * p (PCv1) + in (1)[i];
            if (! pwmJack) cv += fm;
            const float pw = 0.5f + (p (PWidth) - 0.5f) * 0.9f + in (4)[i] * p (PPwCv) * 0.4f + (pwmJack ? fm * 0.4f : 0.0f);
            float s, t, w, q;
            v.tick (octToHz (cv), sampleRate, pw, sync.rising (in (3)[i]), s, t, w, q);
            out (0)[i] = w; out (1)[i] = t; out (2)[i] = q;
        }
    }
private:
    Vco v; EdgeDetector sync;
};

// ================================================================ Polivox VCF (zwei Frontplatten)
class PolivoxVcf : public PanelMod
{
public:
    explicit PolivoxVcf (bool b) : PanelMod (b ? "x_pvcf_b" : "x_pvcf_a")
    {
        addInput ("cv1", "CV 1"); addInput ("cv2", "CV 2"); addInput ("in1", "In 1"); addInput ("in2", "In 2");
        addOutput ("lp", "Low Pass"); addOutput ("bp", "Band Pass");
        addParam (k01 ("cutoff", "Cutoff", 0.6f));
        addParam (ParamInfo::knob ("cvamt", "CV 1 Amount", -1.0f, 1.0f, 0.5f));
        addParam (k01 ("res", "Resonance", 0.3f));
        addParam (k01 ("mix1", "Mix 1", 0.8f));
        addParam (k01 ("mix2", "Mix 2", 0.0f));

        Abs a (panel, 10, 2);

        panel.dials = 1;
        a.text (150, 46, b ? "POLIVOX - VCF II" : "POLIVOX VCF", 13);
        a.knob ("cutoff", 82, 151, 110, kBlack, kOrange); a.text (90, 232, "CUTOFF", 7);
        a.knob ("cvamt", b ? 232 : 238, b ? 181 : 176, 62, kBlack, kOrange);
        a.text (84, 281, "CV I", 7); a.in ("cv1", 42, 281);
        a.text (84, 372, "CV II", 7); a.in ("cv2", 42, 373);
        a.knob ("res", 218, 348, 86, kBlack, kOrange); a.text (218, 420, "RESONANCE", 7);
        a.hline (10, 290, 448);
        a.text (185, b ? 470 : 468, "MIXER", 8);
        a.in ("in1", 42, b ? 466 : 481); a.in ("in2", 42, b ? 551 : 548);
        a.knob ("mix1", b ? 134 : 142, b ? 531 : 534, 64, kBlack, kOrange);
        a.knob ("mix2", b ? 237 : 232, b ? 531 : 534, 64, kBlack, kOrange);
        box (a, 30, 270, 622, 700);
        a.out ("lp", 74, 654); a.out ("bp", 212, 654); a.text (74, 684, "LP", 7); a.text (212, 684, "BP", 7);
        a.text (150, 738, "FILTER", 8);
    }
    void reset() override { s1 = s2 = 0.0f; }
    void process (int n) override
    {
        const float res = p (2);
        for (int i = 0; i < n; ++i)
        {
            const float oct = p (0) * 10.0f + in (0)[i] * p (1) * 3.0f + in (1)[i];
            const float fc = clampv (16.0f * std::exp2 (oct), 16.0f, 0.22f * (float) sampleRate);
            const float x = in (2)[i] * p (3) + in (3)[i] * p (4) + rng.white() * 1.0e-4f;
            // zwei Integratoren mit Saettigung: rauer, bis zur Selbstoszillation
            const float g = std::sin (kPi * fc / (2.0f * (float) sampleRate)) * 2.0f;
            const float damp = 1.6f * (1.0f - res) - 0.08f * res;
            for (int os = 0; os < 2; ++os)
            {
                const float hp = x - s2 - damp * s1;
                s1 = std::tanh (s1 + g * hp);
                s2 = clampv (s2 + g * s1, -2.0f, 2.0f);
            }
            out (0)[i] = std::tanh (s2);
            out (1)[i] = s1;
        }
    }
private:
    float s1 = 0.0f, s2 = 0.0f; Rng rng;
};

// ================================================================ gemeinsame MIDI-Auswertung
struct MidiCore
{
    int stack[32] {}; int count = 0;
    int note = 60; float vel = 0.0f, mod = 0.0f, cc = 0.0f, bend = 0.0f;
    bool gate = false, run = false;
    int trig = 0, resetPulse = 0, clockPulse = 0, sixteenth = 0, ticks = 0;
    int ccNumber = 74; bool learning = false;

    void reset() { const int keep = ccNumber; *this = {}; ccNumber = keep; }
    void release (int n)
    {
        for (int i = 0; i < count; ++i)
            if (stack[i] == n) { for (int j = i; j + 1 < count; ++j) stack[j] = stack[j + 1]; --count; break; }
        if (count > 0) note = stack[count - 1];
        gate = count > 0;
    }
    void handle (const uint8_t* d, int bytes, double sr)
    {
        const int pulse = (int) (0.005 * sr) + 1;
        const uint8_t st = d[0];
        if (st == 0xF8)
        {
            clockPulse = (int) (0.002 * sr) + 1;
            if (ticks % 6 == 0) sixteenth = pulse;
            ++ticks;
            return;
        }
        if (st == 0xFA) { run = true; resetPulse = pulse; ticks = 0; return; }
        if (st == 0xFB) { run = true; return; }
        if (st == 0xFC) { run = false; return; }
        if (bytes < 2) return;
        const int type = st & 0xF0, d1 = d[1], d2 = bytes > 2 ? d[2] : 0;
        if (type == 0x90 && d2 > 0)
        {
            release (d1);
            if (count == 32) release (stack[0]);
            stack[count++] = d1; note = d1; gate = true; vel = (float) d2 / 127.0f; trig = pulse;
        }
        else if (type == 0x80 || type == 0x90) release (d1);
        else if (type == 0xB0)
        {
            if (d1 == 1) mod = (float) d2 / 127.0f;
            if (learning && d1 != 1) { ccNumber = d1; learning = false; }
            if (d1 == ccNumber) cc = (float) d2 / 127.0f;
            if (d1 == 123 || d1 == 120) { count = 0; gate = false; }
        }
        else if (type == 0xE0) bend = (float) (((d2 << 7) | d1) - 8192) / 8192.0f;
    }
    float pitch() const { return (float) (note - 60) / 12.0f + bend / 6.0f; }
};

struct MidiModule : public PanelMod
{
    using PanelMod::PanelMod;
    MidiCore core;
    void reset() override { core.reset(); }

    /** Ruft f(i) je Sample auf, nachdem faellige Ereignisse verarbeitet wurden. */
    template <typename F>
    void run (int n, F&& f)
    {
        struct Ev { int pos; uint8_t d[3]; int bytes; };
        std::array<Ev, 96> ev;
        int num = 0, next = 0;
        if (ctx != nullptr && ctx->midi != nullptr)
            for (const auto m : *ctx->midi)
            {
                const int pos = m.samplePosition - ctx->blockStart;
                if (pos < 0 || pos >= n || m.numBytes < 1 || num >= (int) ev.size()) continue;
                ev[(size_t) num++] = { pos, { m.data[0], m.numBytes > 1 ? m.data[1] : (uint8_t) 0, m.numBytes > 2 ? m.data[2] : (uint8_t) 0 },
                                       juce::jmin (m.numBytes, 3) };
            }
        for (int i = 0; i < n; ++i)
        {
            for (; next < num && ev[(size_t) next].pos <= i; ++next)
                core.handle (ev[(size_t) next].d, ev[(size_t) next].bytes, sampleRate);
            f (i);
            if (core.trig > 0) --core.trig;
            if (core.resetPulse > 0) --core.resetPulse;
            if (core.clockPulse > 0) --core.clockPulse;
            if (core.sixteenth > 0) --core.sixteenth;
        }
    }
};

// ---------------------------------------------------------------- MIDI-CV A (10 HP)
class MidiA : public MidiModule
{
public:
    MidiA() : MidiModule ("x_midi_a")
    {
        addOutput ("clock", "Clock"); addOutput ("reset", "Reset"); addOutput ("gate", "Gate");
        addOutput ("cv1", "CV 1 (Pitch)"); addOutput ("cv2", "CV 2 (Velocity)");
        addParam (offOn ("down", "Octave -")); addParam (offOn ("up", "Octave +"));
        addParam (offOn ("panic", "Panic")); addParam (ParamInfo::choice ("retrig", "Retrigger", { "Off", "On" }, 0));

        Abs a (panel, 10, 2);

        panel.dials = 1;
        a.text (150, 24, "MIDI-CV A", 11); a.text (150, 56, "USB / MIDI to CV / Gate / Sync", 7);
        box (a, 42, 260, 92, 190); a.text (150, 141, "MIDI", 18);
        const int bx[4] = { 37, 112, 187, 262 };
        const char* bl[4] = { "OCT -", "OCT +", "PANIC", "RETRIG" };
        const char* ids[4] = { "down", "up", "panic", "retrig" };
        for (int k = 0; k < 4; ++k) { a.text (bx[k], 278, bl[k], 6); a.button (ids[k], bx[k], 336, 46, k < 3, 0xff55555a); }
        a.out ("clock", 34, 426); a.text (92, 426, "Clock", 7);
        a.out ("reset", 34, 501); a.text (92, 501, "Reset", 7);
        a.out ("gate", 34, 576); a.text (92, 576, "Gate", 7);
        a.out ("cv1", 34, 654); a.out ("cv2", 110, 654); a.text (34, 694, "CV1", 7); a.text (110, 694, "CV2", 7);
        a.text (222, 430, "USB", 7); a.text (222, 520, "MIDI IN", 7); a.text (222, 620, "from host", 7);
        a.text (150, 738, "INTERFACE", 8);
    }
    void reset() override { MidiModule::reset(); shift = 0; up = {}; down = {}; panic = {}; }
    void process (int n) override
    {
        if (down.rising (p (0))) shift = std::max (-3, shift - 1);
        if (up.rising (p (1))) shift = std::min (3, shift + 1);
        if (panic.rising (p (2))) { core.count = 0; core.gate = false; shift = 0; }
        const bool retrig = p (3) > 0.5f;
        run (n, [&] (int i)
        {
            out (0)[i] = core.clockPulse > 0 ? 1.0f : 0.0f;
            out (1)[i] = core.resetPulse > 0 ? 1.0f : 0.0f;
            out (2)[i] = core.gate && ! (retrig && core.trig > 0 && core.count > 1) ? 1.0f : 0.0f;
            out (3)[i] = core.pitch() + (float) shift;
            out (4)[i] = core.vel;
        });
    }
private:
    int shift = 0; EdgeDetector up, down, panic;
};

// ---------------------------------------------------------------- MIDI-CV B (6 HP)
class MidiB : public MidiModule
{
public:
    MidiB() : MidiModule ("x_midi_b")
    {
        const char* ids[10] = { "s16", "clk", "run", "reset", "pitch", "mod", "vel", "cc", "gate", "trig" };
        const char* names[10] = { "1/16", "CLK", "RUN", "RESET", "PITCH", "MOD", "VEL", "CC", "GATE", "TRIG" };
        for (int k = 0; k < 10; ++k) addOutput (ids[k], names[k]);
        addParam (offOn ("learn", "Learn CC")); addParam (offOn ("panic", "Panic"));

        Abs a (panel, 6, 2);

        panel.dials = 1;
        a.text (90, 36, "MIDI-CV B", 9); a.text (60, 120, "MIDI / USB", 7);
        a.button ("learn", 135, 133, 34, true, kRed); a.text (135, 164, "LEARN CC", 6);
        a.button ("panic", 135, 196, 34, true, kBlue); a.text (135, 228, "PANIC", 6);
        const int ry[5] = { 301, 403, 484, 568, 668 };
        for (int r = 0; r < 5; ++r)
            for (int c = 0; c < 2; ++c)
            {
                const int k = r * 2 + c, x = c == 0 ? 47 : 130;
                a.out (ids[k], x, ry[r]); a.text (x, ry[r] + 35, names[k], 7);
            }
        a.text (90, 738, "INTERFACE", 7);
    }
    void reset() override { MidiModule::reset(); learn = {}; panic = {}; }
    void process (int n) override
    {
        if (learn.rising (p (0))) core.learning = true;
        if (panic.rising (p (1))) { core.count = 0; core.gate = false; }
        run (n, [&] (int i)
        {
            const float v[10] = { core.sixteenth > 0 ? 1.0f : 0.0f, core.clockPulse > 0 ? 1.0f : 0.0f, core.run ? 1.0f : 0.0f,
                                  core.resetPulse > 0 ? 1.0f : 0.0f, core.pitch(), core.mod, core.vel, core.cc,
                                  core.gate ? 1.0f : 0.0f, core.trig > 0 ? 1.0f : 0.0f };
            for (int k = 0; k < 10; ++k) out (k)[i] = v[k];
        });
    }
private:
    EdgeDetector learn, panic;
};

// ---------------------------------------------------------------- MIDI-CV C (6 HP)
class MidiC : public MidiModule
{
public:
    MidiC() : MidiModule ("x_midi_c")
    {
        addOutput ("cv1", "CV (Pitch)"); addOutput ("trig1", "V-Trig");
        addOutput ("cv2", "CV (Velocity)"); addOutput ("trig2", "S-Trig");
        addParam (ParamInfo::choice ("mode", "Trig Mode", { "V-Trig", "Both", "S-Trig" }, 1));

        Abs a (panel, 6, 3);

        panel.dials = 1;
        a.text (90, 48, "MIDI-CV", 10);
        a.text (90, 140, "USB", 7); box (a, 60, 120, 158, 210);
        a.text (90, 265, "MIDI IN", 7); a.text (90, 320, "from host", 7);
        a.text (51, 492, "CV", 7); a.out ("cv1", 51, 528); a.text (124, 492, "TRIG", 7); a.out ("trig1", 124, 528);
        a.text (44, 590, "TRIG", 6); a.text (44, 608, "MODE", 6);
        a.lever ("mode", 125, 576, 626); a.text (158, 578, "V", 6); a.text (160, 602, "BOTH", 5); a.text (158, 624, "S", 6);
        a.text (51, 646, "CV", 7); a.out ("cv2", 51, 676); a.text (124, 646, "TRIG", 7); a.out ("trig2", 124, 676);
        a.text (90, 738, "INTERFACE", 7);
    }
    void process (int n) override
    {
        const int m = (int) p (0);
        run (n, [&] (int i)
        {
            const float g = core.gate ? 1.0f : 0.0f;
            out (0)[i] = core.pitch();
            out (1)[i] = m != 2 ? g : 0.0f;
            out (2)[i] = core.vel;
            out (3)[i] = m != 0 ? g : 0.0f;
        });
    }
};

// ================================================================ Kick-Stimme
struct KickVoice
{
    double ph = 0.0; float t = 100.0f, vel = 1.0f, lp = 0.0f; Rng rng;

    struct Set { float length, sustain, attack, pitch, curve, trsDecay, trsTone, color, fx; int mode; };

    void reset() { ph = 0.0; t = 100.0f; lp = 0.0f; }
    void hit (float velocity) { t = 0.0f; ph = 0.0; vel = velocity; }

    float process (const Set& s, double sr)
    {
        if (t > 8.0f) return 0.0f;
        static const float base[4] = { 48.0f, 56.0f, 62.0f, 110.0f }, sweep[4] = { 3.0f, 5.0f, 8.0f, 1.5f };
        const float f0 = base[s.mode] * std::exp2 ((s.pitch - 0.5f) * 2.0f);
        const float f = f0 * (1.0f + sweep[s.mode] * std::exp (-t / (0.008f + 0.09f * s.curve)));
        ph += f / sr; ph -= std::floor (ph);
        const float hold = 0.01f + s.sustain * 0.25f, dec = 0.04f + s.length * s.length * 1.2f;
        float env = t < hold ? 1.0f : std::exp (-(t - hold) * 4.6f / dec);
        const float att = 0.0005f + s.attack * s.attack * 0.05f;
        env *= std::min (1.0f, t / att);
        float y = std::sin (kTwoPi * (float) ph);
        const float drive = 1.0f + s.color * s.color * 8.0f;
        y = std::tanh (y * drive) / std::tanh (drive);
        const float w = rng.white();
        lp += (w - lp) * (0.02f + 0.9f * s.trsTone);
        y = y * env + lp * std::exp (-t / (0.001f + s.trsDecay * 0.05f)) * 0.5f;
        if (s.fx > 0.0f) { const float g = 1.0f + s.fx * 6.0f; y = y * (1.0f - s.fx) + std::sin (y * g) * s.fx; }
        t += (float) (1.0 / sr);
        return y * vel;
    }
};

class KickVoiceModule : public PanelMod
{
public:
    enum { PLength, PSustain, PAttack, PPitch, PCurve, PTrsDec, PColor, PFx, PTrsTone, PFunc, PAtLen, PAtAtt, PAtPitch, PAtColor, PHit };

    KickVoiceModule() : PanelMod ("x_kick")
    {
        const char* ins[13] = { "len", "att", "sus", "hit", "pitch", "curve", "color", "trsdec", "tone", "func", "vel", "fxcv", "" };
        for (int k = 0; k < 12; ++k) addInput (ins[k], juce::String (ins[k]).toUpperCase(), k == 10 ? 1.0f : 0.0f);
        addOutput ("outl", "Out"); addOutput ("outr", "Out");
        addParam (k01 ("length", "Length", 0.5f)); addParam (k01 ("sustain", "Sustain", 0.2f)); addParam (k01 ("attack", "Attack", 0.0f));
        addParam (k01 ("pitch", "Pitch", 0.5f)); addParam (k01 ("curve", "Curve", 0.3f)); addParam (k01 ("trsdecay", "Transient Decay", 0.2f));
        addParam (k01 ("color", "Color", 0.2f)); addParam (k01 ("fx", "FX", 0.0f)); addParam (k01 ("trstone", "Transient Tone", 0.5f));
        addParam (ParamInfo::choice ("function", "Function", { "Deep", "Punch", "Hard", "Tom" }, 0));
        for (const char* id : { "atlen", "atatt", "atpitch", "atcolor" }) addParam (ParamInfo::knob (id, "CV Amount", -1.0f, 1.0f, 0.5f));
        addParam (offOn ("hitbtn", "Hit"));

        Abs a (panel, 18, 3);

        panel.dials = 1;
        a.text (450, 80, "KICK", 22); a.text (450, 120, "VOICE", 10);
        const int xs[3] = { 54, 183, 312 }, ys[3] = { 104, 236, 366 };
        const char* ids[9] = { "length", "sustain", "attack", "pitch", "curve", "trsdecay", "color", "fx", "trstone" };
        const char* names[9] = { "LENGTH", "SUSTAIN", "ATTACK", "PITCH", "CURVE", "TRS DECAY", "COLOR", "FX", "TRS TONE" };
        for (int k = 0; k < 9; ++k)
        {
            a.knob (ids[k], xs[k % 3], ys[k / 3], 92, kWhite);
            a.text (xs[k % 3], ys[k / 3] + 62, names[k], 7);
        }
        a.rotary ("function", 455, 296, 100, kBlack); a.text (455, 370, "FUNCTION", 7);
        a.knob ("atlen", 54, 481, 40, kBlack); a.knob ("atatt", 163, 481, 40, kBlack);
        a.knob ("atpitch", 375, 481, 40, kBlack); a.knob ("atcolor", 482, 481, 40, kBlack);
        a.button ("hitbtn", 268, 501, 36, true, kWhite); a.text (268, 470, "HIT", 7);
        const int jx[7] = { 42, 117, 192, 268, 343, 419, 494 };
        const char* r1[7] = { "len", "att", "sus", "hit", "pitch", "curve", "color" };
        const char* n1[7] = { "LENGTH", "ATTACK", "SUSTAIN", "HIT", "PITCH", "CURVE", "COLOR" };
        for (int k = 0; k < 7; ++k) { a.in (r1[k], jx[k], 573); a.text (jx[k], 540, n1[k], 6); }
        const char* r2[5] = { "trsdec", "tone", "func", "vel", "fxcv" };
        const char* n2[5] = { "TRS DECAY", "TONE", "FUNCTION", "VELOCITY", "FX" };
        for (int k = 0; k < 5; ++k) { a.in (r2[k], jx[k], 656); a.text (jx[k], 620, n2[k], 6); }
        a.out ("outl", 419, 656); a.out ("outr", 494, 656); a.text (456, 620, "OUT", 7);
    }
    void reset() override { v.reset(); trig = {}; btn = {}; }
    void process (int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            auto c = [] (float x) { return clampv (x, 0.0f, 1.0f); };
            KickVoice::Set s;
            s.length = c (p (PLength) + in (0)[i] * p (PAtLen));
            s.attack = c (p (PAttack) + in (1)[i] * p (PAtAtt));
            s.sustain = c (p (PSustain) + in (2)[i]);
            s.pitch = p (PPitch) + in (4)[i] * p (PAtPitch);
            s.curve = c (p (PCurve) + in (5)[i]);
            s.color = c (p (PColor) + in (6)[i] * p (PAtColor));
            s.trsDecay = c (p (PTrsDec) + in (7)[i]);
            s.trsTone = c (p (PTrsTone) + in (8)[i]);
            s.fx = c (p (PFx) + in (11)[i]);
            s.mode = (int) clampv (p (PFunc) + in (9)[i] * 3.0f, 0.0f, 3.0f);
            const bool t = trig.rising (in (3)[i]), b = btn.rising (p (PHit));
            if (t || b) v.hit (clampv (in (10)[i], 0.0f, 1.0f));
            out (0)[i] = out (1)[i] = v.process (s, sampleRate) * 0.9f;
        }
    }
private:
    KickVoice v; EdgeDetector trig, btn;
};

// ---------------------------------------------------------------- Kick Groove (10 HP): Wiederholungen im Takt
class KickGroove : public PanelMod
{
public:
    enum { PTap2, PTap3, PTap4, PLength, PPitch, PFx, PColor, PVol, PAtFx, PAtColor };

    KickGroove() : PanelMod ("x_kickgroove")
    {
        addInput ("fxcv", "FX"); addInput ("clock", "Clock"); addInput ("colorcv", "Color"); addInput ("volcv", "Vol");
        addInput ("lencv", "Length"); addInput ("pitchcv", "Pitch"); addInput ("trig", "Taps In");
        addOutput ("out", "Taps Out");
        addParam (k01 ("tap2", "Tap 2", 0.6f)); addParam (k01 ("tap3", "Tap 3", 0.0f)); addParam (k01 ("tap4", "Tap 4", 0.3f));
        addParam (k01 ("length", "Length", 0.25f)); addParam (k01 ("pitch", "Pitch", 0.6f)); addParam (k01 ("fx", "FX", 0.0f));
        addParam (k01 ("color", "Color", 0.2f)); addParam (k01 ("vol", "Volume", 0.8f));
        addParam (ParamInfo::knob ("atfx", "FX CV", -1.0f, 1.0f, 0.5f)); addParam (ParamInfo::knob ("atcolor", "Color CV", -1.0f, 1.0f, 0.5f));

        Abs a (panel, 10, 3);

        panel.dials = 1;
        a.text (150, 40, "KICK GROOVE", 10);
        a.knob ("tap2", 45, 106, 70, kWhite); a.knob ("tap3", 147, 106, 70, kWhite); a.knob ("tap4", 252, 106, 70, kWhite);
        a.text (78, 146, "2", 7); a.text (180, 146, "3", 7); a.text (262, 156, "4  TAPS", 7);
        a.knob ("length", 54, 226, 92, kWhite); a.knob ("pitch", 170, 226, 92, kWhite);
        a.text (54, 288, "LENGTH", 7); a.text (170, 288, "PITCH", 7);
        a.knob ("fx", 54, 363, 92, kWhite); a.knob ("color", 170, 363, 92, kWhite);
        a.text (54, 425, "FX", 7); a.text (170, 425, "COLOR", 7);
        a.fader ("vol", 257, 195, 470); a.text (257, 494, "VOL", 7);
        a.knob ("atfx", 54, 488, 42, kBlack); a.knob ("atcolor", 170, 488, 42, kBlack);
        const int jx[4] = { 39, 112, 184, 258 };
        const char* r1[4] = { "fxcv", "clock", "colorcv", "volcv" }; const char* n1[4] = { "FX", "CLOCK", "COLOR", "VOL" };
        const char* r2[3] = { "lencv", "pitchcv", "trig" }; const char* n2[3] = { "LENGTH", "PITCH", "TAPS" };
        for (int k = 0; k < 4; ++k) { a.in (r1[k], jx[k], 573); a.text (jx[k], 540, n1[k], 6); }
        for (int k = 0; k < 3; ++k) { a.in (r2[k], jx[k], 656); a.text (jx[k], 620, n2[k], 6); }
        a.out ("out", 258, 656); a.text (258, 620, "OUT", 7);
    }
    void reset() override { v.reset(); clk = {}; trig = {}; step = 99; }
    void process (int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            auto c = [] (float x) { return clampv (x, 0.0f, 1.0f); };
            const bool t = trig.rising (in (6)[i]), k = clk.rising (in (1)[i]);
            if (t) { step = 0; v.hit (1.0f); }
            else if (k && step < 3)
            {
                ++step;
                const float lv = p (PTap2 + step - 1);
                if (lv > 0.01f) v.hit (lv);
            }
            KickVoice::Set s { c (p (PLength) + in (4)[i]), 0.1f, 0.0f, p (PPitch) + in (5)[i], 0.3f, 0.2f, 0.5f,
                               c (p (PColor) + in (2)[i] * p (PAtColor)), c (p (PFx) + in (0)[i] * p (PAtFx)), 1 };
            out (0)[i] = v.process (s, sampleRate) * c (p (PVol) + in (3)[i]);
        }
    }
private:
    KickVoice v; EdgeDetector clk, trig; int step = 99;
};

// ---------------------------------------------------------------- Kick Performer (8 HP): Ducking, FX, Mute
class KickPerformer : public PanelMod
{
public:
    KickPerformer() : PanelMod ("x_kickperf")
    {
        addInput ("duck", "Duck"); addInput ("fxcv", "FX"); addInput ("oncv", "On/Off"); addInput ("in", "In"); addInput ("volcv", "Vol");
        addOutput ("out", "Out");
        addParam (k01 ("duckamt", "Duck", 0.5f)); addParam (k01 ("fx", "FX", 0.0f));
        addParam (ParamInfo::choice ("on", "Channel", { "On", "Off" }, 0)); addParam (k01 ("vol", "Volume", 0.8f));

        Abs a (panel, 8, 3);

        panel.dials = 1;
        a.text (120, 40, "PERFORMER", 10);
        a.knob ("duckamt", 70, 156, 95, kWhite); a.text (70, 222, "DUCK", 7);
        a.knob ("fx", 70, 306, 95, kWhite); a.text (70, 372, "FX", 7);
        a.button ("on", 70, 461, 38, false, kWhite); a.text (70, 494, "ON / OFF", 7);
        a.fader ("vol", 182, 90, 470); a.text (182, 494, "VOL", 7);
        const int jx[3] = { 42, 117, 192 };
        a.in ("duck", jx[0], 573); a.text (jx[0], 540, "DUCK", 6); a.in ("fxcv", jx[1], 573); a.text (jx[1], 540, "FX", 6);
        a.in ("oncv", jx[2], 573); a.text (jx[2], 540, "ON/OFF", 6);
        a.in ("in", jx[0], 656); a.text (jx[0], 620, "IN", 6); a.out ("out", jx[1], 656); a.text (jx[1], 620, "OUT", 6);
        a.in ("volcv", jx[2], 656); a.text (jx[2], 620, "VOL", 6);
    }
    void reset() override { env = 0.0f; g = 0.0f; lp = 0.0f; }
    void process (int n) override
    {
        const float rel = std::exp (-1.0f / (0.12f * (float) sampleRate));
        for (int i = 0; i < n; ++i)
        {
            env = std::max (std::min (1.0f, std::abs (in (0)[i])), env * rel);
            const bool on = (p (2) < 0.5f) != (in (2)[i] > 0.5f);
            g += ((on ? 1.0f : 0.0f) - g) * 0.01f;
            const float fx = clampv (p (1) + in (1)[i], 0.0f, 1.0f);
            float x = in (3)[i];
            lp += (x - lp) * (1.0f - 0.97f * fx);
            x = std::tanh (lp * (1.0f + fx * 3.0f));
            out (0)[i] = x * g * (1.0f - env * p (0)) * clampv (p (3) + in (4)[i], 0.0f, 1.0f);
        }
    }
private:
    float env = 0.0f, g = 0.0f, lp = 0.0f;
};

// ================================================================ Distortion Matrix (14 HP)
class Distortion : public PanelMod
{
public:
    enum { PGain, PMod, PLpfIn, PXover, PBias, PLpfOut, PType, PFam, PAtGain, PAtMod, PAtBias, PAtXover };

    Distortion() : PanelMod ("x_distmatrix")
    {
        const char* ins[10] = { "gaincv", "modcv", "lpfincv", "lpfoutcv", "biascv", "xovercv", "inl", "inr", "typecv", "famcv" };
        for (int k = 0; k < 10; ++k) addInput (ins[k], juce::String (ins[k]).toUpperCase());
        addOutput ("outl", "Out L"); addOutput ("outr", "Out R");
        addParam (k01 ("gain", "Gain", 0.4f)); addParam (k01 ("mod", "Mod", 0.0f)); addParam (k01 ("lpfin", "LPF In", 1.0f));
        addParam (k01 ("xover", "Crossover", 0.0f)); addParam (ParamInfo::knob ("bias", "Bias", -1.0f, 1.0f, 0.0f));
        addParam (k01 ("lpfout", "LPF Out", 1.0f));
        addParam (ParamInfo::choice ("type", "Type", { "Tape", "Tube", "Clip", "Fold", "Rectify", "Crush", "Sine", "Fuzz" }, 0));
        addParam (ParamInfo::choice ("fam", "Family", { "S", "X", "O" }, 0));
        for (const char* id : { "atgain", "atmod", "atbias", "atxover" }) addParam (ParamInfo::knob (id, "CV Amount", -1.0f, 1.0f, 0.5f));

        Abs a (panel, 14, 3);

        panel.dials = 1;
        a.text (210, 44, "DISTORTION MATRIX", 10);
        const char* ids[6] = { "gain", "xover", "mod", "bias", "lpfin", "lpfout" };
        const char* names[6] = { "GAIN", "XOVER", "MOD", "BIAS", "LPF IN", "LPF OUT" };
        for (int k = 0; k < 6; ++k)
        {
            const int x = k % 2 == 0 ? 76 : 349, y = k / 2 == 0 ? 104 : (k / 2 == 1 ? 238 : 369);
            a.knob (ids[k], x, y, 96, kWhite); a.text (x, y + 64, names[k], 7);
        }
        a.rotary ("type", 210, 171, 110, kBlack); a.text (210, 250, "TYPE", 8);
        a.lever ("fam", 210, 386, 436); a.text (210, 360, "FAM", 7);
        a.text (246, 388, "S", 6); a.text (246, 411, "X", 6); a.text (246, 434, "O", 6);
        a.knob ("atgain", 52, 479, 44, kBlack); a.knob ("atmod", 157, 479, 44, kBlack);
        a.knob ("atbias", 262, 479, 44, kBlack); a.knob ("atxover", 370, 479, 44, kBlack);
        const int jx[6] = { 45, 110, 176, 243, 309, 375 };
        const char* r1[6] = { "gaincv", "modcv", "lpfincv", "lpfoutcv", "biascv", "xovercv" };
        const char* n1[6] = { "GAIN", "MOD", "LPF IN", "LPF OUT", "BIAS", "XOVER" };
        for (int k = 0; k < 6; ++k) { a.text (jx[k], 544, n1[k], 6); a.in (r1[k], jx[k], 576); }
        a.text (77, 624, "IN", 6); a.in ("inl", jx[0], 658); a.in ("inr", jx[1], 658);
        a.text (jx[2], 624, "TYPE", 6); a.in ("typecv", jx[2], 658); a.text (jx[3], 624, "FAM", 6); a.in ("famcv", jx[3], 658);
        a.text (342, 624, "OUT", 7); a.out ("outl", jx[4], 658); a.out ("outr", jx[5], 658);
    }
    void reset() override { for (int c = 0; c < 2; ++c) lin[c] = lout[c] = low[c] = dc[c] = 0.0f; ph = 0.0; }
    static float shape (int type, float x)
    {
        switch (type)
        {
            case 0: return std::tanh (x);
            case 1: return x >= 0.0f ? std::tanh (x) : std::tanh (x * 0.6f) * 1.2f;
            case 2: return clampv (x, -0.8f, 0.8f);
            case 3: return 2.0f * std::abs (2.0f * (x * 0.25f + 0.25f - std::floor (x * 0.25f + 0.75f))) - 1.0f;
            case 4: return std::tanh (std::abs (x) * 2.0f - 1.0f);
            case 5: return std::round (clampv (x, -1.0f, 1.0f) * 4.0f) * 0.25f;
            case 6: return std::sin (x * 2.0f);
            default: return std::tanh (x * 8.0f) * 0.8f;
        }
    }
    void process (int n) override
    {
        const bool stereo = isConnected (7);
        for (int i = 0; i < n; ++i)
        {
            auto c = [] (float x) { return clampv (x, 0.0f, 1.0f); };
            const float gain = 1.0f + 30.0f * std::pow (c (p (PGain) + in (0)[i] * p (PAtGain)), 2.0f);
            const float mod = c (p (PMod) + in (1)[i] * p (PAtMod));
            const float bias = p (PBias) + in (4)[i] * p (PAtBias);
            const float xo = c (p (PXover) + in (5)[i] * p (PAtXover));
            const int type = (int) clampv (p (PType) + in (8)[i] * 8.0f, 0.0f, 7.0f);
            const int fam = (int) clampv (p (PFam) + in (9)[i] * 2.0f, 0.0f, 2.0f);
            const float ci = coef (c (p (PLpfIn) + in (2)[i])), co = coef (c (p (PLpfOut) + in (3)[i]));
            const float cx = 1.0f - std::exp (-kTwoPi * (20.0f * std::pow (200.0f, xo)) / (float) sampleRate);
            ph += 90.0 / sampleRate; ph -= std::floor (ph);
            const float m = 1.0f + mod * std::sin (kTwoPi * (float) ph);
            for (int ch = 0; ch < 2; ++ch)
            {
                const float dry = ch == 0 || ! stereo ? in (6)[i] : in (7)[i];
                lin[ch] += (dry - lin[ch]) * ci;
                low[ch] += (lin[ch] - low[ch]) * cx;
                const float keep = xo > 0.001f ? low[ch] : 0.0f;
                const float x = (lin[ch] - keep) * gain * (mod > 0.0f ? m : 1.0f) + bias;
                float y = shape (type, x);
                if (fam == 1) y = y * 0.6f + shape ((type + 3) % 8, x) * 0.4f;
                if (fam == 2) y = 0.5f * (y - shape (type, -x));
                dc[ch] += (y - dc[ch]) * 0.001f;
                lout[ch] += ((y - dc[ch]) + keep - lout[ch]) * co;
                out (ch)[i] = lout[ch] * 0.8f;
            }
        }
    }
private:
    float coef (float k) const { return k >= 0.999f ? 1.0f : 1.0f - std::exp (-kTwoPi * std::min (40.0f * std::pow (500.0f, k), 0.4f * (float) sampleRate) / (float) sampleRate); }
    float lin[2] {}, lout[2] {}, low[2] {}, dc[2] {}; double ph = 0.0;
};

// ================================================================ Effektkern: Hall, Delay, Modulation
struct FxCore
{
    juce::Reverb rev;
    std::vector<float> buf[2];
    int w = 0; double sr = 48000.0, ph = 0.0; float ap[2][4] {}, fb[2] {}, dtime = 0.3f;

    void prepare (double s)
    {
        sr = s;
        for (auto& b : buf) b.assign ((size_t) (s * 2.0) + 8, 0.0f);
        rev.setSampleRate (s);
        reset();
    }
    void reset()
    {
        for (auto& b : buf) std::fill (b.begin(), b.end(), 0.0f);
        rev.reset(); w = 0; fb[0] = fb[1] = 0.0f;
        for (auto& a : ap) for (auto& v : a) v = 0.0f;
    }
    float read (int ch, float samples) const
    {
        const int len = (int) buf[ch].size();
        float pos = (float) w - clampv (samples, 1.0f, (float) (len - 4));
        if (pos < 0.0f) pos += (float) len;
        const int i = (int) pos; const float f = pos - (float) i;
        return buf[ch][(size_t) (i % len)] * (1.0f - f) + buf[ch][(size_t) ((i + 1) % len)] * f;
    }
    /** Typ 0 Hall, 1 Plate, 2 Room, 3 Delay, 4 Ping-Pong, 5 Chorus, 6 Flanger, 7 Phaser; a/b/c 0..1. Liefert nur den Effektanteil. */
    void process (int type, float a, float b, float c, float inL, float inR, float& l, float& r)
    {
        const float x[2] = { inL, inR };
        float o[2] = { 0.0f, 0.0f };
        if (type <= 2)
        {
            juce::Reverb::Parameters pr;
            pr.roomSize = type == 0 ? 0.6f + 0.39f * a : (type == 1 ? 0.45f + 0.45f * a : 0.1f + 0.4f * a);
            pr.damping = b; pr.width = c; pr.wetLevel = 0.4f; pr.dryLevel = 0.0f;
            rev.setParameters (pr);
            o[0] = x[0]; o[1] = x[1];
            rev.processStereo (&o[0], &o[1], 1);
        }
        else if (type <= 4)
        {
            dtime += (0.02f + a * 1.4f - dtime) * 0.0005f;
            const float d0 = read (0, dtime * (float) sr), d1 = read (1, dtime * (float) sr);
            fb[0] += (d0 - fb[0]) * (0.1f + 0.9f * (1.0f - c)); fb[1] += (d1 - fb[1]) * (0.1f + 0.9f * (1.0f - c));
            const float k = b * 0.92f;
            buf[0][(size_t) w] = type == 4 ? (x[0] + x[1]) * 0.5f + fb[1] * k : x[0] + fb[0] * k;
            buf[1][(size_t) w] = type == 4 ? fb[0] * k : x[1] + fb[1] * k;
            o[0] = d0; o[1] = d1;
        }
        else if (type <= 6)
        {
            ph += (0.05 + 4.0 * a * a) / sr; ph -= std::floor (ph);
            const float base = type == 5 ? 0.015f : 0.0025f, depth = base * 0.9f * b;
            for (int ch = 0; ch < 2; ++ch)
            {
                const float m = std::sin (kTwoPi * ((float) ph + 0.25f * (float) ch));
                const float d = read (ch, (base + depth * m) * (float) sr);
                buf[ch][(size_t) w] = x[ch] + d * (type == 6 ? c * 0.9f : c * 0.3f);
                o[ch] = d;
            }
        }
        else
        {
            ph += (0.05 + 3.0 * a * a) / sr; ph -= std::floor (ph);
            const float f = 300.0f * std::exp2 (b * 3.0f * (0.5f + 0.5f * std::sin (kTwoPi * (float) ph)));
            const float g = (std::tan (kPi * f / (float) sr) - 1.0f) / (std::tan (kPi * f / (float) sr) + 1.0f);
            for (int ch = 0; ch < 2; ++ch)
            {
                float v = x[ch] + fb[ch] * c * 0.8f;
                for (int s = 0; s < 4; ++s) { const float y = g * v + ap[ch][s]; ap[ch][s] = v - g * y; v = y; }
                fb[ch] = v; o[ch] = v;
            }
        }
        if (++w >= (int) buf[0].size()) w = 0;
        l = o[0]; r = o[1];
    }
};

// ---------------------------------------------------------------- Multi FX (14 HP)
class MultiFx : public PanelMod
{
public:
    MultiFx() : PanelMod ("x_multifx")
    {
        addInput ("inl", "In L / Mono"); addInput ("inr", "In R");
        addOutput ("outl", "Out L"); addOutput ("outr", "Out R");
        addParam (k01 ("p1", "Parameter 1/2", 0.5f)); addParam (k01 ("p3", "Parameter 3", 0.5f));
        addParam (k01 ("send", "FX Send", 0.4f));
        addParam (ParamInfo::choice ("program", "Program", { "Hall", "Plate", "Room", "Delay", "Ping Pong", "Chorus", "Flanger", "Phaser" }, 0));
        addParam (ParamInfo::choice ("level", "Input Level", { "High", "Low" }, 0));
        Abs a (panel, 14, 3);
        panel.dials = 1;
        a.text (210, 48, "STEREO MULTI FX", 11);
        box (a, 70, 350, 106, 206);
        a.text (210, 130, "1 HALL  2 PLATE  3 ROOM  4 DELAY", 7); a.text (210, 156, "5 PING PONG  6 CHORUS", 7);
        a.text (210, 182, "7 FLANGER  8 PHASER", 7);
        a.text (92, 236, "PARAMETER", 6); a.text (92, 252, "1/2", 6); a.text (324, 236, "PARAMETER 3", 6);
        a.knob ("p1", 92, 304, 76, kOrange); a.knob ("p3", 324, 304, 76, kOrange);
        a.text (95, 376, "FX SEND", 6); a.knob ("send", 95, 448, 92, kBlack, kOrange);
        a.text (322, 376, "PROGRAM", 6); a.rotary ("program", 322, 448, 100, kBlack);
        a.text (210, 535, "INPUT LEVEL", 6); a.text (158, 561, "HIGH", 6); a.slide ("level", 188, 234, 561); a.text (262, 561, "LOW", 6);
        a.text (60, 565, "INPUTS", 6); a.in ("inl", 60, 599); a.in ("inr", 60, 672); a.text (28, 599, "L", 7); a.text (28, 672, "R", 7);
        a.text (358, 565, "OUTPUTS", 6); a.out ("outl", 358, 599); a.out ("outr", 358, 672); a.text (392, 599, "L", 7); a.text (392, 672, "R", 7);
        a.text (210, 636, "> DSP >", 9);
    }
    void prepare (double sr) override { Module::prepare (sr); fx.prepare (sr); }
    void reset() override { fx.reset(); }
    void process (int n) override
    {
        const float gain = p (4) > 0.5f ? 2.0f : 1.0f, send = p (2);
        const bool stereo = isConnected (1);
        for (int i = 0; i < n; ++i)
        {
            const float l = in (0)[i] * gain, r = stereo ? in (1)[i] * gain : l;
            float wl, wr;
            fx.process ((int) p (3), p (0), p (0), p (1), l * send, r * send, wl, wr);
            out (0)[i] = l + wl; out (1)[i] = r + wr;
        }
    }
private:
    FxCore fx;
};

// ---------------------------------------------------------------- DSP Space (16 HP)
class DspSpace : public PanelMod
{
public:
    enum { PCrush, PPatch, P1, P2, P3, PLevel, PMix, PCrushCv };

    DspSpace() : PanelMod ("x_dspspace")
    {
        const char* ins[8] = { "p1cv", "p2cv", "p3cv", "patchcv", "crushcv", "inl", "inr", "mixcv" };
        for (int k = 0; k < 8; ++k) addInput (ins[k], juce::String (ins[k]).toUpperCase());
        addOutput ("outl", "Out L"); addOutput ("outr", "Out R");
        addParam (k01 ("crush", "Crush", 0.0f));
        juce::StringArray patches; for (int k = 1; k <= 16; ++k) patches.add (juce::String (k));
        addParam (ParamInfo::choice ("patch", "Patch", patches, 0));
        addParam (k01 ("p1", "Param 1", 0.6f)); addParam (k01 ("p2", "Param 2", 0.4f)); addParam (k01 ("p3", "Param 3", 0.8f));
        addParam (k01 ("level", "In Level", 0.7f)); addParam (k01 ("mix", "Dry / Wet", 0.4f));
        addParam (ParamInfo::knob ("crushcvlvl", "Crush CV", -1.0f, 1.0f, 0.5f));
        Abs a (panel, 16, 3);
        panel.dials = 1;
        const char* ids[8] = { "crush", "patch", "p1", "p2", "p3", "level", "mix", "crushcvlvl" };
        const char* names[8] = { "CRUSH", "PATCH", "PARAM 1", "PARAM 2", "PARAM 3", "IN LEVEL", "DRY / WET", "CRUSH CV LVL" };
        const int x[8] = { 75, 400, 75, 238, 400, 75, 238, 400 }, y[8] = { 136, 136, 276, 276, 276, 421, 426, 421 };
        for (int k = 0; k < 8; ++k)
        {
            if (k == 1) a.rotary (ids[k], x[k], y[k], 90, kBlack);
            else a.knob (ids[k], x[k], y[k], k == 6 ? 128 : 100, kBlack);
            a.text (x[k], k == 6 ? 352 : y[k] - 64, names[k], 7);
        }
        box (a, 180, 296, 100, 180); a.text (238, 140, "1-16", 16);
        const int jx[5] = { 48, 143, 238, 333, 428 };
        const char* r1[5] = { "p1cv", "p2cv", "p3cv", "patchcv", "crushcv" };
        const char* n1[5] = { "PARAM1 CV", "PARAM2 CV", "PARAM3 CV", "PATCH CV", "CRUSH CV" };
        for (int k = 0; k < 5; ++k) { a.text (jx[k], 522, n1[k], 6); a.in (r1[k], jx[k], 556); }
        a.text (jx[0], 610, "IN L", 6); a.in ("inl", jx[0], 646); a.text (jx[1], 610, "IN R", 6); a.in ("inr", jx[1], 646);
        a.text (jx[2], 610, "DRY/WET CV", 6); a.in ("mixcv", jx[2], 646);
        a.text (jx[3], 610, "OUT L", 6); a.out ("outl", jx[3], 646); a.text (jx[4], 610, "OUT R", 6); a.out ("outr", jx[4], 646);
        a.text (240, 706, "DSP SPACE", 10);
    }
    void prepare (double sr) override { Module::prepare (sr); fx.prepare (sr); }
    void reset() override { fx.reset(); hold[0] = hold[1] = 0.0f; acc = 1.0f; }
    void process (int n) override
    {
        const bool stereo = isConnected (6);
        for (int i = 0; i < n; ++i)
        {
            auto c = [] (float v) { return clampv (v, 0.0f, 1.0f); };
            const float l = in (5)[i] * p (PLevel) * 1.4f, r = stereo ? in (6)[i] * p (PLevel) * 1.4f : l;
            const int patch = (int) clampv (p (PPatch) + in (3)[i] * 15.0f, 0.0f, 15.0f);
            const float crush = c (p (PCrush) + in (4)[i] * p (PCrushCv));
            float wl, wr;
            // Patches 1-8 reine Programme, 9-16 dieselben mit langsamerem/dunklerem Charakter
            const float p3 = patch >= 8 ? c (p (P3) + in (2)[i]) * 0.4f : c (p (P3) + in (2)[i]);
            fx.process (patch % 8, c (p (P1) + in (0)[i]), c (p (P2) + in (1)[i]), p3, l, r, wl, wr);
            if (patch >= 8) { wl = std::tanh (wl * 1.8f) * 0.7f; wr = std::tanh (wr * 1.8f) * 0.7f; }
            acc += 1.0f - 0.96f * crush;
            if (acc >= 1.0f)
            {
                acc -= std::floor (acc);
                const float q = std::exp2 (10.0f - 7.0f * crush);
                hold[0] = std::round (wl * q) / q; hold[1] = std::round (wr * q) / q;
            }
            if (crush > 0.001f) { wl = hold[0]; wr = hold[1]; }
            const float mix = c (p (PMix) + in (7)[i]);
            out (0)[i] = l * (1.0f - mix) + wl * mix;
            out (1)[i] = r * (1.0f - mix) + wr * mix;
        }
    }
private:
    FxCore fx; float hold[2] {}, acc = 1.0f;
};
} // namespace

void registerExtraModules1 (std::vector<ModuleType>& list)
{
    auto add = [&list] (const char* id, const char* name, const char* cat, auto factory)
    {
        list.push_back ({ id, name, cat, [factory]() { return std::unique_ptr<Module> (factory()); } });
    };
    add ("x_pvco_a",     "Polivox VCO",        "Sources", [] { return new PolivoxVco (false); });
    add ("x_pvco_b",     "Polivox VCO II",     "Sources", [] { return new PolivoxVco (true); });
    add ("x_pvcf_a",     "Polivox VCF",        "Filters", [] { return new PolivoxVcf (false); });
    add ("x_pvcf_b",     "Polivox VCF II",     "Filters", [] { return new PolivoxVcf (true); });
    add ("x_midi_a",     "MIDI-CV A",          "Host",    [] { return new MidiA(); });
    add ("x_midi_b",     "MIDI-CV B",          "Host",    [] { return new MidiB(); });
    add ("x_midi_c",     "MIDI-CV C",          "Host",    [] { return new MidiC(); });
    add ("x_kick",       "Kick Voice",         "Sources", [] { return new KickVoiceModule(); });
    add ("x_kickgroove", "Kick Groove",        "Sources", [] { return new KickGroove(); });
    add ("x_kickperf",   "Kick Performer",     "Effects", [] { return new KickPerformer(); });
    add ("x_distmatrix", "Distortion Matrix",  "Effects", [] { return new Distortion(); });
    add ("x_multifx",    "Stereo Multi FX",    "Effects", [] { return new MultiFx(); });
    add ("x_dspspace",   "DSP Space",          "Effects", [] { return new DspSpace(); });
}
} // namespace mod
