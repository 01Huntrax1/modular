/*
    Module nach Vorbild von VCV Fundamental und Cardinal.

    Die Algorithmen folgen den Modulen aus
      * VCV Fundamental  (https://github.com/VCVRack/Fundamental),
        Copyright (c) 2016-2023 VCV, GPL-3.0-or-later:
        SEQ3, Random, Quantizer, Octave, Pulses, Mutes, 8vert, VCA, Logic, Compare,
        Fade, SequentialSwitch (4-1 / 1-4)
      * Cardinal (https://github.com/DISTRHO/Cardinal), GPL-3.0-or-later:
        Host Time, Host MIDI CC, Host MIDI Gate

    Sie wurden fuer dieses Projekt neu geschrieben und an dessen Signalkonventionen angepasst
    (Gates 0/1 statt 0/10 V, Zufalls- und Modulationssignale +-1 statt +-5 V). Grafiken und Panels
    wurden nicht uebernommen. Das Ergebnis steht damit unter GPL-3.0-or-later (siehe LICENSE).
*/

#include "ModuleFactory.h"
#include "Dsp.h"
#include "MidiUtil.h"

#include <algorithm>
#include <array>

namespace mod
{
namespace
{
// ---------------------------------------------------------------------------
// SEQ3: 8 Schritte, 3 CV-Reihen, Gate pro Schritt, Step-Ausgaenge
// ---------------------------------------------------------------------------
class Seq3Module : public Module
{
public:
    static constexpr int kSteps = 8;
    enum { Tempo, Steps, Run, CvBase = 3, GateBase = CvBase + 3 * kSteps };
    enum { OutA, OutB, OutC, OutTrig, OutClock, OutReset, OutRun, OutStep };

    Seq3Module() : Module ("seq3")
    {
        addInput ("clock", "Clock");
        addInput ("reset", "Reset");
        addInput ("run", "Run");
        addInput ("tempo", "Tempo");
        addOutput ("a", "CV A");
        addOutput ("b", "CV B");
        addOutput ("c", "CV C");
        addOutput ("trig", "Trig");
        addOutput ("clock", "Clock");
        addOutput ("reset", "Reset");
        addOutput ("run", "Run");
        for (int i = 0; i < kSteps; ++i)
            addOutput ("step" + juce::String (i + 1), "S" + juce::String (i + 1));

        addParam (ParamInfo::knob ("tempo", "Tempo", 30.0f, 300.0f, 120.0f, "bpm", 120.0f, 1.0f));
        addParam (ParamInfo::knob ("steps", "Steps", 1.0f, (float) kSteps, (float) kSteps, "", 0.0f, 1.0f));
        addParam (ParamInfo::toggle ("run", "Run", true));
        static const char* rows[] = { "a", "b", "c" };
        static const float defaults[kSteps] = { 0, 3, 7, 12, 10, 7, 3, -2 };
        for (int r = 0; r < 3; ++r)
            for (int s = 0; s < kSteps; ++s)
                addParam (ParamInfo::knob (juce::String (rows[r]) + juce::String (s + 1),
                                           juce::String (rows[r]).toUpperCase() + juce::String (s + 1),
                                           -3.0f, 3.0f, r == 0 ? defaults[s] / 12.0f : 0.0f, "V", 0.0f, 1.0f / 12.0f));
        for (int s = 0; s < kSteps; ++s)
            addParam (ParamInfo::toggle ("g" + juce::String (s + 1), "G" + juce::String (s + 1), true));
    }

    void reset() override
    {
        index = 0; phase = 0.0f; runToggle = false;
        clockEdge = {}; resetEdge = {}; runEdge = {};
    }

