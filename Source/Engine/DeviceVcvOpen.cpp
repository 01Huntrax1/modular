/*
    Freie Module aus der VCV-Welt (GPL-3.0-or-later), mit eigenen Frontplatten.
    - Plate-Hall: DSP aus ValleyAudio/ValleyRackFree (ThirdParty/valley), (c) Dale Johnson.
    - Die uebrigen sind nach dem Quelltext von VCVRack/Befaco neu geschrieben, (c) VCV / Befaco.
    Pegel: 1.0 entspricht hier 5 V, Tonhoehe 1.0 = 1 Oktave, Gate 1.0.
*/
#include "DeviceMore.h"
#include "ModuleFactory.h"
#include "../../ThirdParty/valley/Plateau/Dattorro.hpp"

namespace mod
{
namespace
{
using namespace more;

class VcvPanel : public Panel
{
public:
    VcvPanel (const char* id, int width, const char* title, const char* maker) : Panel (id, width, 760, 0)
    {
        face (0xffd9d6cf, 0xffc8c4bc, false);
        text ((float) width / 2.0f, 40, title, 8);
        text ((float) width / 2.0f, 740, maker, 4);
    }
};

class Plate : public VcvPanel
{
public:
    Plate() : VcvPanel ("x_plate", 560, "PLATE REVERB", "Valley DSP")
    {
        static const char* id[12] = { "dry", "wet", "predelay", "in_low", "in_high", "size", "diffusion", "decay", "rev_low", "rev_high", "mod_speed", "mod_depth" };
        static const char* lb[12] = { "DRY", "WET", "PRE-DELAY", "IN LOW", "IN HIGH", "SIZE", "DIFF", "DECAY", "TAIL LOW", "TAIL HIGH", "MOD RATE", "MOD DEPTH" };
        static const float def[12] = { 1.0f, 0.5f, 0.0f, 1.0f, 1.0f, 0.5f, 1.0f, 0.55f, 1.0f, 1.0f, 0.0f, 0.03f };
        static const float x[12] = { 80, 480, 200, 80, 200, 280, 360, 280, 360, 480, 130, 430 };
        static const float y[12] = { 130, 130, 130, 260, 260, 150, 130, 300, 260, 260, 390, 390 };
        for (int i = 0; i < 12; ++i) pk[i] = k (id[i], lb[i], def[i], x[i], y[i], i == 5 || i == 7 ? 100.0f : 62.0f, lb[i]);
        pShape = k ("mod_shape", "Mod Shape", 0.5f, 280, 430, 56, "SHAPE");
        pHold = btn ("hold", "Hold (Freeze)", 130, 500, 46, kBl, false); text (130, 536, "HOLD", 4);
        pClear = btn ("clear", "Clear", 280, 530, 46, kRd, true); text (280, 566, "CLEAR", 4);
        pDiff = sw ("diffuse_in", "Input Diffusion", { "Off", "On" }, 1, 430, 500, 20); text (430, 536, "DIFFUSE IN", 4);
        iL = ji ("in", "In L", 60, 690, "IN L", -34); iR = ji ("in_r", "In R", 130, 690, "IN R", -34);
        iHold = ji ("hold_gate", "Hold Gate", 210, 690, "HOLD", -34); iSize = ji ("size_cv", "Size CV", 280, 690, "SIZE CV", -34);
        iDec = ji ("decay_cv", "Decay CV", 350, 690, "DECAY CV", -34);
        oL = jo ("out", "Out L", 430, 690, "OUT L", -34); oR = jo ("out_r", "Out R", 500, 690, "OUT R", -34);
    }
    void prepare (double s) override
    {
        sampleRate = s;
        verb = std::make_unique<Dattorro> (192000.0, 16.0, 4.0);
        verb->setSampleRate (s);
        frozen = false;
    }
    void reset() override { if (verb != nullptr) verb->clear(); }
    void process (int n) override
    {
        if (verb == nullptr) return;
        auto v = [this] (int i) { return p (pk[i]); };
        float size = clampv (v (5) + sig (iSize, 0) * 0.5f, 0.0f, 1.0f);
        size = 0.01f + size * size * 3.99f;
        float decay = clampv (0.1f + 0.8999f * v (7) + sig (iDec, 0) * 0.5f, 0.1f, 0.9999f);
        decay = 1.0f - decay;
        decay = 1.0f - decay * decay;
        verb->setTimeScale (size);
        verb->setPreDelay (0.5 * v (2));
        verb->setInputFilterLowCutoffPitch (10.0 - 10.0 * v (3));
        verb->setInputFilterHighCutoffPitch (10.0 * v (4));
        verb->enableInputDiffusion (on (pDiff));
        verb->setDecay (decay);
        verb->setTankDiffusion (10.0 * v (6));
        verb->setTankFilterLowCutFrequency (10.0 - 10.0 * v (8));
        verb->setTankFilterHighCutFrequency (10.0 * v (9));
        verb->setTankModSpeed (v (10) * v (10) * 99.0f + 1.0f);
        verb->setTankModDepth (16.0 * v (11));
        verb->setTankModShape (clampv (p (pShape), 0.001f, 0.999f));
        const bool hold = on (pHold) || sig (iHold, 0) > 0.5f;
        if (hold != frozen) { frozen = hold; verb->freeze (hold); }
        if (clearE.rising (p (pClear))) verb->clear();
        for (int i = 0; i < n; ++i)
        {
            const float l = sig (iL, i), r = sig (iR, i, l);
            verb->process (l * 5.0f * 0.1f * 1.2589f, r * 5.0f * 0.1f * 1.2589f);
            out (oL)[i] = sat (l * v (0) + (float) verb->getLeftOutput() * v (1) * 0.2f);
            out (oR)[i] = sat (r * v (0) + (float) verb->getRightOutput() * v (1) * 0.2f);
        }
    }
private:
    std::unique_ptr<Dattorro> verb;
    int pk[12], pShape, pHold, pClear, pDiff, iL, iR, iHold, iSize, iDec, oL, oR;
    bool frozen = false;
    EdgeDetector clearE;
};

class EvenVco : public VcvPanel
{
public:
    EvenVco() : VcvPanel ("x_evenvco", 300, "EVEN VCO", "nach Befaco")
    {
        pOct = k ("octave", "Octave", 0.5f, 150, 150, 100, "OCTAVE");
        pTune = k ("tune", "Tune", 0.5f, 90, 290, 76, "TUNE");
        pPw = k ("pwm", "Pulse Width", 0.5f, 210, 290, 76, "PWM");
        i1 = ji ("voct", "V/Oct 1", 60, 440, "V/OCT", -34); i2 = ji ("pitch2", "V/Oct 2", 120, 440, "PITCH 2", -34);
        iFm = ji ("fm", "FM", 180, 440, "FM", -34); iSync = ji ("sync", "Sync", 240, 440, "SYNC", -34);
        iPwm = ji ("pwm_cv", "PWM CV", 150, 520, "PWM", -34);
        o[0] = jo ("tri", "Triangle", 70, 620, "TRI", -34); o[1] = jo ("sine", "Sine", 230, 620, "SINE", -34);
        o[2] = jo ("even", "Even", 150, 650, "EVEN", -34);
        o[3] = jo ("saw", "Saw", 70, 690, "SAW", -34); o[4] = jo ("square", "Square", 230, 690, "SQUARE", -34);
    }
    void prepare (double s) override { sampleRate = s; reset(); }
    void reset() override { vco.reset(); dbl.reset(); syncE = {}; }
    void process (int n) override
    {
        const float base = std::round ((p (pOct) - 0.5f) * 10.0f) + (p (pTune) - 0.5f) * 14.0f / 12.0f;
        for (int i = 0; i < n; ++i)
        {
            const float oct = base + sig (i1, i) + sig (i2, i) + sig (iFm, i) * 1.25f;
            const double f = std::min (261.626 * std::exp2 (clampv (oct, -9.0f, 9.0f)), 0.45 * sampleRate);
            const bool sync = syncE.rising (sig (iSync, i));
            float sn, tri, saw, sq, s2, t2, saw2, q2;
            const float pw = clampv (p (pPw) + sig (iPwm, i) * 0.5f, 0.03f, 0.97f);
            vco.tick (f, sampleRate, pw, sync, sn, tri, saw, sq);
            dbl.tick (2.0 * f, sampleRate, 0.5f, sync, s2, t2, saw2, q2);
            out (o[0])[i] = tri;
            out (o[1])[i] = sn;
            out (o[2])[i] = 0.55f * (saw2 + 1.27f * sn);
            out (o[3])[i] = saw;
            out (o[4])[i] = sq;
        }
    }
private:
    int pOct, pTune, pPw, i1, i2, iFm, iSync, iPwm, o[5];
    Vco vco, dbl;
    EdgeDetector syncE;
};

class Rampage : public VcvPanel
{
public:
    Rampage() : VcvPanel ("x_rampage", 620, "DUAL FUNCTION GENERATOR", "nach Befaco Rampage")
    {
        for (int c = 0; c < 2; ++c)
        {
            auto& s = ch[c];
            const juce::String sf = c == 0 ? "_a" : "_b", up = c == 0 ? " A" : " B";
            const float x = c == 0 ? 110.0f : 510.0f, m = c == 0 ? 1.0f : -1.0f;
            auto id = [&sf] (const char* t) { return juce::String (t) + sf; };
            s.pRise = k (id ("rise").toRawUTF8(), ("Rise" + up).toRawUTF8(), 0.3f, x - 50, 150, 66, "RISE");
            s.pFall = k (id ("fall").toRawUTF8(), ("Fall" + up).toRawUTF8(), 0.3f, x + 50, 150, 66, "FALL");
            s.pShape = k (id ("shape").toRawUTF8(), ("Shape" + up).toRawUTF8(), 0.5f, x, 250, 70, "LOG  EXP");
            s.pRange = sw (id ("range").toRawUTF8(), ("Range" + up).toRawUTF8(), { "Medium", "Fast", "Slow" }, 0, x - 60, 340, 22); text (x - 60, 378, "RANGE", 3);
            s.pCyc = btn (id ("cycle").toRawUTF8(), ("Cycle" + up).toRawUTF8(), x, 340, 40, kBl, false); text (x, 374, "CYCLE", 3);
            s.pTrig = btn (id ("trig_btn").toRawUTF8(), ("Trigger" + up).toRawUTF8(), x + 60, 340, 40, kRd, true); text (x + 60, 374, "TRIG", 3);
            s.iIn = ji (id ("in").toRawUTF8(), ("In" + up).toRawUTF8(), x - 60, 440, "IN", -32);
            s.iTrig = ji (id ("trig").toRawUTF8(), ("Trig" + up).toRawUTF8(), x, 440, "TRIG", -32);
            s.iCyc = ji (id ("cycle_gate").toRawUTF8(), ("Cycle Gate" + up).toRawUTF8(), x + 60, 440, "CYCLE", -32);
            s.iRise = ji (id ("rise_cv").toRawUTF8(), ("Rise CV" + up).toRawUTF8(), x - 60, 520, "RISE CV", -32);
            s.iExp = ji (id ("exp_cv").toRawUTF8(), ("Exp CV" + up).toRawUTF8(), x, 520, "EXP CV", -32);
            s.iFall = ji (id ("fall_cv").toRawUTF8(), ("Fall CV" + up).toRawUTF8(), x + 60, 520, "FALL CV", -32);
            s.oRising = jo (id ("rising").toRawUTF8(), ("Rising" + up).toRawUTF8(), x - 60, 620, "RISING", -32);
            s.oFalling = jo (id ("falling").toRawUTF8(), ("Falling" + up).toRawUTF8(), x, 620, "FALLING", -32);
            s.oEoc = jo (id ("eoc").toRawUTF8(), ("End of Cycle" + up).toRawUTF8(), x + 60, 620, "EOC", -32);
            s.oOut = jo (id ("out").toRawUTF8(), ("Out" + up).toRawUTF8(), x + 40.0f * m, 695, "OUT", -30);
        }
        pBal = k ("balance", "Balance A/B", 0.5f, 310, 180, 90, "BALANCE");
        oCmp = jo ("comp", "B > A", 310, 340, "B > A", -34);
        oMin = jo ("min", "Min", 310, 440, "MIN", -34);
        oMax = jo ("max", "Max", 310, 540, "MAX", -34);
    }
    void prepare (double s) override { sampleRate = s; reset(); }
    void reset() override { for (auto& s : ch) { s.v = 0.0f; s.gate = false; s.trig = {}; s.eoc = 0; s.falling = false; } }
    void process (int n) override
    {
        const float dt = 1.0f / (float) sampleRate;
        for (int i = 0; i < n; ++i)
        {
            float val[2];
            for (int c = 0; c < 2; ++c)
            {
                auto& s = ch[c];
                const int range = sel (s.pRange);
                const float minRate = range == 0 ? 1e-2f : (range == 1 ? 1e-3f : 1e-1f);
                const bool cycle = on (s.pCyc) || sig (s.iCyc, i) > 0.4f;
                if (s.trig.rising (p (s.pTrig) + sig (s.iTrig, i))) s.gate = true;
                const float in = s.gate ? 10.0f : sig (s.iIn, i) * 5.0f;
                const float delta = in - s.v;
                const float exp_ = sig (s.iExp, i) * 5.0f;
                float cv = delta > 0.0f ? p (s.pRise) * 10.0f - exp_ + sig (s.iRise, i) * 5.0f : p (s.pFall) * 10.0f - exp_ + sig (s.iFall, i) * 5.0f;
                const float time = minRate * std::exp2 (clampv (cv, 0.0f, 10.0f));
                const float shape = (p (s.pShape) - 0.5f) * 2.0f;
                const float sgn = delta > 0.0f ? 1.0f : (delta < 0.0f ? -1.0f : 0.0f);
                const float lin = sgn * 10.0f / time;
                const float speed = shape < 0.0f ? lin + (sgn * 40.0f / time / (std::abs (delta) + 1.0f) - lin) * (-0.95f * shape)
                                                 : lin + (M_E_F * delta / time - lin) * (0.90f * shape);
                s.v += speed * dt;
                const bool rising = delta > 0.0f && (in - s.v) > 1e-3f;
                const bool falling = delta < 0.0f && (in - s.v) < -1e-3f;
                const bool ended = delta < 0.0f && ! falling;
                if (ended) s.eoc = (int) (0.001 * sampleRate);
                if (delta > 0.0f && ! rising) s.gate = false;
                if (ended && cycle) s.gate = true;
                if (delta == 0.0f) { s.gate = cycle; }
                if (! rising && ! falling) s.v = in;
                out (s.oOut)[i] = s.v * 0.2f;
                out (s.oRising)[i] = rising ? 1.0f : 0.0f;
                out (s.oFalling)[i] = falling ? 1.0f : 0.0f;
                out (s.oEoc)[i] = s.eoc > 0 ? 1.0f : 0.0f;
                if (s.eoc > 0) --s.eoc;
                val[c] = s.v * 0.2f;
            }
            const float bal = p (pBal);
            float a = val[0], b = val[1];
            if (bal < 0.5f) b *= 2.0f * bal; else if (bal > 0.5f) a *= 2.0f * (1.0f - bal);
            out (oCmp)[i] = b > a ? 1.0f : 0.0f;
            out (oMin)[i] = std::min (a, b);
            out (oMax)[i] = std::max (a, b);
        }
    }
private:
    static constexpr float M_E_F = 2.7182818f;
    struct Ch { int pRise, pFall, pShape, pRange, pCyc, pTrig, iIn, iTrig, iCyc, iRise, iExp, iFall, oRising, oFalling, oEoc, oOut;
                float v = 0.0f; bool gate = false, falling = false; int eoc = 0; EdgeDetector trig; };
    Ch ch[2];
    int pBal, oCmp, oMin, oMax;
};

/** Zweimal A x B + C. Offene Eingaenge: B = 5 V, C = 10 V, die Regler wirken dann als Spannungsquellen. */
class AbcMult : public VcvPanel
{
public:
    AbcMult() : VcvPanel ("x_abc", 240, "A x B + C", "nach Befaco")
    {
        for (int c = 0; c < 2; ++c)
        {
            const juce::String n (c + 1);
            const float y = 90.0f + 320.0f * (float) c;
            pB[c] = k (("b_level" + n).toRawUTF8(), ("B Level " + n).toRawUTF8(), 0.5f, 70, y + 40, 62, "B");
            pC[c] = k (("c_level" + n).toRawUTF8(), ("C Level " + n).toRawUTF8(), 0.5f, 170, y + 40, 62, "C");
            iA[c] = ji (("a" + n).toRawUTF8(), ("A " + n).toRawUTF8(), 50, y + 150, "A", -32);
            iB[c] = ji (("b" + n).toRawUTF8(), ("B " + n).toRawUTF8(), 120, y + 150, "B", -32);
            iC[c] = ji (("c" + n).toRawUTF8(), ("C " + n).toRawUTF8(), 190, y + 150, "C", -32);
            oO[c] = jo (("out" + n).toRawUTF8(), ("Out " + n).toRawUTF8(), 120, y + 235, "OUT", -32);
        }
    }
    void process (int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            float sum = 0.0f;
            for (int c = 0; c < 2; ++c)
            {
                const float b = (p (pB[c]) - 0.5f) * 2.0f, g = (p (pC[c]) - 0.5f) * 2.0f;
                const float gb = 2.0f * b * std::abs (b), gc = g * std::abs (g);
                sum += sig (iA[c], i) * sig (iB[c], i, 1.0f) * gb + sig (iC[c], i, 2.0f) * gc;
                out (oO[c])[i] = clampv (sum, -2.0f, 2.0f);
                if (c == 0 && isConnected (oO[0])) sum = 0.0f;          // Stecker in Ausgang 1 trennt die Summe
            }
        }
    }
private:
    int pB[2], pC[2], iA[2], iB[2], iC[2], oO[2];
};

class BefMix : public VcvPanel
{
public:
    BefMix() : VcvPanel ("x_bmixer", 160, "MIXER", "nach Befaco")
    {
        for (int c = 0; c < 4; ++c)
        {
            const juce::String n (c + 1);
            pL[c] = k (("level" + n).toRawUTF8(), ("Level " + n).toRawUTF8(), 0.7f, 80, 110.0f + 90.0f * (float) c, 56, n.toRawUTF8());
            iIn[c] = ji (("in" + n).toRawUTF8(), ("In " + n).toRawUTF8(), c % 2 == 0 ? 50.0f : 110.0f, 490.0f + 70.0f * (float) (c / 2), n.toRawUTF8(), -30);
        }
        oA = jo ("out", "Out", 50, 690, "OUT", -32); oB = jo ("inv", "Inverted Out", 110, 690, "INV", -32);
    }
    void process (int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            float s = 0.0f;
            for (int c = 0; c < 4; ++c) s += sig (iIn[c], i) * p (pL[c]);
            s = clampv (s, -2.4f, 2.4f);
            out (oA)[i] = s;
            out (oB)[i] = -s;
        }
    }
private:
    int pL[4], iIn[4], oA, oB;
};

