/*
    Acht Drum-Module nach den Vorlagen (Anordnung wie dort, Grafik und DSP eigene Entwuerfe), ohne Herstellernamen.
    Verhalten nach den Anleitungen: Akzent ist ohne Stecker mit dem Gate verbunden, der Akzentregler wirkt dann
    als Feinpegel; bei Becken und Hi-Hats wird die Tonhoehe ueber die Abspielrate eines 6-Bit-Klangs gestimmt.
    Die ROM-Klaenge des Originals sind nicht enthalten: Becken und Hats werden beim Start selbst erzeugt.
    Pegel 1.0 = 5 V.
*/
#include "DeviceMore.h"
#include "ModuleFactory.h"
#include "DspBlocks.h"

namespace mod
{
namespace
{
using namespace more;

constexpr float kZ = 760.0f / 700.0f;     // Masse aus der auf 700 px vergroesserten Vorlage
inline float Z (float v) { return v * kZ; }
inline float frac (float x) { return x - std::floor (x); }
inline float sqr (float x) { return x * x; }

/** Abklingfaktor je Sample fuer eine Zeit bis -60 dB. */
inline float dec (float seconds, double sr) { return std::exp (-6.9f / (std::max (0.0005f, seconds) * (float) sr)); }
inline float expo (float lo, float hi, float x) { return lo * std::pow (hi / lo, clampv (x, 0.0f, 1.0f)); }

/** Gemeinsame Frontplatte mit Vorlagen-Koordinaten. */
class Drum : public Panel
{
public:
    Drum (const char* id, float zoomWidth, uint32_t top, uint32_t bottom, bool lightInk) : Panel (id, zoomWidth * kZ, 760, 0)
    {
        face (top, bottom, lightInk);
    }

protected:
    int pot (const char* id, const char* name, float def, float x, float y, float d, const char* cap = nullptr, float capDy = -54.0f)
    {
        const int i = k (id, name, def, Z (x), Z (y), d, nullptr, kBlk);
        if (cap != nullptr) text (Z (x), Z (y + capDy), cap, 4);
        return i;
    }
    int inJ (const char* id, const char* name, float x, float y, const char* cap = nullptr)
    {
        if (cap != nullptr) text (Z (x), Z (y - 36.0f), cap, 3);
        return ji (id, name, Z (x), Z (y), nullptr);
    }
    int outJ (const char* id, const char* name, float x, float y, const char* cap = nullptr)
    {
        if (cap != nullptr) text (Z (x), Z (y - 36.0f), cap, 3);
        return jo (id, name, Z (x), Z (y), nullptr);
    }
    void title (float x, float y, const char* t) { text (Z (x), Z (y), t, 6); }
    void cap (float x, float y, const char* t, int size = 4) { text (Z (x), Z (y), t, size); }

    bool hit (EdgeDetector& e, int in, int i) { return e.rising (sig (in, i)); }
    /** Lautstaerke eines Anschlags: ohne Akzentstecker bestimmt der Regler, mit Stecker zusaetzlich das Signal. */
    float accent (int accIn, int i, float knobValue) const
    {
        const float a = isConnected (accIn) ? clampv (sig (accIn, i), 0.0f, 1.0f) : 1.0f;
        return 0.4f + 0.6f * knobValue * a;
    }
};

// ------------------------------------------------------------------ Bassdrum 909
class Bd909 : public Drum
{
public:
    Bd909() : Drum ("d9_bd", 217, 0xffdcdcda, 0xffc6c6c4, false)
    {
        title (150, 12, "BD 909");
        over = pot ("overload", "Overload", 0.0f, 55, 80, 66, "OVERLOAD", -46);
        level = pot ("level", "Level", 0.7f, 165, 80, 66, "LEVEL", -46);
        cap (110, 120, "909");
        attack = pot ("attack", "Attack (Click)", 0.5f, 55, 178, 66, "ATTACK", -44);
        decay = pot ("decay", "Decay", 0.5f, 165, 178, 66, "DECAY", -44);
        cap (110, 222, "TUNE");
        tAtt = pot ("tune_attack", "Tune Attack", 0.15f, 55, 276, 66, "ATTACK", -44);
        tDec = pot ("tune_decay", "Tune Decay", 0.4f, 165, 276, 66, "DECAY", -44);
        osc = pot ("tune", "Osc Tune", 0.45f, 55, 372, 70, "OSC TUNE", -44);
        acc = pot ("accent", "Accent", 0.7f, 165, 372, 70, "ACCENT", -44);
        vcAmt = pot ("vctune_amt", "VC-Tune Amount", 0.5f, 55, 460, 66, "VC-TUNE", -42);
        iAcc = inJ ("accent_in", "Accent In", 165, 458, "ACCENT IN");
        iVc = inJ ("vctune", "VC-Tune", 55, 537);
        iGate = inJ ("gate", "Gate In", 165, 537, "GATE IN");
        iOver = inJ ("vcover", "VC-Overload", 55, 620, "VC-OVERLOAD");
        oOut = outJ ("out", "BD Out", 165, 620, "BD OUT");
    }
    void reset() override { amp = env = envA = click = phase = lp = 0.0f; gate = {}; }
    void prepare (double s) override { sampleRate = s; reset(); }