    void process (int n) override
    {
        const float* clk = in (0);
        const float* rst = in (1);
        const float* runIn = in (2);
        const float* tempoCv = in (3);
        const bool extClock = isConnected (0);
        const int numSteps = juce::jlimit (1, kSteps, (int) p (Steps));
        const float baseFreq = p (Tempo) / 60.0f;
        const float invSr = 1.0f / (float) sampleRate;

        for (int i = 0; i < n; ++i)
        {
            if (runEdge.rising (runIn[i])) { runToggle = ! runToggle; runPulse.trigger (sampleRate); }
            const bool running = (p (Run) > 0.5f) != runToggle;

            const int oldIndex = index;
            if (resetEdge.rising (rst[i]))
            {
                resetPulse.trigger (sampleRate);
                index = 0;
                phase = 0.0f;
            }
            const bool resetGate = resetPulse.process();

            bool clock = false;
            if (running)
            {
                if (extClock)
                {
                    if (clockEdge.rising (clk[i]) && ! resetGate) clock = true;
                }
                else
                {
                    phase += baseFreq * std::exp2 (tempoCv[i]) * invSr;
                    if (phase >= 1.0f) { phase -= std::floor (phase); clock = true; }
                }
            }

            if (clock)
            {
                ++index;
                if (index >= numSteps) index = 0;
            }
            index = std::min (index, numSteps - 1);

            if (index != oldIndex) clockPulse.trigger (sampleRate);
            const bool clockGate = clockPulse.process();

            for (int r = 0; r < 3; ++r)
                out (OutA + r)[i] = p (CvBase + r * kSteps + index);
            out (OutTrig)[i] = (clockGate && p (GateBase + index) > 0.5f) ? 1.0f : 0.0f;
            out (OutClock)[i] = clockGate ? 1.0f : 0.0f;
            out (OutReset)[i] = resetGate ? 1.0f : 0.0f;
            out (OutRun)[i] = runPulse.process() ? 1.0f : 0.0f;
            for (int s = 0; s < kSteps; ++s)
                out (OutStep + s)[i] = index == s ? 1.0f : 0.0f;
        }
    }

private:
    int index = 0;
    float phase = 0.0f;
    bool runToggle = false;
    EdgeDetector clockEdge, resetEdge, runEdge;
    PulseGen clockPulse, resetPulse, runPulse;
};

// ---------------------------------------------------------------------------
// Random: Zufallswerte mit gestuften, linearen, glatten und exponentiellen Uebergaengen
// ---------------------------------------------------------------------------
class RandomModule : public Module
{
public:
    enum { Rate, Prob, Spread, Shape, Unipolar };

    RandomModule() : Module ("random")
    {
        addInput ("trig", "Trig");
        addInput ("ext", "Ext");
        addInput ("rate", "Rate");
        addInput ("prob", "Prob");
        addInput ("spread", "Spread");
        addInput ("shape", "Shape");
        addOutput ("stepped", "Step");
        addOutput ("linear", "Lin");
        addOutput ("smooth", "Smooth");
        addOutput ("exp", "Exp");
        addOutput ("trigout", "Trig");
        addParam (ParamInfo::knob ("rate", "Rate", 0.002f, 2000.0f, 2.0f, "Hz", 2.0f));
        addParam (ParamInfo::knob ("prob", "Prob", 0.0f, 1.0f, 1.0f));
        addParam (ParamInfo::knob ("spread", "Spread", 0.0f, 1.0f, 1.0f));
        addParam (ParamInfo::knob ("shape", "Shape", 0.0f, 1.0f, 1.0f));
        addParam (ParamInfo::toggle ("unipolar", "Unipolar", false));
    }

    void reset() override
    {
        lastV = nextV = 0.0f; phase = 0.0f; clockFreq = 0.0f; clockPhase = 0.0f; timer = 0.0f;
        trigEdge = {};
    }

