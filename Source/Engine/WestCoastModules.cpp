/*
    West-Coast-Module nach dem Vorbild der Buchla-200-Serie.

    Komplett eigene Implementierungen (keine fremden Quelltexte): komplexer Oszillator mit
    Wellenfaltung, Lowpass Gate mit Vactrol-Modell, vierfacher Funktionsgenerator,
    Source of Uncertainty und eine sequenzielle Spannungsquelle mit Skip/Stop je Stufe.
    Die Namen sind bewusst generisch gehalten ("Buchla" ist eine Marke).
*/

#include "ModuleFactory.h"
#include "Dsp.h"
#include "DspBlocks.h"

#include <algorithm>
#include <array>

namespace mod
{
namespace
{
inline float foldTri (float x)
{
    // Dreiecksfaltung: identisch zu x fuer |x| <= 1, danach wird an +-1 gespiegelt.
    return (2.0f / kPi) * std::asin (std::sin (0.5f * kPi * x));
}

// ---------------------------------------------------------------------------
// Complex Oscillator: Hauptoszillator + Modulationsoszillator, FM, AM, Timbre-Faltung
// ---------------------------------------------------------------------------
class ComplexOscModule : public Module
{
public:
    enum { Coarse, Fine, Ratio, ModWave, Fm, Am, Timbre, Sym };

    ComplexOscModule() : Module ("wc_complex")
    {
        addInput ("voct", "V/Oct");
        addInput ("modpitch", "Mod Pitch");
        addInput ("fm", "FM");
        addInput ("timbre", "Timbre");
        addInput ("sym", "Sym");
        addOutput ("principal", "Princ");
        addOutput ("mod", "Mod");
        addOutput ("complex", "Complex");

        addParam (ParamInfo::knob ("coarse", "Coarse", -36.0f, 36.0f, 0.0f, "st", 0.0f, 1.0f));
        addParam (ParamInfo::knob ("fine", "Fine", -100.0f, 100.0f, 0.0f, "ct"));
        addParam (ParamInfo::knob ("ratio", "Mod Ratio", 0.25f, 8.0f, 1.0f, "x", 1.0f));
        addParam (ParamInfo::choice ("modwave", "Mod Wave", { "Sine", "Triangle", "Square" }, 0));
        addParam (ParamInfo::knob ("fmamt", "FM", 0.0f, 1.0f, 0.0f));
        addParam (ParamInfo::knob ("amamt", "AM", 0.0f, 1.0f, 0.0f));
        addParam (ParamInfo::knob ("timbre", "Timbre", 0.0f, 1.0f, 0.3f));
        addParam (ParamInfo::knob ("sym", "Symmetry", -1.0f, 1.0f, 0.0f));
    }

    void reset() override { ph1 = ph2 = 0.0; }

    void process (int n) override
    {
        const float* vo = in (0);
        const float* mp = in (1);
        const float* fmIn = in (2);
        const float* tIn = in (3);
        const float* sIn = in (4);
        float* oP = out (0);
        float* oM = out (1);
        float* oC = out (2);

        const float base = p (Coarse) / 12.0f + p (Fine) / 1200.0f;
        const float ratio = p (Ratio);
        const int wave = (int) p (ModWave);
        const float fmAmt = p (Fm), amAmt = p (Am);
        const double maxF = 0.45 * sampleRate;

        for (int i = 0; i < n; ++i)
        {
            const double f1 = clampv<double> ((double) kC4Hz * std::exp2 ((double) (base + vo[i])), 0.01, maxF);
            const double f2 = clampv<double> (f1 * (double) ratio * std::exp2 ((double) mp[i]), 0.01, maxF);
            ph1 += f1 / sampleRate; ph1 -= std::floor (ph1);
            ph2 += f2 / sampleRate; ph2 -= std::floor (ph2);

            float m;
            const float q = (float) ph2;
            if (wave == 0)      m = std::sin (kTwoPi * q);
            else if (wave == 1) m = 1.0f - 4.0f * std::abs (q - 0.5f);
            else                m = q < 0.5f ? 1.0f : -1.0f;

            const float idx = fmAmt * 6.0f + fmIn[i] * 3.0f;
            const float s = std::sin (kTwoPi * (float) ph1 + idx * m);
            const float sAm = s * (1.0f - amAmt + amAmt * (0.5f + 0.5f * m));

            const float tim = clampv (p (Timbre) + tIn[i], 0.0f, 1.0f);
            const float sym = clampv (p (Sym) + sIn[i], -1.0f, 1.0f);
            const float x = (1.0f + tim * 9.0f) * sAm + sym * 2.0f;

            oP[i] = s;
            oM[i] = m;
            oC[i] = foldTri (x);
        }
    }

private:
    double ph1 = 0.0, ph2 = 0.0;
};

// ---------------------------------------------------------------------------
// Lowpass Gate: Vactrol-Modell (schneller Anstieg, helligkeitsabhaengiger Abfall)
// ---------------------------------------------------------------------------
class LowpassGateModule : public Module
{
public:
    enum { Mode, Level, Amount, Decay };

