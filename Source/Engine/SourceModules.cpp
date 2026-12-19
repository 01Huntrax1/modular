#include "ModuleFactory.h"
#include "Dsp.h"

#include <algorithm>

namespace mod
{
namespace
{
// ---------------------------------------------------------------------------
// MIDI -> CV
// ---------------------------------------------------------------------------
class MidiInModule : public Module
{
public:
    enum { Glide, BendRange, Transpose };
    enum { OutPitch, OutGate, OutVel, OutTrig, OutMod, OutBend };

    MidiInModule() : Module ("midi")
    {
        addOutput ("pitch", "Pitch");
        addOutput ("gate", "Gate");
        addOutput ("vel", "Vel");
        addOutput ("trig", "Trig");
        addOutput ("mod", "Mod");
        addOutput ("bend", "Bend");
        addParam (ParamInfo::knob ("glide", "Glide", 0.0f, 2000.0f, 0.0f, "ms", 200.0f));
        addParam (ParamInfo::knob ("bendrange", "Bend", 0.0f, 24.0f, 2.0f, "st", 0.0f, 1.0f));
        addParam (ParamInfo::knob ("transpose", "Transp", -24.0f, 24.0f, 0.0f, "st", 0.0f, 1.0f));
        stack.reserve (256);
    }

    void prepare (double sr) override { Module::prepare (sr); reset(); }

    void reset() override
    {
        stack.clear();
        pedal = false;
        sustained.fill (false);
        gate = 0.0f;
        trigLeft = 0;
        bend = 0.0f;
        modWheel = 0.0f;
        pitchSmooth.init = false;
    }

    void process (int n) override
    {
        struct Ev { int pos; uint8_t status, d1, d2; };
        std::array<Ev, 64> events;
        int numEv = 0;

        if (ctx != nullptr && ctx->midi != nullptr)
        {
            for (const auto meta : *ctx->midi)
            {
                const int pos = meta.samplePosition - ctx->blockStart;
                if (pos < 0 || pos >= n) continue;
                if (meta.numBytes < 2 || numEv >= (int) events.size()) continue;

                const auto* d = meta.data;
                events[(size_t) numEv++] = { pos, d[0], d[1], meta.numBytes > 2 ? d[2] : (uint8_t) 0 };
            }
        }

        pitchSmooth.setTime (p (Glide), sampleRate);
        bendSmooth.setTime (5.0f, sampleRate);

        float* oPitch = out (OutPitch);
        float* oGate = out (OutGate);
        float* oVel = out (OutVel);
        float* oTrig = out (OutTrig);
        float* oMod = out (OutMod);
        float* oBend = out (OutBend);

        int ev = 0;
        for (int i = 0; i < n; ++i)
        {
            while (ev < numEv && events[(size_t) ev].pos <= i)
                handle (events[(size_t) ev++]);

            const float target = ((float) currentNote + p (Transpose) - 60.0f) / 12.0f;
            const float b = bendSmooth.next (bend);

            oPitch[i] = pitchSmooth.next (target) + b * p (BendRange) / 12.0f;
            oGate[i] = gate;
            oVel[i] = velocity;
            oTrig[i] = trigLeft > 0 ? 1.0f : 0.0f;
            oMod[i] = modWheel;
            oBend[i] = b;
            if (trigLeft > 0) --trigLeft;
        }
    }

private:
    template <typename E>
    void handle (const E& e)
    {
        const int type = e.status & 0xF0;

        if (type == 0x90 && e.d2 > 0)
        {
            noteOn (e.d1, e.d2);
        }
        else if (type == 0x80 || (type == 0x90 && e.d2 == 0))
        {
            noteOff (e.d1);
        }
        else if (type == 0xB0)
        {
            if (e.d1 == 1) modWheel = (float) e.d2 / 127.0f;
            else if (e.d1 == 64)
            {
                const bool down = e.d2 >= 64;
                if (pedal && ! down)
                {
                    for (int note = 0; note < 128; ++note)
                        if (sustained[(size_t) note]) { sustained[(size_t) note] = false; removeFromStack (note); }
                    updateGate();
                }
                pedal = down;
            }
            else if (e.d1 == 123 || e.d1 == 120)
            {
                stack.clear();
                sustained.fill (false);
                updateGate();
            }
        }
        else if (type == 0xE0)
        {
            const int v = (e.d2 << 7) | e.d1;
            bend = (float) (v - 8192) / 8192.0f;
        }
    }

