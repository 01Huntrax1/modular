/* Delay- und Hallgeraete als Rack-Module (eigene Naeherungen). */
#include "DeviceCommon.h"

namespace mod
{
namespace
{
using namespace dev;

constexpr uint32_t kBlackCap = 0xff101114, kWhite = 0xfff4f4f6, kAlu = 0xffc9cacd, kIvory = 0xffece9dd, kGold = 0xffd9a648,
                   kRed = 0xffc4232f, kGrey = 0xff9a9ba0, kGreen = 0xff37a860, kAmber = 0xffe39a20;

// ================================================================ Organismus FX (Doppeldelay + Verzerrer)
class OrganismFx : public Dev
{
public:
    OrganismFx() : Dev ("x_dev_orga", 546, 696, 2)
    {
        auto k = [this] (const char* id, const char* name, float def, float x, float y, const char* label)
        { return knob (id, name, 0.0f, 1.0f, def, x, y, 98, label, 66, kBlackCap, kAlu); };
        pIn = k ("in", "Input", 0.5f, 75, 93, "IN");
        pT1 = k ("time1", "Time 1", 0.72f, 205, 93, "TIME 1"); pT2 = k ("time2", "Time 2", 0.78f, 335, 93, "TIME 2");
        pMix = k ("mixdly", "Mix Delay", 0.4f, 75, 243, "MIX DLY");
        pM1 = k ("mod1", "Time 1 Mod", 0.0f, 205, 243, nullptr); pM2 = k ("mod2", "Time 2 Mod", 0.0f, 335, 243, nullptr);
        pMixD = k ("mixdist", "Mix Dist", 0.2f, 465, 243, "MIX DIST");
        pFb = k ("fb", "Feedback", 0.4f, 75, 390, "FB"); pDrv = k ("drive", "Drive", 0.4f, 465, 390, "DRIVE");
        pFbCv = k ("fbcv", "Feedback CV Amount", 0.0f, 75, 538, nullptr); pDrvCv = k ("drvcv", "Drive CV Amount", 0.0f, 465, 538, nullptr);
        pS1 = lever ("self1", "Time 1 Mod Source", { "CV", "Self" }, 1, 205, 403, 28); pS2 = lever ("self2", "Time 2 Mod Source", { "CV", "Self" }, 1, 335, 403, 28);
        text (205, 368, "SELF", 5); text (335, 368, "SELF", 5);
        iTime = jackIn ("timecv", "Time CV", 270, 465); iFb = jackIn ("fbin", "Feedback CV", 205, 538); iDrv = jackIn ("drvin", "Drive CV", 335, 538);
        iIn = jackIn ("audio", "In", 172, 607, "IN", 34); oDly = jackOut ("dly", "Delay Out", 268, 607, "DLY OUT", 34); oOut = jackOut ("out", "Out", 365, 607, "OUT", 34);
        text (465, 62, "ORGANISMUS", 8); text (465, 100, "FX", 9); text (465, 163, "8 FX TYP", 5);
        box (143, 34, 264, 500); box (276, 34, 401, 500); box (12, 330, 140, 604); box (404, 330, 530, 604); box (142, 575, 400, 662);
    }
    void prepare (double sr) override { Module::prepare (sr); for (auto& l : line) l.prepare ((size_t) (sr * 2.2) + 8); clearAll(); }
    void reset() override { clearAll(); }
    void process (int n) override
    {
        if (line[0].d.empty()) prepare (sampleRate);
        const float sr = (float) sampleRate;
        for (int i = 0; i < n; ++i)
        {
            const float x = std::tanh (sig (iIn, i) * p (pIn) * 2.5f);
            const float fb = clampv (p (pFb) + sig (iFb, i) * p (pFbCv), 0.0f, 1.0f) * 1.12f;
            float d[2];
            for (int c = 0; c < 2; ++c)
            {
                const float target = 0.001f * std::pow (1500.0f, p (c == 0 ? pT1 : pT2)) * sr;
                t[c] += (target - t[c]) * 0.0008f;
                const float mod = sel (c == 0 ? pS1 : pS2) == 1 ? last[c] : sig (iTime, i);
                d[c] = line[(size_t) c].read (t[c] * std::max (0.1f, 1.0f + mod * p (c == 0 ? pM1 : pM2) * 0.8f));
                // Lo-Fi: je laenger, desto dunkler
                const float a = clampv (0.7f - 0.5f * p (c == 0 ? pT1 : pT2), 0.12f, 0.9f);
                lp[c] += a * (d[c] - lp[c]);
                d[c] = lp[c];
                last[c] = d[c];
            }
            for (int c = 0; c < 2; ++c) line[(size_t) c].write (std::tanh (x + fb * d[1 - c]));
            const float del = (d[0] + d[1]) * 0.6f;
            const float y = x + (del - x) * p (pMix);
            const float drive = clampv (p (pDrv) + sig (iDrv, i) * p (pDrvCv), 0.0f, 1.0f);
            const float dist = std::tanh (y * (1.0f + drive * drive * 40.0f) + 0.15f) - 0.1489f;
            out (oDly)[i] = del;
            out (oOut)[i] = y + (dist * 0.8f - y) * p (pMixD);
        }
    }
private:
    void clearAll() { for (auto& l : line) l.clear(); t[0] = t[1] = 1000.0f; lp[0] = lp[1] = last[0] = last[1] = 0.0f; }
    int pIn, pT1, pT2, pMix, pM1, pM2, pMixD, pFb, pDrv, pFbCv, pDrvCv, pS1, pS2, iTime, iFb, iDrv, iIn, oDly, oOut;
    std::array<Line, 2> line;
    float t[2] = { 1000, 1000 }, lp[2] = {}, last[2] = {};
};

// ================================================================ Federhall mit Filter, VCA, LFO und Huellkurve
class SpringLancet : public Dev
{
public:
    SpringLancet() : Dev ("x_dev_spring", 1269, 696, 3)
    {
        auto k = [this] (const char* id, const char* name, float def, float x, float y, const char* label, float d = 92, float lo = 0.0f)
        { return knob (id, name, lo, 1.0f, def, x, y, d, label, d * 0.5f + 24, kIvory, kBlackCap); };
        pTone = k ("tone", "Spring Tone", 0.5f, 122, 203, "TONE");
        pSpring = lever ("spring", "Spring", { "Off", "Pre", "Post" }, 1, 140, 375, 42);
        pCrash = push ("crash", "Crash", { "Off", "On" }, 0, 122, 545, 44, kIvory, 7);
        pMode = lever ("mode", "Filter Mode", { "LP", "BP", "HP" }, 0, 262, 200, 36);
        pBalls = k ("balls", "Balls", 0.0f, 352, 203, "BALLS");
        pCut = knob ("cutoff", "Cutoff", 0.0f, 1.0f, 0.75f, 490, 200, 114, "CUTOFF", 71, kIvory, kBlackCap);
        pRes = k ("reso", "Resonance", 0.2f, 628, 203, "RESONANCE");
        pInt = k ("int", "Mod Intensity", 0.0f, 753, 203, "INT", 92, -1.0f);
        pFSrc = lever ("fsrc", "Filter Mod Source", { "EG", "EF", "CV" }, 0, 858, 200, 36);
        pFLfo = k ("flfo", "Filter LFO Intensity", 0.0f, 947, 203, "LFO INT");
        pVcf = lever ("vcf", "Filter", { "Off", "On" }, 1, 1040, 205, 40);
        pGain = k ("gain", "Gain", 0.2f, 258, 372, "GAIN"); pDrive = k ("drive", "Drive", 0.15f, 385, 372, "DRIVE");
        pMix = k ("mix", "Mix", 0.5f, 510, 372, "MIX"); pVol = k ("vol", "Volume", 0.65f, 637, 372, "VOLUME");
        pByp = lever ("bypass", "Bypass", { "Off", "On" }, 0, 727, 375, 40);
        pVLfo = k ("vlfo", "VCA LFO Intensity", 0.0f, 857, 372, "LFO INT");
        pVSrc = lever ("vsrc", "VCA Mod Source", { "EG", "EF", "CV" }, 0, 950, 375, 40);
        pVMod = lever ("vmod", "VCA Modulation", { "Off", "On" }, 0, 1040, 375, 40);
        pRange = lever ("range", "LFO Range", { "Lo/Trig", "Lo", "Hi" }, 1, 262, 545, 36);
        pSpeed = k ("speed", "LFO Speed", 0.45f, 355, 545, "SPEED");
        pWave = rot ("wave", "LFO Wave", { "Saw Up", "Saw Down", "Square", "Sine", "S&H", "EG" }, 3, 498, 545, 104, kIvory); text (498, 622, "WAVE", 5);
        pAtt = k ("attack", "Attack", 0.15f, 662, 545, "ATTACK"); pDec = k ("decay", "Decay / Release", 0.5f, 800, 545, "DECAY/REL");
        pSense = k ("sense", "Sense", 0.6f, 947, 545, "SENSE");
        pTrig = lever ("trigsrc", "Trigger Source", { "Audio", "Gate", "Input" }, 2, 1040, 540, 40);
        iIn = jackIn ("audio", "In", 1185, 110, "IN"); iCv = jackIn ("cv", "Pedal / CV", 1185, 212, "CV");
        iCrash = jackIn ("crashin", "Crash", 1185, 314, "CRASH"); iTrig = jackIn ("trigin", "Trigger In", 1185, 416, "TRIG");
        oOut = jackOut ("out", "Out", 1185, 560, "OUT");

        text (190, 82, "FEDERWERK  LANZE", 9);
        text (122, 120, "SPRING", 7); text (228, 120, "VCF", 7); text (235, 292, "IN", 7); text (490, 292, "OUT", 7); text (830, 292, "VCA", 7);
        text (235, 460, "LFO", 7); text (632, 460, "EG", 7);
        const char* side[] = { "HP", "BP", "LP" };
        for (int i = 0; i < 3; ++i) text (228, 162 + i * 37.0f, side[i], 5);
        text (262, 272, "MODE", 5); text (105, 331, "POST", 5); text (105, 367, "PRE", 5); text (105, 402, "OFF", 5); text (125, 442, "SPRING", 5); text (125, 613, "CRASH", 5);
        text (826, 162, "CV", 5); text (826, 199, "EF", 5); text (826, 235, "EG", 5); text (858, 272, "MOD SRC", 5); text (1040, 272, "VCF", 5);
        text (727, 440, "BYPASS", 5); text (950, 440, "MOD SRC", 5); text (1040, 440, "MOD", 5);
        text (222, 507, "HI", 5); text (222, 542, "LO", 5); text (215, 577, "LO/TR", 5); text (262, 615, "RANGE", 5);
        text (1085, 505, "INPUT", 5); text (1085, 540, "GATE", 5); text (1085, 575, "AUDIO", 5); text (1040, 615, "TRIG SRC", 5);
        line (190, 110, 190, 610); line (200, 285, 1120, 285); line (200, 452, 1120, 452); line (448, 292, 448, 440); line (787, 292, 787, 440); line (592, 462, 592, 610);
    }
    void prepare (double sr) override
    {
        Module::prepare (sr);
        static const float ms[3] = { 33.0f, 38.5f, 43.7f };
        for (int s = 0; s < 3; ++s) spring[(size_t) s].prepare ((size_t) (ms[s] * 0.001 * sr) + 64);
        reset();
    }
    void reset() override
    {
        for (auto& l : spring) l.clear();
        for (auto& a_ : disp) a_ = {};
        lpS = {}; toneLp = 0.0f; follow = env = 0.0f; stage = 0; ph = 0.0; held = 0.0f; crashEnv = 0.0f; f4.reset(); s1.reset(); s2.reset(); armed = true;
    }
    void process (int n) override
    {
        if (spring[0].d.empty()) prepare (sampleRate);
        const float sr = (float) sampleRate;
        static const float ms[3] = { 33.0f, 38.5f, 43.7f };
        const float attT = 0.001f * std::pow (15000.0f, p (pAtt)), decT = 0.001f * std::pow (15000.0f, p (pDec));
        const float aC = 1.0f - std::exp (-1.0f / (attT * sr * 0.4f)), dC = 1.0f - std::exp (-1.0f / (decT * sr * 0.25f));
        const int range = sel (pRange), wave = sel (pWave), trig = sel (pTrig), mode = sel (pMode), where = sel (pSpring);
        const float rate = range == 2 ? std::pow (300.0f, p (pSpeed)) : 0.05f * std::pow (200.0f, p (pSpeed));
        const float thr = 0.01f + (1.0f - p (pSense)) * 0.5f;

        for (int i = 0; i < n; ++i)
        {
            const float x = sig (iIn, i);
            const float src = trig == 2 ? x : sig (iTrig, i);
            const float mag = std::abs (src);
            follow += (mag - follow) * (mag > follow ? 0.02f : 0.0008f);
            bool fire = false;
            if (trig == 1) fire = gateEdge.rising (sig (iTrig, i));
            else if (armed && follow > thr) { fire = true; armed = false; }
            else if (follow < thr * 0.6f) armed = true;
            if (fire) { stage = 1; if (range == 0) ph = 0.0; }
            if (stage == 1) { env += aC * (1.3f - env); if (env >= 1.0f) { env = 1.0f; stage = 2; } }
            else env += dC * (0.0f - env);

            ph += rate / sr;
            if (ph >= 1.0) { ph -= 1.0; held = noise.next(); }
            const float t = (float) ph;
            const float lfo = wave == 0 ? 2 * t - 1 : wave == 1 ? 1 - 2 * t : wave == 2 ? (t < 0.5f ? 1.0f : -1.0f)
                            : wave == 3 ? std::sin (kTwoPi * t) : wave == 4 ? held : env;

            float y = std::tanh (x * (0.5f + p (pGain) * 6.0f));
            const float dr = p (pDrive);
            y += (std::tanh (y * (1.0f + dr * 14.0f)) * 0.9f - y) * std::min (1.0f, dr * 3.0f);

            const bool crashNow = sel (pCrash) == 1;
            if ((crashNow && ! crashWas) || crashEdge.rising (sig (iCrash, i))) crashEnv = 1.0f;
            crashWas = crashNow;
            const float crash = noise.next() * crashEnv;
            crashEnv *= 0.9985f;

            if (where == 1) y += springTank (y * 0.5f + crash, ms, sr);

            const float ef = std::min (1.0f, follow * 2.0f);
            const float cvIn = sig (iCv, i);
            if (sel (pVcf) == 1)
            {
                const float modSrc = sel (pFSrc) == 0 ? env : sel (pFSrc) == 1 ? ef : cvIn;
                const float fc = 20.0f * std::exp2 (clampv (p (pCut) * 10.0f + p (pInt) * modSrc * 6.0f + p (pFLfo) * lfo * 3.0f, 0.0f, 10.0f));
                const float in = std::tanh (y * (1.0f + p (pBalls) * 6.0f));
                if (mode == 0) { f4.process (in, fc, p (pRes), sampleRate); y = f4.y[4] * 1.3f; }
                else
                {
                    float lp, bp, hp;
                    s1.process (in, fc, 0.6f + p (pRes) * 14.0f, sampleRate, lp, bp, hp);
                    if (mode == 1) y = std::tanh (bp);
                    else { float lp2, bp2, hp2; s2.process (hp, fc, 0.7f, sampleRate, lp2, bp2, hp2); y = std::tanh (hp2); }
                }
            }
            float g = 1.0f;
            if (sel (pVMod) == 1) g = sel (pVSrc) == 0 ? env : sel (pVSrc) == 1 ? ef : clampv (cvIn, 0.0f, 1.0f);
            g *= 1.0f - p (pVLfo) * (0.5f - 0.5f * lfo);
            y *= g;
            if (where == 2) y += springTank (y * 0.5f + crash, ms, sr);

            const float mixed = x + (y - x) * p (pMix);
            out (oOut)[i] = sel (pByp) == 1 ? x : mixed * p (pVol) * 1.5f;
        }
    }
private:
    float springTank (float x, const float (&ms)[3], float sr)
    {
        float sum = 0.0f;
        for (int s = 0; s < 3; ++s)
        {
            float v = spring[(size_t) s].read (ms[s] * 0.001f * sr);
            for (auto& ap : disp[(size_t) s])          // Dispersion: das typische "Zwitschern"
            {
                const float o = -0.62f * v + ap;
                ap = v + 0.62f * o;
                v = o;
            }
            lpS[(size_t) s] += 0.45f * (v - lpS[(size_t) s]);
            const float fb = std::pow (10.0f, -3.0f * ms[s] * 0.001f / (3.0f + 0.4f * (float) s));
            spring[(size_t) s].write (clampv (x + lpS[(size_t) s] * fb, -3.0f, 3.0f));
            sum += lpS[(size_t) s];
        }
        toneLp += 0.15f * (sum - toneLp);
        const float t = p (pTone);
        return (toneLp * (1.0f - t) * 1.4f + (sum - toneLp) * t * 1.6f) * 0.7f;
    }