    void process (int n) override
    {
        const float sr = (float) sampleRate;
        const float dAmp = dec (expo (0.06f, 2.2f, p (decay)), sampleRate), dEnv = dec (expo (0.012f, 0.35f, p (tDec)), sampleRate);
        const float aCoef = 1.0f - std::exp (-1.0f / (expo (0.0003f, 0.02f, p (tAtt)) * sr)), dClick = dec (0.012f, sampleRate);
        for (int i = 0; i < n; ++i)
        {
            if (hit (gate, iGate, i)) { vel = accent (iAcc, i, p (acc)); amp = 1.0f; env = 1.0f; envA = 0.0f; click = 1.0f; phase = 0.0f; }
            envA += (env - envA) * aCoef;
            env *= dEnv;
            const float base = expo (28.0f, 110.0f, p (osc) + sig (iVc, i) * p (vcAmt) * 0.6f);
            phase = frac (phase + base * (1.0f + 5.0f * envA) / sr);
            float y = std::sin (kTwoPi * phase);
            const float drive = clampv (p (over) + sig (iOver, i), 0.0f, 1.0f);
            y = std::tanh (y * (1.3f + 9.0f * drive)) / std::tanh (1.3f + 9.0f * drive);
            const float nz = noise.next();
            lp += 0.45f * (nz - lp);
            const float c = (lp * 0.8f + (click > 0.5f ? 0.5f : 0.0f)) * click * p (attack) * (0.6f + vel);
            click *= dClick;
            out (oOut)[i] = sat ((y * amp + c) * vel * p (level) * 1.3f);
            amp *= dAmp;
        }
    }

private:
    int over, level, attack, decay, tAtt, tDec, osc, acc, vcAmt, iAcc, iVc, iGate, iOver, oOut;
    float amp = 0, env = 0, envA = 0, click = 0, phase = 0, lp = 0, vel = 0;
    EdgeDetector gate;
    Noise noise;
};

// ------------------------------------------------------------------ Toms 909
class Toms909 : public Drum
{
public:
    Toms909() : Drum ("d9_toms", 437, 0xffdcdcda, 0xffc6c6c4, false)
    {
        title (218, 10, "TOMS 909");
        static const char* pre[3] = { "low", "mid", "high" };
        static const char* up[3] = { "LOW", "MID", "HIGH" };
        for (int v = 0; v < 3; ++v)
        {
            auto& t = tom[v];
            const float x = 55.0f + 109.0f * (float) v;
            const juce::String s (pre[v]), n = juce::String (up[v]) + " ";
            cap (x, 34, "LEVEL");
            t.level = pot ((s + "_level").toRawUTF8(), (n + "Level").toRawUTF8(), 0.7f, x, 76, 66);
            cap (x, 113, up[v]);
            t.tune = pot ((s + "_tune").toRawUTF8(), (n + "Tune").toRawUTF8(), 0.5f, x, 176, 66, "TUNE", -44);
            t.decay = pot ((s + "_decay").toRawUTF8(), (n + "Decay").toRawUTF8(), 0.5f, x, 272, 66, "DECAY", -44);
            t.acc = pot ((s + "_accent").toRawUTF8(), (n + "Accent").toRawUTF8(), 0.7f, x, 370, 66, "ACCENT", -44);
            t.iAcc = inJ ((s + "_accin").toRawUTF8(), (n + "Accent In").toRawUTF8(), x, 458, "ACCENT IN");
            t.iGate = inJ ((s + "_gate").toRawUTF8(), (n + "Gate In").toRawUTF8(), x, 537, "GATE IN");
            t.out = outJ (s.toRawUTF8(), (n + "Out").toRawUTF8(), x, 616, (juce::String (up[v]) + " OUT").toRawUTF8());
        }
        const float x = 382;
        static const char* vcName[3] = { "VC-L-TUNE", "VC-M-TUNE", "VC-H-TUNE" };
        for (int v = 0; v < 3; ++v)
        {
            const int row = 2 - v;    // oben High, unten Low
            tom[v].vcAmt = pot ((juce::String (pre[v]) + "_vcamt").toRawUTF8(), vcName[v], 0.5f, x, 76.0f + 98.0f * (float) row, 66, vcName[v], -44);
            tom[v].iVc = inJ ((juce::String (pre[v]) + "_vc").toRawUTF8(), vcName[v], x, 373.0f + 83.0f * (float) row, vcName[v]);
        }
        oMix = outJ ("mix", "Mix Out", x, 616, "MIX OUT");
    }
    void reset() override { for (auto& t : tom) { t.amp = t.amp2 = t.env = t.click = t.ph1 = t.ph2 = t.ph3 = 0.0f; t.gate = {}; } }
    void prepare (double s) override { sampleRate = s; reset(); }