    void process (int n) override
    {
        const float* trigIn = in (0);
        const float* ext = in (1);
        const float* rateCv = in (2);
        const float* probCv = in (3);
        const float* spreadCv = in (4);
        const float* shapeCv = in (5);
        const bool extConnected = isConnected (1);
        const bool trigConnected = isConnected (0);
        const bool uni = p (Unipolar) > 0.5f;
        const float dt = 1.0f / (float) sampleRate;

        for (int i = 0; i < n; ++i)
        {
            auto trigger = [&]
            {
                const float prob = clampv (p (Prob) + probCv[i], 0.0f, 1.0f);
                if (prob < 1.0f && 0.5f * (rng.white() + 1.0f) > prob)
                    return;

                lastV = nextV;
                if (extConnected)
                {
                    nextV = ext[i];
                }
                else
                {
                    const float spread = clampv (p (Spread) + spreadCv[i], 0.0f, 1.0f);
                    float v = 0.5f * (rng.white() + 1.0f);
                    if (! uni) v = v * 2.0f - 1.0f;
                    nextV = nextV + (v - nextV) * spread;
                }
                phase = 0.0f;
                pulse.trigger (sampleRate);
            };

            float deltaPhase;
            if (trigConnected)
            {
                timer += dt;
                if (trigEdge.rising (trigIn[i]))
                {
                    clockFreq = timer > 0.0f ? 1.0f / timer : 0.0f;
                    timer = 0.0f;
                    trigger();
                }
                deltaPhase = std::min (clockFreq * dt, 0.5f);
            }
            else
            {
                clockFreq = p (Rate) * std::exp2 (rateCv[i]);
                deltaPhase = std::min (clockFreq * dt, 0.5f);
                clockPhase += deltaPhase;
                if (clockPhase >= 1.0f) { clockPhase -= 1.0f; trigger(); }
            }

            phase = std::min (1.0f, phase + deltaPhase);
            const float shape = clampv (p (Shape) + shapeCv[i], 0.0f, 1.0f);

            auto mix = [&] (float v) { return lastV + (nextV - lastV) * v; };

            const float steps = std::ceil (shape * shape * 15.0f + 1.0f);
            out (0)[i] = mix (std::ceil (phase * steps) / steps);

            const float slope = shape > 1e-6f ? 1.0f / shape : 1e7f;
            out (1)[i] = mix (slope < 1e6f ? std::min (phase * slope, 1.0f) : 1.0f);

            float sm = 1.0f;
            if (slope < 1e6f)
                sm = (1.0f - std::cos (kPi * std::min (phase * slope, 1.0f))) * 0.5f;
            out (2)[i] = mix (sm);

            const float b = std::pow (shape, 8.0f);
            float e;
            if (b > 0.999f) e = phase;
            else if (b > 1e-20f) e = (std::pow (b, phase) - 1.0f) / (b - 1.0f);
            else e = 1.0f;
            out (3)[i] = mix (e);

            out (4)[i] = pulse.process() ? 1.0f : 0.0f;
        }
    }

private:
    float lastV = 0.0f, nextV = 0.0f, phase = 0.0f, clockFreq = 0.0f, clockPhase = 0.0f, timer = 0.0f;
    EdgeDetector trigEdge;
    PulseGen pulse;
    Rng rng;
};

// ---------------------------------------------------------------------------
// Quantizer: rastet 1-V/Okt-Pitch auf aktivierte Noten ein
// ---------------------------------------------------------------------------
class QuantizerModule : public Module
{
public:
    QuantizerModule() : Module ("quantizer")
    {
        addInput ("pitch", "Pitch");
        addOutput ("out", "Pitch");
        addParam (ParamInfo::knob ("offset", "Offset", -12.0f, 12.0f, 0.0f, "st", 0.0f, 1.0f));
        static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        for (int i = 0; i < 12; ++i)
            addParam (ParamInfo::toggle (juce::String ("n") + juce::String (i), names[i], true));
        updateRanges (0xfff);
    }

    int uiColumns() const override { return 3; }