    void noteOn (int note, int vel)
    {
        removeFromStack (note);
        sustained[(size_t) note] = false;
        stack.push_back (note);
        currentNote = note;
        velocity = (float) vel / 127.0f;
        gate = 1.0f;
        trigLeft = std::max (1, (int) (0.005 * sampleRate));
    }

    void noteOff (int note)
    {
        if (pedal) { sustained[(size_t) note] = true; return; }
        removeFromStack (note);
        updateGate();
    }

    void removeFromStack (int note)
    {
        stack.erase (std::remove (stack.begin(), stack.end(), note), stack.end());
    }

    void updateGate()
    {
        if (stack.empty())
            gate = 0.0f;
        else
            currentNote = stack.back();
    }

    std::vector<int> stack;
    std::array<bool, 128> sustained {};
    bool pedal = false;
    int currentNote = 60;
    float gate = 0.0f, velocity = 0.0f, bend = 0.0f, modWheel = 0.0f;
    int trigLeft = 0;
    Smooth pitchSmooth, bendSmooth;
};

// ---------------------------------------------------------------------------
// Audio-Eingang des Hosts
// ---------------------------------------------------------------------------
class AudioInModule : public Module
{
public:
    AudioInModule() : Module ("audioin")
    {
        addOutput ("l", "L");
        addOutput ("r", "R");
        addParam (ParamInfo::knob ("gain", "Gain", 0.0f, 2.0f, 1.0f));
    }

    int uiColumns() const override { return 1; }

    void process (int n) override
    {
        float* l = out (0);
        float* r = out (1);
        const float g = p (0);
        const float* il = ctx != nullptr ? ctx->inL : nullptr;
        const float* ir = ctx != nullptr ? ctx->inR : nullptr;
        for (int i = 0; i < n; ++i)
        {
            l[i] = il != nullptr ? il[i] * g : 0.0f;
            r[i] = ir != nullptr ? ir[i] * g : (il != nullptr ? il[i] * g : 0.0f);
        }
    }
};

// ---------------------------------------------------------------------------
// Makros: Host-automatisierbare Regler als CV
// ---------------------------------------------------------------------------
class MacroModule : public Module
{
public:
    MacroModule() : Module ("macros")
    {
        for (int i = 0; i < kNumMacros; ++i)
            addOutput ("m" + juce::String (i + 1), "M" + juce::String (i + 1));
    }

    void process (int n) override
    {
        for (int m = 0; m < kNumMacros; ++m)
        {
            const float v = ctx != nullptr ? ctx->macros[(size_t) m] : 0.0f;
            float* o = out (m);
            for (int i = 0; i < n; ++i) o[i] = v;
        }
    }
};

// ---------------------------------------------------------------------------
// VCO
// ---------------------------------------------------------------------------
class VcoModule : public Module
{
public:
    enum { Octave, Coarse, Fine, Pw, FmAmt, PwmAmt };