    void process (int n) override
    {
        const float sr = (float) sampleRate;
        static const float lo[3] = { 60.0f, 95.0f, 140.0f }, hi[3] = { 150.0f, 240.0f, 350.0f };
        const float dEnv = dec (0.12f, sampleRate), dClick = dec (0.02f, sampleRate);
        float d1[3], d2[3];
        for (int v = 0; v < 3; ++v)
        {
            const float t = expo (0.08f, 1.3f, p (tom[v].decay));
            d1[v] = dec (t, sampleRate);
            d2[v] = dec (t * 0.45f, sampleRate);
        }
        for (int i = 0; i < n; ++i)
        {
            float mix = 0.0f;
            for (int v = 0; v < 3; ++v)
            {
                auto& t = tom[v];
                if (hit (t.gate, t.iGate, i))
                {
                    t.vel = accent (t.iAcc, i, p (t.acc));
                    t.amp = t.amp2 = t.env = t.click = 1.0f;
                    t.ph1 = t.ph2 = t.ph3 = 0.0f;
                }
                const float f = expo (lo[v], hi[v], p (t.tune) + sig (t.iVc, i) * p (t.vcAmt)) * (1.0f + 0.7f * t.env * t.vel);
                t.ph1 = frac (t.ph1 + f / sr);
                t.ph2 = frac (t.ph2 + f * 1.5f / sr);
                t.ph3 = frac (t.ph3 + f * 1.78f / sr);
                float y = std::sin (kTwoPi * t.ph1) * t.amp + (0.35f * std::sin (kTwoPi * t.ph2) + 0.2f * std::sin (kTwoPi * t.ph3)) * t.amp2;
                y += noise.next() * 0.18f * t.click;
                t.amp *= d1[v];
                t.amp2 *= d2[v];
                t.env *= dEnv;
                t.click *= dClick;
                y = sat (y * 0.85f * t.vel * p (t.level) * 1.3f);
                out (t.out)[i] = y;
                mix += y;
            }
            out (oMix)[i] = sat (mix * 0.7f);
        }
    }

private:
    struct Tom
    {
        int level, tune, decay, acc, vcAmt, iAcc, iGate, iVc, out;
        float amp = 0, amp2 = 0, env = 0, click = 0, ph1 = 0, ph2 = 0, ph3 = 0, vel = 0;
        EdgeDetector gate;
    } tom[3];
    int oMix;
    Noise noise;
};

// ------------------------------------------------------------------ 6-Bit-Klaenge fuer Becken und Hats
constexpr double kRomRate = 32000.0;
enum Rom { romHat = 0, romCrash, romRide };

const std::vector<float>& rom (Rom which)
{
    static const auto build = [] (int type)
    {
        const int len = type == romHat ? 16000 : 64000;
        std::vector<float> data ((size_t) len);
        static const float hat[6] = { 3150.0f, 4420.0f, 5380.0f, 6710.0f, 8150.0f, 9870.0f };
        static const float crash[6] = { 2040.0f, 2930.0f, 4180.0f, 5570.0f, 7390.0f, 9130.0f };
        static const float ride[6] = { 820.0f, 1370.0f, 2350.0f, 3120.0f, 5240.0f, 7810.0f };
        const float* f = type == romHat ? hat : (type == romCrash ? crash : ride);
        Noise nz;
        nz.r += (uint32_t) type * 7919u;
        float ph[6] {}, last = 0.0f;
        for (int i = 0; i < len; ++i)
        {
            float m = 0.0f;
            for (int k_ = 0; k_ < 6; ++k_)
            {
                ph[k_] = frac (ph[k_] + f[k_] / (float) kRomRate);
                m += ph[k_] < 0.5f ? 1.0f : -1.0f;
            }
            // Ringmodulation zweier Rechtecke ergibt die dichten Seitenbaender von Metall
            const float ring = ((ph[0] < 0.5f) != (ph[3] < 0.5f) ? 1.0f : -1.0f) * ((ph[1] < 0.5f) != (ph[4] < 0.5f) ? 1.0f : -1.0f);
            const float x = type == romRide ? m / 8.0f + 0.25f * ring + 0.12f * nz.next() : m / 10.0f + 0.25f * ring + (type == romCrash ? 0.55f : 0.35f) * nz.next();
            const float hp = x - last * (type == romRide ? 0.5f : 0.85f);
            last = x;
            data[(size_t) i] = std::round (clampv (hp * 0.8f, -1.0f, 1.0f) * 31.0f) / 31.0f;
        }
        return data;
    };
    static const std::vector<float> a = build (romHat), b = build (romCrash), c = build (romRide);
    return which == romHat ? a : (which == romCrash ? b : c);
}

/** Abspielen ohne Interpolation: die Stufen gehoeren zum Klang. */
struct Player
{
    double pos = 0.0;
    float next (const std::vector<float>& d, double step)
    {
        const float v = d[(size_t) pos % d.size()];
        pos += step;
        if (pos >= (double) d.size()) pos -= (double) d.size();
        return v;
    }
};

/** Tune-Regler: 0,6 ist die Originalhoehe (Regler etwa auf ein bis zwei Uhr). */
inline double rate (float x, double sr) { return kRomRate / sr * std::pow (2.0, (double) clampv (x, -0.3f, 1.4f) * 4.0 - 2.4); }

class Cymbal909 : public Drum
{
public:
    Cymbal909() : Drum ("d9_cym", 217, 0xffdcdcda, 0xffc6c6c4, false)
    {
        rom (romCrash);
        title (110, 12, "CYMBAL 909");
        line (Z (110), Z (25), Z (110), Z (640));
        for (int v = 0; v < 2; ++v)
        {
            auto& c = cy[v];
            const float x = v == 0 ? 55.0f : 165.0f;
            const juce::String s (v == 0 ? "crash" : "ride"), n (v == 0 ? "Crash " : "Ride ");
            cap (x, 36, "LEVEL");
            c.level = pot ((s + "_level").toRawUTF8(), (n + "Level").toRawUTF8(), 0.7f, x, 76, 66);
            cap (x, 114, v == 0 ? "CRASH" : "RIDE");
            c.tune = pot ((s + "_tune").toRawUTF8(), (n + "Tune").toRawUTF8(), 0.6f, x, 176, 66, "TUNE", -44);
            c.iVc = inJ ((s + "_vc").toRawUTF8(), (n + "VC-Tune").toRawUTF8(), x, 273, "VC-TUNE");
            c.acc = pot ((s + "_accent").toRawUTF8(), (n + "Accent").toRawUTF8(), 0.8f, x, 370, 66, "ACCENT", -44);
            c.iAcc = inJ ((s + "_accin").toRawUTF8(), (n + "Accent In").toRawUTF8(), x, 458, "ACCENT IN");
            c.iGate = inJ ((s + "_gate").toRawUTF8(), (n + "Gate").toRawUTF8(), x, 537, v == 0 ? "CR GATE" : "RD GATE");
            c.out = outJ (s.toRawUTF8(), (n + "Out").toRawUTF8(), x, 616, v == 0 ? "CR OUT" : "RD OUT");
        }
    }
    void reset() override { for (auto& c : cy) { c.amp = c.lp = 0.0f; c.player.pos = 0; c.gate = {}; } }
    void prepare (double s) override { sampleRate = s; reset(); }