    void process (int n) override
    {
        int mask = 0;
        for (int i = 0; i < 12; ++i)
            if (p (1 + i) > 0.5f) mask |= 1 << i;
        if (mask != lastMask) updateRanges (mask);

        const float* x = in (0);
        float* o = out (0);
        const float offset = p (0) / 12.0f;

        for (int i = 0; i < n; ++i)
        {
            const float pitch = x[i] + offset;
            int range = (int) std::floor (pitch * 24.0f);
            const int octave = floorDiv (range, 24);
            range -= octave * 24;
            const int note = ranges[(size_t) range] + octave * 12;
            o[i] = (float) note / 12.0f;
        }
    }

private:
    void updateRanges (int mask)
    {
        lastMask = mask;
        const bool any = mask != 0;
        for (int i = 0; i < 24; ++i)
        {
            int closest = 0, closestDist = 1 << 30;
            for (int note = -12; note <= 24; ++note)
            {
                const int dist = std::abs ((i + 1) / 2 - note);
                if (any && ! (mask & (1 << floorMod (note, 12)))) continue;
                if (dist < closestDist) { closest = note; closestDist = dist; }
                else break;
            }
            ranges[(size_t) i] = closest;
        }
    }

    std::array<int, 24> ranges {};
    int lastMask = -1;
};

// ---------------------------------------------------------------------------
// Octave
// ---------------------------------------------------------------------------
class OctaveModule : public Module
{
public:
    OctaveModule() : Module ("octave")
    {
        addInput ("pitch", "Pitch");
        addInput ("oct", "Oct");
        addOutput ("out", "Pitch");
        addParam (ParamInfo::knob ("octave", "Octave", -4.0f, 4.0f, 0.0f, "", 0.0f, 1.0f));
    }

    int uiColumns() const override { return 2; }

    void process (int n) override
    {
        const float* x = in (0);
        const float* cv = in (1);
        float* o = out (0);
        const float oct = std::round (p (0));
        for (int i = 0; i < n; ++i) o[i] = x[i] + oct + std::round (cv[i]);
    }
};

// ---------------------------------------------------------------------------
// Sequentieller Schalter 4-1 und 1-4
// ---------------------------------------------------------------------------
class SeqSwitchBase : public Module
{
public:
    using Module::Module;

protected:
    /** Aktualisiert den Index und liefert pro Sample die Gewichte der 4 Kanaele. */
    void step (int n, int length, const float* clk, const float* rst, std::array<std::array<float, kBlock>, 4>& gains)
    {
        for (auto& s : smooth) s.setTime (1.5f, sampleRate);
        for (int i = 0; i < n; ++i)
        {
            if (clockEdge.rising (clk[i])) ++index;
            if (resetEdge.rising (rst[i])) index = 0;
            if (index >= length) index = 0;
            for (int c = 0; c < 4; ++c)
                gains[(size_t) c][(size_t) i] = smooth[(size_t) c].next (c == index ? 1.0f : 0.0f);
        }
    }

    int index = 0;
    EdgeDetector clockEdge, resetEdge;
    std::array<Smooth, 4> smooth;
};

class Switch41Module : public SeqSwitchBase
{
public:
    Switch41Module() : SeqSwitchBase ("switch41")
    {
        for (int i = 1; i <= 4; ++i) addInput ("in" + juce::String (i), "In " + juce::String (i));
        addInput ("clock", "Clock");
        addInput ("reset", "Reset");
        addOutput ("out", "Out");
        addParam (ParamInfo::knob ("steps", "Steps", 2.0f, 4.0f, 4.0f, "", 0.0f, 1.0f));
    }

    int uiColumns() const override { return 2; }

    void process (int n) override
    {
        std::array<std::array<float, kBlock>, 4> g;
        step (n, (int) p (0), in (4), in (5), g);
        float* o = out (0);
        for (int i = 0; i < n; ++i)
        {
            float s = 0.0f;
            for (int c = 0; c < 4; ++c) s += in (c)[i] * g[(size_t) c][(size_t) i];
            o[i] = s;
        }
    }
};

class Switch14Module : public SeqSwitchBase
{
public:
    Switch14Module() : SeqSwitchBase ("switch14")
    {
        addInput ("in", "In");
        addInput ("clock", "Clock");
        addInput ("reset", "Reset");
        for (int i = 1; i <= 4; ++i) addOutput ("out" + juce::String (i), "Out " + juce::String (i));
        addParam (ParamInfo::knob ("steps", "Steps", 2.0f, 4.0f, 4.0f, "", 0.0f, 1.0f));
    }

