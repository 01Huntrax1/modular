#include "ModuleFactory.h"
#include "Dsp.h"

#include <algorithm>

namespace mod
{
namespace
{
// ---------------------------------------------------------------------------
// ADSR
// ---------------------------------------------------------------------------
class AdsrModule : public Module
{
public:
    enum { Attack, Decay, Sustain, Release };
    enum class Stage { Idle, Attack, Decay, Sustain, Release };

    AdsrModule() : Module ("adsr")
    {
        addInput ("gate", "Gate");
        addOutput ("env", "Env");
        addOutput ("inv", "Inv");
        addParam (ParamInfo::knob ("attack", "A", 0.001f, 10.0f, 0.01f, "s", 0.3f));
        addParam (ParamInfo::knob ("decay", "D", 0.005f, 10.0f, 0.3f, "s", 0.5f));
        addParam (ParamInfo::knob ("sustain", "S", 0.0f, 1.0f, 0.6f));
        addParam (ParamInfo::knob ("release", "R", 0.005f, 10.0f, 0.4f, "s", 0.5f));
    }

    void reset() override { value = 0.0f; stage = Stage::Idle; gateEdge = {}; gateHigh = false; }

    void process (int n) override
    {
        const float* gate = in (0);
        float* o = out (0);
        float* inv = out (1);

        const float sr = (float) sampleRate;
        const float aCoef = 1.0f - std::exp (-1.0f / (std::max (0.0001f, p (Attack) / 1.466f) * sr));
        const float dCoef = 1.0f - std::exp (-1.0f / (std::max (0.0001f, p (Decay) / 4.6f) * sr));
        const float rCoef = 1.0f - std::exp (-1.0f / (std::max (0.0001f, p (Release) / 4.6f) * sr));
        const float sus = p (Sustain);

        for (int i = 0; i < n; ++i)
        {
            const bool wasHigh = gateHigh;
            gateHigh = gateHigh ? gate[i] > 0.3f : gate[i] > 0.6f;

            if (gateHigh && ! wasHigh)
                stage = Stage::Attack;
            else if (! gateHigh && wasHigh)
                stage = Stage::Release;

            switch (stage)
            {
                case Stage::Idle:
                    value = 0.0f;
                    break;
                case Stage::Attack:
                    value += aCoef * (1.3f - value);
                    if (value >= 1.0f) { value = 1.0f; stage = Stage::Decay; }
                    break;
                case Stage::Decay:
                    value += dCoef * (sus - value);
                    if (std::abs (value - sus) < 1e-4f) stage = Stage::Sustain;
                    break;
                case Stage::Sustain:
                    value += dCoef * (sus - value);
                    break;
                case Stage::Release:
                    value += rCoef * (0.0f - value);
                    if (value < 1e-5f) { value = 0.0f; stage = Stage::Idle; }
                    break;
            }

            o[i] = value;
            inv[i] = 1.0f - value;
        }
    }

private:
    float value = 0.0f;
    Stage stage = Stage::Idle;
    bool gateHigh = false;
    EdgeDetector gateEdge;
};

// ---------------------------------------------------------------------------
// State-Variable-Filter (TPT)
// ---------------------------------------------------------------------------
class VcfModule : public Module
{
public:
    enum { Cutoff, Res, Drive, CvAmt };

    VcfModule() : Module ("vcf")
    {
        addInput ("in", "In");
        addInput ("cutoff", "Cutoff");
        addInput ("res", "Res");
        addOutput ("lp", "LP");
        addOutput ("bp", "BP");
        addOutput ("hp", "HP");
        addOutput ("notch", "Notch");
        addParam (ParamInfo::knob ("cutoff", "Cutoff", 20.0f, 20000.0f, 1500.0f, "Hz", 800.0f));
        addParam (ParamInfo::knob ("res", "Res", 0.0f, 1.0f, 0.2f));
        addParam (ParamInfo::knob ("drive", "Drive", 0.0f, 1.0f, 0.0f));
        addParam (ParamInfo::knob ("cvamt", "CV Amt", 0.0f, 6.0f, 1.0f, "oct"));
    }

    void reset() override { ic1 = ic2 = 0.0f; cut.init = false; }

