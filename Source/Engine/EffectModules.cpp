#include "ModuleFactory.h"
#include "Dsp.h"

#include <algorithm>

namespace mod
{
namespace
{
// ---------------------------------------------------------------------------
// Delay mit Feedback und Tonblende
// ---------------------------------------------------------------------------
class DelayModule : public Module
{
public:
    enum { Time, Feedback, Tone, Mix };

    DelayModule() : Module ("delay")
    {
        addInput ("in", "In");
        addInput ("time", "Time");
        addOutput ("out", "Out");
        addParam (ParamInfo::knob ("time", "Time", 1.0f, 2000.0f, 350.0f, "ms", 300.0f));
        addParam (ParamInfo::knob ("feedback", "Fdbk", 0.0f, 0.95f, 0.4f));
        addParam (ParamInfo::knob ("tone", "Tone", 200.0f, 18000.0f, 5000.0f, "Hz", 3000.0f));
        addParam (ParamInfo::knob ("mix", "Mix", 0.0f, 1.0f, 0.35f));
    }

    void prepare (double sr) override
    {
        Module::prepare (sr);
        size = (int) (sr * 2.2) + 8;
        buffer.assign ((size_t) size, 0.0f);
        write = 0;
        lp = 0.0f;
        timeSmooth.init = false;
    }

    void reset() override
    {
        std::fill (buffer.begin(), buffer.end(), 0.0f);
        lp = 0.0f;
    }

    void process (int n) override
    {
        const float* x = in (0);
        const float* tcv = in (1);
        float* o = out (0);

        timeSmooth.setTime (60.0f, sampleRate);
        const float fb = p (Feedback);
        const float mix = p (Mix);
        const float lpCoef = 1.0f - std::exp (-kTwoPi * p (Tone) / (float) sampleRate);
        const float maxDelay = (float) (size - 4);

        for (int i = 0; i < n; ++i)
        {
            const float ms = timeSmooth.next (p (Time) * std::exp2 (tcv[i]));
            const float d = clampv (ms * 0.001f * (float) sampleRate, 1.0f, maxDelay);

            float rp = (float) write - d;
            if (rp < 0.0f) rp += (float) size;
            const float frac = rp - std::floor (rp);
            const int i0 = (int) rp % size;          // rp + size kann auf genau size gerundet werden
            const int i1 = (i0 + 1) % size;
            const float wet = buffer[(size_t) i0] * (1.0f - frac) + buffer[(size_t) i1] * frac;

            lp += lpCoef * (wet - lp);
            buffer[(size_t) write] = std::tanh (x[i] + lp * fb);
            write = (write + 1) % size;

            o[i] = x[i] * (1.0f - mix) + wet * mix;
        }
    }

private:
    std::vector<float> buffer;
    int size = 0, write = 0;
    float lp = 0.0f;
    Smooth timeSmooth;
};

// ---------------------------------------------------------------------------
// Hall (Freeverb)
// ---------------------------------------------------------------------------
class ReverbModule : public Module
{
public:
    ReverbModule() : Module ("reverb")
    {
        addInput ("in", "In");
        addOutput ("l", "L");
        addOutput ("r", "R");
        addParam (ParamInfo::knob ("size", "Size", 0.0f, 1.0f, 0.5f));
        addParam (ParamInfo::knob ("damp", "Damp", 0.0f, 1.0f, 0.5f));
        addParam (ParamInfo::knob ("width", "Width", 0.0f, 1.0f, 1.0f));
        addParam (ParamInfo::knob ("mix", "Mix", 0.0f, 1.0f, 0.3f));
    }

    void prepare (double sr) override
    {
        Module::prepare (sr);
        reverb.setSampleRate (sr);
        reverb.reset();
    }

    void reset() override { reverb.reset(); }

    void process (int n) override
    {
        juce::Reverb::Parameters rp;
        rp.roomSize = p (0);
        rp.damping = p (1);
        rp.width = p (2);
        rp.wetLevel = 0.33f;
        rp.dryLevel = 0.0f;
        rp.freezeMode = 0.0f;
        reverb.setParameters (rp);

        const float* x = in (0);
        float* ol = out (0);
        float* orr = out (1);
        const float mix = p (3);

        for (int i = 0; i < n; ++i) { tl[(size_t) i] = x[i]; tr[(size_t) i] = x[i]; }
        reverb.processStereo (tl.data(), tr.data(), n);

        for (int i = 0; i < n; ++i)
        {
            ol[i] = x[i] * (1.0f - mix) + tl[(size_t) i] * mix;
            orr[i] = x[i] * (1.0f - mix) + tr[(size_t) i] * mix;
        }
    }

private:
    juce::Reverb reverb;
    Buffer tl {}, tr {};
};

// ---------------------------------------------------------------------------
// Oszilloskop
// ---------------------------------------------------------------------------
class ScopeImpl : public ScopeModule
{
public:
    enum { Time, Level };