    int uiColumns() const override { return 2; }

    void process (int n) override
    {
        std::array<std::array<float, kBlock>, 4> g;
        step (n, (int) p (0), in (1), in (2), g);
        const float* x = in (0);
        for (int c = 0; c < 4; ++c)
            for (int i = 0; i < n; ++i)
                out (c)[i] = x[i] * g[(size_t) c][(size_t) i];
    }
};

// ---------------------------------------------------------------------------
// Pulses: 8 Tasten mit Trigger- und Gate-Ausgang
// ---------------------------------------------------------------------------
class PulsesModule : public Module
{
public:
    static constexpr int kN = 8;

    PulsesModule() : Module ("pulses")
    {
        for (int i = 0; i < kN; ++i) addOutput ("trig" + juce::String (i + 1), "T" + juce::String (i + 1));
        for (int i = 0; i < kN; ++i) addOutput ("gate" + juce::String (i + 1), "G" + juce::String (i + 1));
        for (int i = 0; i < kN; ++i) addParam (ParamInfo::toggle ("push" + juce::String (i + 1), juce::String (i + 1), false));
    }

    int uiColumns() const override { return 4; }
    void reset() override { prev.fill (false); }

    void process (int n) override
    {
        for (int i = 0; i < n; ++i)
            for (int k = 0; k < kN; ++k)
            {
                const bool tap = p (k) > 0.5f;
                if (tap && ! prev[(size_t) k]) pulses[(size_t) k].trigger (sampleRate);
                prev[(size_t) k] = tap;
                out (k)[i] = pulses[(size_t) k].process() ? 1.0f : 0.0f;
                out (kN + k)[i] = tap ? 1.0f : 0.0f;
            }
    }

private:
    std::array<bool, kN> prev {};
    std::array<PulseGen, kN> pulses;
};

// ---------------------------------------------------------------------------
// Mutes: 8 Kanaele, Eingaenge sind auf den darueberliegenden normalisiert
// ---------------------------------------------------------------------------
class MutesModule : public Module
{
public:
    static constexpr int kN = 8;

    MutesModule() : Module ("mutes")
    {
        for (int i = 0; i < kN; ++i) addInput ("in" + juce::String (i + 1), "In " + juce::String (i + 1));
        for (int i = 0; i < kN; ++i) addOutput ("out" + juce::String (i + 1), "Out " + juce::String (i + 1));
        for (int i = 0; i < kN; ++i) addParam (ParamInfo::toggle ("mute" + juce::String (i + 1), "M" + juce::String (i + 1), false));
    }

    int uiColumns() const override { return 4; }

    void process (int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            float v = 0.0f;
            for (int k = 0; k < kN; ++k)
            {
                if (isConnected (k)) v = in (k)[i];
                out (k)[i] = p (k) > 0.5f ? 0.0f : v;
            }
        }
    }
};

// ---------------------------------------------------------------------------
// 8vert: 8 Spannungsquellen/Abschwaecher, normalisiert auf den Eingang darueber (Start: 1)
// ---------------------------------------------------------------------------
class Vert8Module : public Module
{
public:
    static constexpr int kN = 8;

    Vert8Module() : Module ("vert8")
    {
        for (int i = 0; i < kN; ++i) addInput ("in" + juce::String (i + 1), "In " + juce::String (i + 1));
        for (int i = 0; i < kN; ++i) addOutput ("out" + juce::String (i + 1), "Out " + juce::String (i + 1));
        for (int i = 0; i < kN; ++i)
            addParam (ParamInfo::knob ("gain" + juce::String (i + 1), "Gain " + juce::String (i + 1), -1.0f, 1.0f, 0.0f));
    }

    int uiColumns() const override { return 4; }