    void process (int n) override
    {
        const float* x = in (0);
        const float* cv = in (1);
        const float* resCv = in (2);
        float* lp = out (0);
        float* bp = out (1);
        float* hp = out (2);
        float* nt = out (3);

        cut.setTime (8.0f, sampleRate);
        const float amt = p (CvAmt);
        const float driveGain = 1.0f + 4.0f * p (Drive);
        const float maxF = 0.45f * (float) sampleRate;

        for (int i = 0; i < n; ++i)
        {
            const float base = cut.next (p (Cutoff));
            const float fc = clampv (base * std::exp2 (cv[i] * amt), 10.0f, maxF);
            const float g = std::tan (kPi * fc / (float) sampleRate);
            const float r = clampv (p (Res) + resCv[i], 0.0f, 1.0f);
            const float k = 2.0f * (1.0f - 0.98f * r);

            const float a1 = 1.0f / (1.0f + g * (g + k));
            const float a2 = g * a1;
            const float a3 = g * a2;

            float v0 = x[i];
            if (driveGain > 1.0f)
                v0 = std::tanh (v0 * driveGain) / std::tanh (driveGain);

            const float v3 = v0 - ic2;
            const float v1 = a1 * ic1 + a2 * v3;
            const float v2 = ic2 + a2 * ic1 + a3 * v3;
            ic1 = 2.0f * v1 - ic1;
            ic2 = 2.0f * v2 - ic2;

            lp[i] = v2;
            bp[i] = v1;
            hp[i] = v0 - k * v1 - v2;
            nt[i] = v0 - k * v1;
        }
    }

private:
    float ic1 = 0.0f, ic2 = 0.0f;
    Smooth cut;
};

// ---------------------------------------------------------------------------
// Moog-artiger Leiterfilter
// ---------------------------------------------------------------------------
class LadderModule : public Module
{
public:
    enum { Cutoff, Res, Drive, CvAmt };

    LadderModule() : Module ("ladder")
    {
        addInput ("in", "In");
        addInput ("cutoff", "Cutoff");
        addOutput ("lp24", "LP 24");
        addOutput ("lp12", "LP 12");
        addParam (ParamInfo::knob ("cutoff", "Cutoff", 20.0f, 20000.0f, 1000.0f, "Hz", 800.0f));
        addParam (ParamInfo::knob ("res", "Res", 0.0f, 1.0f, 0.3f));
        addParam (ParamInfo::knob ("drive", "Drive", 0.0f, 1.0f, 0.2f));
        addParam (ParamInfo::knob ("cvamt", "CV Amt", 0.0f, 6.0f, 1.0f, "oct"));
    }

    void reset() override { s[0] = s[1] = s[2] = s[3] = 0.0f; cut.init = false; }

    void process (int n) override
    {
        const float* x = in (0);
        const float* cv = in (1);
        float* o24 = out (0);
        float* o12 = out (1);

        cut.setTime (8.0f, sampleRate);
        const float amt = p (CvAmt);
        const float k = 4.0f * p (Res);
        const float gain = 1.0f + 3.0f * p (Drive);
        const float maxF = 0.4f * (float) sampleRate;

        for (int i = 0; i < n; ++i)
        {
            const float fc = clampv (cut.next (p (Cutoff)) * std::exp2 (cv[i] * amt), 10.0f, maxF);
            const float g = 1.0f - std::exp (-kTwoPi * fc / (float) sampleRate);

            const float u = std::tanh (x[i] * gain - k * s[3]);
            const float t0 = std::tanh (s[0]);
            const float t1 = std::tanh (s[1]);
            const float t2 = std::tanh (s[2]);
            const float t3 = std::tanh (s[3]);

            s[0] += g * (u - t0);
            s[1] += g * (t0 - t1);
            s[2] += g * (t1 - t2);
            s[3] += g * (t2 - t3);

            const float makeup = 1.0f + 0.5f * p (Res);
            o24[i] = s[3] * makeup;
            o12[i] = s[1] * makeup;
        }
    }

private:
    float s[4] = { 0, 0, 0, 0 };
    Smooth cut;
};

// ---------------------------------------------------------------------------
// VCA
// ---------------------------------------------------------------------------
class VcaModule : public Module
{
public:
    VcaModule() : Module ("vca")
    {
        addInput ("in", "In");
        addInput ("cv", "CV", 1.0f);
        addOutput ("out", "Out");
        addParam (ParamInfo::knob ("gain", "Gain", 0.0f, 1.0f, 1.0f));
        addParam (ParamInfo::choice ("response", "Response", { "Linear", "Exponential" }, 0));
    }

    int uiColumns() const override { return 1; }