    VcoModule() : Module ("vco")
    {
        addInput ("pitch", "V/Oct");
        addInput ("fm", "FM");
        addInput ("pwm", "PWM");
        addInput ("sync", "Sync");
        addOutput ("sine", "Sine");
        addOutput ("tri", "Tri");
        addOutput ("saw", "Saw");
        addOutput ("pulse", "Pulse");
        addParam (ParamInfo::knob ("octave", "Oct", -3.0f, 3.0f, 0.0f, "", 0.0f, 1.0f));
        addParam (ParamInfo::knob ("coarse", "Coarse", -12.0f, 12.0f, 0.0f, "st", 0.0f, 1.0f));
        addParam (ParamInfo::knob ("fine", "Fine", -100.0f, 100.0f, 0.0f, "ct"));
        addParam (ParamInfo::knob ("pw", "PW", 0.05f, 0.95f, 0.5f));
        addParam (ParamInfo::knob ("fmamt", "FM Amt", 0.0f, 4.0f, 0.0f));
        addParam (ParamInfo::knob ("pwmamt", "PWM Amt", 0.0f, 0.45f, 0.0f));
    }

    void reset() override { phase = 0.0f; syncEdge = {}; }

    void process (int n) override
    {
        const float* pitch = in (0);
        const float* fm = in (1);
        const float* pwm = in (2);
        const float* sync = in (3);
        float* oSine = out (0);
        float* oTri = out (1);
        float* oSaw = out (2);
        float* oPulse = out (3);

        const float fmAmt = p (FmAmt);
        const float pwmAmt = p (PwmAmt);
        const float maxF = 0.45f * (float) sampleRate;
        const float invSr = 1.0f / (float) sampleRate;

        tune.setTime (5.0f, sampleRate);
        pwSmooth.setTime (5.0f, sampleRate);

        for (int i = 0; i < n; ++i)
        {
            const float t = tune.next (p (Octave) + p (Coarse) / 12.0f + p (Fine) / 1200.0f);
            const float pwBase = pwSmooth.next (p (Pw));

            float f = kC4Hz * std::exp2 (pitch[i] + t + fm[i] * fmAmt);
            f = clampv (f, 0.01f, maxF);
            const float dt = f * invSr;

            if (syncEdge.rising (sync[i]))
                phase = 0.0f;

            const float pw = clampv (pwBase + pwm[i] * pwmAmt, 0.05f, 0.95f);

            oSine[i] = std::sin (kTwoPi * phase);
            oTri[i] = 1.0f - 4.0f * std::abs (phase - 0.5f);
            oSaw[i] = 2.0f * phase - 1.0f - polyBlep (phase, dt);

            float pulse = phase < pw ? 1.0f : -1.0f;
            pulse += polyBlep (phase, dt);
            float shifted = phase - pw;
            if (shifted < 0.0f) shifted += 1.0f;
            pulse -= polyBlep (shifted, dt);
            oPulse[i] = pulse;

            phase += dt;
            if (phase >= 1.0f) phase -= 1.0f;
        }
    }

private:
    float phase = 0.0f;
    EdgeDetector syncEdge;
    Smooth tune, pwSmooth;
};

// ---------------------------------------------------------------------------
// LFO
// ---------------------------------------------------------------------------
class LfoModule : public Module
{
public:
    enum { Rate, Unipolar };

    LfoModule() : Module ("lfo")
    {
        addInput ("rate", "Rate");
        addInput ("reset", "Reset");
        addOutput ("sine", "Sine");
        addOutput ("tri", "Tri");
        addOutput ("saw", "Saw");
        addOutput ("square", "Square");
        addOutput ("rand", "S&H");
        addParam (ParamInfo::knob ("rate", "Rate", 0.02f, 40.0f, 2.0f, "Hz", 2.0f));
        addParam (ParamInfo::toggle ("unipolar", "Unipolar", false));
    }

    int uiColumns() const override { return 2; }

    void reset() override { phase = 0.0f; randVal = 0.0f; resetEdge = {}; }