    int pTone, pSpring, pCrash, pMode, pBalls, pCut, pRes, pInt, pFSrc, pFLfo, pVcf, pGain, pDrive, pMix, pVol, pByp, pVLfo, pVSrc, pVMod,
        pRange, pSpeed, pWave, pAtt, pDec, pSense, pTrig, iIn, iCv, iCrash, iTrig, oOut;
    std::array<Line, 3> spring;
    std::array<std::array<float, 24>, 3> disp {};
    std::array<float, 3> lpS {};
    float toneLp = 0, follow = 0, env = 0, held = 0, crashEnv = 0;
    int stage = 0;
    double ph = 0.0;
    bool armed = true, crashWas = false;
    Pole4 f4;
    Svf s1, s2;
    Noise noise;
    EdgeDetector gateEdge, crashEdge;
};

// ================================================================ Nachthall (Stereo)
class NightHall : public Dev
{
public:
    NightHall() : Dev ("x_dev_night", 1230, 696, 3)
    {
        auto k = [this] (const char* id, const char* name, float def, float x, float y, const char* label, float d = 100)
        { return knob (id, name, 0.0f, 1.0f, def, x, y, d, label, -(d * 0.5f + 22), kBlackCap, kWhite); };
        pGain = k ("gain", "Gain", 0.0f, 98, 155, "GAIN"); pPre = k ("predelay", "Pre-Delay", 0.1f, 327, 155, "PRE-DELAY");
        pData = rot ("data", "Data (Character)", { "Normal", "Gated", "Lo-Fi" }, 0, 808, 155, 100, kBlackCap); text (808, 83, "DATA");
        pVol = k ("volume", "Volume", 0.8f, 1040, 155, "VOLUME");
        pByp = push ("bypass", "Bypass", { "Off", "On" }, 0, 205, 270, 56, kGrey); text (205, 222, "BYPASS", 5);
        pFrz = push ("freeze", "Freeze", { "Off", "On" }, 0, 932, 270, 56, kGrey); text (932, 222, "FREEZE", 5);
        pSpin = k ("spin", "Spin", 0.5f, 95, 365, "SPIN"); pShape = k ("shape", "Shape", 0.5f, 325, 352, "SHAPE", 134);
        pSize = k ("size", "Size", 0.55f, 567, 288, "", 174); text (567, 390, "SIZE");
        pDecay = k ("feedback", "Feedback (Decay)", 0.55f, 808, 352, "FEEDBACK", 134);
        pWidth = k ("stereo", "Stereo Width", 0.5f, 1040, 365, "STEREO");
        pLoD = k ("lowdamp", "Low Damp", 0.2f, 93, 548, "LOW-DAMP"); pHiD = k ("hidamp", "Hi Damp", 0.35f, 257, 548, "HI-DAMP");
        pEl = k ("earlylate", "Early / Late", 0.6f, 450, 535, "EARLY/LATE", 134); pMix = k ("drywet", "Dry / Wet", 0.4f, 682, 535, "DRY/WET", 134);
        pBass = k ("bass", "Bass", 0.5f, 875, 548, "BASS"); pTreb = k ("treble", "Treble", 0.5f, 1040, 548, "TREBLE");
        iL = jackIn ("inl", "In L", 1185, 110, "IN L"); iR = jackIn ("inr", "In R", 1185, 210, "IN R");
        iFrz = jackIn ("freezecv", "Freeze Gate", 1185, 330, "FREEZE");
        oL = jackOut ("outl", "Out L", 1185, 470, "OUT L"); oR = jackOut ("outr", "Out R", 1185, 570, "OUT R");
        tint (567, 68, "NACHTHALL", 9, kGold);
        a.display (X (460), X (118), X (674), X (180));
        for (int i = 0; i < 7; ++i)
        {
            led (440 - 3.0f * i + 0.9f * i * i, 210 + 26.0f * i, 9, 0xff7d7a20);
            led (694 + 3.0f * i - 0.9f * i * i, 210 + 26.0f * i, 9, 0xff7d7a20);
        }
    }
    juce::String displayText() const override
    {
        const float rt = rtOf (getParam (pDecay));
        return "DECAY " + (rt < 1.0f ? juce::String ((int) (rt * 1000.0f)) + " MS" : juce::String (rt, 1) + " S");
    }
    void prepare (double sr) override
    {
        Module::prepare (sr);
        hall.prepare (sr);
        pre.prepare ((size_t) (0.45 * sr) + 8);
        reset();
    }
    void reset() override { hall.clear(); pre.clear(); for (auto& b : eq) b.reset(); gateEnv = 0.0f; gateT = 0; hold = 0; heldL = heldR = 0.0f; }
    void process (int n) override
    {
        if (pre.d.empty()) prepare (sampleRate);
        const float sr = (float) sampleRate;
        const int mode = sel (pData);
        for (int c = 0; c < 2; ++c)
        {
            eq[(size_t) c].shelf (250.0f, (p (pBass) - 0.5f) * 36.0f, false, sampleRate);
            eq[(size_t) c + 2].shelf (4000.0f, (p (pTreb) - 0.5f) * 36.0f, true, sampleRate);
        }
        const float gain = std::pow (10.0f, p (pGain) * 24.0f / 20.0f), rt = rtOf (p (pDecay));
        const float preS = (0.004f + 0.196f * p (pPre)) * sr, shape = p (pShape), size = p (pSize);
        for (int i = 0; i < n; ++i)
        {
            const float l = sig (iL, i), r = sig (iR, i, l);
            const float gl = std::tanh (l * gain), gr = std::tanh (r * gain);
            const bool freeze = sel (pFrz) == 1 || sig (iFrz, i) > 0.5f;
            pre.write ((gl + gr) * 0.5f);
            const float fed = pre.read (preS);
            // fruehe Reflexionen: Abstaende folgen Shape und Size
            static const float taps[6] = { 7.0f, 11.0f, 17.0f, 23.0f, 31.0f, 41.0f };
            float eL = 0.0f, eR = 0.0f;
            const float spread = (0.3f + 1.7f * shape) * (0.4f + size) * 0.001f * sr;
            for (int t = 0; t < 6; ++t)
                (t % 2 == 0 ? eL : eR) += pre.read (preS + taps[t] * spread) * (0.55f - 0.06f * (float) t);
            float lateL, lateR;
            hall.process (fed, fed, size, rt, p (pLoD), p (pHiD), p (pSpin), freeze, lateL, lateR);
            float wl = eL + (lateL - eL) * p (pEl), wr = eR + (lateR - eR) * p (pEl);
            if (mode == 1)          // Gate: der Hall bricht nach dem Signal ab
            {
                if (std::abs (gl + gr) > 0.08f) gateT = (int) (0.25f * sr);
                if (gateT > 0) --gateT;
                gateEnv += ((gateT > 0 || freeze ? 1.0f : 0.0f) - gateEnv) * 0.004f;
                wl *= gateEnv; wr *= gateEnv;
            }
            if (mode == 2)          // Lo-Fi
            {
                if (++hold >= 5) { hold = 0; heldL = std::round (wl * 64.0f) / 64.0f; heldR = std::round (wr * 64.0f) / 64.0f; }
                wl = heldL; wr = heldR;
            }
            wl = eq[2].process (eq[0].process (wl)); wr = eq[3].process (eq[1].process (wr));
            const float mid = (wl + wr) * 0.5f, side = (wl - wr) * 0.5f * p (pWidth) * 2.0f;
            const float vol = p (pVol) * p (pVol) * 1.56f;
            const bool byp = sel (pByp) == 1;
            out (oL)[i] = byp ? l : clampv ((gl + (mid + side - gl) * p (pMix)) * vol, -2.0f, 2.0f);
            out (oR)[i] = byp ? r : clampv ((gr + (mid - side - gr) * p (pMix)) * vol, -2.0f, 2.0f);
        }
    }
private:
    static float rtOf (float k) { return 0.001f * std::pow (10.0f, 6.0f * k); }
    int pGain, pPre, pData, pVol, pByp, pFrz, pSpin, pShape, pSize, pDecay, pWidth, pLoD, pHiD, pEl, pMix, pBass, pTreb, iL, iR, iFrz, oL, oR;
    Fdn hall;
    Line pre;
    std::array<Bq, 4> eq;
    float gateEnv = 0, heldL = 0, heldR = 0;
    int gateT = 0, hold = 0;
};

// ================================================================ Echo-Ortung (Stereo-Delay mit Filter, Shimmer, Hall)
class EchoLoc : public Dev
{
public:
    EchoLoc() : Dev ("x_dev_echo", 1248, 696, 3)
    {
        auto k = [this] (const char* id, const char* name, float def, float x, float y, const char* label, float d = 104, float lo = 0.0f, float hi = 1.0f)
        { return knob (id, name, lo, hi, def, x, y, d, label, -(d * 0.5f + 22), kBlackCap, kWhite); };
        pGain = k ("gain", "Gain", 0.0f, 98, 178, "GAIN"); pOrbit = k ("orbit", "Orbit (Jitter)", 0.0f, 330, 178, "ORBIT");
        pData = rot ("data", "Data (Character)", { "Tape", "BBD" }, 0, 822, 178, 104, kBlackCap); text (822, 104, "DATA");
        pVol = k ("volume", "Volume", 0.8f, 1056, 178, "VOLUME");
        pFrz = push ("freeze", "Freeze", { "Off", "On" }, 0, 210, 292, 60, kGrey); text (210, 244, "FREEZE", 5);
        pTap = push ("tap", "Tap Tempo", { "Off", "On" }, 0, 946, 292, 60, kGrey, 7); text (946, 244, "TAP TEMPO", 5);
        pQ = k ("filterq", "Filter Q", 0.1f, 98, 390, "FILTER Q"); pCut = k ("cutoff", "Filter Cutoff", 0.8f, 330, 376, "FILTER CUTOFF", 136);
        pTime = k ("time", "Time", 0.66f, 578, 300, "", 168); text (578, 402, "TIME");
        pFb = k ("feedback", "Feedback", 0.45f, 822, 376, "FEEDBACK", 136);
        pPing = k ("pingpong", "Ping Pong", 0.0f, 1056, 390, "PING PONG", 104, -1.0f);
        pSpeed = k ("modspeed", "Mod Speed", 0.3f, 98, 572, "MOD SPEED"); pDepth = k ("moddepth", "Mod Depth", 0.15f, 265, 572, "MOD DEPTH");
        pRev = k ("reverb", "Reverb", 0.0f, 458, 555, "REVERB", 136); pMix = k ("drywet", "Dry / Wet", 0.4f, 694, 555, "DRY/WET", 136);
        pPitch = k ("pitch", "Pitch Shift", 12.0f, 890, 572, "PITCH SHIFT", 104, -12.0f, 12.0f); pShim = k ("shimmer", "Shimmer", 0.0f, 1056, 572, "SHIMMER");
        iL = jackIn ("inl", "In L", 1200, 110, "IN L"); iR = jackIn ("inr", "In R", 1200, 210, "IN R");
        iClk = jackIn ("clock", "Clock", 1200, 330, "CLOCK");
        oL = jackOut ("outl", "Out L", 1200, 470, "OUT L"); oR = jackOut ("outr", "Out R", 1200, 570, "OUT R");
        tint (578, 90, "ECHO-ORTUNG", 9, kRed);
        a.display (X (468), X (136), X (690), X (196));
        for (int i = 0; i < 8; ++i)
        {
            const float bow = 16.0f - (i - 3.5f) * (i - 3.5f) * 1.4f;
            led (462 - bow, 236 + 21.0f * i, 9, 0xff6a1018); led (696 + bow, 236 + 21.0f * i, 9, 0xff6a1018);
        }
    }
    juce::String displayText() const override
    {
        return juce::String ((int) std::lround (timeOf (getParam (pTime)) * 1000.0f)) + " MS";
    }
    void prepare (double sr) override
    {
        Module::prepare (sr);
        for (auto& l : line) l.prepare ((size_t) (4.3 * sr) + 8);
        for (auto& s : shift) s.prepare (sr);
        hall.prepare (sr);
        reset();
    }
    void reset() override
    {
        for (auto& l : line) l.clear();
        for (auto& s : shift) s.clear();
        for (auto& f : flt) f.reset();
        hall.clear(); t = 0.0f; ph = 0.0; jit = jitT = 0.0f; since = 0; dark[0] = dark[1] = 0.0f;
    }
    void process (int n) override
    {
        if (line[0].d.empty()) prepare (sampleRate);
        const float sr = (float) sampleRate;
        const bool bbd = sel (pData) == 1;
        const float fc = 15.0f * std::pow (1500.0f, p (pCut)), q = 0.6f + p (pQ) * 9.0f, ratio = std::exp2 (p (pPitch) / 12.0f);
        const float gain = std::pow (10.0f, p (pGain) * 24.0f / 20.0f);
        for (int i = 0; i < n; ++i)
        {
            // Tap-Taste und Clock setzen die Zeit
            const bool tapNow = sel (pTap) == 1;
            const bool hit = (tapNow && ! tapWas) || clk.rising (sig (iClk, i));
            tapWas = tapNow;
            ++since;
            if (hit)
            {
                const float secs = (float) since / sr;
                since = 0;
                if (secs > 0.02f && secs < 4.0f) setParamNow (pTime, std::log (secs / 0.004f) / std::log (1000.0f));
            }
            const float target = timeOf (p (pTime)) * sr;
            if (t <= 0.0f) t = target;
            t += (target - t) * 0.0004f;
            ph += p (pSpeed) * 2.0 / sr;
            if (ph >= 1.0) ph -= 1.0;
            if (--jitN <= 0) { jitN = (int) (sr / 90.0f); jitT = noise.next(); }
            jit += (jitT - jit) * 0.01f;
            const float wob = std::sin (kTwoPi * (float) ph) * p (pDepth) * 0.006f * sr + jit * p (pOrbit) * 0.004f * sr;
            const float len = std::max (2.0f, t + wob);

            const float l = sig (iL, i), r = sig (iR, i, l);
            const float xl = std::tanh (l * gain), xr = std::tanh (r * gain);
            const bool freeze = sel (pFrz) == 1;
            const float ping = p (pPing), amt = std::abs (ping);
            const float d[2] = { line[0].read (len), line[1].read (len) };
            const float fb = freeze ? 1.0f : p (pFb) * 1.1f;
            // Ping-Pong: Eingang auf eine Seite, Rueckfuehrung ueber Kreuz
            const float mono = (xl + xr) * 0.5f;
            const float feed[2] = { freeze ? 0.0f : xl + ((ping < 0 ? mono : 0.0f) - xl) * amt,
                                    freeze ? 0.0f : xr + ((ping > 0 ? mono : 0.0f) - xr) * amt };
            for (int c = 0; c < 2; ++c)
            {
                float back = d[c] + (d[1 - c] - d[c]) * amt;
                if (! freeze)
                {
                    float lp, bp, hp;
                    flt[(size_t) c].process (back, std::min (fc, 0.45f * sr), q, sampleRate, lp, bp, hp);
                    back = lp / std::max (1.0f, q * 0.6f);
                    const float sh = shift[(size_t) c].process (back, ratio, sampleRate);
                    back += (sh - back) * p (pShim);
                    if (bbd) { dark[c] += 0.25f * (back - dark[c]); back = dark[c]; }
                    back = std::tanh (back);
                }
                line[(size_t) c].write (clampv (feed[c] + back * fb, -3.0f, 3.0f));
            }
            float rl, rr;
            hall.process (d[0], d[1], 0.6f, 3.5f, 0.2f, 0.4f, 0.3f, false, rl, rr);
            const float wl = d[0] + rl * p (pRev), wr = d[1] + rr * p (pRev);
            const float vol = p (pVol) * p (pVol) * 1.56f;
            out (oL)[i] = clampv ((xl + (wl - xl) * p (pMix)) * vol, -2.0f, 2.0f);
            out (oR)[i] = clampv ((xr + (wr - xr) * p (pMix)) * vol, -2.0f, 2.0f);
        }
    }
private:
    static float timeOf (float k) { return 0.004f * std::pow (1000.0f, k); }
    int pGain, pOrbit, pData, pVol, pFrz, pTap, pQ, pCut, pTime, pFb, pPing, pSpeed, pDepth, pRev, pMix, pPitch, pShim, iL, iR, iClk, oL, oR;
    std::array<Line, 2> line;
    std::array<Shifter, 2> shift;
    std::array<Svf, 2> flt;
    Fdn hall;
    Noise noise;
    EdgeDetector clk;
    float t = 0, jit = 0, jitT = 0, dark[2] = {};
    double ph = 0.0;
    int since = 0, jitN = 0;
    bool tapWas = false;
};

// ================================================================ Grosser Himmel (zwoelf Hallarten)
const juce::StringArray kHalls { "Room", "Hall", "Plate", "Spring", "Swell", "Bloom", "Cloud", "Chorale", "Shimmer", "Magneto", "Nonlinear", "Reflections" };

class BigHeaven : public Dev
{
public:
    BigHeaven() : Dev ("x_dev_sky", 1014, 678, 3)
    {
        auto k = [this] (const char* id, const char* name, float def, float x, float y, const char* label, float lo = 0.0f)
        { return knob (id, name, lo, 1.0f, def, x, y, 76, label, 62, 0xff17181c, kAlu); };
        pValue = k ("value", "Value (Decay Fine)", 0.0f, 390, 108, "VALUE", -1.0f);
        pDecay = k ("decay", "Decay", 0.45f, 543, 108, "DECAY"); pPre = k ("predelay", "Pre-Delay", 0.05f, 670, 108, "PRE-DELAY"); pMix = k ("mix", "Mix", 0.4f, 797, 108, "MIX");
        pType = rot ("type", "Type", kHalls, 1, 163, 272, 78, 0xff17181c); text (170, 368, "TYPE", 5);
        pTone = k ("tone", "Tone", 0.6f, 479, 272, "TONE"); p1 = k ("param1", "Param 1 (Size)", 0.5f, 607, 272, "PARAM 1");
        p2 = k ("param2", "Param 2 (Low End)", 0.6f, 732, 272, "PARAM 2"); pMod = k ("mod", "Mod", 0.3f, 857, 272, "MOD");
        const float lx[12] = { 153, 123, 108, 105, 124, 153, 188, 219, 237, 237, 219, 190 };
        const float ly[12] = { 337, 320, 289, 253, 222, 204, 204, 222, 253, 288, 320, 337 };
        static const char* names[12] = { "ROOM", "HALL", "PLATE", "SPRING", "SWELL", "BLOOM", "CLOUD", "CHORALE", "SHIMMER", "MAGNETO", "NONLINEAR", "REFLECT" };
        for (int i = 0; i < 12; ++i)
        {
            led (lx[i], ly[i], 17, kGreen, "type", i);
            const float off = lx[i] < 171 ? -(i == 0 || i == 5 ? 36.0f : 42.0f) : (i == 6 || i == 11 ? 45.0f : 50.0f);
            text (lx[i] + off, ly[i], names[i], 5);
        }
        pFrz = push ("freeze", "Footswitch A: Freeze", { "Off", "On" }, 0, 105, 545, 82, kAlu); led (105, 458, 16, kRed, "freeze", 1); text (138, 460, "A", 8); text (105, 620, "FREEZE", 5);
        pByp = push ("bypass", "Footswitch B: Bypass", { "Off", "On" }, 0, 462, 545, 82, kAlu); led (462, 458, 16, kGreen, "bypass", 0); text (496, 460, "B", 8); text (462, 620, "BYPASS", 5);
        pBoost = push ("boost", "Footswitch C: Boost", { "Off", "On" }, 0, 820, 545, 82, kAlu); led (820, 458, 16, kAmber, "boost", 1); text (854, 460, "C", 8); text (820, 620, "BOOST", 5);
        iL = jackIn ("inl", "In L", 966, 110, "IN L"); iR = jackIn ("inr", "In R", 966, 210, "IN R");
        oL = jackOut ("outl", "Out L", 966, 450, "OUT L"); oR = jackOut ("outr", "Out R", 966, 550, "OUT R");
        a.display (X (33), X (76), X (312), X (148));
        text (462, 390, "GROSSER HIMMEL", 16);
    }
    juce::String displayText() const override { return kHalls[(int) std::lround (getParam (pType))].toUpperCase(); }
    void prepare (double sr) override
    {
        Module::prepare (sr);
        hall.prepare (sr);
        for (auto& l : tape) l.prepare ((size_t) (2.6 * sr) + 8);
        for (auto& s : shift) s.prepare (sr);
        reset();
    }
    void reset() override
    {
        hall.clear(); for (auto& l : tape) l.clear(); for (auto& s : shift) s.clear(); for (auto& f : form) f.reset();
        tone[0] = tone[1] = swell = follow = 0.0f; back[0] = back[1] = 0.0f; lowz[0] = lowz[1] = 0.0f;
    }
    void process (int n) override
    {
        if (tape[0].d.empty()) prepare (sampleRate);
        const float sr = (float) sampleRate;
        const int type = sel (pType);
        //                         Room  Hall  Plate Spring Swell Bloom Cloud Chorale Shimmer
        static const float sz[9] = { 0.18f, 0.6f, 0.4f, 0.22f, 0.6f, 0.75f, 0.95f, 0.65f, 0.8f };
        static const float hd[9] = { 0.45f, 0.35f, 0.08f, 0.3f, 0.35f, 0.3f, 0.5f, 0.3f, 0.25f };
        const float decK = clampv (p (pDecay) + p (pValue) * 0.08f, 0.0f, 1.0f);
        const float rt = 0.3f * std::pow (100.0f, decK);
        const float preS = std::max (2.0f, p (pPre) * 1.5f * sr);
        const float toneA = clampv (0.04f + p (pTone) * p (pTone) * 0.96f, 0.0f, 1.0f);
        const bool freeze = sel (pFrz) == 1;
        for (int i = 0; i < n; ++i)
        {
            const float l = sig (iL, i), r = sig (iR, i, l);
            float inl = l, inr = r, wl = 0.0f, wr = 0.0f;
            if (type == 9)                 // Magneto: Bandecho mit vier Koepfen
            {
                const float time = (0.05f + 0.55f * decK) * sr, fb = p (pPre) * 0.92f;
                const float wob = std::sin ((float) phase) * p (pMod) * 0.0015f * sr;
                phase += kTwoPi * 0.8f / sr; if (phase > kTwoPi) phase -= kTwoPi;
                for (int h = 1; h <= 4; ++h)
                    (h % 2 ? wl : wr) += tape[0].read (time * (float) h * (0.5f + p (p1)) * 0.5f + wob + 2.0f) * 0.5f;
                lowz[0] += 0.4f * (tape[0].read (time * 2.0f * (0.5f + p (p1)) * 0.5f + wob + 2.0f) - lowz[0]);
                tape[0].write (std::tanh ((freeze ? 0.0f : (l + r) * 0.5f) + lowz[0] * (freeze ? 1.0f : fb)));
            }
            else if (type >= 10)           // Nonlinear und Reflections: feste Abgriffe
            {
                const bool refl = type == 11;
                const float len = (refl ? 0.02f + 0.15f * p (p1) : 0.1f + 1.4f * decK) * sr;
                const float fb = refl ? 0.0f : p (pPre) * 0.85f;
                const int count = refl ? 10 : 24;
                for (int t = 0; t < count; ++t)
                {
                    const float u = ((float) t + 0.5f + 0.3f * std::sin ((float) t * 7.3f)) / (float) count;
                    const float g = refl ? 0.55f * (1.0f - u * 0.8f) : 0.28f * (p (p1) < 0.5f ? 1.0f : u);   // Gate oder rueckwaerts
                    (t % 2 ? wl : wr) += tape[0].read (u * len + 2.0f) * g;
                }
                tape[0].write (std::tanh ((l + r) * 0.5f + tape[0].read (len) * fb));
            }
            else
            {
                float m = (l + r) * 0.5f;
                if (type == 4)             // Swell: der Hall schwillt an
                {
                    const float mag = std::abs (m);
                    follow += (mag - follow) * (mag > follow ? 0.01f : 0.0005f);
                    swell += ((follow > 0.03f ? 1.0f : 0.0f) - swell) * (follow > 0.03f ? 1.0f / (0.6f * sr) : 0.002f);
                    inl *= swell; inr *= swell;
                }
                if (type == 7)             // Chorale: zwei Formanten
                {
                    float lp, b1, hp, b2;
                    form[0].process (m, 500.0f + 400.0f * p (p1), 6.0f, sampleRate, lp, b1, hp);
                    form[1].process (m, 1500.0f + 900.0f * p (p1), 8.0f, sampleRate, lp, b2, hp);
                    inl = inr = m * 0.4f + (b1 + b2) * 0.25f;
                }
                if (type == 8)             // Shimmer: Oktave in der Rueckfuehrung
                {
                    inl += shift[0].process (back[0], 2.0f, sampleRate) * 0.45f;
                    inr += shift[1].process (back[1], 2.0f, sampleRate) * 0.45f;
                }
                tape[0].write (inl); tape[1].write (inr);
                const float dl = tape[0].read (preS), dr = tape[1].read (preS);
                const float size = type == 3 || type == 7 || type == 8 ? sz[type] : clampv (sz[type] * (0.5f + p (p1)), 0.0f, 1.0f);
                const float modAmt = p (pMod) * (type == 6 || type == 5 ? 2.5f : 1.0f);
                hall.process (dl, dr, size, type == 5 || type == 6 ? rt * 1.8f : rt, 1.0f - p (p2), hd[type], modAmt, freeze, wl, wr);
                back[0] = std::tanh (wl); back[1] = std::tanh (wr);
            }
            tone[0] += toneA * (wl - tone[0]); tone[1] += toneA * (wr - tone[1]);
            const float boost = sel (pBoost) == 1 ? 1.41f : 1.0f;
            const bool byp = sel (pByp) == 1;
            out (oL)[i] = byp ? l : clampv ((l + (tone[0] - l) * p (pMix)) * boost, -2.0f, 2.0f);
            out (oR)[i] = byp ? r : clampv ((r + (tone[1] - r) * p (pMix)) * boost, -2.0f, 2.0f);
        }
    }
private:
    int pValue, pDecay, pPre, pMix, pType, pTone, p1, p2, pMod, pFrz, pByp, pBoost, iL, iR, oL, oR;
    Fdn hall;
    std::array<Line, 2> tape;
    std::array<Shifter, 2> shift;
    std::array<Svf, 2> form;
    float tone[2] = {}, back[2] = {}, lowz[2] = {}, swell = 0, follow = 0;
    float phase = 0.0f;
};

template <typename T>
void add (std::vector<ModuleType>& list, const char* id, const char* name)
{
    addDevice (list, id, name, "Effects", [] { return std::unique_ptr<Module> (new T()); });
}
} // namespace

void registerDeviceSpace (std::vector<ModuleType>& list)
{
    add<OrganismFx> (list, "x_dev_orga", "Organismus FX (Lyra Typ)");
    add<SpringLancet> (list, "x_dev_spring", "Federwerk Lanze (Spring)");
    add<NightHall> (list, "x_dev_night", "Nachthall");
    add<EchoLoc> (list, "x_dev_echo", "Echo-Ortung Delay");
    add<BigHeaven> (list, "x_dev_sky", "Grosser Himmel Reverb");
}
} // namespace mod