    void process (int n) override
    {
        const float d[2] = { dec (1.8f, sampleRate), dec (2.6f, sampleRate) };
        for (int v = 0; v < 2; ++v)
        {
            auto& c = cy[v];
            const auto& data = rom (v == 0 ? romCrash : romRide);
            for (int i = 0; i < n; ++i)
            {
                if (hit (c.gate, c.iGate, i)) { c.vel = accent (c.iAcc, i, p (c.acc)); c.amp = 1.0f; c.player.pos = 0; }
                const float x = c.player.next (data, rate (p (c.tune) + sig (c.iVc, i) * 0.5f, sampleRate));
                c.lp += 0.7f * (x - c.lp);
                out (c.out)[i] = sat (c.lp * c.amp * c.vel * p (c.level) * 1.4f);
                c.amp *= d[v];
            }
        }
    }

private:
    struct Voice { int level, tune, iVc, acc, iAcc, iGate, out; float amp = 0, lp = 0, vel = 0; Player player; EdgeDetector gate; } cy[2];
};

class Hats909 : public Drum
{
public:
    Hats909() : Drum ("d9_hats", 217, 0xffdcdcda, 0xffc6c6c4, false)
    {
        rom (romHat);
        title (120, 12, "HATS 909");
        tune = pot ("tune", "Tune", 0.6f, 55, 80, 66, "TUNE", -46);
        level = pot ("level", "Level", 0.7f, 165, 80, 66, "LEVEL", -46);
        chDec = pot ("ch_decay", "CH Decay", 0.4f, 55, 178, 66, "CH DECAY", -46);
        ohDec = pot ("oh_decay", "OH Decay", 0.5f, 165, 178, 66, "OH DECAY", -46);
        cap (55, 224, "SOURCE");
        cap (165, 224, "MODULATION");
        source = sw ("source", "Source", { "RAW", "909" }, 1, Z (55), Z (275), 12.0f);
        cap (55, 248, "909", 3);
        cap (55, 303, "RAW", 3);
        mode = sw ("mod", "Modulation", { "AM", "FM" }, 1, Z (165), Z (275), 12.0f);
        cap (165, 248, "FM", 3);
        cap (165, 303, "AM", 3);
        cvAmt = pot ("cv_amt", "CV In Amount", 0.0f, 55, 372, 66, "CV IN", -44);
        acc = pot ("accent", "Accent", 0.8f, 165, 372, 66, "ACCENT", -44);
        iCv = inJ ("cv", "FM / AM In", 55, 458, "FM/AM");
        iAcc = inJ ("accent_in", "Accent In", 165, 458, "ACCENT IN");
        iOh = inJ ("oh_gate", "OH Gate", 55, 537, "OH GATE");
        iVc = inJ ("vctune", "VC-Tune", 165, 537, "VC-TUNE");
        iCh = inJ ("ch_gate", "CH Gate", 55, 616, "CH GATE");
        oOut = outJ ("out", "Hats Out", 165, 616, "HATS OUT");
    }
    void reset() override { amp = lp = 0.0f; open = false; player.pos = 0; oh = {}; ch = {}; }
    void prepare (double s) override { sampleRate = s; reset(); }