    void process (int n) override
    {
        const float* x = in (0);
        const float* cv = in (1);
        float* o = out (0);
        const bool expo = p (1) > 0.5f;
        gain.setTime (5.0f, sampleRate);

        for (int i = 0; i < n; ++i)
        {
            const float g = gain.next (p (0));
            const float c = expo ? cv[i] * std::abs (cv[i]) : cv[i];
            o[i] = x[i] * g * c;
        }
    }

private:
    Smooth gain;
};

// ---------------------------------------------------------------------------
// Mixer 4 -> 1
// ---------------------------------------------------------------------------
class MixerModule : public Module
{
public:
    MixerModule() : Module ("mixer")
    {
        for (int i = 1; i <= 4; ++i) addInput ("in" + juce::String (i), "In " + juce::String (i));
        addOutput ("out", "Out");
        addOutput ("inv", "Inv");
        for (int i = 1; i <= 4; ++i)
            addParam (ParamInfo::knob ("lvl" + juce::String (i), "Lvl " + juce::String (i), 0.0f, 1.0f, 0.8f));
        addParam (ParamInfo::knob ("master", "Master", 0.0f, 1.5f, 1.0f));
    }

    int uiColumns() const override { return 3; }

    void process (int n) override
    {
        float* o = out (0);
        float* inv = out (1);
        for (auto& s : smooth) s.setTime (5.0f, sampleRate);
        master.setTime (5.0f, sampleRate);

        for (int i = 0; i < n; ++i)
        {
            float sum = 0.0f;
            for (int c = 0; c < 4; ++c)
                sum += in (c)[i] * smooth[(size_t) c].next (p (c));
            sum *= master.next (p (4));
            o[i] = sum;
            inv[i] = -sum;
        }
    }

private:
    std::array<Smooth, 4> smooth;
    Smooth master;
};

// ---------------------------------------------------------------------------
// Doppel-Attenuverter mit Offset
// ---------------------------------------------------------------------------
class AttenuverterModule : public Module
{
public:
    AttenuverterModule() : Module ("atten")
    {
        addInput ("in1", "In 1");
        addInput ("in2", "In 2");
        addOutput ("out1", "Out 1");
        addOutput ("out2", "Out 2");
        addParam (ParamInfo::knob ("amt1", "Amt 1", -2.0f, 2.0f, 1.0f));
        addParam (ParamInfo::knob ("off1", "Off 1", -5.0f, 5.0f, 0.0f));
        addParam (ParamInfo::knob ("amt2", "Amt 2", -2.0f, 2.0f, 1.0f));
        addParam (ParamInfo::knob ("off2", "Off 2", -5.0f, 5.0f, 0.0f));
    }

    int uiColumns() const override { return 2; }

    void process (int n) override
    {
        for (int c = 0; c < 2; ++c)
        {
            const float* x = in (c);
            float* o = out (c);
            const float a = p (c * 2);
            const float off = p (c * 2 + 1);
            for (int i = 0; i < n; ++i) o[i] = x[i] * a + off;
        }
    }
};

// ---------------------------------------------------------------------------
// Slew Limiter / Glide
// ---------------------------------------------------------------------------
class SlewModule : public Module
{
public:
    SlewModule() : Module ("slew")
    {
        addInput ("in", "In");
        addOutput ("out", "Out");
        addParam (ParamInfo::knob ("rise", "Rise", 0.0f, 2000.0f, 50.0f, "ms", 150.0f));
        addParam (ParamInfo::knob ("fall", "Fall", 0.0f, 2000.0f, 50.0f, "ms", 150.0f));
    }

    int uiColumns() const override { return 2; }
    void reset() override { y = 0.0f; }

    void process (int n) override
    {
        const float* x = in (0);
        float* o = out (0);
        auto coef = [this] (float ms)
        {
            return ms <= 0.01f ? 1.0f : 1.0f - std::exp (-1.0f / (0.001f * ms * (float) sampleRate));
        };
        const float up = coef (p (0));
        const float down = coef (p (1));

        for (int i = 0; i < n; ++i)
        {
            y += (x[i] > y ? up : down) * (x[i] - y);
            o[i] = y;
        }
    }

private:
    float y = 0.0f;
};

// ---------------------------------------------------------------------------
// Sample & Hold / Track & Hold
// ---------------------------------------------------------------------------
class SampleHoldModule : public Module
{
public:
    SampleHoldModule() : Module ("samplehold")
    {
        addInput ("in", "In");
        addInput ("trig", "Trig");
        addOutput ("out", "Out");
        addParam (ParamInfo::toggle ("track", "Track&Hold", false));
    }

    int uiColumns() const override { return 1; }
    void reset() override { held = 0.0f; edge = {}; }