    void process (int n) override
    {
        const float* rateCv = in (0);
        const float* rst = in (1);
        float* oSine = out (0);
        float* oTri = out (1);
        float* oSaw = out (2);
        float* oSq = out (3);
        float* oRand = out (4);

        const float base = p (Rate);
        const bool uni = p (Unipolar) > 0.5f;
        const float invSr = 1.0f / (float) sampleRate;

        for (int i = 0; i < n; ++i)
        {
            if (resetEdge.rising (rst[i])) phase = 0.0f;

            const float f = clampv (base * std::exp2 (rateCv[i]), 0.001f, 2000.0f);

            float sine = std::sin (kTwoPi * phase);
            float tri = 1.0f - 4.0f * std::abs (phase - 0.5f);
            float saw = 2.0f * phase - 1.0f;
            float sq = phase < 0.5f ? 1.0f : -1.0f;

            if (uni)
            {
                sine = 0.5f * (sine + 1.0f);
                tri = 0.5f * (tri + 1.0f);
                saw = 0.5f * (saw + 1.0f);
                sq = 0.5f * (sq + 1.0f);
            }

            oSine[i] = sine;
            oTri[i] = tri;
            oSaw[i] = saw;
            oSq[i] = sq;
            oRand[i] = uni ? 0.5f * (randVal + 1.0f) : randVal;

            phase += f * invSr;
            if (phase >= 1.0f)
            {
                phase -= std::floor (phase);
                randVal = rng.white();
            }
        }
    }

private:
    float phase = 0.0f, randVal = 0.0f;
    EdgeDetector resetEdge;
    Rng rng;
};

// ---------------------------------------------------------------------------
// Rauschen
// ---------------------------------------------------------------------------
class NoiseModule : public Module
{
public:
    NoiseModule() : Module ("noise")
    {
        addOutput ("white", "White");
        addOutput ("pink", "Pink");
    }

    int uiColumns() const override { return 1; }

    void process (int n) override
    {
        float* w = out (0);
        float* pk = out (1);
        for (int i = 0; i < n; ++i)
        {
            const float x = rng.white();
            b0 = 0.99765f * b0 + x * 0.0990460f;
            b1 = 0.96300f * b1 + x * 0.2965164f;
            b2 = 0.57000f * b2 + x * 1.0526913f;
            w[i] = x;
            pk[i] = (b0 + b1 + b2 + x * 0.1848f) * 0.25f;
        }
    }

private:
    Rng rng;
    float b0 = 0.0f, b1 = 0.0f, b2 = 0.0f;
};

// ---------------------------------------------------------------------------
// Clock
// ---------------------------------------------------------------------------
class ClockModule : public Module
{
public:
    enum { Bpm, Division, Sync };

    ClockModule() : Module ("clock")
    {
        addOutput ("clock", "Clock");
        addOutput ("reset", "Reset");
        addParam (ParamInfo::knob ("bpm", "BPM", 30.0f, 300.0f, 120.0f, "", 0.0f, 1.0f));
        addParam (ParamInfo::choice ("div", "Division",
                                     { "1/1", "1/2", "1/4", "1/8", "1/8T", "1/16", "1/16T", "1/32" }, 5));
        addParam (ParamInfo::toggle ("sync", "Host Sync", true));
    }

    void reset() override { phase = 0.0f; wasPlaying = false; resetLeft = 0; }

    void process (int n) override
    {
        static constexpr float stepsPerBeat[] = { 0.25f, 0.5f, 1.0f, 2.0f, 3.0f, 4.0f, 6.0f, 8.0f };
        const float spb = stepsPerBeat[juce::jlimit (0, 7, (int) p (Division))];

        const bool wantSync = p (Sync) > 0.5f && ctx != nullptr;
        const bool locked = wantSync && ctx->hostPlaying && ctx->hostHasPosition;
        const double bpm = wantSync ? ctx->bpm : (double) p (Bpm);

        float* oClk = out (0);
        float* oRst = out (1);

        if (locked && ! wasPlaying)
            resetLeft = std::max (1, (int) (0.005 * sampleRate));
        wasPlaying = locked;

        const double ppqPerSample = bpm / (60.0 * sampleRate);

        for (int i = 0; i < n; ++i)
        {
            if (locked)
            {
                const double pos = (ctx->ppq + (double) i * ppqPerSample) * (double) spb;
                phase = (float) (pos - std::floor (pos));
            }
            else
            {
                phase += (float) (ppqPerSample * (double) spb);
                if (phase >= 1.0f) phase -= std::floor (phase);
            }

            oClk[i] = phase < 0.5f ? 1.0f : 0.0f;
            oRst[i] = resetLeft > 0 ? 1.0f : 0.0f;
            if (resetLeft > 0) --resetLeft;
        }
    }

private:
    float phase = 0.0f;
    bool wasPlaying = false;
    int resetLeft = 0;
};

// ---------------------------------------------------------------------------
// 8-Schritt-Sequencer
// ---------------------------------------------------------------------------
class SequencerModule : public Module
{
public:
    static constexpr int kSteps = 8;