    void process (int n) override
    {
        const auto& data = rom (romHat);
        const float dCh = dec (expo (0.02f, 0.45f, p (chDec)), sampleRate), dOh = dec (expo (0.08f, 2.0f, p (ohDec)), sampleRate);
        const bool raw = sel (source) == 0, fm = sel (mode) == 1;
        for (int i = 0; i < n; ++i)
        {
            const bool o = hit (oh, iOh, i), c = hit (ch, iCh, i);
            if (o || c)    // nur eine Stimme, die offene hat Vorrang
            {
                open = o;
                vel = accent (iAcc, i, p (acc));
                amp = 1.0f;
                player.pos = 0;
            }
            const float m = sig (iCv, i) * p (cvAmt);
            const float x = player.next (data, rate (p (tune) + sig (iVc, i) * 0.5f + (fm ? m * 0.5f : 0.0f), sampleRate));
            lp += 0.75f * (x - lp);
            const float am = fm ? 0.0f : m;
            const float y = raw ? x * std::max (0.0f, 0.8f + am) : lp * std::max (0.0f, amp + am) * vel * 1.4f;
            out (oOut)[i] = sat (y * p (level));
            amp *= open ? dOh : dCh;
        }
    }

private:
    int tune, level, chDec, ohDec, source, mode, cvAmt, acc, iCv, iAcc, iOh, iVc, iCh, oOut;
    float amp = 0, lp = 0, vel = 0;
    bool open = false;
    Player player;
    EdgeDetector oh, ch;
};

// ------------------------------------------------------------------ Rimshot und Clap (4 HP)
class Rim909 : public Drum
{
public:
    Rim909() : Drum ("d9_rs", 105, 0xffdcdcda, 0xffc6c6c4, false)
    {
        title (52, 14, "909 RS");
        level = pot ("level", "Level", 0.7f, 52, 80, 66, "LEVEL", -46);
        o1 = pot ("osc1", "Osc 1", 0.5f, 52, 178, 66, "OSC 1", -44);
        o2 = pot ("osc2", "Osc 2", 0.5f, 52, 276, 66, "OSC 2", -44);
        acc = pot ("accent", "Accent", 0.7f, 52, 372, 66, "ACCENT", -44);
        iAcc = inJ ("accent_in", "Accent In", 52, 458, "ACCENT IN");
        iGate = inJ ("gate", "Gate In", 52, 537, "GATE IN");
        oOut = outJ ("out", "RS Out", 52, 616, "RS OUT");
    }
    void reset() override { a.reset(); b.reset(); c.reset(); amp = kick = 0.0f; gate = {}; }
    void prepare (double s) override { sampleRate = s; reset(); }

    void process (int n) override
    {
        a.peak (expo (110.0f, 460.0f, p (o1)), 14.0f, 30.0f, sampleRate);
        b.peak (expo (260.0f, 1040.0f, p (o2)), 16.0f, 30.0f, sampleRate);
        c.peak (expo (520.0f, 2100.0f, p (o2)), 12.0f, 24.0f, sampleRate);
        const float d = dec (0.05f, sampleRate);
        const int pulse = std::max (2, (int) (sampleRate * 0.0004));
        for (int i = 0; i < n; ++i)
        {
            if (hit (gate, iGate, i)) { vel = accent (iAcc, i, p (acc)); amp = 1.0f; count = pulse; a.reset(); b.reset(); c = {}; }
            const float x = count > 0 ? 0.5f : 0.0f;
            if (count > 0) --count;
            const float y = a.process (x) + b.process (x) + 0.6f * c.process (x);
            out (oOut)[i] = sat (std::tanh (y * 1.2f) * amp * vel * p (level) * 1.4f);
            amp *= d;
        }
    }

private:
    int level, o1, o2, acc, iAcc, iGate, oOut, count = 0;
    Bq a, b, c;
    float amp = 0, kick = 0, vel = 0;
    EdgeDetector gate;
};

class Clap909 : public Drum
{
public:
    Clap909() : Drum ("d9_cp", 105, 0xffdcdcda, 0xffc6c6c4, false)
    {
        title (52, 14, "909 CP");
        level = pot ("level", "Level", 0.7f, 52, 80, 66, "LEVEL", -46);
        trash = pot ("trash", "Trash", 1.0f, 52, 178, 66, "TRASH", -44);
        cap (52, 270, "CLAP", 6);
        acc = pot ("accent", "Accent", 0.7f, 52, 372, 66, "ACCENT", -44);
        iAcc = inJ ("accent_in", "Accent In", 52, 458, "ACCENT IN");
        iGate = inJ ("gate", "Gate In", 52, 537, "GATE IN");
        oOut = outJ ("out", "Clap Out", 52, 616, "CLAP OUT");
    }
    void reset() override { band.reset(); body = burst = held = clock = 0.0f; age = 1 << 28; gate = {}; }
    void prepare (double s) override { sampleRate = s; reset(); }