    void process (int n) override
    {
        const float* x = in (0);
        const float* t = in (1);
        float* o = out (0);
        const bool track = p (0) > 0.5f;

        for (int i = 0; i < n; ++i)
        {
            if (edge.rising (t[i])) held = x[i];
            else if (track && edge.high) held = x[i];
            o[i] = held;
        }
    }

private:
    float held = 0.0f;
    EdgeDetector edge;
};

// ---------------------------------------------------------------------------
// Ringmodulator / Multiplizierer
// ---------------------------------------------------------------------------
class RingModModule : public Module
{
public:
    RingModModule() : Module ("ringmod")
    {
        addInput ("a", "A");
        addInput ("b", "B", 1.0f);
        addOutput ("out", "Out");
        addParam (ParamInfo::knob ("mix", "Mix", 0.0f, 1.0f, 1.0f));
    }

    int uiColumns() const override { return 1; }

    void process (int n) override
    {
        const float* a = in (0);
        const float* b = in (1);
        float* o = out (0);
        const float mix = p (0);
        for (int i = 0; i < n; ++i)
            o[i] = a[i] * (1.0f - mix) + a[i] * b[i] * mix;
    }
};

// ---------------------------------------------------------------------------
// Waveshaper
// ---------------------------------------------------------------------------
class WaveshaperModule : public Module
{
public:
    enum { Drive, Shape, Mix, Level };

    WaveshaperModule() : Module ("waveshaper")
    {
        addInput ("in", "In");
        addInput ("drive", "Drive");
        addOutput ("out", "Out");
        addParam (ParamInfo::knob ("drive", "Drive", 0.0f, 1.0f, 0.3f));
        addParam (ParamInfo::choice ("shape", "Shape", { "Soft", "Hard", "Fold", "Asym" }, 0));
        addParam (ParamInfo::knob ("mix", "Mix", 0.0f, 1.0f, 1.0f));
        addParam (ParamInfo::knob ("level", "Level", 0.0f, 1.5f, 0.8f));
    }

    void reset() override { dcX = dcY = 0.0f; }

    void process (int n) override
    {
        const float* x = in (0);
        const float* dcv = in (1);
        float* o = out (0);
        const int shape = (int) p (Shape);
        const float mix = p (Mix);
        const float level = p (Level);
        const float dcCoef = 1.0f - std::exp (-kTwoPi * 10.0f / (float) sampleRate);

        for (int i = 0; i < n; ++i)
        {
            const float d = clampv (p (Drive) + dcv[i], 0.0f, 1.0f);
            const float g = 1.0f + d * 29.0f;
            const float v = x[i] * g;
            float y;

            switch (shape)
            {
                case 0:  y = std::tanh (v) / std::tanh (g); break;
                case 1:  y = clampv (v, -1.0f, 1.0f); break;
                case 2:  y = std::sin (v * 1.5707963f); break;
                default: y = std::tanh (v + 0.5f) - std::tanh (0.5f); y /= std::max (0.2f, std::tanh (g)); break;
            }

            // DC-Blocker (wichtig fuer Asym)
            dcY += dcCoef * (y - dcY);
            y -= dcY;

            o[i] = (x[i] * (1.0f - mix) + y * mix) * level;
        }
    }

private:
    float dcX = 0.0f, dcY = 0.0f;
};
} // namespace

void registerProcessorModules (std::vector<ModuleType>& list)
{
    auto add = [&list] (const char* id, const char* name, const char* cat, auto factory)
    {
        list.push_back ({ id, name, cat, [factory]() { return std::unique_ptr<Module> (factory()); } });
    };

    add ("vcf", "VCF (SVF)", "Filters", [] { return new VcfModule(); });
    add ("ladder", "Ladder Filter", "Filters", [] { return new LadderModule(); });
    add ("adsr", "ADSR", "Modulation", [] { return new AdsrModule(); });
    add ("slew", "Slew / Glide", "Modulation", [] { return new SlewModule(); });
    add ("samplehold", "Sample & Hold", "Modulation", [] { return new SampleHoldModule(); });
    add ("vca", "VCA", "Utilities", [] { return new VcaModule(); });
    add ("mixer", "Mixer 4", "Utilities", [] { return new MixerModule(); });
    add ("atten", "Attenuverter x2", "Utilities", [] { return new AttenuverterModule(); });
    add ("ringmod", "Ring Mod / Mult", "Utilities", [] { return new RingModModule(); });
    add ("waveshaper", "Waveshaper", "Effects", [] { return new WaveshaperModule(); });
}
} // namespace mod
