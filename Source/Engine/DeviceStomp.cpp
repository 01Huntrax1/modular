/*
    Vierzehn Bodeneffekte als Rack-Module (Kategorie "Effects").
    Nur die Anordnung der Bedienelemente folgt den Vorbildern; Grafik, Namen und DSP sind eigene Naeherungen.
*/
#include "DeviceMore.h"
#include "ModuleFactory.h"

namespace mod
{
namespace
{
using namespace more;

inline float db2lin (float d) { return std::pow (10.0f, d / 20.0f); }
inline float pole (float hz, double sr) { return 1.0f - std::exp (-kTwoPi * std::min (hz, 0.45f * (float) sr) / (float) sr); }

/** Einpol-Tief- und Hochpass. */
struct Lp
{
    float z = 0.0f;
    float lp (float x, float k) { z += k * (x - z); return z; }
    float hp (float x, float k) { return x - lp (x, k); }
};

/** Kennlinie mit doppelter Abtastrate (weniger Aliasing). */
struct Os2
{
    float last = 0.0f;
    template <typename F> float run (float x, F&& f)
    {
        const float a = f (0.5f * (last + x)), b = f (x);
        last = x;
        return 0.5f * (a + b);
    }
};

/** Gemeinsames Gehaeuse: Regler oben, Buchsen an den Seiten, Trittflaeche unten. */
class Pedal : public Panel
{
public:
    Pedal (const char* id, const char* name1, const char* name2, const char* model, uint32_t colour, bool lightInk, bool stereo = false)
        : Panel (id, 400, 760, 0), isStereo (stereo)
    {
        face (colour, colour, lightInk);
        led (200, 36, 16, kRd, "@on", 1);
        iL = ji ("in", stereo ? "In A" : "In", 352, 300, stereo ? "IN A" : "IN", -34);
        oL = jo ("out", stereo ? "Out A" : "Out", 48, 300, stereo ? "OUT A" : "OUT", -34);
        if (stereo)
        {
            iR = ji ("in_b", "In B", 352, 390, "IN B", -34);
            oR = jo ("out_b", "Out B", 48, 390, "OUT B", -34);
        }
        box (100, 318, 300, 440);
        text (200, 346, name1, 6);
        text (200, 378, name2, 6);
        text (200, 416, model, 5);
        box (30, 470, 370, 720);
        bOn = push ("effect", "Effekt an/aus", { "Off", "On" }, 1, 200, 595, 130, 0xff17181c, 6);
        text (200, 695, "EFFEKT", 5);
    }
    int panelState (const juce::String& key) const override { return key == "@on" ? shownOn.load() : -1; }
    void prepare (double s) override { sampleRate = s; init(); reset(); }
    void reset() override { mix = 1.0f; clear(); }
    void process (int n) override
    {
        const bool active = on (bOn);
        const float k = pole (60.0f, sampleRate);
        begin (n);
        for (int i = 0; i < n; ++i)
        {
            const float l = sig (iL, i);
            const float r = isStereo ? sig (iR, i, l) : l;
            float a = 0.0f, b = 0.0f;
            mix += k * ((active ? 1.0f : 0.0f) - mix);
            isActive = active;
            fx (i, l, r, a, b);
            if (! ownBypass()) { a = l + (a - l) * mix; b = r + (b - r) * mix; }
            out (oL)[i] = sat (a);
            if (isStereo) out (oR)[i] = sat (b);
        }
        shownOn.store (active ? 1 : 0);
    }

protected:
    virtual void init() {}
    virtual void clear() = 0;
    virtual void begin (int) {}
    virtual void fx (int i, float l, float r, float& a, float& b) = 0;
    virtual bool ownBypass() const { return false; }
    /** Vier Regler in einer Reihe. */
    int top (const char* id, const char* name, float def, int slot, int count, const char* label)
    {
        const float step = 400.0f / (float) count;
        return k (id, name, def, step * ((float) slot + 0.5f), 130, std::min (78.0f, step - 20.0f), label);
    }
    int iL = 0, iR = 0, oL = 0, oR = 0, bOn = 0;
    bool isStereo, isActive = true;

private:
    float mix = 1.0f;
    std::atomic<int> shownOn { 1 };
};

class Fuzz : public Pedal
{
public:
    Fuzz() : Pedal ("x_hyperfuzz", "HYPER", "FUZZ", "HF300", 0xffff6a1e, false)
    {
        pLvl = top ("level", "Level", 0.5f, 0, 4, "LEVEL"); pTre = top ("treble", "Treble", 0.5f, 1, 4, "TREBLE");
        pGain = top ("gain", "Gain", 0.6f, 2, 4, "GAIN"); pMode = rot ("mode", "Mode", { "Fuzz 1", "Fuzz 2", "Boost" }, 0, 350, 130, 60, kBlk); text (350, 82, "MODE");
        pBass = k ("bass", "Bass", 0.5f, 150, 232, 60, "BASS");
    }
private:
    void clear() override { lo.reset(); hi.reset(); os = {}; dc = {}; }
    void begin (int) override
    {
        lo.shelf (150.0f, (p (pBass) - 0.5f) * 30.0f, false, sampleRate);
        hi.shelf (2800.0f, (p (pTre) - 0.5f) * 30.0f, true, sampleRate);
    }
    void fx (int, float l, float, float& a, float& b) override
    {
        const int m = sel (pMode);
        const float g = p (pGain);
        float y = os.run (l, [&] (float x)
        {
            if (m == 0) return clampv (x * db2lin (18.0f + 36.0f * g) + 0.15f, -0.7f, 0.55f);
            if (m == 1) return std::tanh ((0.4f * x + 0.9f * std::abs (x)) * db2lin (16.0f + 34.0f * g)) - 0.3f;
            return std::tanh (x * db2lin (26.0f * g));
        });
        y = dc.hp (y, pole (25.0f, sampleRate));
        a = b = hi.process (lo.process (y)) * p (pLvl) * (m == 2 ? 1.2f : 1.0f);
    }
    int pLvl, pTre, pBass, pGain, pMode;
    Bq lo, hi;
    Os2 os;
    Lp dc;
};

class OverDist : public Pedal
{
public:
    OverDist() : Pedal ("x_od_dist", "OVERDRIVE", "DISTORTION", "OD3", 0xff9a3fc8, true)
    {
        pLvl = top ("level", "Level", 0.6f, 0, 4, "LEVEL"); pTone = top ("tone", "Tone", 0.5f, 1, 4, "TONE");
        pDrv = top ("drive", "Drive", 0.5f, 2, 4, "DRIVE"); pMode = top ("mode", "Mode (OD - Dist)", 0.3f, 3, 4, "MODE");
    }
private:
    void clear() override { os = {}; pre = {}; post = {}; dc = {}; }
    void fx (int, float l, float, float& a, float& b) override
    {
        const float g = db2lin (8.0f + 34.0f * p (pDrv)), m = p (pMode);
        const float x = pre.hp (l, pole (180.0f - 100.0f * m, sampleRate));
        float y = os.run (x, [&] (float v)
        {
            const float od = std::tanh (v * g * 0.6f);
            const float ds = clampv (v * g * 2.0f, -0.65f, 0.65f) * 1.3f;
            return od + (ds - od) * m;
        });
        y = post.lp (dc.hp (y, pole (30.0f, sampleRate)), pole (700.0f * std::pow (12.0f, p (pTone)), sampleRate));
        a = b = y * p (pLvl) * 1.1f;
    }
    int pLvl, pTone, pDrv, pMode;
    Os2 os;
    Lp pre, post, dc;
};

class TubeAmp : public Pedal
{
public:
    TubeAmp() : Pedal ("x_tube_model", "TUBE AMP", "MODELER", "TM3", 0xff1f7fd0, true)
    {
        pLvl = top ("level", "Level", 0.6f, 0, 4, "LEVEL"); pLow = top ("low", "Low", 0.5f, 1, 4, "LOW");
        pHigh = top ("high", "High", 0.5f, 2, 4, "HIGH"); pDrv = top ("drive", "Drive", 0.4f, 3, 4, "DRIVE");
        pMic = sw ("mic", "Mikrofon", { "Classic", "Center", "Off Axis" }, 0, 90, 236, 22); text (90, 272, "MIC", 4);
        pMode = sw ("gain", "Gain-Modus", { "Clean", "Hi Gain", "Hot" }, 0, 200, 236, 22); text (200, 272, "MODE", 4);
        pAmp = sw ("amp", "Verstaerker", { "Tweed", "British", "Californian" }, 1, 310, 236, 22); text (310, 272, "AMP", 4);
    }
private:
    void clear() override { lo.reset(); hi.reset(); voice.reset(); cab.reset(); cab2.reset(); os = {}; hpA = {}; hpB = {}; c1 = {}; c2 = {}; }
    void begin (int) override
    {
        static const float vf[3] = { 450.0f, 900.0f, 350.0f }, vg[3] = { 3.0f, 6.0f, -5.0f };
        const int amp = sel (pAmp), mic = sel (pMic);
        lo.shelf (160.0f, (p (pLow) - 0.5f) * 24.0f, false, sampleRate);
        hi.shelf (2500.0f, (p (pHigh) - 0.5f) * 24.0f, true, sampleRate);
        voice.peak (vf[amp], 0.8f, vg[amp], sampleRate);
        cab.peak (mic == 1 ? 3200.0f : 2200.0f, 1.2f, mic == 2 ? -3.0f : 5.0f, sampleRate);
        cab2.peak (110.0f, 1.4f, 4.0f, sampleRate);
    }
    void fx (int, float l, float, float& a, float& b) override
    {
        static const float boost[3] = { 4.0f, 20.0f, 32.0f };
        const int mic = sel (pMic), mode = sel (pMode);
        const float g = db2lin (boost[mode] + 24.0f * p (pDrv));
        float y = voice.process (hpA.hp (l, pole (sel (pAmp) == 1 ? 160.0f : 80.0f, sampleRate)));
        y = os.run (y, [g] (float v) { return std::tanh (v * g + 0.2f) - 0.19738f; });
        y = hi.process (lo.process (y));
        y = cab2.process (cab.process (hpB.hp (y, pole (75.0f, sampleRate))));
        const float fc = mic == 1 ? 6500.0f : (mic == 2 ? 3300.0f : 4800.0f);
        y = c2.lp (c1.lp (y, pole (fc, sampleRate)), pole (fc, sampleRate));
        a = b = y * p (pLvl) * 0.9f;
    }
    int pLvl, pLow, pHigh, pDrv, pMic, pMode, pAmp;
    Bq lo, hi, voice, cab, cab2;
    Os2 os;
    Lp hpA, hpB, c1, c2;
};

class Booster : public Pedal
{
public:
    Booster() : Pedal ("x_boost", "PREAMP", "BOOSTER", "PB1", 0xffa9d4ee, false)
    {
        pBass = k ("bass", "Bass", 0.5f, 80, 120, 78, "BASS");
        pGain = k ("gain", "Gain", 0.4f, 200, 200, 78, "GAIN");
        pTre = k ("treble", "Treble", 0.5f, 320, 120, 78, "TREBLE");
    }
private:
    void clear() override { lo.reset(); hi.reset(); }
    void begin (int) override
    {
        lo.shelf (120.0f, (p (pBass) - 0.5f) * 30.0f, false, sampleRate);
        hi.shelf (3000.0f, (p (pTre) - 0.5f) * 30.0f, true, sampleRate);
    }
    void fx (int, float l, float, float& a, float& b) override
    {
        a = b = sat (hi.process (lo.process (l * db2lin (26.0f * p (pGain)))));
    }
    int pBass, pGain, pTre;
    Bq lo, hi;
};

class SlowSwell : public Pedal
{
public:
    SlowSwell() : Pedal ("x_slowswell", "SLOW", "SWELL", "SM2", 0xff6c7a26, true)
    {
        pSens = k ("sens", "Sensitivity", 0.5f, 100, 140, 90, "SENS");
        pAtt = k ("attack", "Attack", 0.4f, 300, 140, 90, "ATTACK");
    }
private:
    void clear() override { fast = slow = 0.0f; ramp = 0.0f; armed = true; }
    void fx (int, float l, float, float& a, float& b) override
    {
        const float x = std::abs (l);
        fast += (x - fast) * pole (x > fast ? 200.0f : 12.0f, sampleRate);
        slow += (x - slow) * pole (3.0f, sampleRate);
        const float thr = 0.004f * std::pow (60.0f, 1.0f - p (pSens));
        if (armed && fast > thr && fast > slow * 1.6f) { ramp = 0.0f; armed = false; }     // neuer Anschlag
        if (fast < slow * 1.1f || fast < thr * 0.5f) armed = true;
        const float t = 0.02f * std::pow (150.0f, p (pAtt));
        ramp = fast > thr * 0.5f ? std::min (1.0f, ramp + 1.0f / (t * (float) sampleRate)) : ramp * (1.0f - pole (8.0f, sampleRate));
        a = b = l * ramp * ramp;
    }
    int pSens, pAtt;
    float fast = 0.0f, slow = 0.0f, ramp = 0.0f;
    bool armed = true;
};

class Divider : public Pedal
{
public:
    Divider() : Pedal ("x_octdivide", "OCTAVE", "DIVIDER", "analog", 0xffd8dade, false)
    {
        pMix = k ("mix", "Mix", 0.5f, 110, 120, 80, "MIX");
        pTone = k ("tone", "Tone", 0.5f, 290, 120, 80, "TONE");
        pRing = btn ("ringer", "Ringer", 90, 232, 48, kGn, false); text (90, 270, "RINGER", 4);
        pStab = btn ("stabilize", "Stabilize", 200, 232, 48, kBl, false); text (200, 270, "STABILIZE", 4);
        pBass = btn ("bassonly", "Bass Only", 310, 232, 48, kRd, false); text (310, 270, "BASS ONLY", 4);
    }
private:
    void clear() override { trk = {}; trk2 = {}; tone = {}; tone2 = {}; dc = {}; env = 0.0f; high = false; flip = 1.0f; soft = 1.0f; }
    void fx (int, float l, float, float& a, float& b) override
    {
        const float tk = pole (on (pStab) ? 220.0f : 900.0f, sampleRate);
        const float t = trk2.lp (trk.lp (l, tk), tk);
        env += (std::abs (t) - env) * pole (std::abs (t) > env ? 120.0f : 8.0f, sampleRate);
        const float h = std::max (0.002f, env * (on (pStab) ? 0.5f : 0.2f));
        if (! high && t > h) { high = true; flip = -flip; }
        else if (high && t < -h) high = false;
        soft += (flip - soft) * pole (2500.0f, sampleRate);
        const float tc = pole (120.0f * std::pow (25.0f, p (pTone)), sampleRate);
        const float sub = tone2.lp (tone.lp (l * soft, tc), tc) * 1.6f;
        const float m = p (pMix);
        float dry = l;
        if (on (pRing)) dry = 0.5f * l + dc.hp (std::abs (l), pole (60.0f, sampleRate));
        a = b = on (pBass) ? sub : dry * (1.0f - m) + sub * m;
    }
    int pMix, pTone, pRing, pStab, pBass;
    Lp trk, trk2, tone, tone2, dc;
    float env = 0.0f, flip = 1.0f, soft = 1.0f;
    bool high = false;
};

class PhaseNine : public Pedal
{
public:
    PhaseNine() : Pedal ("x_phasenine", "PHASER", "NINE", "PH9", 0xff2a67b4, true)
    {
        pRate = k ("rate", "Rate", 0.35f, 260, 150, 130, "RATE");
        pSwirl = sw ("swirl", "Swirl", { "Off", "On" }, 0, 80, 150, 30); text (80, 96, "SWIRL", 5);
    }
private:
    void clear() override { for (auto& s : ap) s = {}; fb = 0.0f; ph = 0.0; }
    void fx (int, float l, float, float& a, float& b) override
    {
        ph += 0.08 * std::pow (90.0, (double) p (pRate)) / sampleRate;
        ph -= std::floor (ph);
        const float tri = 1.0f - 2.0f * std::abs (2.0f * (float) ph - 1.0f);
        const float fc = 560.0f * std::exp2 (tri * 2.0f);
        float y = l + fb * (on (pSwirl) ? 0.62f : 0.1f);
        for (auto& s : ap) y = s.process (y, fc, sampleRate);
        fb = y;
        a = b = 0.6f * (l + y);
    }
    int pRate, pSwirl;
    std::array<a100::Allpass1, 4> ap;
    float fb = 0.0f;
    double ph = 0.0;
};

class Chorus : public Pedal
{
public:
    Chorus() : Pedal ("x_ultrachorus", "ULTRA", "CHORUS", "UC1", 0xfff2c300, false, true)
    {
        pLvl = top ("level", "Level", 0.6f, 0, 4, "LEVEL"); pTone = top ("tone", "Tone", 0.6f, 1, 4, "TONE");
        pRate = top ("rate", "Rate", 0.3f, 2, 4, "RATE"); pDepth = top ("depth", "Depth", 0.5f, 3, 4, "DEPTH");
    }
private:
    void init() override { for (auto& d : line_) d.prepare ((size_t) (0.05 * sampleRate) + 8); }
    void clear() override { for (auto& d : line_) d.clear(); tone = {}; ph = 0.0; }
    void fx (int, float l, float r, float& a, float& b) override
    {
        ph += 0.08 * std::pow (80.0, (double) p (pRate)) / sampleRate;
        ph -= std::floor (ph);
        const float in[2] = { l, r };
        float* o[2] = { &a, &b };
        for (int c = 0; c < 2; ++c)
        {
            line_[(size_t) c].write (in[c]);
            const float m = sine ((float) ph + 0.5f * (float) c);
            const float d = (0.008f + 0.0045f * p (pDepth) * m) * (float) sampleRate;
            const float w = tone[(size_t) c].lp (line_[(size_t) c].read (d), pole (1200.0f * std::pow (10.0f, p (pTone)), sampleRate));
            *o[c] = 0.75f * in[c] + w * p (pLvl);
        }
    }
    int pLvl, pTone, pRate, pDepth;
    std::array<Line, 2> line_;
    std::array<Lp, 2> tone;
    double ph = 0.0;
};

class Flanger : public Pedal
{
public:
    Flanger() : Pedal ("x_superflange", "SUPER", "FLANGER", "SF4", 0xffa6c92c, false, true)
    {
        pMan = top ("manual", "Manual", 0.4f, 0, 5, "MANUAL"); pDepth = top ("depth", "Depth", 0.7f, 1, 5, "DEPTH");
        pRate = top ("rate", "Rate", 0.25f, 2, 5, "RATE"); pRes = top ("resonance", "Resonance", 0.6f, 3, 5, "RES");
        pMode = rot ("mode", "Mode", { "Standard", "Ultra", "Gate/Pan", "Momentary" }, 0, 360, 130, 56, kBlk); text (360, 80, "MODE");
        pTap = btn ("tap", "Tap Tempo / Momentary", 200, 232, 48, kWht, true); text (200, 270, "TAP", 4);
    }
private:
    void init() override { for (auto& d : line_) d.prepare ((size_t) (0.03 * sampleRate) + 8); }
    void clear() override { for (auto& d : line_) d.clear(); ph = 0.0; since = 0; tapHz = 0.0; lastRate = -1.0f; tapE = {}; }
    void fx (int, float l, float r, float& a, float& b) override
    {
        const int mode = sel (pMode);
        ++since;
        if (tapE.rising (p (pTap)) && mode != 3)
        {
            const double s = (double) since / sampleRate;
            if (s > 0.1 && s < 8.0) { tapHz = 1.0 / s; lastRate = p (pRate); }
            since = 0;
        }
        if (tapHz > 0.0 && std::abs (p (pRate) - lastRate) > 0.01f) tapHz = 0.0;    // Regler hebt Tap auf
        ph += (tapHz > 0.0 ? tapHz : 0.04 * std::pow (200.0, (double) p (pRate))) / sampleRate;
        ph -= std::floor (ph);
        const float res = p (pRes) * (mode == 1 ? 0.96f : 0.85f);
        const float in[2] = { l, r };
        float out_[2];
        for (int c = 0; c < 2; ++c)
        {
            const float m = 0.5f - 0.5f * std::cos (kTwoPi * ((float) ph + 0.25f * (float) c));
            const float ms = 0.3f + 6.0f * p (pMan) * (1.0f - 0.5f * p (pDepth)) + (mode == 1 ? 9.0f : 5.0f) * p (pDepth) * m;
            const float w = line_[(size_t) c].read (ms * 0.001f * (float) sampleRate);
            line_[(size_t) c].write (sat (in[c] + w * res));
            out_[c] = 0.65f * (in[c] + w);
        }
        if (mode == 2)
        {
            const float pan = 0.5f + 0.5f * clampv (sine ((float) ph * 4.0f) * 6.0f, -1.0f, 1.0f);
            out_[0] *= pan; out_[1] *= 1.0f - pan;
        }
        if (mode == 3 && p (pTap) < 0.5f) { out_[0] = l; out_[1] = r; }
        a = out_[0]; b = out_[1];
    }
    int pMan, pDepth, pRate, pRes, pMode, pTap;
    std::array<Line, 2> line_;
    double ph = 0.0, tapHz = 0.0;
    long long since = 0;
    float lastRate = -1.0f;
    EdgeDetector tapE;
};

class Rotary : public Pedal
{
public:
    Rotary() : Pedal ("x_rotary", "ROTARY", "MACHINE", "RM6", 0xff7a2417, true, true)
    {
        pFast = top ("fast", "Fast", 0.6f, 0, 4, "FAST"); pSlow = top ("slow", "Slow", 0.4f, 1, 4, "SLOW");
        pDrv = top ("drive", "Drive", 0.2f, 2, 4, "DRIVE"); pBlend = top ("blend", "Blend", 0.5f, 3, 4, "BLEND");
        pRamp = sw ("ramp", "Ramp", { "Fast", "Med", "Slow" }, 1, 90, 232, 22); text (90, 268, "RAMP", 4);
        pSpeed = btn ("speed", "Schnell/Langsam", 200, 232, 48, kBl, false); text (200, 270, "SPEED", 4);
        pModel = sw ("model", "Model", { "145", "L16", "122" }, 0, 310, 232, 22); text (310, 268, "MODEL", 4);
    }
private:
    void init() override { horn.prepare ((size_t) (0.02 * sampleRate) + 8); drum.prepare ((size_t) (0.02 * sampleRate) + 8); }
    void clear() override { horn.clear(); drum.clear(); xo = {}; xo2 = {}; phH = phD = 0.0; hzH = hzD = 0.7f; }
    void fx (int, float l, float r, float& a, float& b) override
    {
        const int model = sel (pModel);
        const float target = on (pSpeed) ? 4.5f + 4.0f * p (pFast) : 0.3f + 1.7f * p (pSlow);
        const float ramp = sel (pRamp) == 0 ? 0.4f : (sel (pRamp) == 1 ? 1.0f : 2.5f);
        hzH += (target - hzH) / (ramp * (float) sampleRate);
        hzD += (target * 0.86f - hzD) / (ramp * 2.2f * (float) sampleRate);      // die Trommel ist traeger
        phH += hzH / sampleRate; phH -= std::floor (phH);
        phD += hzD / sampleRate; phD -= std::floor (phD);

        float x = 0.5f * (l + r);
        const float d = p (pDrv);
        if (d > 0.001f) x += (std::tanh (x * db2lin (26.0f * d)) * 0.8f - x) * std::min (1.0f, d * 3.0f);
        static const float cross[3] = { 800.0f, 1100.0f, 700.0f }, depth[3] = { 1.0f, 0.6f, 0.85f };
        const float low = xo2.lp (xo.lp (x, pole (cross[model], sampleRate)), pole (cross[model], sampleRate));
        horn.write (x - low);
        drum.write (low);
        const float bl = p (pBlend);
        float o[2];
        for (int c = 0; c < 2; ++c)
        {
            const float angH = (float) phH + 0.25f * (float) c, angD = (float) phD + 0.25f * (float) c;
            const float h = horn.read ((0.0012f + 0.00055f * depth[model] * sine (angH)) * (float) sampleRate) * (1.0f + 0.5f * depth[model] * sine (angH + 0.25f));
            const float w = drum.read ((0.0015f + 0.00025f * sine (angD)) * (float) sampleRate) * (1.0f + 0.3f * sine (angD + 0.25f));
            o[c] = 1.4f * (h * bl + w * (1.0f - bl));
        }
        a = o[0]; b = o[1];
    }
    int pFast, pSlow, pDrv, pBlend, pRamp, pSpeed, pModel;
    Line horn, drum;
    Lp xo, xo2;
    double phH = 0.0, phD = 0.0;
    float hzH = 0.7f, hzD = 0.7f;
};

class Reverb : public Pedal
{
public:
    Reverb() : Pedal ("x_reverbmachine", "REVERB", "MACHINE", "RV6", 0xff1ea6d8, false, true)
    {
        pMix = top ("mix", "Mix", 0.4f, 0, 5, "MIX"); pDec = top ("decay", "Decay", 0.5f, 1, 5, "DECAY");
        pTime = top ("time", "Time", 0.2f, 2, 5, "TIME"); pTone = top ("tone", "Tone", 0.6f, 3, 5, "TONE");
        pMode = rot ("mode", "Mode", { "Echo", "Tile", "Cave", "Space", "Ducking", "Hall", "Chamber", "Room", "Plate", "Spring", "'63 Spring" }, 5, 360, 130, 56, kBlk);
        text (360, 80, "MODE");
        pTrails = sw ("trails", "Trails", { "Off", "On" }, 1, 200, 236, 22); text (200, 272, "TRAILS", 4);
    }
private:
    bool ownBypass() const override { return true; }
    void init() override
    {
        verb.prepare (sampleRate); shift.prepare (sampleRate);
        for (auto& d : pre) d.prepare ((size_t) (1.3 * sampleRate) + 8);
    }
    void clear() override
    {
        verb.clear(); shift.clear(); for (auto& d : pre) d.clear(); for (auto& s : chirp) s = {};
        tl = {}; tr = {}; env = 0.0f; wl = wr = 0.0f; gate = 1.0f;
    }
    void fx (int, float l, float r, float& a, float& b) override
    {
        //                                 Echo  Tile  Cave  Space Duck  Hall  Chmbr Room  Plate Spr   '63
        static const float size[11]  = { 0.55f, 0.12f, 0.95f, 0.85f, 0.7f, 0.72f, 0.45f, 0.28f, 0.4f, 0.22f, 0.18f };
        static const float rtMax[11] = { 4.0f, 2.0f, 9.0f, 14.0f, 7.0f, 7.0f, 5.0f, 2.2f, 5.0f, 3.5f, 3.0f };
        static const float damp[11]  = { 0.4f, 0.05f, 0.55f, 0.3f, 0.25f, 0.15f, 0.2f, 0.35f, 0.0f, 0.3f, 0.45f };
        const int m = sel (pMode);
        if (isActive) gate = 1.0f;
        else if (! on (pTrails)) gate = 0.0f;
        const float feed = isActive ? 1.0f : 0.0f;
        const float dec = p (pDec), time = p (pTime);
        float inL = l * feed, inR = r * feed;

        const bool echo = m == 0 || m == 2;
        const float delay = echo ? 0.08f + 1.1f * time : 0.001f + (m == 3 ? 0.02f : 0.25f * time);
        const float dl = pre[0].read (delay * (float) sampleRate), dr = pre[1].read (delay * (float) sampleRate);
        const float fbk = m == 0 ? dec * 0.85f : (m == 2 ? dec * 0.6f : 0.0f);
        pre[0].write (sat (inL + dr * fbk));
        pre[1].write (sat (inR + dl * fbk));
        inL = dl; inR = dr;

        if (m >= 9)
            for (size_t i = 0; i < chirp.size(); ++i)         // Federn: dispersive Allpass-Kette
                inL = inR = chirp[i].process (0.5f * (inL + inR), m == 9 ? 2600.0f : 1700.0f, sampleRate);
        if (m == 3)
        {
            const float up = shift.process (0.5f * (wl + wr), 2.0f, sampleRate) * (0.1f + 0.35f * time);
            inL += up; inR += up;
        }
        float yl = 0.0f, yr = 0.0f;
        verb.process (inL, inR, size[m], 0.2f + rtMax[m] * dec * dec, m >= 9 ? 0.8f : 0.2f, damp[m], m == 3 ? 1.0f : 0.25f, false, yl, yr);
        wl = yl; wr = yr;
        if (echo) { yl = 0.6f * yl + dl; yr = 0.6f * yr + dr; }
        if (m == 4)
        {
            const float x = std::abs (l) + std::abs (r);
            env += (x - env) * pole (x > env ? 40.0f : 2.0f, sampleRate);
            const float duck = 1.0f / (1.0f + env * 8.0f);
            yl *= duck; yr *= duck;
        }
        const float tc = pole (900.0f * std::pow (18.0f, p (pTone)), sampleRate);
        const float g = p (pMix) * 0.9f * gate;
        a = l + tl.lp (yl, tc) * g;
        b = r + tr.lp (yr, tc) * g;
    }
    int pMix, pDec, pTime, pTone, pMode, pTrails;
    Fdn verb;
    Shifter shift;
    std::array<Line, 2> pre;
    std::array<a100::Allpass1, 24> chirp;
    Lp tl, tr;
    float env = 0.0f, wl = 0.0f, wr = 0.0f, gate = 1.0f;
};

class Octaver : public Pedal
{
public:
    Octaver() : Pedal ("x_superoct", "SUPER", "OCTAVER", "SO4", 0xffc8cbd0, false)
    {
        pDir = top ("direct", "Direct", 0.8f, 0, 4, "DIRECT"); pOct = top ("oct1", "Oct 1", 0.6f, 1, 4, "OCT 1");
        pVar = top ("range", "Range / Oct 2 / Drive", 0.5f, 2, 4, "R/O2/DRV");
        pMode = rot ("mode", "Mode", { "Poly", "Oct 2", "Drive" }, 0, 350, 130, 60, kBlk); text (350, 82, "MODE");
        oDir = jo ("dirout", "Dir Out", 48, 390, "DIR OUT", -34);
    }
private:
    void init() override { s1.prepare (sampleRate); s2.prepare (sampleRate); }
    void clear() override { s1.clear(); s2.clear(); band = {}; t1 = {}; t2 = {}; }
    void fx (int i, float l, float, float& a, float& b) override
    {
        const int m = sel (pMode);
        const float v = p (pVar);
        // nur im Modus Poly begrenzt der Regler den ausloesenden Frequenzbereich
        const float x = band.lp (l, pole (m == 0 ? 180.0f * std::pow (30.0f, v) : 2500.0f, sampleRate));
        float y = t1.lp (s1.process (x, 0.5f, sampleRate), pole (2500.0f, sampleRate)) * p (pOct) * 1.3f;
        const float second = t2.lp (s2.process (x, 0.25f, sampleRate), pole (900.0f, sampleRate));
        if (m == 1) y += second * v * 1.3f;
        y += l * p (pDir);
        if (m == 2) y = std::tanh (y * db2lin (32.0f * v)) * (1.0f - 0.35f * v);
        a = b = y;
        out (oDir)[i] = l;
    }
    int pDir, pOct, pVar, pMode, oDir;
    Shifter s1, s2;
    Lp band, t1, t2;
};

class Enhancer : public Pedal
{
public:
    Enhancer() : Pedal ("x_enhancer", "SPECTRUM", "ENHANCER", "SE2", 0xffe2a610, false)
    {
        pBal = k ("balance", "Balance", 0.5f, 110, 140, 90, "BALANCE");
        pSpec = k ("spectrum", "Spectrum", 0.5f, 290, 140, 90, "SPECTRUM");
    }
private:
    void clear() override { h1 = {}; h2 = {}; low = {}; os = {}; }
    void fx (int, float l, float, float& a, float& b) override
    {
        const float s = p (pSpec);
        const float k = pole (1500.0f + 2500.0f * (1.0f - s), sampleRate);
        const float high = h1.hp (l, k);
        const float harm = h2.hp (os.run (high, [] (float v) { return std::tanh (4.0f * v + 0.3f) - 0.29131f; }), k);
        const float wet = l + harm * (0.3f + 0.9f * s) + high * s + low.lp (l, pole (110.0f, sampleRate)) * s * 0.8f;
        a = b = l + (wet - l) * p (pBal);
    }
    int pBal, pSpec;
    Lp h1, h2, low;
    Os2 os;
};

class VintageTube : public Pedal
{
public:
    VintageTube() : Pedal ("x_vintage_od", "VINTAGE TUBE", "OVERDRIVE", "TO8", 0xff24b858, false)
    {
        pDrv = k ("drive", "Drive", 0.5f, 90, 120, 82, "DRIVE");
        pTone = k ("tone", "Tone", 0.5f, 200, 205, 70, "TONE");
        pLvl = k ("level", "Level", 0.6f, 310, 120, 82, "LEVEL");
    }
private:
    void clear() override { pre = {}; post = {}; os = {}; dc = {}; }
    void fx (int, float l, float, float& a, float& b) override
    {
        const float g = db2lin (12.0f + 30.0f * p (pDrv));
        const float mid = pre.hp (l, pole (720.0f, sampleRate));              // Mitten werden verzerrt, Baesse bleiben sauber
        float y = l + os.run (mid, [g] (float v) { return std::tanh (v * g) * 0.7f; });
        y = post.lp (dc.hp (y, pole (30.0f, sampleRate)), pole (720.0f * std::pow (8.0f, p (pTone)), sampleRate));
        a = b = y * p (pLvl);
    }
    int pDrv, pTone, pLvl;
    Lp pre, post, dc;
    Os2 os;
};
} // namespace

void registerDeviceStomp (std::vector<ModuleType>& list)
{
    using more::addType;
    addType<Fuzz> (list, "x_hyperfuzz", "Hyper Fuzz HF300", "Effects");
    addType<OverDist> (list, "x_od_dist", "Overdrive Distortion OD3", "Effects");
    addType<TubeAmp> (list, "x_tube_model", "Tube Amp Modeler TM3", "Effects");
    addType<Booster> (list, "x_boost", "Preamp Booster PB1", "Effects");
    addType<SlowSwell> (list, "x_slowswell", "Slow Swell SM2", "Effects");
    addType<Divider> (list, "x_octdivide", "Analog Octave Divider", "Effects");
    addType<PhaseNine> (list, "x_phasenine", "Phaser Nine PH9", "Effects");
    addType<Chorus> (list, "x_ultrachorus", "Ultra Chorus UC1", "Effects");
    addType<Flanger> (list, "x_superflange", "Super Flanger SF4", "Effects");
    addType<Rotary> (list, "x_rotary", "Rotary Machine RM6", "Effects");
    addType<Reverb> (list, "x_reverbmachine", "Reverb Machine RV6", "Effects");
    addType<Octaver> (list, "x_superoct", "Super Octaver SO4", "Effects");
    addType<Enhancer> (list, "x_enhancer", "Spectrum Enhancer SE2", "Effects");
    addType<VintageTube> (list, "x_vintage_od", "Vintage Tube Overdrive TO8", "Effects");
}
} // namespace mod