    SequencerModule() : Module ("sequencer")
    {
        addInput ("clock", "Clock");
        addInput ("reset", "Reset");
        addOutput ("pitch", "Pitch");
        addOutput ("gate", "Gate");
        addOutput ("step", "Step");

        addParam (ParamInfo::knob ("steps", "Steps", 1.0f, (float) kSteps, (float) kSteps, "", 0.0f, 1.0f));
        addParam (ParamInfo::knob ("glide", "Glide", 0.0f, 500.0f, 0.0f, "ms", 80.0f));
        static const int defaults[kSteps] = { 0, 3, 7, 12, 10, 7, 3, -2 };
        for (int s = 0; s < kSteps; ++s)
            addParam (ParamInfo::knob ("pitch" + juce::String (s + 1), "P" + juce::String (s + 1),
                                       -24.0f, 24.0f, (float) defaults[s], "st", 0.0f, 1.0f));
        for (int s = 0; s < kSteps; ++s)
            addParam (ParamInfo::toggle ("gate" + juce::String (s + 1), "G" + juce::String (s + 1), true));
    }

    int uiColumns() const override { return 4; }

    void reset() override { step = kSteps - 1; clockEdge = {}; resetEdge = {}; glide.init = false; }

    void process (int n) override
    {
        const float* clk = in (0);
        const float* rst = in (1);
        float* oPitch = out (0);
        float* oGate = out (1);
        float* oStep = out (2);

        const int numSteps = juce::jlimit (1, kSteps, (int) p (0));
        glide.setTime (p (1), sampleRate);

        for (int i = 0; i < n; ++i)
        {
            if (resetEdge.rising (rst[i]))
                step = numSteps - 1;

            if (clockEdge.rising (clk[i]))
                step = (step + 1) % numSteps;

            step = std::min (step, numSteps - 1);

            const float semis = p (2 + step);
            const bool gateOn = p (2 + kSteps + step) > 0.5f;

            oPitch[i] = glide.next (semis / 12.0f);
            oGate[i] = (gateOn && clk[i] > 0.5f) ? 1.0f : 0.0f;
            oStep[i] = (float) step / (float) kSteps;
        }
    }

private:
    int step = kSteps - 1;
    EdgeDetector clockEdge, resetEdge;
    Smooth glide;
};
} // namespace

void registerSourceModules (std::vector<ModuleType>& list)
{
    auto add = [&list] (const char* id, const char* name, auto factory)
    {
        list.push_back ({ id, name, "Sources", [factory]() { return std::unique_ptr<Module> (factory()); } });
    };

    add ("midi", "MIDI to CV", [] { return new MidiInModule(); });
    add ("audioin", "Audio In", [] { return new AudioInModule(); });
    add ("macros", "Macros (Host)", [] { return new MacroModule(); });
    add ("vco", "VCO", [] { return new VcoModule(); });
    add ("lfo", "LFO", [] { return new LfoModule(); });
    add ("noise", "Noise", [] { return new NoiseModule(); });
    add ("clock", "Clock", [] { return new ClockModule(); });
    add ("sequencer", "Sequencer", [] { return new SequencerModule(); });
}
} // namespace mod
