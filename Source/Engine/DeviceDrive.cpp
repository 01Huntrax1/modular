/* Verzerrer und Roehren-Delay als Rack-Module (eigene Naeherungen). */
#include "DeviceCommon.h"

namespace mod
{
namespace
{
using namespace dev;

constexpr uint32_t kBlackCap = 0xff101114, kWhite = 0xfff4f4f6, kGreen = 0xff2fbd4e, kOrange = 0xffee9030,
                   kRed = 0xffc4232f, kGrey = 0xff9a9ba0, kPink = 0xffe8908a, kYellow = 0xffe8c820;

// ================================================================ Roehren-Delay
class TubeDelay : public Dev
{
public:
    TubeDelay() : Dev ("x_dev_zen", 1074, 696, 3)
    {
        auto k = [this] (const char* id, const char* name, float def, float x, float y, float d, const char* label)
        { return knob (id, name, 0.0f, 1.0f, def, x, y, d, label, -(d * 0.5f + 20), kBlackCap, kWhite); };
        pTime = k ("time", "Delay Time", 0.65f, 188, 188, 160, "DELAY TIME"); pCut = k ("cutoff", "VCF Cutoff", 0.7f, 800, 188, 160, "VCF CUTOFF");
        pFb = k ("feedback", "Feedback", 0.45f, 122, 388, 134, "FEEDBACK"); pDrive = k ("drive", "Drive", 0.3f, 855, 388, 134, "DRIVE");
        pMix = k ("drywet", "Dry / Wet", 0.4f, 330, 420, 112, "DRY/WET"); pRes = k ("reso", "Resonance", 0.2f, 650, 420, 112, "RESONANCE");
        pMode = rot ("dmode", "Delay Mode", { "Off", "Tape", "Tape Ping-Pong", "Digital Ping-Pong", "Digital", "Vintage" }, 1, 128, 578, 92, kBlackCap); text (128, 512, "DELAY MODE", 5);
        pVcf = rot ("vmode", "VCF Mode", { "Bypass", "LP", "BP", "HP" }, 1, 858, 578, 92, kBlackCap); text (858, 512, "VCF MODE", 5);
        pTap = push ("tap", "Tap", { "Off", "On" }, 0, 308, 582, 50, kPink, 7); text (308, 542, "TAP", 5);
        pLevel = k ("level", "In Level", 0.5f, 490, 582, 92, "IN LEVEL");
        pByp = push ("bypass", "Bypass", { "Off", "On" }, 0, 673, 582, 50, kPink); text (673, 542, "BYPASS", 5);
        led (490, 496, 14, kYellow);
        iL = jackIn ("inl", "In L", 1030, 90, "L IN"); iR = jackIn ("inr", "In R", 1030, 185, "R IN");
        iCv = jackIn ("cv", "Control In (Cutoff)", 1030, 290, "CTRL IN"); iClk = jackIn ("clock", "Clock", 1030, 390, "CLOCK");
        oL = jackOut ("outl", "Out L", 1030, 500, "L OUT"); oR = jackOut ("outr", "Out R", 1030, 600, "R OUT");
        text (490, 130, "R O E H R E N   D E L A Y", 9);
        // Roehre in der Mitte
        box (452, 184, 532, 266); box (376, 206, 612, 238);
        led (492, 222, 34, 0x80ff8a20);
        const char* modes[6] = { "1 DELAY OFF", "2 TAPE", "3 TAPE PINGPONG", "4 DIGITAL PINGPONG", "5 DIGITAL", "6 VINTAGE" };
        for (int i = 0; i < 6; ++i) text (490, 388 + 15.0f * i, modes[i], 5);
    }
    void prepare (double sr) override { Module::prepare (sr); for (auto& l : line) l.prepare ((size_t) (5.2 * sr) + 8); reset(); }
    void reset() override
    {
        for (auto& l : line) l.clear();
        for (auto& f : flt) f.reset();
        t = told = 0.0f; fade = 1.0f; since = 0; hold = 0; held[0] = held[1] = 0.0f;
    }
    void process (int n) override
    {
        if (line[0].d.empty()) prepare (sampleRate);
        const float sr = (float) sampleRate;
        const int mode = sel (pMode), vcf = sel (pVcf);
        const bool ping = mode == 2 || mode == 3, digital = mode == 3 || mode == 4;
        for (int i = 0; i < n; ++i)
        {
            const bool tapNow = sel (pTap) == 1;
            const bool hit = (tapNow && ! tapWas) || clk.rising (sig (iClk, i));
            tapWas = tapNow;
            ++since;
            if (hit)
            {
                const float secs = (float) since / sr;
                since = 0;
                if (secs > 0.01f && secs < 5.0f) setParamNow (pTime, std::log (secs / 0.001f) / std::log (5000.0f));
            }
            const float target = 0.001f * std::pow (5000.0f, p (pTime)) * sr;
            if (t <= 0.0f) t = told = target;
            // Band: Zeit gleitet (Tonhoehe biegt sich); digital: ueberblenden ohne Tonhoehensprung
            if (digital) { if (fade >= 1.0f && std::abs (target - t) > 2.0f) { told = t; t = target; fade = 0.0f; } }
            else { t += (target - t) * 0.0003f; told = t; fade = 1.0f; }
            fade = std::min (1.0f, fade + 1.0f / (0.03f * sr));

            const float l = sig (iL, i), r = sig (iR, i, l);
            const float lvl = p (pLevel) * 2.0f;
            const float x[2] = { std::tanh (l * lvl), std::tanh (r * lvl) };
            float d[2] = { 0, 0 };
            if (mode != 0)
                for (int c = 0; c < 2; ++c)
                    d[c] = line[(size_t) c].read (told) * (1.0f - fade) + line[(size_t) c].read (t) * fade;
            if (mode == 5)
            {
                const float crush = p (pTime);
                if (++hold >= 1 + (int) (crush * crush * 14.0f))
                {
                    hold = 0;
                    const float steps = 512.0f / (1.0f + crush * 24.0f);
                    for (int c = 0; c < 2; ++c) held[c] = std::round (d[c] * steps) / steps;
                }
                d[0] = held[0]; d[1] = held[1];
            }
            float wet[2];
            const float fc = 20.0f * std::exp2 (clampv (p (pCut) * 10.0f + sig (iCv, i) * 4.0f, 0.0f, 10.0f));
            const float drv = 1.0f + p (pDrive) * p (pDrive) * 14.0f;
            for (int c = 0; c < 2; ++c)
            {
                float y = mode == 0 ? x[c] : d[c];
                if (vcf != 0)
                {
                    float lp, bp, hp, lp2, bp2, hp2;                 // zwei Stufen: 24 dB
                    flt[(size_t) c].process (y, fc, 0.6f + p (pRes) * 9.0f, sampleRate, lp, bp, hp);
                    flt[(size_t) c + 2].process (vcf == 1 ? lp : vcf == 2 ? bp : hp, fc, 0.7f, sampleRate, lp2, bp2, hp2);
                    y = std::tanh (vcf == 1 ? lp2 : vcf == 2 ? bp2 * 1.4f : hp2);
                }
                // Roehrenstufe: unsymmetrisch, Pegel etwa gehalten
                wet[c] = (std::tanh (y * drv + 0.2f) - 0.19738f) / std::sqrt (drv);
            }
            if (mode != 0)
            {
                const float fb = p (pFb) * 1.25f;
                const float mono = (x[0] + x[1]) * 0.5f;
                line[0].write (std::tanh ((ping ? mono : x[0]) + wet[ping ? 1 : 0] * fb));
                line[1].write (std::tanh ((ping ? 0.0f : x[1]) + wet[ping ? 0 : 1] * fb));
            }
            const float mix = mode == 0 ? 1.0f : p (pMix);
            const bool byp = sel (pByp) == 1;
            out (oL)[i] = byp ? l : x[0] + (wet[0] - x[0]) * mix;
            out (oR)[i] = byp ? r : x[1] + (wet[1] - x[1]) * mix;
        }
    }
private:
    int pTime, pCut, pFb, pDrive, pMix, pRes, pMode, pVcf, pTap, pLevel, pByp, iL, iR, iCv, iClk, oL, oR;
    std::array<Line, 2> line;
    std::array<Svf, 4> flt;
    EdgeDetector clk;
    float t = 0, told = 0, fade = 1, held[2] = {};
    int since = 0, hold = 0;
    bool tapWas = false;
};

// ================================================================ Xeno Shaper (Kompressor, Overdrive, Wellenformer)
constexpr int kGrid = 16, kPts = 256;

class XenoShaper : public Dev
{
public:
    XenoShaper() : Dev ("x_dev_xeno", 1224, 696, 3)
    {
        auto k = [this] (const char* id, const char* name, float def, float x, float y, const char* label, float d = 100, float lo = 0.0f)
        { return knob (id, name, lo, 1.0f, def, x, y, d, label, -(d * 0.5f + 20), kBlackCap, kWhite); };
        pGain = k ("gain", "Gain", 0.0f, 95, 162, "GAIN"); pComp = k ("comp", "Compressor", 0.2f, 323, 162, "COMP.");
        pGate = k ("gate", "Data (Noise Gate)", 0.1f, 806, 162, "GATE"); pVol = k ("volume", "Volume", 0.7f, 1033, 162, "VOLUME");
        pByp = push ("bypass", "Bypass", { "Off", "On" }, 0, 204, 276, 58, kGrey); text (204, 228, "BYPASS", 5);
        pScream = push ("scream", "Scream", { "Off", "On" }, 0, 924, 276, 58, kGrey); text (924, 228, "SCREAM", 5);
        pDrive = k ("drive", "Drive", 0.35f, 95, 372, "DRIVE"); pX = k ("xwave", "X Wave", 0.2f, 323, 355, "X WAVE", 134);
        pShape = k ("shapergain", "Shaper Gain", 0.3f, 566, 290, "", 178); text (566, 398, "SHAPER GAIN");
        pXmod = k ("xmod", "X Mod (Envelope)", 0.0f, 806, 355, "X MOD", 134, -1.0f);
        pShift = k ("eqshift", "EQ Shift", 0.0f, 1036, 372, "EQ SHIFT", 100, -1.0f);
        pTone = k ("tone", "Tone", 0.55f, 95, 550, "TONE"); pRot = k ("rotate", "Rotate", 0.0f, 258, 550, "ROTATE", 100, -1.0f);
        pY = k ("ywave", "Y Wave", 0.0f, 447, 538, "Y WAVE", 134); pMix = k ("shapermix", "Shaper Mix", 0.5f, 678, 538, "SHAPER MIX", 134);
        pLow = k ("low", "Low EQ", 0.0f, 870, 550, "LOW EQ", 100, -1.0f); pHigh = k ("high", "High EQ", 0.0f, 1033, 550, "HIGH EQ", 100, -1.0f);
        iL = jackIn ("inl", "In L", 1180, 110, "IN L"); iR = jackIn ("inr", "In R", 1180, 210, "IN R");
        oL = jackOut ("outl", "Out L", 1180, 470, "OUT L"); oR = jackOut ("outr", "Out R", 1180, 570, "OUT R");
        tint (566, 90, "XENO SHAPER", 9, kGreen);
        a.display (X (457), X (124), X (675), X (184));
        for (int i = 0; i < 8; ++i)
        {
            const float bow = (i - 3.5f) * (i - 3.5f) * 2.0f;
            led (424 + bow * 0.6f, 232 + 20.0f * i, 10, 0xff1e8c34); led (710 - bow * 0.6f, 232 + 20.0f * i, 10, 0xff1e8c34);
        }
        buildGrid();
    }
    juce::String displayText() const override
    {
        return "WAVE " + juce::String (1 + (int) std::lround (getParam (pX) * 15.0f)) + " / " + juce::String (1 + (int) std::lround (getParam (pY) * 15.0f));
    }
    void reset() override { for (auto& b : eq) b.reset(); for (auto& s : sc_) s.reset(); env[0] = env[1] = follow = gateG = hp[0] = hp[1] = 0.0f; }
    void process (int n) override
    {
        const float shift = std::exp2 (p (pShift) * 2.0f);
        for (int c = 0; c < 2; ++c)
        {
            eq[(size_t) c].shelf (200.0f * shift, p (pLow) * (p (pLow) < 0 ? 40.0f : 18.0f), false, sampleRate);
            eq[(size_t) c + 2].shelf (2500.0f * shift, p (pHigh) * 24.0f, true, sampleRate);
        }
        const float gain = std::pow (10.0f, p (pGain) * 24.0f / 20.0f), comp = p (pComp);
        const float drive = 1.0f + p (pDrive) * p (pDrive) * 60.0f, sg = 0.5f + p (pShape) * p (pShape) * 7.0f;
        const float hpA = clampv (kTwoPi * 10.0f * std::pow (1000.0f, p (pTone) * 0.6f) / (float) sampleRate, 0.0f, 0.9f);
        const bool scream = sel (pScream) == 1;
        for (int i = 0; i < n; ++i)
        {
            const float raw[2] = { sig (iL, i), sig (iR, i, sig (iL, i)) };
            const float mag = std::max (std::abs (raw[0]), std::abs (raw[1])) * gain;
            follow += (mag - follow) * (mag > follow ? 0.01f : 0.0008f);
            const float cg = 1.0f / (1.0f + comp * std::max (0.0f, follow - 0.15f) * 6.0f) * (1.0f + comp * 0.8f);
            const float open = p (pGate) <= 0.001f || follow > p (pGate) * p (pGate) * 0.4f ? 1.0f : 0.0f;
            gateG += (open - gateG) * (open > gateG ? 0.02f : 0.001f);
            const float xPos = clampv (p (pX) + p (pXmod) * std::min (1.0f, follow), 0.0f, 1.0f) * (kGrid - 1);
            for (int c = 0; c < 2; ++c)
            {
                float x = raw[c] * gain * cg;
                hp[c] += hpA * (x - hp[c]);
                x -= hp[c] * 0.85f;
                const float od = (std::tanh (x * drive + 0.25f) - 0.2449f) * 0.9f;           // Germanium-artig
                const float u = od * sg + p (pRot);                                          // Faltung: Phase laeuft um
                const float w = lookup (xPos, p (pY) * (kGrid - 1), u);
                float y = od + (w - od) * p (pMix);
                y = eq[(size_t) c + 2].process (eq[(size_t) c].process (y));
                if (scream)
                {
                    float lp, bp, h;
                    sc_[(size_t) c].process (y, 1400.0f * shift, 9.0f, sampleRate, lp, bp, h);
                    y += std::tanh (bp) * 0.8f;
                }
                env[c] = std::tanh (y) * gateG * p (pVol) * 1.2f;
            }
            const bool byp = sel (pByp) == 1;
            out (oL)[i] = byp ? raw[0] : env[0];
            out (oR)[i] = byp ? raw[1] : env[1];
        }
    }
private:
    void buildGrid()
    {
        grid.assign ((size_t) (kGrid * kGrid * kPts), 0.0f);
        for (int gy = 0; gy < kGrid; ++gy)
            for (int gx = 0; gx < kGrid; ++gx)
            {
                float* w = grid.data() + (size_t) ((gy * kGrid + gx) * kPts);
                const float fx = (float) gx / (kGrid - 1), fy = (float) gy / (kGrid - 1);
                float peak = 0.001f;
                for (int i = 0; i < kPts; ++i)
                {
                    const float ph = kTwoPi * (float) i / (float) kPts;
                    float v = std::sin (ph + fx * 2.5f * std::sin (2.0f * ph));              // X: Phasenverzerrung
                    v += fy * 0.6f * std::sin (ph * (3.0f + std::floor (fy * 6.0f)));         // Y: Obertoene
                    v += fx * fy * 0.5f * (std::sin (ph) > 0 ? 1.0f : -1.0f);
                    w[i] = v;
                    peak = std::max (peak, std::abs (v));
                }
                for (int i = 0; i < kPts; ++i) w[i] /= peak;
            }
    }
    /** u: -1..1 entspricht einer Periode; darueber hinaus wird gefaltet (umlaufend). */
    float lookup (float x, float y, float u) const
    {
        float pos = (u * 0.5f) * (float) kPts;
        pos -= std::floor (pos / (float) kPts) * (float) kPts;
        const int i = (int) pos % kPts, j = (i + 1) % kPts;
        const float f = pos - std::floor (pos);
        const int x0 = (int) x, y0 = (int) y, x1 = std::min (x0 + 1, kGrid - 1), y1 = std::min (y0 + 1, kGrid - 1);
        auto at = [this, i, j, f] (int gx, int gy)
        {
            const float* w = grid.data() + (size_t) ((gy * kGrid + gx) * kPts);
            return w[i] + f * (w[j] - w[i]);
        };
        const float fx = x - (float) x0, fy = y - (float) y0;
        const float a_ = at (x0, y0) + fx * (at (x1, y0) - at (x0, y0));
        const float b_ = at (x0, y1) + fx * (at (x1, y1) - at (x0, y1));
        return a_ + fy * (b_ - a_);
    }