class BefSlew : public VcvPanel
{
public:
    BefSlew() : VcvPanel ("x_bslew", 180, "SLEW LIMITER", "nach Befaco")
    {
        pShape = k ("shape", "Shape", 0.0f, 90, 130, 66, "LIN  EXP");
        pRise = k ("rise", "Rise", 0.3f, 90, 250, 80, "RISE");
        pFall = k ("fall", "Fall", 0.3f, 90, 370, 80, "FALL");
        iRise = ji ("rise_cv", "Rise CV", 55, 500, "RISE", -32); iFall = ji ("fall_cv", "Fall CV", 125, 500, "FALL", -32);
        iIn = ji ("in", "In", 90, 590, "IN", -32);
        oOut = jo ("out", "Out", 90, 690, "OUT", -32);
    }
    void prepare (double s) override { sampleRate = s; reset(); }
    void reset() override { v = 0.0f; }
    void process (int n) override
    {
        const float dt = 1.0f / (float) sampleRate, shape = p (pShape);
        for (int i = 0; i < n; ++i)
        {
            const float in = sig (iIn, i) * 5.0f, delta = in - v;
            const float cv = clampv ((delta > 0.0f ? p (pRise) * 10.0f + sig (iRise, i) * 5.0f : p (pFall) * 10.0f + sig (iFall, i) * 5.0f), 0.0f, 10.0f) * 0.1f;
            const float slew = 10000.0f * std::pow (0.1f / 10000.0f, cv);
            const float sgn = delta > 0.0f ? 1.0f : (delta < 0.0f ? -1.0f : 0.0f);
            v += slew * (sgn + (delta * 0.1f - sgn) * shape) * dt;
            if ((delta > 0.0f && v > in) || (delta < 0.0f && v < in)) v = in;
            out (oOut)[i] = v * 0.2f;
        }
    }
private:
    int pShape, pRise, pFall, iRise, iFall, iIn, oOut;
    float v = 0.0f;
};