    void process (int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            float v = 1.0f;
            for (int k = 0; k < kN; ++k)
            {
                if (isConnected (k)) v = in (k)[i];
                out (k)[i] = v * p (k);
            }
        }
    }
};

// ---------------------------------------------------------------------------
// VCA-2: zwei Kanaele mit linearem und exponentiellem CV
// ---------------------------------------------------------------------------
class Vca2Module : public Module
{
public:
    Vca2Module() : Module ("vca2")
    {
        for (int c = 1; c <= 2; ++c)
        {
            const auto s = juce::String (c);
            addInput ("in" + s, "In " + s);
            addInput ("exp" + s, "Exp " + s, 1.0f);
            addInput ("lin" + s, "Lin " + s, 1.0f);
        }
        addOutput ("out1", "Out 1");
        addOutput ("out2", "Out 2");
        addParam (ParamInfo::knob ("level1", "Level 1", 0.0f, 1.0f, 1.0f));
        addParam (ParamInfo::knob ("level2", "Level 2", 0.0f, 1.0f, 1.0f));
    }

    int uiColumns() const override { return 2; }

    void process (int n) override
    {
        for (int c = 0; c < 2; ++c)
        {
            const float* x = in (c * 3);
            const float* ex = in (c * 3 + 1);
            const float* lin = in (c * 3 + 2);
            float* o = out (c);
            const float level = p (c);
            for (int i = 0; i < n; ++i)
            {
                const float e = clampv (ex[i], 0.0f, 1.0f);
                const float expGain = (std::pow (50.0f, e) - 1.0f) / 49.0f;
                o[i] = x[i] * level * clampv (lin[i], 0.0f, 1.0f) * expGain;
            }
        }
    }
};

// ---------------------------------------------------------------------------
// Logic und Compare
// ---------------------------------------------------------------------------
class LogicModule : public Module
{
public:
    LogicModule() : Module ("logic")
    {
        addInput ("a", "A");
        addInput ("b", "B");
        for (auto* id : { "nota", "notb", "or", "nor", "and", "nand", "xor", "xnor" })
            addOutput (id, juce::String (id).toUpperCase());
        addParam (ParamInfo::toggle ("bpush", "B On", false));
    }

    int uiColumns() const override { return 2; }

    void process (int n) override
    {
        const bool push = p (0) > 0.5f;
        for (int i = 0; i < n; ++i)
        {
            const bool a = in (0)[i] >= 0.5f;
            const bool b = push || in (1)[i] >= 0.5f;
            const bool s[8] = { ! a, ! b, a || b, ! (a || b), a && b, ! (a && b), a != b, a == b };
            for (int k = 0; k < 8; ++k) out (k)[i] = s[k] ? 1.0f : 0.0f;
        }
    }
};

class CompareModule : public Module
{
public:
    CompareModule() : Module ("compare")
    {
        addInput ("a", "A");
        addInput ("b", "B");
        for (auto* id : { "max", "min", "gt", "lt", "clip", "lim" })
            addOutput (id, juce::String (id).toUpperCase());
        addParam (ParamInfo::knob ("boffset", "B Offset", -1.0f, 1.0f, 0.0f));
    }

    int uiColumns() const override { return 2; }

    void process (int n) override
    {
        const float off = p (0);
        for (int i = 0; i < n; ++i)
        {
            const float a = in (0)[i];
            const float b = in (1)[i] + off;
            const float bAbs = std::abs (b);
            float clip = a;
            if (bAbs < a) clip = bAbs; else if (a < -bAbs) clip = -bAbs;

            out (0)[i] = std::max (a, b);
            out (1)[i] = std::min (a, b);
            out (2)[i] = a > b ? 1.0f : 0.0f;
            out (3)[i] = a < b ? 1.0f : 0.0f;
            out (4)[i] = clip;
            out (5)[i] = a - clip;
        }
    }
};

class CrossfadeModule : public Module
{
public:
    CrossfadeModule() : Module ("crossfade")
    {
        addInput ("a", "A");
        addInput ("b", "B");
        addInput ("cv", "CV");
        addOutput ("out", "Out");
        addParam (ParamInfo::knob ("fade", "Fade", 0.0f, 1.0f, 0.5f));
    }