    int pGain, pComp, pGate, pVol, pByp, pScream, pDrive, pX, pShape, pXmod, pShift, pTone, pRot, pY, pMix, pLow, pHigh, iL, iR, oL, oR;
    std::vector<float> grid;
    std::array<Bq, 4> eq;
    std::array<Svf, 2> sc_;
    float env[2] = {}, hp[2] = {}, follow = 0, gateG = 0;
};

// ================================================================ Verzerrer-Pedale
/** Gemeinsames fuer beide Pedale: zwei Stufen, doppelt abgetastet. */
struct Clipper
{
    float last = 0.0f;
    template <typename F> float run (float x, F f)
    {
        const float mid = 0.5f * (x + last);
        last = x;
        return 0.5f * (f (mid) + f (x));
    }
};

class HeavyPedal : public Dev
{
public:
    HeavyPedal() : Dev ("x_dev_hm2", 390, 696, 3)
    {
        const float x[4] = { 75, 153, 235, 318 };
        auto k = [this] (const char* id, const char* name, float def, float cx)
        { return knob (id, name, 0.0f, 1.0f, def, cx, 110, 62, nullptr, 0, kOrange, kBlackCap); };
        pLevel = k ("level", "Level", 0.6f, x[0]); pLo = k ("low", "Color Mix L", 0.8f, x[1]); pHi = k ("high", "Color Mix H", 0.8f, x[2]); pDist = k ("dist", "Distortion", 0.8f, x[3]);
        tint (195, 18, "CHECK", 6, kOrange);
        led (195, 44, 20, kRed, "bypass", 0);
        tint (73, 178, "LEVEL", 7, kOrange); tint (195, 176, "L  COLOR MIX  H", 6, kOrange); tint (318, 178, "DIST.", 7, kOrange);
        line (125, 188, 262, 188);
        pMode = lever ("mode", "Mode (Standard / Custom)", { "Standard", "Custom" }, 0, 195, 245, 26);
        text (158, 245, "S", 6); text (232, 245, "C", 6);
        oOut = jackOut ("out", "Output", 70, 300, "OUTPUT"); iIn = jackIn ("audio", "Input", 320, 300, "INPUT");
        tint (195, 378, "HEAVY METAL", 12, kOrange); tint (270, 418, "HM-2 TYP", 8, kOrange);
        box (38, 450, 352, 662);
        push ("bypass", "Pedal (Bypass)", { "Off", "On" }, 0, 195, 556, 150, 0xff23252b);
        pByp = numParams() - 1;
        text (195, 645, "ON / OFF", 6);
    }
    void reset() override { for (auto& b : eq) b.reset(); hp = lp = 0.0f; c1 = c2 = {}; }
    void process (int n) override
    {
        const bool custom = sel (pMode) == 1;
        eq[0].peak (900.0f, 0.7f, 9.0f, sampleRate);                                    // Anhebung vor der Verzerrung
        eq[1].peak (100.0f, 0.9f, (p (pLo) - 0.5f) * (custom ? 44.0f : 36.0f), sampleRate);
        eq[2].peak (1050.0f, 1.0f, (p (pHi) - 0.5f) * (custom ? 44.0f : 36.0f), sampleRate);
        const float g = 4.0f + p (pDist) * p (pDist) * (custom ? 320.0f : 200.0f);
        const float hpA = kTwoPi * (custom ? 60.0f : 100.0f) / (float) sampleRate, lpA = clampv (kTwoPi * 6000.0f / (float) sampleRate, 0.0f, 1.0f);
        for (int i = 0; i < n; ++i)
        {
            const float x = sig (iIn, i);
            hp += hpA * (x - hp);
            float y = eq[0].process (x - hp);
            y = c1.run (y, [g] (float v) { return std::tanh (v * g * 0.25f + 0.2f) - 0.1974f; });
            y = c2.run (y, [] (float v) { return clampv (v * 6.0f, -0.8f, 0.65f); });
            lp += lpA * (y - lp);
            y = eq[2].process (eq[1].process (lp));
            out (oOut)[i] = sel (pByp) == 1 ? x : std::tanh (y * 0.6f) * p (pLevel) * 1.2f;
        }
    }
private:
    int pLevel, pLo, pHi, pDist, pMode, pByp, iIn, oOut;
    std::array<Bq, 3> eq;
    Clipper c1, c2;
    float hp = 0, lp = 0;
};

class MetalPedal : public Dev
{
public:
    MetalPedal() : Dev ("x_dev_mt2", 390, 696, 3)
    {
        auto k = [this] (const char* id, const char* name, float def, float x, float y, float d, float lo = 0.0f)
        { return knob (id, name, lo, 1.0f, def, x, y, d, nullptr, 0, 0xff0c0d10, kWhite); };
        pLevel = k ("level", "Level", 0.6f, 70, 108, 62);
        pHigh = k ("high", "EQ High", 0.1f, 153, 108, 62, -1.0f); pMid = k ("mid", "EQ Middle", 0.0f, 233, 108, 62, -1.0f);
        pDist = k ("dist", "Distortion", 0.7f, 318, 108, 62);
        pLow = k ("low", "EQ Low", 0.1f, 153, 185, 46, -1.0f); pFreq = k ("freq", "Mid Frequency", 0.5f, 233, 185, 46);
        tint (195, 18, "CHECK", 6, kRed);
        led (195, 44, 20, kRed, "bypass", 0);
        text (68, 62, "LEVEL"); text (195, 62, "EQUALIZER"); text (318, 62, "DIST");
        text (88, 172, "HIGH", 5); text (88, 192, "LOW", 5); text (303, 172, "MIDDLE", 5); text (303, 192, "MID FREQ", 5);
        pMode = lever ("mode", "Mode (Standard / Custom)", { "Standard", "Custom" }, 0, 195, 248, 26);
        text (158, 248, "S", 6); text (232, 248, "C", 6);
        oOut = jackOut ("out", "Output", 70, 300, "OUTPUT"); iIn = jackIn ("audio", "Input", 320, 300, "INPUT");
        tint (195, 370, "METALL ZONE", 12, 0xffef5030); tint (270, 412, "MT-2 TYP", 8, 0xffef5030);
        box (38, 450, 352, 662);
        push ("bypass", "Pedal (Bypass)", { "Off", "On" }, 0, 195, 556, 150, 0xff23252b);
        pByp = numParams() - 1;
        text (195, 645, "ON / OFF", 6);
    }
    void reset() override { for (auto& b : eq) b.reset(); hp = lp = 0.0f; c1 = c2 = {}; }
    void process (int n) override
    {
        const bool custom = sel (pMode) == 1;
        eq[0].peak (1000.0f, custom ? 0.5f : 0.9f, custom ? 10.0f : 15.0f, sampleRate);      // Mittenbuckel davor
        eq[1].peak (105.0f, 1.1f, p (pLow) * 15.0f + (custom ? 3.0f : 5.0f), sampleRate);
        eq[2].peak (200.0f * std::pow (25.0f, p (pFreq)), custom ? 0.8f : 1.2f, p (pMid) * 15.0f, sampleRate);
        eq[3].shelf (4500.0f, p (pHigh) * 15.0f, true, sampleRate);
        eq[4].peak (500.0f, 0.9f, custom ? -2.0f : -5.0f, sampleRate);
        const float g = 3.0f + p (pDist) * p (pDist) * 260.0f;
        const float hpA = kTwoPi * (custom ? 90.0f : 160.0f) / (float) sampleRate, lpA = clampv (kTwoPi * 7000.0f / (float) sampleRate, 0.0f, 1.0f);
        for (int i = 0; i < n; ++i)
        {
            const float x = sig (iIn, i);
            hp += hpA * (x - hp);
            float y = eq[0].process (x - hp);
            y = c1.run (y, [g] (float v) { return std::tanh (v * std::sqrt (g)); });
            y = c2.run (y, [g] (float v) { return std::tanh (v * std::sqrt (g) * 1.5f + 0.1f) - 0.0997f; });
            lp += lpA * (y - lp);
            y = lp;
            for (int e = 1; e < 5; ++e) y = eq[(size_t) e].process (y);
            out (oOut)[i] = sel (pByp) == 1 ? x : std::tanh (y * 0.5f) * p (pLevel) * 1.1f;
        }
    }
private:
    int pLevel, pHigh, pMid, pDist, pLow, pFreq, pMode, pByp, iIn, oOut;
    std::array<Bq, 5> eq;
    Clipper c1, c2;
    float hp = 0, lp = 0;
};

template <typename T>
void add (std::vector<ModuleType>& list, const char* id, const char* name)
{
    addDevice (list, id, name, "Effects", [] { return std::unique_ptr<Module> (new T()); });
}
} // namespace

void registerDeviceDrive (std::vector<ModuleType>& list)
{
    add<TubeDelay> (list, "x_dev_zen", "Roehren-Delay");
    add<XenoShaper> (list, "x_dev_xeno", "Xeno Shaper");
    add<HeavyPedal> (list, "x_dev_hm2", "Heavy Metal Pedal HM-2 Typ");
    add<MetalPedal> (list, "x_dev_mt2", "Metall Zone Pedal MT-2 Typ");
}
} // namespace mod