    void process (int n) override
    {
        band.peak (1100.0f, 1.6f, 18.0f, sampleRate);
        const float dBurst = dec (0.018f, sampleRate), dTail = dec (0.35f, sampleRate);
        const int gap = (int) (sampleRate * 0.0105);
        const float step = expo (700.0f, 24000.0f, p (trash)) / (float) sampleRate;
        for (int i = 0; i < n; ++i)
        {
            if (hit (gate, iGate, i)) { vel = accent (iAcc, i, p (acc)); age = 0; }
            if (age <= 2 * gap && age % gap == 0) burst = 1.0f;
            if (age == 3 * gap) body = 0.6f;
            if (age < (1 << 28)) ++age;
            clock += step;
            if (clock >= 1.0f) { clock -= std::floor (clock); held = noise.next(); }
            const float y = band.process (held * 0.35f) * (burst + body);
            burst *= dBurst;
            body *= dTail;
            out (oOut)[i] = sat (y * vel * p (level) * 1.3f);
        }
    }

private:
    int level, trash, acc, iAcc, iGate, oOut, age = 1 << 28;
    Bq band;
    float body = 0, burst = 0, held = 0, clock = 0, vel = 0;
    EdgeDetector gate;
    Noise noise;
};

// ------------------------------------------------------------------ Mutanten-Bassdrum mit Sub-Oszillator
class MutantBd : public Drum
{
public:
    MutantBd() : Drum ("d9_mutant", 350, 0xffe4e4e2, 0xffd2d2d0, false)
    {
        title (175, 34, "MUTANTEN-BD 9");
        pitch = pot ("pitch", "Pitch", 0.3f, 55, 122, 78);
        pDec = pot ("pitch_decay", "Pitch Decay", 0.35f, 175, 122, 78);
        aDec = pot ("amp_decay", "Amp Decay", 0.5f, 290, 122, 78);
        cap (55, 182, "PITCH"); cap (175, 182, "PITCH DECAY"); cap (290, 182, "AMP DECAY");
        pCv = knob ("pitch_cv", "Pitch CV", -1.0f, 1.0f, 0.0f, Z (55), Z (246), 66, nullptr, 0, kBlk, kWht);
        amount = pot ("amount", "Amount", 0.5f, 175, 246, 76);
        dCv = knob ("decay_cv", "Amp Decay CV", -1.0f, 1.0f, 0.0f, Z (290), Z (246), 66, nullptr, 0, kBlk, kWht);
        cap (55, 306, "PITCH CV"); cap (175, 306, "AMOUNT"); cap (290, 306, "AMP DECAY CV");
        sub = pot ("sub", "Sub Level", 0.3f, 55, 380, 74);
        drive = pot ("drive", "Output Drive", 0.2f, 175, 380, 88);
        clk = pot ("click", "Click Level", 0.5f, 290, 380, 74);
        cap (55, 440, "SUB LVL"); cap (175, 444, "OUTPUT DRIVE"); cap (290, 440, "CLICK LVL");
        iTrig = inJ ("trig", "Trigger", 55, 494);
        cap (55, 528, "TRIG", 3);
        led (Z (55), Z (548), 9, kOr, "@hit", 1);
        iSub = inJ ("sub_cv", "Sub Level CV", 133, 494);
        cap (133, 532, "SUB LVL", 3);
        oct = sw ("sub_oct", "Sub Oktave", { "-2", "-1", "0" }, 1, Z (211), Z (494), 14.0f);
        cap (211, 532, "SUB OCT", 3);
        wave = sw ("wave", "Wave", { "Square", "Sine" }, 1, Z (290), Z (492), 11.0f);
        cap (290, 532, "WAVE", 3);
        iAcc = inJ ("acc", "Accent", 55, 590); cap (55, 626, "ACC", 3);
        iPitch = inJ ("pitch_in", "Pitch CV", 133, 590); cap (133, 626, "PITCH", 3);
        iDec = inJ ("dec_in", "Amp Decay CV", 211, 590); cap (211, 626, "AMP DEC", 3);
        oOut = outJ ("out", "Out", 288, 590); cap (288, 626, "OUT", 3);
    }
    int panelState (const juce::String& key) const override { return key == "@hit" ? (lit.load() ? 1 : 0) : -1; }
    void reset() override { amp = env = click = phase = subPhase = lp = 0.0f; gate = {}; lit.store (false); }
    void prepare (double s) override { sampleRate = s; reset(); }