class BefAtte : public VcvPanel
{
public:
    BefAtte() : VcvPanel ("x_atten2", 160, "ATTENUVERT", "nach Befaco")
    {
        for (int c = 0; c < 2; ++c)
        {
            const juce::String n (c + 1);
            const float y = 80.0f + 330.0f * (float) c;
            pA[c] = k (("atten" + n).toRawUTF8(), ("Attenuverter " + n).toRawUTF8(), 1.0f, 80, y + 50, 66, "ATTEN");
            pO[c] = k (("offset" + n).toRawUTF8(), ("Offset " + n).toRawUTF8(), 0.5f, 80, y + 150, 66, "OFFSET");
            iIn[c] = ji (("in" + n).toRawUTF8(), ("In " + n).toRawUTF8(), 48, y + 250, "IN", -30);
            oO[c] = jo (("out" + n).toRawUTF8(), ("Out " + n).toRawUTF8(), 112, y + 250, "OUT", -30);
        }
    }
    void process (int n) override
    {
        for (int c = 0; c < 2; ++c)
        {
            const float att = (p (pA[c]) - 0.5f) * 2.0f, off = (p (pO[c]) - 0.5f) * 4.0f;
            for (int i = 0; i < n; ++i) out (oO[c])[i] = clampv (sig (iIn[c], i) * att + off, -2.0f, 2.0f);
        }
    }
private:
    int pA[2], pO[2], iIn[2], oO[2];
};
} // namespace

void registerDeviceVcvOpen (std::vector<ModuleType>& list)
{
    using more::addType;
    addType<Plate> (list, "x_plate", "Plate Reverb (Valley)", "VCV Open");
    addType<EvenVco> (list, "x_evenvco", "Even VCO (Befaco)", "VCV Open");
    addType<Rampage> (list, "x_rampage", "Rampage (Befaco)", "VCV Open");
    addType<AbcMult> (list, "x_abc", "A x B + C (Befaco)", "VCV Open");
    addType<BefMix> (list, "x_bmixer", "Mixer (Befaco)", "VCV Open");
    addType<BefSlew> (list, "x_bslew", "Slew Limiter (Befaco)", "VCV Open");
    addType<BefAtte> (list, "x_atten2", "Dual Attenuverter (Befaco)", "VCV Open");
}
} // namespace mod