    LowpassGateModule() : Module ("wc_lpg")
    {
        addInput ("in", "In");
        addInput ("cv", "CV");
        addInput ("ping", "Ping");
        addOutput ("out", "Out");
        addOutput ("env", "Vactrol");

        addParam (ParamInfo::choice ("mode", "Mode", { "Combo", "Lowpass", "VCA" }, 0));
        addParam (ParamInfo::knob ("level", "Level", 0.0f, 1.0f, 0.0f));
        addParam (ParamInfo::knob ("amount", "CV Amt", 0.0f, 1.0f, 1.0f));
        addParam (ParamInfo::knob ("decay", "Decay", 0.02f, 3.0f, 0.25f, "s", 0.3f));
    }

    void reset() override { v = 0.0f; s = 0.0f; pingLeft = 0; ping = {}; }

    void process (int n) override
    {
        const float* x = in (0);
        const float* cv = in (1);
        const float* pg = in (2);
        float* o = out (0);
        float* e = out (1);

        const int mode = (int) p (Mode);
        const float level = p (Level), amt = p (Amount);
        const float aAtt = 1.0f - std::exp (-1.0f / (0.0015f * (float) sampleRate));
        const float decay = std::max (0.005f, p (Decay));
        const int pingLen = (int) (0.004 * sampleRate) + 1;

        for (int i = 0; i < n; ++i)
        {
            if (ping.rising (pg[i])) pingLeft = pingLen;
            float target = clampv (cv[i] * amt + level, 0.0f, 1.0f);
            if (pingLeft > 0) { target = 1.0f; --pingLeft; }

            if (target > v)
                v += aAtt * (target - v);
            else
            {
                const float tau = decay * (0.12f + 0.88f * (1.0f - v));
                v += (target - v) * (1.0f - std::exp (-1.0f / (tau * (float) sampleRate)));
            }
            v = clampv (v, 0.0f, 1.0f);

            float y = x[i];
            if (mode != 2)   // Lowpass: einpoliges Filter, Grenzfrequenz folgt dem Vactrol
            {
                const float fc = std::min (20.0f * std::pow (900.0f, v), 0.45f * (float) sampleRate);
                const float g = std::tan (kPi * fc / (float) sampleRate);
                const float v1 = (y - s) * g / (1.0f + g);
                const float lp = v1 + s;
                s = lp + v1;
                y = lp;
            }
            if (mode != 1) y *= v;   // VCA-Anteil
            o[i] = y;
            e[i] = v;
        }
    }

private:
    float v = 0.0f, s = 0.0f;
    int pingLeft = 0;
    EdgeDetector ping;
};

// ---------------------------------------------------------------------------
// Function Generator: 4 Kanaele, Rise/Fall/Curve, Loop, EOC. Unverbundene Trigger-Eingaenge
// werden vom EOC des Vorgaengerkanals getriggert (Kanaele lassen sich so verketten).
// ---------------------------------------------------------------------------
class FunctionGenModule : public Module
{
public:
    static constexpr int kCh = 4;

    FunctionGenModule() : Module ("wc_function")
    {
        for (int c = 0; c < kCh; ++c) addInput ("trig" + juce::String (c + 1), "Trig " + juce::String (c + 1));
        for (int c = 0; c < kCh; ++c)
        {
            addOutput ("out" + juce::String (c + 1), "Out " + juce::String (c + 1));
            addOutput ("eoc" + juce::String (c + 1), "EOC " + juce::String (c + 1));
        }
        addOutput ("max", "Max");

        for (int c = 0; c < kCh; ++c)
        {
            const juce::String n = juce::String (c + 1);
            addParam (ParamInfo::knob ("rise" + n, "Rise " + n, 0.001f, 20.0f, 0.01f, "s", 0.2f));
            addParam (ParamInfo::knob ("fall" + n, "Fall " + n, 0.001f, 20.0f, 0.3f, "s", 0.2f));
            addParam (ParamInfo::knob ("curve" + n, "Curve " + n, -1.0f, 1.0f, -0.5f));
            addParam (ParamInfo::toggle ("loop" + n, "Loop " + n, false));
        }
    }

    void reset() override { for (auto& c : ch) c = {}; }