    void process (int n) override
    {
        const float sr = (float) sampleRate;
        const float dEnv = dec (expo (0.008f, 0.6f, p (pDec)), sampleRate), dClick = dec (0.01f, sampleRate);
        const float decayKnob = p (aDec) + sig (iDec, 0) * p (dCv);
        const float dAmp = dec (expo (0.05f, 2.5f, decayKnob), sampleRate);
        const bool square = sel (wave) == 0;
        const float subDiv = sel (oct) == 0 ? 0.25f : (sel (oct) == 1 ? 0.5f : 1.0f);
        for (int i = 0; i < n; ++i)
        {
            if (hit (gate, iTrig, i))
            {
                vel = isConnected (iAcc) ? 0.5f + 0.5f * clampv (sig (iAcc, i), 0.0f, 1.0f) : 0.85f;
                amp = env = click = 1.0f;
                phase = subPhase = 0.0f;
            }
            const float base = expo (30.0f, 240.0f, p (pitch) + sig (iPitch, i) * p (pCv) * 0.5f);
            const float f = base * (1.0f + 8.0f * p (amount) * env);
            phase = frac (phase + f / sr);
            subPhase = frac (subPhase + f * subDiv / sr);
            const float core = square ? 0.7f * (phase < 0.5f ? 1.0f : -1.0f) : std::sin (kTwoPi * phase);
            const float level = clampv (p (sub) + sig (iSub, i), 0.0f, 1.0f);
            float y = (core + (subPhase < 0.5f ? 1.0f : -1.0f) * level * 0.6f) * amp;
            const float nz = noise.next();
            lp += 0.5f * (nz - lp);
            y += lp * click * p (clk) * 1.5f;
            const float g = 1.0f + 14.0f * p (drive) * p (drive);
            y = std::tanh (y * g) / std::tanh (std::max (1.0f, g * 0.8f));
            out (oOut)[i] = sat (y * vel * 0.85f);
            amp *= dAmp;
            env *= dEnv;
            click *= dClick;
        }
        lit.store (amp > 0.2f);
    }

private:
    int pitch, pDec, aDec, pCv, amount, dCv, sub, drive, clk, iTrig, iSub, oct, wave, iAcc, iPitch, iDec, oOut;
    float amp = 0, env = 0, click = 0, phase = 0, subPhase = 0, lp = 0, vel = 0;
    std::atomic<bool> lit { false };
    EdgeDetector gate;
    Noise noise;
};

// ------------------------------------------------------------------ Digital gesteuerte Kick (20 HP)
class KickBase : public Drum
{
    enum Dest { dOff, dTune, dPitch, dDecay, dHarm, dPulse, dNoise, dAttack, dEq, dSpeed, dInt, dCount };

public:
    KickBase() : Drum ("d9_base", 549, 0xff1c2027, 0xff101318, true)
    {
        title (275, 13, "KICK-BASE 09");
        static const char* id[8] = { "tune", "pitch", "decay", "harmonics", "pulse", "noise", "attack", "eq" };
        static const char* name[8] = { "Tune", "Pitch", "Decay", "Harmonics", "Pulse", "Noise", "Attack", "EQ" };
        static const char* lab[8] = { "TUNE", "PITCH", "DECAY", "HARMONICS", "PULSE", "NOISE", "ATTACK", "EQ" };
        static const float def[8] = { 0.5f, 0.4f, 0.5f, 0.2f, 0.4f, 0.2f, 0.6f, 1.0f };
        for (int k_ = 0; k_ < 8; ++k_)
        {
            const float x = 66.0f + 139.0f * (float) (k_ % 4), y = k_ < 4 ? 92.0f : 233.0f;
            main[k_] = pot (id[k_], name[k_], def[k_], x, y, 84);
            cap (x, y + 64.0f, lab[k_]);
        }
        const auto small = [this] (const char* i, const char* nm, float d, float x, float y, const char* t)
        {
            cap (x, y - 30.0f, t, 3);
            return pot (i, nm, d, x, y, 40);
        };
        lfoWave = rot ("lfo_wave", "LFO Wave", { "Saw Up", "Saw Down", "Sine", "Triangle", "Square" }, 2, Z (45), Z (340), 36, kBlk);
        cap (45, 312, "LFO WAVE", 3);
        lfoSpeed = small ("lfo_speed", "LFO Speed", 0.4f, 135, 340, "SPEED");
        lfoInt = small ("lfo_int", "LFO Intensity", 0.0f, 45, 416, "LFO INT");
        gateT = small ("gate_time", "Gate Time", 0.3f, 135, 416, "GATE T");
        compr = small ("compr", "Compression", 0.0f, 45, 492, "COMPR");
        metal = small ("metal", "Metal Noise", 0.0f, 135, 492, "MET NZE");
        volume = small ("volume", "Volume", 0.75f, 45, 568, "VOLUME");

        const juce::StringArray dests { "Off", "Tune", "Pitch", "Decay", "Harmonics", "Pulse", "Noise", "Attack", "EQ", "LFO Speed", "LFO Int" };
        static const int cvDef[4] = { dPitch, dDecay, dOff, dOff };
        static const float cx[4] = { 213, 310, 213, 310 }, cy[4] = { 420, 420, 642, 642 };
        for (int c = 0; c < 4; ++c)
        {
            const juce::String num (c + 1);
            cvDest[c] = rot (("cv" + num + "_dest").toRawUTF8(), ("CV " + num + " Ziel").toRawUTF8(), dests, cvDef[c],
                             Z (c < 2 ? 213.0f + 130.0f * (float) c : 408.0f + 97.0f * (float) (c - 2)), Z (420), 36, kSil);
            cap (c < 2 ? 213.0f + 130.0f * (float) c : 408.0f + 97.0f * (float) (c - 2), 448, ("CV " + num + " ZIEL").toRawUTF8(), 3);
            iCv[c] = inJ (("cv" + num).toRawUTF8(), ("CV " + num).toRawUTF8(), cx[c], c < 2 ? 512.0f : 615.0f);
            cap (cx[c], c < 2 ? 550.0f : 653.0f, ("CV " + num).toRawUTF8(), 3);
        }
        juce::ignoreUnused (cy);
        a.display (X (Z (190)), X (Z (315)), X (Z (390)), X (Z (385)));
        play = btn ("play", "Play", Z (430), Z (340), 40, kSil, true);
        cap (430, 372, "PLAY", 3);
        iFm = inJ ("linfm", "Lin FM", 408, 512); cap (408, 550, "LIN FM", 3);
        iAcc = inJ ("acc", "Accent", 408, 615); cap (408, 653, "ACC", 3);
        oOut = outJ ("out", "Out", 505, 512); cap (505, 550, "OUT", 3);
        iGate = inJ ("gate", "Gate", 505, 615); cap (505, 653, "GATE", 3);
    }

    juce::String displayText() const override
    {
        return juce::String (juce::roundToInt (expo (10.0f, 175.0f, getParam (main[1])))) + " Hz\n"
               + juce::String (expo (0.05f, 2.0f, getParam (main[2])), 2) + " s";
    }
    void reset() override { amp = env = atk = phase = lfo = lp = lp2 = comp = 0.0f; held = false; gate = {}; }
    void prepare (double s) override { sampleRate = s; reset(); }