    int uiColumns() const override { return 1; }

    void process (int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            const float f = clampv (p (0) + in (2)[i], 0.0f, 1.0f);
            out (0)[i] = in (0)[i] * (1.0f - f) + in (1)[i] * f;
        }
    }
};

// ---------------------------------------------------------------------------
// Host Time: Transport und Taktimpulse aus der DAW
// ---------------------------------------------------------------------------
class HostTimeModule : public Module
{
public:
    HostTimeModule() : Module ("hosttime")
    {
        addOutput ("playing", "Play");
        addOutput ("reset", "Reset");
        addOutput ("bar", "Bar");
        addOutput ("beat", "Beat");
        addOutput ("clock16", "1/16");
        addOutput ("bpm", "BPM");
    }

    int uiColumns() const override { return 2; }
    void reset() override { wasPlaying = false; prevPpq = 0.0; havePrev = false; }

    void process (int n) override
    {
        const bool playing = ctx != nullptr && ctx->hostPlaying && ctx->hostHasPosition;
        const double bpm = ctx != nullptr ? ctx->bpm : 120.0;
        const double perSample = bpm / (60.0 * sampleRate);
        const double beatsPerBar = ctx != nullptr ? 4.0 * ctx->timeSigNumerator / std::max (1, ctx->timeSigDenominator) : 4.0;

        if (playing && ! wasPlaying) { resetPulse.trigger (sampleRate); havePrev = false; }
        wasPlaying = playing;

        for (int i = 0; i < n; ++i)
        {
            if (playing)
            {
                const double ppq = ctx->ppq + (double) i * perSample;
                if (havePrev && ppq >= prevPpq)
                {
                    if (std::floor (ppq) != std::floor (prevPpq)) beatPulse.trigger (sampleRate);
                    if (std::floor (ppq * 4.0) != std::floor (prevPpq * 4.0)) sixteenthPulse.trigger (sampleRate);
                    if (std::floor (ppq / beatsPerBar) != std::floor (prevPpq / beatsPerBar)) barPulse.trigger (sampleRate);
                }
                prevPpq = ppq;
                havePrev = true;
            }

            out (0)[i] = playing ? 1.0f : 0.0f;
            out (1)[i] = resetPulse.process() ? 1.0f : 0.0f;
            out (2)[i] = barPulse.process() ? 1.0f : 0.0f;
            out (3)[i] = beatPulse.process() ? 1.0f : 0.0f;
            out (4)[i] = sixteenthPulse.process() ? 1.0f : 0.0f;
            out (5)[i] = (float) std::log2 (bpm / 120.0);
        }
    }

private:
    bool wasPlaying = false, havePrev = false;
    double prevPpq = 0.0;
    PulseGen resetPulse, barPulse, beatPulse, sixteenthPulse;
};

// ---------------------------------------------------------------------------
// MIDI CC: 4 Controller als CV (0..1)
// ---------------------------------------------------------------------------
class MidiCcModule : public Module
{
public:
    MidiCcModule() : Module ("midicc")
    {
        for (int i = 1; i <= 4; ++i) addOutput ("cc" + juce::String (i), "CC " + juce::String (i));
        static const int defaults[4] = { 1, 11, 74, 71 };
        for (int i = 0; i < 4; ++i)
            addParam (ParamInfo::knob ("num" + juce::String (i + 1), "CC# " + juce::String (i + 1), 0.0f, 127.0f,
                                       (float) defaults[i], "", 0.0f, 1.0f));
    }

    int uiColumns() const override { return 2; }
    void reset() override { values.fill (0.0f); for (auto& s : smooth) s.init = false; }