    void process (int n) override
    {
        const float sr = (float) sampleRate;
        for (int i = 0; i < n; ++i)
        {
            bool prevEoc = false;
            float mx = 0.0f;
            for (int c = 0; c < kCh; ++c)
            {
                Chan& k = ch[(size_t) c];
                const int pb = c * 4;
                const float rise = std::max (0.0005f, p (pb)), fall = std::max (0.0005f, p (pb + 1));
                const float curve = p (pb + 2);
                const bool loop = p (pb + 3) > 0.5f;

                const bool trig = isConnected (c) ? k.ed.rising (in (c)[i])
                                                  : (c > 0 && prevEoc && ! k.eocPrev);
                if (! isConnected (c)) k.ed.high = false;
                k.eocPrev = prevEoc;

                bool eoc = false;
                // Loop laeuft auch ohne Trigger von selbst an
                if (trig || (loop && k.stage == 0)) { k.stage = 1; k.x = 0.0f; k.from = k.v; }

                if (k.stage == 1)
                {
                    k.x += 1.0f / (rise * sr);
                    if (k.x >= 1.0f) { k.x = 0.0f; k.stage = 2; k.v = 1.0f; }
                    else k.v = k.from + (1.0f - k.from) * shape (k.x, curve);
                }
                else if (k.stage == 2)
                {
                    k.x += 1.0f / (fall * sr);
                    if (k.x >= 1.0f)
                    {
                        k.v = 0.0f; k.x = 0.0f; eoc = true;
                        if (loop) { k.stage = 1; k.from = 0.0f; } else k.stage = 0;
                    }
                    else k.v = 1.0f - shape (k.x, curve);
                }

                if (eoc) k.pulse.trigger (sampleRate);
                const bool pulseNow = k.pulse.process();
                out (c * 2)[i] = k.v;
                out (c * 2 + 1)[i] = pulseNow ? 1.0f : 0.0f;
                mx = std::max (mx, k.v);
                prevEoc = eoc || pulseNow;
            }
            out (kCh * 2)[i] = mx;
        }
    }

private:
    struct Chan
    {
        EdgeDetector ed;
        PulseGen pulse;
        int stage = 0;
        float x = 0.0f, from = 0.0f, v = 0.0f;
        bool eocPrev = false;
    };

    /** -1: logarithmisch (schneller Start), 0: linear, +1: exponentiell (langsamer Start). */
    static float shape (float x, float c)
    {
        return c >= 0.0f ? std::pow (x, 1.0f + 3.0f * c) : 1.0f - std::pow (1.0f - x, 1.0f - 3.0f * c);
    }

    std::array<Chan, kCh> ch;
};

// ---------------------------------------------------------------------------
// Source of Uncertainty: Rauschen, Stepped, Smooth, Fluctuating (langsame Zufallsdrift)
// ---------------------------------------------------------------------------
class UncertaintyModule : public Module
{
public:
    enum { Rate, Dist, Slew };

    UncertaintyModule() : Module ("wc_uncertainty")
    {
        addInput ("clock", "Clock");
        addOutput ("noise", "Noise");
        addOutput ("stepped", "Stepped");
        addOutput ("smooth", "Smooth");
        addOutput ("fluct", "Fluct");
        addOutput ("trig", "Trig");
        addOutput ("low", "-3 dB");      // Rauschfarben wie bei der Vorlage: -3, 0 und +3 dB/Okt
        addOutput ("high", "+3 dB");

        addParam (ParamInfo::knob ("rate", "Rate", 0.05f, 100.0f, 4.0f, "Hz", 3.0f));
        addParam (ParamInfo::knob ("dist", "Gauss", 0.0f, 1.0f, 0.0f));
        addParam (ParamInfo::knob ("slew", "Slew", 1.0f, 2000.0f, 80.0f, "ms", 100.0f));
    }

    void reset() override { stepped = 0.0f; smoothZ = 0.0f; fl = 0.0f; phase = 0.0; ed = {}; pulse = {}; pink = {}; last = 0.0f; }