    ScopeImpl() : ScopeModule ("scope")
    {
        addInput ("in", "In");
        addOutput ("thru", "Thru");
        addParam (ParamInfo::knob ("time", "Time", 1.0f, 64.0f, 8.0f, "x", 8.0f, 1.0f));
        addParam (ParamInfo::knob ("trig", "Trig", -1.0f, 1.0f, 0.0f));
        for (auto& v : display) v.store (0.0f);
    }

    int uiColumns() const override { return 2; }

    void reset() override { state = Idle; idleCount = 0; prev = 0.0f; }

    void copyDisplay (float* dest) const override
    {
        for (int i = 0; i < kPoints; ++i)
            dest[i] = display[(size_t) i].load (std::memory_order_relaxed);
    }

    void process (int n) override
    {
        const float* x = in (0);
        float* o = out (0);
        const int decim = std::max (1, (int) p (Time));
        const float trig = p (Level);

        for (int i = 0; i < n; ++i)
        {
            o[i] = x[i];

            if (state == Idle)
            {
                ++idleCount;
                const bool crossed = prev < trig && x[i] >= trig;
                if (crossed || idleCount > decim * kPoints * 2)
                {
                    state = Capturing;
                    fill = 0;
                    decimCount = 0;
                    idleCount = 0;
                }
            }

            if (state == Capturing)
            {
                if (decimCount == 0)
                {
                    work[(size_t) fill++] = x[i];
                    if (fill >= kPoints)
                    {
                        for (int k = 0; k < kPoints; ++k)
                            display[(size_t) k].store (work[(size_t) k], std::memory_order_relaxed);
                        state = Idle;
                    }
                }
                decimCount = (decimCount + 1) % decim;
            }

            prev = x[i];
        }
    }

private:
    enum State { Idle, Capturing };
    State state = Idle;
    int fill = 0, decimCount = 0, idleCount = 0;
    float prev = 0.0f;
    std::array<float, kPoints> work {};
    std::array<std::atomic<float>, kPoints> display;
};

// ---------------------------------------------------------------------------
// Stereo-Ausgang
// ---------------------------------------------------------------------------
class OutputModule : public Module
{
public:
    enum { Level, SoftClip };

    OutputModule() : Module ("output")
    {
        addInput ("l", "L");
        addInput ("r", "R");
        addParam (ParamInfo::knob ("level", "Level", 0.0f, 1.5f, 0.7f));
        addParam (ParamInfo::toggle ("softclip", "Soft Clip", true));
    }

    int uiColumns() const override { return 1; }

    void process (int n) override
    {
        if (ctx == nullptr || ctx->outL == nullptr || ctx->outR == nullptr)
            return;

        const float* l = in (0);
        const float* r = isConnected (1) ? in (1) : in (0);
        const bool clip = p (SoftClip) > 0.5f;
        level.setTime (5.0f, sampleRate);

        for (int i = 0; i < n; ++i)
        {
            const float g = level.next (p (Level));
            float a = l[i] * g;
            float b = r[i] * g;
            if (clip) { a = std::tanh (a); b = std::tanh (b); }
            ctx->outL[i] += a;
            ctx->outR[i] += b;
        }
    }

private:
    Smooth level;
};
} // namespace

void registerEffectModules (std::vector<ModuleType>& list)
{
    auto add = [&list] (const char* id, const char* name, const char* cat, auto factory)
    {
        list.push_back ({ id, name, cat, [factory]() { return std::unique_ptr<Module> (factory()); } });
    };

    add ("delay", "Delay", "Effects", [] { return new DelayModule(); });
    add ("reverb", "Reverb", "Effects", [] { return new ReverbModule(); });
    add ("scope", "Scope", "Utilities", [] { return new ScopeImpl(); });
    add ("output", "Output", "Output", [] { return new OutputModule(); });
}
} // namespace mod