    void process (int n) override
    {
        const float sr = (float) sampleRate;
        float v[dCount] {};
        v[dTune] = p (main[0]); v[dPitch] = p (main[1]); v[dDecay] = p (main[2]); v[dHarm] = p (main[3]);
        v[dPulse] = p (main[4]); v[dNoise] = p (main[5]); v[dAttack] = p (main[6]); v[dEq] = p (main[7]);
        v[dSpeed] = p (lfoSpeed); v[dInt] = p (lfoInt);
        for (int c = 0; c < 4; ++c) v[clampv (sel (cvDest[c]), 0, dCount - 1)] += sig (iCv[c], 0);
        for (int k_ = 1; k_ < dCount; ++k_) v[k_] = clampv (v[k_], 0.0f, 1.0f);

        const float dAmp = dec (expo (0.05f, 2.0f, v[dDecay]), sampleRate), dEnv = dec (0.09f, sampleRate);
        const float gateSec = expo (0.0001f, 0.016f, p (gateT)), dAtk = dec (std::max (0.002f, gateSec), sampleRate);
        const float eq = 1.0f - std::exp (-kTwoPi * std::min (0.45f * sr, expo (90.0f, 18000.0f, v[dEq])) / sr);
        const int pulseLen = std::max (1, (int) (sr * gateSec));
        const int shape = sel (lfoWave);
        const bool button = on (play);
        for (int i = 0; i < n; ++i)
        {
            const bool g = gate.rising (sig (iGate, i)), b = button && ! held;
            held = button;
            if (g || b)
            {
                vel = isConnected (iAcc) ? 0.35f + 0.65f * clampv (sig (iAcc, i), 0.0f, 1.0f) : 0.85f;
                amp = env = atk = 1.0f;
                count = pulseLen;
                phase = lfo = 0.0f;    // die LFO beginnt mit jedem Anschlag von vorn
            }
            lfo = frac (lfo + expo (0.2f, 60.0f, v[dSpeed]) / sr);
            const float w = shape == 0 ? 2.0f * lfo - 1.0f : shape == 1 ? 1.0f - 2.0f * lfo : shape == 2 ? std::sin (kTwoPi * lfo)
                          : shape == 3 ? 1.0f - 4.0f * std::abs (lfo - 0.5f) : (lfo < 0.5f ? 1.0f : -1.0f);
            float f = expo (10.0f, 175.0f, v[dPitch]) * (1.0f + 8.0f * v[dTune] * env) * std::pow (2.0f, w * v[dInt]);
            f = std::max (0.0f, f * (1.0f + sig (iFm, i)));
            phase = frac (phase + f / sr);
            const float s = std::sin (kTwoPi * phase);
            const float par = (phase < 0.5f ? 1.0f : -1.0f) * (1.0f - sqr (4.0f * frac (phase * 2.0f) * 0.5f - 1.0f));
            float y = (s + v[dHarm] * (par - s)) * amp;

            const float nz = noise.next();
            lp2 += 0.4f * (nz - lp2);
            metalPh1 = frac (metalPh1 + 3710.0f / sr);
            metalPh2 = frac (metalPh2 + 5230.0f / sr);
            const float met = (metalPh1 < 0.5f) != (metalPh2 < 0.5f) ? 0.8f : -0.8f;
            const float pulse = count > 0 ? 1.0f : 0.0f;
            if (count > 0) --count;
            y += (pulse * v[dPulse] + (lp2 + (met - lp2) * p (metal)) * v[dNoise]) * atk * v[dAttack] * 1.5f;
            atk *= dAtk;

            lp += eq * (y - lp);
            y = lp;
            // Kompression des abklingenden Tons: hebt die Fahne an
            comp += (std::abs (y) > comp ? 0.05f : 0.002f) * (std::abs (y) - comp);
            const float c = p (compr);
            y *= 1.0f + c * (std::min (4.0f, 0.6f / (comp + 0.05f)) - 1.0f);
            out (oOut)[i] = sat (y * vel * p (volume) * 1.25f);
            amp *= dAmp;
            env *= dEnv;
        }
    }

private:
    int main[8], lfoWave, lfoSpeed, lfoInt, gateT, compr, metal, volume, cvDest[4], iCv[4], play, iFm, iAcc, oOut, iGate, count = 0;
    float amp = 0, env = 0, atk = 0, phase = 0, lfo = 0, lp = 0, lp2 = 0, comp = 0, vel = 0, metalPh1 = 0, metalPh2 = 0;
    bool held = false;
    EdgeDetector gate;
    Noise noise;
};
} // namespace

void registerDeviceDrum909 (std::vector<ModuleType>& list)
{
    more::addType<Bd909> (list, "d9_bd", "BD 909", "Drum 909");
    more::addType<Toms909> (list, "d9_toms", "Toms 909", "Drum 909");
    more::addType<Cymbal909> (list, "d9_cym", "Cymbal 909 (Crash/Ride)", "Drum 909");
    more::addType<Hats909> (list, "d9_hats", "Hats 909", "Drum 909");
    more::addType<Rim909> (list, "d9_rs", "Rimshot 909", "Drum 909");
    more::addType<Clap909> (list, "d9_cp", "Clap 909", "Drum 909");
    more::addType<MutantBd> (list, "d9_mutant", "Mutanten-BD 9", "Drum 909");
    more::addType<KickBase> (list, "d9_base", "Kick-Base 09", "Drum 909");
}
} // namespace mod