    void process (int n) override
    {
        const bool ext = isConnected (0);
        const float* clk = in (0);
        const float rate = p (Rate);
        const float dist = p (Dist);
        const float aSlew = 1.0f - std::exp (-1.0f / (0.001f * p (Slew) * (float) sampleRate));
        const float aFl = 1.0f - std::exp (-kTwoPi * (rate * 0.5f) / (float) sampleRate);
        const float flGain = 0.5f / std::max (0.02f, std::sqrt (aFl / (2.0f - aFl)) * 0.577f);

        for (int i = 0; i < n; ++i)
        {
            const float w = rng.white();
            bool tick = false;
            if (ext) tick = ed.rising (clk[i]);
            else
            {
                phase += rate / sampleRate;
                if (phase >= 1.0) { phase -= std::floor (phase); tick = true; }
            }
            if (tick)
            {
                const float u = rng.white();
                const float g = clampv ((u + rng.white() + rng.white() + rng.white()) * 0.5f, -1.0f, 1.0f);
                stepped = u + dist * (g - u);
                pulse.trigger (sampleRate);
            }
            smoothZ += aSlew * (stepped - smoothZ);
            fl += aFl * (w - fl);

            const float pk = pink.process (w);
            out (5)[i] = clampv (pk * 3.0f, -1.0f, 1.0f);
            out (6)[i] = 0.5f * (w - last);
            last = w;
            out (0)[i] = w;
            out (1)[i] = stepped;
            out (2)[i] = smoothZ;
            out (3)[i] = clampv (fl * flGain, -1.0f, 1.0f);
            out (4)[i] = pulse.process() ? 1.0f : 0.0f;
        }
    }

private:
    Rng rng { 0x9e3779b9u };
    EdgeDetector ed;
    PulseGen pulse;
    blocks::Pink pink;
    float last = 0.0f;
    double phase = 0.0;
    float stepped = 0.0f, smoothZ = 0.0f, fl = 0.0f;
};

// ---------------------------------------------------------------------------
// Sequential Voltage Source: 8 Stufen, je Spannung, Skip und Stop; Start-Eingang setzt fort
// ---------------------------------------------------------------------------
class SeqVoltageModule : public Module
{
public:
    static constexpr int kSteps = 8;
    enum { Length, VoltBase };

    SeqVoltageModule() : Module ("wc_seqvolt")
    {
        addInput ("clock", "Clock");
        addInput ("reset", "Reset");
        addInput ("start", "Start");
        addOutput ("cv", "CV");
        addOutput ("pulse", "Pulse");
        addOutput ("eos", "EOS");

        addParam (ParamInfo::knob ("length", "Length", 1.0f, (float) kSteps, (float) kSteps, "", 0.0f, 1.0f));
        static const float defaults[kSteps] = { 0.0f, 0.25f, 0.5f, 0.25f, 0.75f, 0.5f, 0.25f, 0.0f };
        for (int s = 0; s < kSteps; ++s)
            addParam (ParamInfo::knob ("v" + juce::String (s + 1), "V" + juce::String (s + 1), -2.0f, 2.0f, defaults[s], "V"));
        for (int s = 0; s < kSteps; ++s)
            addParam (ParamInfo::toggle ("skip" + juce::String (s + 1), "Skip " + juce::String (s + 1), false));
        for (int s = 0; s < kSteps; ++s)
            addParam (ParamInfo::toggle ("stop" + juce::String (s + 1), "Stop " + juce::String (s + 1), false));
    }

    void reset() override { cur = 0; halted = false; edC = edR = edS = {}; pulse = {}; eos = {}; }

    void process (int n) override
    {
        const float* clk = in (0);
        const float* rst = in (1);
        const float* st = in (2);

        for (int i = 0; i < n; ++i)
        {
            const int len = juce::jlimit (1, kSteps, (int) std::lround (p (Length)));
            if (cur >= len) cur = 0;

            const bool r = edR.rising (rst[i]);
            const bool s = edS.rising (st[i]);
            const bool c = edC.rising (clk[i]);

            if (s) halted = false;
            if (r) { cur = 0; halted = false; pulse.trigger (sampleRate); }
            else if (c && ! halted)
            {
                int next = cur;
                bool wrapped = false;
                for (int k = 1; k <= len; ++k)
                {
                    const int cand = (cur + k) % len;
                    if (cur + k >= len) wrapped = true;
                    if (p (1 + kSteps + cand) < 0.5f) { next = cand; break; }
                    if (k == len) wrapped = false;   // alles uebersprungen: stehen bleiben
                }
                if (wrapped) eos.trigger (sampleRate);
                cur = next;
                pulse.trigger (sampleRate);
                if (p (1 + 2 * kSteps + cur) > 0.5f) halted = true;
            }

            out (0)[i] = p (VoltBase + cur);
            out (1)[i] = pulse.process() ? 1.0f : 0.0f;
            out (2)[i] = eos.process() ? 1.0f : 0.0f;
        }
    }

private:
    int cur = 0;
    bool halted = false;
    EdgeDetector edC, edR, edS;
    PulseGen pulse, eos;
};
} // namespace

void registerWestCoastModules (std::vector<ModuleType>& list)
{
    auto add = [&list] (const char* id, const char* name, auto factory)
    {
        list.push_back ({ id, name, "West Coast", [factory]() { return std::unique_ptr<Module> (factory()); } });
    };

    add ("wc_complex", "Complex Osc", [] { return new ComplexOscModule(); });
    add ("wc_lpg", "Lowpass Gate", [] { return new LowpassGateModule(); });
    add ("wc_function", "Function Gen", [] { return new FunctionGenModule(); });
    add ("wc_uncertainty", "Uncertainty", [] { return new UncertaintyModule(); });
    add ("wc_seqvolt", "Seq Voltage", [] { return new SeqVoltageModule(); });
}
} // namespace mod