    void process (int n) override
    {
        std::array<MidiEv, 64> ev;
        const int num = collectMidi (ctx, n, ev);
        for (auto& s : smooth) s.setTime (4.0f, sampleRate);

        int e = 0;
        for (int i = 0; i < n; ++i)
        {
            while (e < num && ev[(size_t) e].pos <= i)
            {
                const auto& m = ev[(size_t) e++];
                if ((m.status & 0xF0) == 0xB0)
                    values[(size_t) (m.d1 & 127)] = (float) m.d2 / 127.0f;
            }
            for (int k = 0; k < 4; ++k)
                out (k)[i] = smooth[(size_t) k].next (values[(size_t) juce::jlimit (0, 127, (int) p (k))]);
        }
    }

private:
    std::array<float, 128> values {};
    std::array<Smooth, 4> smooth;
};

// ---------------------------------------------------------------------------
// MIDI Gate: 8 Gates fuer aufeinanderfolgende Noten
// ---------------------------------------------------------------------------
class MidiGateModule : public Module
{
public:
    static constexpr int kN = 8;

    MidiGateModule() : Module ("midigate")
    {
        for (int i = 0; i < kN; ++i) addOutput ("gate" + juce::String (i + 1), "G" + juce::String (i + 1));
        addParam (ParamInfo::knob ("start", "Start", 0.0f, 120.0f, 36.0f, "", 0.0f, 1.0f));
    }

    int uiColumns() const override { return 2; }
    void reset() override { down.fill (false); }

    void process (int n) override
    {
        std::array<MidiEv, 64> ev;
        const int num = collectMidi (ctx, n, ev);
        int e = 0;
        for (int i = 0; i < n; ++i)
        {
            while (e < num && ev[(size_t) e].pos <= i)
            {
                const auto& m = ev[(size_t) e++];
                const int type = m.status & 0xF0;
                if (type == 0x90 && m.d2 > 0) down[(size_t) (m.d1 & 127)] = true;
                else if (type == 0x80 || (type == 0x90 && m.d2 == 0)) down[(size_t) (m.d1 & 127)] = false;
                else if (type == 0xB0 && (m.d1 == 123 || m.d1 == 120)) down.fill (false);
            }
            const int start = (int) p (0);
            for (int k = 0; k < kN; ++k)
                out (k)[i] = down[(size_t) juce::jlimit (0, 127, start + k)] ? 1.0f : 0.0f;
        }
    }

private:
    std::array<bool, 128> down {};
};
} // namespace

void registerCardinalModules (std::vector<ModuleType>& list)
{
    auto add = [&list] (const char* id, const char* name, const char* cat, auto factory)
    {
        list.push_back ({ id, name, cat, [factory]() { return std::unique_ptr<Module> (factory()); } });
    };

    add ("seq3", "SEQ3", "Sequencing", [] { return new Seq3Module(); });
    add ("random", "Random", "Sequencing", [] { return new RandomModule(); });
    add ("quantizer", "Quantizer", "Sequencing", [] { return new QuantizerModule(); });
    add ("octave", "Octave", "Sequencing", [] { return new OctaveModule(); });
    add ("switch41", "Switch 4-1", "Sequencing", [] { return new Switch41Module(); });
    add ("switch14", "Switch 1-4", "Sequencing", [] { return new Switch14Module(); });
    add ("pulses", "Pulses", "Sequencing", [] { return new PulsesModule(); });
    add ("logic", "Logic", "Sequencing", [] { return new LogicModule(); });
    add ("compare", "Compare", "Utilities", [] { return new CompareModule(); });
    add ("mutes", "Mutes", "Utilities", [] { return new MutesModule(); });
    add ("vert8", "8vert", "Utilities", [] { return new Vert8Module(); });
    add ("vca2", "VCA-2", "Utilities", [] { return new Vca2Module(); });
    add ("crossfade", "Crossfade", "Utilities", [] { return new CrossfadeModule(); });
    add ("hosttime", "Host Time", "Host", [] { return new HostTimeModule(); });
    add ("midicc", "MIDI CC", "Host", [] { return new MidiCcModule(); });
    add ("midigate", "MIDI Gate", "Host", [] { return new MidiGateModule(); });
}
} // namespace mod
