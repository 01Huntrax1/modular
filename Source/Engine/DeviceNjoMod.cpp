/*
    Modulationsquellen nach dem Synthesizer Njohrr (GPL-3): LFO, Huellkurve, Step-Sequencer
    und Arpeggiator als Eurorack-Module. Das Verhalten folgt dem Original, der Code ist neu
    in C++ geschrieben. CV-Signale liegen bei -1..1 bzw. 0..1, Gates bei 0/1.
*/
#include "DeviceMore.h"
#include "MidiUtil.h"

#include <algorithm>
#include <atomic>

namespace mod
{
namespace
{
using namespace more;
using juce::String;
using juce::StringArray;

const StringArray kDivNames { "8/1", "4/1", "2/1", "1/1", "1/2.", "1/2", "1/2T", "1/4.", "1/4", "1/4T", "1/8.", "1/8", "1/8T", "1/16.", "1/16", "1/16T", "1/32", "1/32T" };
const float kDivBeats[18] = { 32.0f, 16.0f, 8.0f, 4.0f, 3.0f, 2.0f, 4.0f / 3.0f, 1.5f, 1.0f, 2.0f / 3.0f, 0.75f, 0.5f, 1.0f / 3.0f, 0.375f, 0.25f, 1.0f / 6.0f, 0.125f, 1.0f / 12.0f };

constexpr uint32_t kAmber = 0xffffc98a, kAccent = 0xffff8a1e;

struct Edge
{
    bool high = false;
    bool rising (float v) { const bool h = v > 0.5f; const bool r = h && ! high; high = h; return r; }
};

/** Panel mit den drei Bausteinen, die alle Modulationsmodule brauchen. */
struct ModPanel : public Panel
{
    ModPanel (const char* id, int hp, const char* title) : Panel (id, (float) hp * 30.0f, 760.0f, 3)
    {
        face (0xff262b33, 0xff13151b, true);
        text ((float) hp * 15.0f, 22, title, 8);
    }
    void prepare (double s) override { Module::prepare (s); reset(); }

    /** Regler mit echter Einheit; mid = Wert in der Reglermitte (0 = linear). */
    int kn (const char* id, const char* name, float lo, float hi, float def, const char* unit, float mid, float x, float y, const char* label,
            float d = 42.0f, float step = 0.0f)
    {
        const int i = addParam (ParamInfo::knob (id, name, lo, hi, def, unit, mid, step));
        a.knob (id, X (x), X (y), D (d), kBlk, kWht);
        text (x, y + d * 0.5f + 14.0f, label, 4);
        return i;
    }
    /** Wahlfeld "< NAME >". */
    int stp (const char* id, const char* name, const StringArray& items, int def, float x, float y, float w, const char* label)
    {
        const int i = addParam (ParamInfo::choice (id, name, items, def));
        a.add (Abs::K::Param, id, X (x - w * 0.5f) / 2, X (y - 13) / 2, X (w) / 2, X (26) / 2, 12, kAmber);
        if (label != nullptr) text (x, y - 20, label, 4);
        return i;
    }
    double bpm() const { return ctx != nullptr && ctx->bpm > 1.0 ? ctx->bpm : 120.0; }
    bool playing() const { return ctx != nullptr && ctx->hostPlaying; }
    /** Position in Notenwerten der Teilung div am Sample i (nur bei laufendem Host). */
    double songPos (int div, int i, double mult = 1.0) const
    {
        return (ctx->ppq + (double) i * bpm() / (60.0 * sampleRate)) * mult / (double) kDivBeats[div];
    }
    double syncHz (int div) const { return bpm() / 60.0 / (double) kDivBeats[div]; }
};

// ================================================================ LFO
class NjoLfo : public ModPanel
{
public:
    NjoLfo() : ModPanel ("x_nj_lfo", 11, "NJ LFO")
    {
        pWave = stp ("wave", "Wave", { "Sine", "Triangle", "Square", "S&H", "Ramp Up", "Ramp Down" }, 0, 87, 70, 140, "WAVE");
        pMode = stp ("mode", "Mode", { "Free", "Trig", "Env" }, 0, 243, 70, 140, "MODE");
        pSync = stp ("sync", "Sync", { "Free", "Sync" }, 0, 87, 128, 140, "SYNC");
        pDiv = stp ("div", "Division", kDivNames, 8, 243, 128, 140, "DIVISION");
        pPol = stp ("pol", "Polarity", { "Unipolar", "Bipolar" }, 1, 87, 186, 140, "POLARITY");
        pKey = stp ("key", "Key Follow", { "Key Off", "Key On" }, 0, 243, 186, 140, "KEY FOLLOW");
        pRate = kn ("rate", "Rate", 0.01f, 50.0f, 1.0f, "Hz", 2.0f, 165, 262, "RATE", 66);
        pDepth = kn ("depth", "Depth", 0.0f, 1.0f, 1.0f, "", 0.0f, 57, 262, "DEPTH");
        pOct = kn ("keyoct", "Key Octave", -8.0f, 4.0f, -6.0f, "oct", 0.0f, 273, 262, "KEY OCT", 42, 1.0f);
        pPhase = kn ("phase", "Phase", 0.0f, 1.0f, 0.0f, "", 0.0f, 57, 352, "PHASE");
        pSkew = kn ("skew", "Skew", -1.0f, 1.0f, 0.0f, "", 0.0f, 165, 352, "SKEW");
        pSteps = kn ("steps", "Steps", 0.0f, 32.0f, 0.0f, "", 0.0f, 273, 352, "STEPS", 42, 1.0f);
        pDelay = kn ("delay", "Delay", 0.0f, 5000.0f, 0.0f, "ms", 500.0f, 57, 442, "DELAY");
        pRise = kn ("rise", "Rise", 0.0f, 5000.0f, 0.0f, "ms", 500.0f, 165, 442, "RISE");
        pSmooth = kn ("smooth", "Smooth", 0.0f, 1.0f, 0.0f, "", 0.0f, 273, 442, "SMOOTH");
        pJit = kn ("jitter", "Jitter", 0.0f, 1.0f, 0.0f, "", 0.0f, 57, 532, "JITTER");
        led (165, 532, 14, kAccent, "@hi", 1);
        iCv = ji ("ratecv", "Rate CV (1 V/Oct)", 57, 652, "RATE CV", -28);
        iReset = ji ("reset", "Reset / Gate", 165, 652, "GATE", -28);
        iVoct = ji ("voct", "V/Oct", 273, 652, "V/OCT", -28);
        oOut = jo ("out", "Out", 57, 718, "OUT", -28);
        oInv = jo ("inv", "Inverted", 165, 718, "INV", -28);
        oSync = jo ("eoc", "Cycle Trigger", 273, 718, "CYCLE", -28);
    }
    void reset() override { ph = 0.0; age = 0.0; lag = 0.0f; sh = noise.next(); jit = noise.next(); gate = {}; trigLeft = 0; }
    int panelState (const String& key) const override { return key == "@hi" ? lit.load() : -1; }

    void process (int n) override
    {
        const int wave = sel (pWave), mode = sel (pMode), sync = sel (pSync), div = sel (pDiv);
        const bool uni = sel (pPol) == 0, keyed = sel (pKey) == 1;
        const float dt = 1.0f / (float) sampleRate;
        const float depth = p (pDepth), skew = p (pSkew), smooth = p (pSmooth), start = p (pPhase), jitter = p (pJit);
        const int steps = (int) std::lround (p (pSteps));
        const float delay = p (pDelay) * 0.001f, rise = p (pRise) * 0.001f;
        const float skewExp = std::exp2 (skew * 2.0f);
        const float lagK = smooth <= 0.001f ? 1.0f : 1.0f - std::exp (-dt / (0.0002f + smooth * 0.25f));
        const bool follow = sync == 1 && mode == 0 && ! keyed && playing() && ! isConnected (iReset);

        for (int i = 0; i < n; ++i)
        {
            if (gate.rising (sig (iReset, i))) { ph = 0.0; age = 0.0; sh = noise.next(); }
            double hz = sync == 1 ? syncHz (div) : (double) p (pRate);
            if (keyed) hz = 261.6256 * std::exp2 ((double) (sig (iVoct, i) + std::round (p (pOct))));
            if (isConnected (iCv)) hz *= std::exp2 ((double) juce::jlimit (-8.0f, 8.0f, sig (iCv, i)));
            hz = juce::jlimit (0.001, sampleRate * 0.45, hz * (1.0 + jitter * 0.5 * jit));

            double next = ph + hz * dt;
            if (follow)
            {
                const double pos = songPos (div, i);
                next = pos - std::floor (pos);
                if (next + 0.5 < ph) next += 1.0;
            }
            if (next >= 1.0)
            {
                if (mode == 2) next = 1.0;
                else
                {
                    next -= std::floor (next);
                    sh = noise.next(); jit = noise.next();
                    trigLeft = (int) (0.002 * sampleRate);
                }
            }
            ph = next;
            age += dt;

            float x = (float) ph;
            if (mode != 2) { x += start; if (x >= 1.0f) x -= 1.0f; }
            if (std::abs (skew) > 0.001f) x = std::pow (juce::jlimit (0.0f, 1.0f, x), skewExp);

            float v;
            switch (wave)
            {
                case 0:  v = std::sin (kTwoPi * x); break;
                case 1:  v = 4.0f * std::abs (x - 0.5f) - 1.0f; break;
                case 2:  v = x < 0.5f ? 1.0f : -1.0f; break;
                case 3:  v = sh; break;
                case 4:  v = 2.0f * x - 1.0f; break;
                default: v = 1.0f - 2.0f * x; break;
            }
            if (steps >= 2)
                v = juce::jlimit (0.0f, (float) steps - 1.0f, std::floor ((v * 0.5f + 0.5f) * (float) steps - 0.0001f)) / (float) (steps - 1) * 2.0f - 1.0f;

            float fade = 1.0f;
            if (age < delay) fade = 0.0f;
            else if (rise > 0.0001f) fade = juce::jlimit (0.0f, 1.0f, (float) (age - delay) / rise);

            lag += ((uni ? v * 0.5f + 0.5f : v) * depth * fade - lag) * lagK;
            out (oOut)[i] = lag;
            out (oInv)[i] = uni ? depth * fade - lag : -lag;
            out (oSync)[i] = trigLeft > 0 ? 1.0f : 0.0f;
            if (trigLeft > 0) --trigLeft;
        }
        lit.store (lag > (uni ? 0.5f * depth : 0.0f) ? 1 : 0);
    }

private:
    int pWave, pMode, pSync, pDiv, pPol, pKey, pRate, pDepth, pOct, pPhase, pSkew, pSteps, pDelay, pRise, pSmooth, pJit;
    int iCv, iReset, iVoct, oOut, oInv, oSync;
    double ph = 0.0, age = 0.0;
    float lag = 0.0f, sh = 0.0f, jit = 0.0f;
    int trigLeft = 0;
    Edge gate;
    Noise noise;
    std::atomic<int> lit { 0 };
};

// ================================================================ Huellkurve
/** Rest eines Abfalls (1 -> 0) beim Fortschritt q; c = 0 etwa exponentiell, -1 fast linear, +1 sehr knackig. */
float envFall (float q, float c)
{
    const float k = 5.0f + 6.0f * c;
    if (q >= 1.0f) return 0.0f;
    if (std::abs (k) < 0.01f) return 1.0f - q;
    return (std::exp (-k * q) - std::exp (-k)) / (1.0f - std::exp (-k));
}

class NjoEnv : public ModPanel
{
public:
    NjoEnv() : ModPanel ("x_nj_env", 11, "NJ ENVELOPE")
    {
        pLoop = stp ("loop", "Loop", { "Once", "Loop" }, 0, 87, 70, 140, "LOOP");
        pPol = stp ("pol", "Polarity", { "Unipolar", "Bipolar" }, 0, 243, 70, 140, "POLARITY");
        pA = kn ("attack", "Attack", 0.0f, 5000.0f, 10.0f, "ms", 300.0f, 57, 152, "ATTACK", 56);
        pD = kn ("decay", "Decay", 1.0f, 5000.0f, 300.0f, "ms", 400.0f, 165, 152, "DECAY", 56);
        pS = kn ("sustain", "Sustain", 0.0f, 1.0f, 0.5f, "", 0.0f, 273, 152, "SUSTAIN", 56);
        pR = kn ("release", "Release", 1.0f, 5000.0f, 300.0f, "ms", 400.0f, 57, 252, "RELEASE", 56);
        pDelay = kn ("delay", "Delay", 0.0f, 5000.0f, 0.0f, "ms", 400.0f, 165, 252, "DELAY");
        pHold = kn ("hold", "Hold", 0.0f, 5000.0f, 0.0f, "ms", 400.0f, 273, 252, "HOLD");
        pAC = kn ("acurve", "Attack Curve", -1.0f, 1.0f, 0.0f, "", 0.0f, 57, 352, "A CURVE");
        pDC = kn ("dcurve", "Decay Curve", -1.0f, 1.0f, 0.0f, "", 0.0f, 165, 352, "D CURVE");
        pRC = kn ("rcurve", "Release Curve", -1.0f, 1.0f, 0.0f, "", 0.0f, 273, 352, "R CURVE");
        pLevel = kn ("level", "Level", 0.0f, 1.0f, 1.0f, "", 0.0f, 57, 442, "LEVEL");
        pVel = kn ("velamt", "Velocity Amount", 0.0f, 1.0f, 0.0f, "", 0.0f, 165, 442, "VELOCITY");
        pKey = kn ("keytime", "Key Time Scaling", -1.0f, 1.0f, 0.0f, "", 0.0f, 273, 442, "KEY TIME");
        pMan = btn ("trigbtn", "Manual Gate", 165, 542, 30, kWht);
        text (165, 574, "MANUAL", 4);
        led (273, 542, 14, kAccent, "@on", 1);
        iGate = ji ("gate", "Gate", 57, 652, "GATE", -28);
        iRetrig = ji ("retrig", "Retrigger", 134, 652, "RETRIG", -28);
        iVelo = ji ("velo", "Velocity", 211, 652, "VELO", -28);
        iVoct = ji ("voct", "V/Oct", 288, 652, "V/OCT", -28);
        oOut = jo ("out", "Envelope", 57, 718, "ENV", -28);
        oInv = jo ("inv", "Inverted", 165, 718, "INV", -28);
        oEnd = jo ("end", "End Trigger", 273, 718, "END", -28);
    }
    void reset() override { stage = Idle; level = from = q = 0.0f; t = 0.0f; gate = retrig = {}; trigLeft = 0; velo = 1.0f; }
    int panelState (const String& key) const override { return key == "@on" ? lit.load() : -1; }

    void process (int n) override
    {
        const float dt = 1.0f / (float) sampleRate;
        const bool loop = sel (pLoop) == 1, bip = sel (pPol) == 1, manual = on (pMan);
        const float a = p (pA) * 0.001f, d = p (pD) * 0.001f, s = p (pS), r = p (pR) * 0.001f;
        const float delay = p (pDelay) * 0.001f, hold = p (pHold) * 0.001f;
        const float ac = p (pAC), dc = p (pDC), rc = p (pRC), velAmt = p (pVel), keyAmt = p (pKey);
        const float aShape = std::pow (4.0f, -ac);

        for (int i = 0; i < n; ++i)
        {
            const bool g = manual || sig (iGate, i) > 0.5f;
            const bool start = gate.rising (g ? 1.0f : 0.0f);
            const bool again = retrig.rising (sig (iRetrig, i));
            const float ts = keyAmt == 0.0f ? 1.0f : std::exp2 (-keyAmt * sig (iVoct, i));
            if (start || again || (loop && stage == Idle && g))
            {
                velo = juce::jlimit (0.0f, 1.0f, sig (iVelo, i, 1.0f));
                const float peakNow = p (pLevel) * (1.0f - velAmt + velAmt * velo);
                float x = peakNow > 0.0001f ? juce::jlimit (0.0f, 1.0f, level / peakNow) : 1.0f;
                if (ac != 0.0f) x = std::pow (x, std::pow (4.0f, ac));
                q = x;            // vom aktuellen Pegel aus weiter, ohne Knacks
                t = 0.0f;
                stage = Delay;
            }
            const float peak = p (pLevel) * (1.0f - velAmt + velAmt * velo);
            if (! g && ! loop && stage != Idle && stage != Release) { stage = Release; from = level; q = 0.0f; }
            if (! g && loop && stage == Sustain) { stage = Release; from = level; q = 0.0f; }

            switch (stage)
            {
                case Idle: level = 0.0f; break;
                case Delay:
                    if (t < delay * ts) { t += dt; break; }
                    stage = Attack;
                    [[fallthrough]];
                case Attack:
                    q += dt / std::max (a * ts, 0.000001f);
                    if (q >= 1.0f) { level = peak; stage = Hold; t = 0.0f; }
                    else level = peak * (ac != 0.0f ? std::pow (q, aShape) : q);
                    break;
                case Hold:
                    level = peak;
                    if (t < hold * ts) t += dt;
                    else { stage = Decay; from = level; q = 0.0f; }
                    break;
                case Decay:
                    q += dt / std::max (d * ts, 0.000001f);
                    level = s * peak + (from - s * peak) * envFall (q, dc);
                    if (q >= 1.0f)
                    {
                        if (loop) { stage = Release; from = level; q = 0.0f; }
                        else stage = Sustain;
                    }
                    break;
                case Sustain: level = s * peak; break;
                case Release:
                    q += dt / std::max (r * ts, 0.000001f);
                    level = from * envFall (q, rc);
                    if (q >= 1.0f) { stage = Idle; level = 0.0f; trigLeft = (int) (0.002 * sampleRate); }
                    break;
            }
            const float v = bip ? level * 2.0f - 1.0f : level;
            out (oOut)[i] = v;
            out (oInv)[i] = bip ? -v : 1.0f - level;
            out (oEnd)[i] = trigLeft > 0 ? 1.0f : 0.0f;
            if (trigLeft > 0) --trigLeft;
        }
        lit.store (level > 0.05f ? 1 : 0);
    }

private:
    enum Stage { Idle, Delay, Attack, Hold, Decay, Sustain, Release };
    int pLoop, pPol, pA, pD, pS, pR, pDelay, pHold, pAC, pDC, pRC, pLevel, pVel, pKey, pMan;
    int iGate, iRetrig, iVelo, iVoct, oOut, oInv, oEnd;
    Stage stage = Idle;
    float level = 0.0f, from = 0.0f, q = 0.0f, t = 0.0f, velo = 1.0f;
    int trigLeft = 0;
    Edge gate, retrig;
    std::atomic<int> lit { 0 };
};

// ================================================================ 16-Schritt-Sequencer
float stepShape (int sh, float ph)
{
    switch (sh)
    {
        case 1:  return 1.0f - ph;
        case 2:  return ph;
        case 3:  return 1.0f - std::abs (2.0f * ph - 1.0f);
        case 4:  return std::sin (kPi * ph);
        case 5:  return ph < 0.5f ? 1.0f : 0.0f;
        case 6:  return ph < 0.25f ? 1.0f : 0.0f;
        case 7:  return std::exp (-4.0f * ph);
        default: return 1.0f;
    }
}

class NjoSeq : public ModPanel
{
public:
    NjoSeq() : ModPanel ("x_nj_seq", 24, "NJ STEP SEQUENCER")
    {
        static const float defs[16] = { 0.5f, 1.0f, 0.25f, 0.75f, 0.0f, 0.6f, 0.3f, 0.9f, 0.5f, 1.0f, 0.25f, 0.75f, 0.0f, 0.6f, 0.3f, 0.9f };
        static const char* const ids[16] = { "s1", "s2", "s3", "s4", "s5", "s6", "s7", "s8", "s9", "s10", "s11", "s12", "s13", "s14", "s15", "s16" };
        static const char* const sh[16] = { "h1", "h2", "h3", "h4", "h5", "h6", "h7", "h8", "h9", "h10", "h11", "h12", "h13", "h14", "h15", "h16" };
        const StringArray shapes { "Flat", "Ramp Down", "Ramp Up", "Triangle", "Half Sine", "Gate 50", "Gate 25", "Decay" };
        for (int s = 0; s < 16; ++s)
        {
            const float x = 45.0f + 42.0f * (float) s;
            led (x, 55, 10, kAccent, "@step", s);
            pStep[s] = fader (ids[s], ("Step " + String (s + 1)).toRawUTF8(), defs[s], x, 80, 330, kSil);
            pShape[s] = rot (sh[s], ("Shape " + String (s + 1)).toRawUTF8(), shapes, 0, x, 372, 28, kBlk);
            text (x, 402, String (s + 1).toRawUTF8(), 4);
        }
        text (360, 420, "SHAPE: FLAT - DOWN - UP - TRI - SINE - GATE 50 - GATE 25 - DECAY", 4);
        pSync = stp ("sync", "Sync", { "Free", "Sync", "Song Pos" }, 1, 120, 458, 150, "SYNC");
        pDiv = stp ("div", "Division", kDivNames, 14, 290, 458, 150, "DIVISION");
        pDir = stp ("dir", "Direction", { "Forward", "Backward", "Ping-Pong", "Random" }, 0, 460, 458, 150, "DIRECTION");
        pPol = stp ("pol", "Polarity", { "Unipolar", "Bipolar" }, 0, 630, 458, 150, "POLARITY");
        pHold = stp ("hold", "Hold (shapes off)", { "Shapes On", "Hold" }, 0, 120, 510, 150, nullptr);
        pRate = kn ("rate", "Rate", 0.05f, 50.0f, 6.0f, "Hz", 5.0f, 75, 576, "RATE");
        pLen = kn ("length", "Length", 1.0f, 16.0f, 16.0f, "", 0.0f, 165, 576, "LENGTH", 42, 1.0f);
        pLoop = kn ("loopstart", "Loop Start", 1.0f, 16.0f, 1.0f, "", 0.0f, 255, 576, "LOOP", 42, 1.0f);
        pTime = kn ("time", "Time Multiplier", 1.0f, 4.0f, 1.0f, "x", 0.0f, 345, 576, "TIME x", 42, 1.0f);
        pGlide = kn ("glide", "Glide", 0.0f, 1.0f, 0.0f, "", 0.0f, 435, 576, "GLIDE");
        pGate = kn ("gatelen", "Gate Length", 0.05f, 1.0f, 0.5f, "", 0.0f, 525, 576, "GATE");
        pRange = kn ("range", "Pitch Range", 0.0f, 4.0f, 1.0f, "oct", 0.0f, 615, 576, "RANGE");
        iClock = ji ("clock", "Clock", 75, 718, "CLOCK", -28);
        iReset = ji ("reset", "Reset", 150, 718, "RESET", -28);
        iRun = ji ("run", "Run Gate", 225, 718, "RUN", -28);
        oCv = jo ("cv", "CV", 390, 718, "CV", -28);
        oPitch = jo ("pitch", "Pitch (quantised)", 465, 718, "V/OCT", -28);
        oGate = jo ("gate", "Gate", 540, 718, "GATE", -28);
        oTrig = jo ("trig", "Step Trigger", 615, 718, "TRIG", -28);
        oEnd = jo ("end", "Cycle Trigger", 675, 718, "CYCLE", -28);
    }
    void reset() override { restart(); clock = rst = {}; value = 0.0f; since = 0; period = 0; }
    int panelState (const String& key) const override { return key == "@step" ? shown.load() : -1; }

    void process (int n) override
    {
        const float sr = (float) sampleRate;
        const int sync = sel (pSync), div = sel (pDiv), dir = sel (pDir);
        const bool bip = sel (pPol) == 1, hold = sel (pHold) == 1, ext = isConnected (iClock);
        const int len = juce::jlimit (1, 16, (int) std::lround (p (pLen)));
        const int loop = juce::jlimit (0, len - 1, (int) std::lround (p (pLoop)) - 1);
        const double mult = std::round (p (pTime));
        const double hz = std::max (0.01, (sync == 0 ? (double) p (pRate) : syncHz (div)) * mult);
        const float glide = p (pGlide), gateLen = p (pGate), range = p (pRange);
        const bool song = ! ext && sync > 0 && playing() && (sync == 2 || ! isConnected (iRun));

        for (int i = 0; i < n; ++i)
        {
            const bool run = sig (iRun, i, 1.0f) > 0.5f;
            if (rst.rising (sig (iReset, i))) restart();
            bool stepped = false;
            if (ext)
            {
                ++since;
                if (clock.rising (sig (iClock, i)) && run)
                {
                    period = fresh ? 0 : since;
                    since = 0;
                    advance (len, loop, dir);
                    stepped = true;
                }
                ph = period > 0 ? std::min (0.999f, (float) since / (float) period) : 0.0f;
            }
            else if (song)   // Position folgt dem Song: Schritt ist an die Zaehlzeit gebunden
            {
                const double pos = songPos (div, i, mult);
                const long long at = (long long) std::floor (pos);
                ph = (float) (pos - (double) at);
                if (at != songStep || fresh)
                {
                    songStep = at;
                    const int region = len - loop;
                    const int k = (int) (((at % region) + region) % region);
                    const int cycle = std::max (2 * region - 2, 1);
                    const int c = (int) (((at % cycle) + cycle) % cycle);
                    if (dir == 1)      idx = len - 1 - k;
                    else if (dir == 2) idx = loop + (c < region ? c : cycle - c);
                    else if (dir == 3) idx = loop + std::min (region - 1, (int) (std::abs (noise.next()) * (float) region));
                    else               idx = at >= 0 && at < len ? (int) at : loop + (int) ((((at - loop) % region) + region) % region);
                    fresh = false;
                    stepped = true;
                }
            }
            else if (run)
            {
                if (fresh) { advance (len, loop, dir); ph = 0.0f; stepped = true; }
                else
                {
                    ph += (float) (hz / sr);
                    if (ph >= 1.0f) { ph -= std::floor (ph); advance (len, loop, dir); stepped = true; }
                }
            }
            if (idx >= len) idx = len - 1;

            const float lvl = p (pStep[idx]);
            const int shape = hold ? 0 : sel (pShape[idx]);
            const float shp = stepShape (shape, ph);
            const float target = bip ? (lvl * 2.0f - 1.0f) * shp : lvl * shp;
            const float k = glide < 0.002f ? 1.0f : 1.0f - std::exp (-1.0f / (sr * std::max (glide * 0.6f / (float) hz, 0.00005f)));
            value += (target - value) * k;

            if (stepped) { trigLeft = (int) (0.002f * sr); if (idx == (dir == 1 ? len - 1 : loop)) endLeft = trigLeft; }
            const bool gateOn = run && ! fresh && (ext && period == 0 ? sig (iClock, i) > 0.5f : ph < gateLen);
            out (oCv)[i] = value;
            out (oPitch)[i] = std::round (p (pStep[idx]) * range * 12.0f) / 12.0f;
            out (oGate)[i] = gateOn ? 1.0f : 0.0f;
            out (oTrig)[i] = trigLeft > 0 ? 1.0f : 0.0f;
            out (oEnd)[i] = endLeft > 0 ? 1.0f : 0.0f;
            if (trigLeft > 0) --trigLeft;
            if (endLeft > 0) --endLeft;
        }
        shown.store (fresh ? -1 : idx);
    }

private:
    void restart() { fresh = true; idx = 0; ph = 0.0f; step = 1; songStep = 0; trigLeft = endLeft = 0; }
    void advance (int len, int loop, int dir)
    {
        if (fresh)
        {
            fresh = false;
            idx = dir == 1 ? len - 1 : 0;
            return;
        }
        switch (dir)
        {
            case 1:  idx = idx - 1 < loop ? len - 1 : idx - 1; break;
            case 2:
                if (idx + step >= len || idx + step < loop) step = -step;
                idx = juce::jlimit (loop, len - 1, idx + step);
                break;
            case 3:  idx = loop + std::min (len - loop - 1, (int) (std::abs (noise.next()) * (float) (len - loop))); break;
            default: idx = idx + 1 >= len ? loop : idx + 1; break;
        }
    }

    int pStep[16], pShape[16], pSync, pDiv, pDir, pPol, pHold, pRate, pLen, pLoop, pTime, pGlide, pGate, pRange;
    int iClock, iReset, iRun, oCv, oPitch, oGate, oTrig, oEnd;
    int idx = 0, step = 1, trigLeft = 0, endLeft = 0, since = 0, period = 0;
    long long songStep = 0;
    float ph = 0.0f, value = 0.0f;
    bool fresh = true;
    Edge clock, rst;
    Noise noise;
    std::atomic<int> shown { -1 };
};

// ================================================================ Arpeggiator
class NjoArp : public ModPanel
{
public:
    NjoArp() : ModPanel ("x_nj_arp", 11, "NJ ARPEGGIATOR")
    {
        pOn = stp ("on", "Arp On", { "Off", "On" }, 1, 87, 70, 140, "ARP");
        pLatch = stp ("latch", "Latch", { "Off", "On" }, 0, 243, 70, 140, "LATCH");
        pMode = stp ("mode", "Mode", { "Up", "Down", "Up / Down", "Random", "As Played" }, 0, 87, 128, 140, "MODE");
        pDiv = stp ("div", "Division", kDivNames, 11, 243, 128, 140, "DIVISION");
        pSync = stp ("sync", "Sync", { "Free", "Sync" }, 1, 165, 186, 140, "SYNC");
        pRate = kn ("rate", "Rate", 0.25f, 30.0f, 6.0f, "Hz", 5.0f, 57, 282, "RATE", 56);
        pGate = kn ("gatelen", "Gate", 0.05f, 1.0f, 0.6f, "", 0.0f, 165, 282, "GATE", 56);
        pOct = kn ("octaves", "Octaves", 1.0f, 4.0f, 1.0f, "", 0.0f, 273, 282, "OCTAVES", 56, 1.0f);
        pTrans = kn ("transpose", "Transpose", -24.0f, 24.0f, 0.0f, "st", 0.0f, 165, 392, "TRANSPOSE", 42, 1.0f);
        led (273, 392, 14, kAccent, "@on", 1);
        text (165, 478, "NOTEN: MIDI-TASTATUR ODER V/OCT + GATE", 4);
        iClock = ji ("clock", "Clock", 57, 590, "CLOCK", -28);
        iReset = ji ("reset", "Reset", 165, 590, "RESET", -28);
        iVoct = ji ("voct", "V/Oct In", 57, 652, "V/OCT", -28);
        iGate = ji ("gate", "Gate In", 165, 652, "GATE", -28);
        oVoct = jo ("pitch", "V/Oct Out", 57, 718, "V/OCT", -28);
        oGate = jo ("gateout", "Gate Out", 134, 718, "GATE", -28);
        oVel = jo ("vel", "Velocity", 211, 718, "VEL", -28);
        oClk = jo ("clockout", "Step Trigger", 288, 718, "TRIG", -28);
    }
    void reset() override
    {
        count = keys = extNote = 0; extHeld = false;
        restart(); clock = rst = extGate = {}; pitch = 0.0f; vel = 0.0f; since = period = 0;
    }
    int panelState (const String& key) const override { return key == "@on" ? lit.load() : -1; }

    void process (int n) override
    {
        std::array<MidiEv, 128> ev;
        const int numEv = collectMidi (ctx, n, ev);
        int e = 0;

        const bool active = sel (pOn) == 1, latch = sel (pLatch) == 1, ext = isConnected (iClock);
        const int mode = sel (pMode), div = sel (pDiv);
        const int octs = juce::jlimit (1, 4, (int) std::lround (p (pOct)));
        const bool sync = sel (pSync) == 1;
        const double hz = std::max (0.01, sync ? syncHz (div) : (double) p (pRate));
        const float gateLen = p (pGate);
        const int trans = (int) std::lround (p (pTrans));
        const bool song = ! ext && sync && playing();

        if (! latch && wasLatched)   // Latch aus: nur noch die gehaltenen Tasten
        {
            if (keys <= 0) count = 0;
        }
        wasLatched = latch;

        for (int i = 0; i < n; ++i)
        {
            while (e < numEv && ev[(size_t) e].pos <= i)
            {
                const auto& m = ev[(size_t) e++];
                const int type = m.status & 0xf0;
                if (type == 0x90 && m.d2 > 0)       press (m.d1, (float) m.d2 / 127.0f, latch);
                else if (type == 0x80 || type == 0x90) release (m.d1, latch);
                else if (type == 0xb0 && (m.d1 == 120 || m.d1 == 123)) { count = keys = 0; }
            }
            // Noten von den Buchsen
            const bool g = sig (iGate, i) > 0.5f;
            if (extGate.rising (g ? 1.0f : 0.0f))
            {
                extNote = juce::jlimit (0, 127, 60 + (int) std::lround (12.0f * sig (iVoct, i)));
                extHeld = true;
                press (extNote, 1.0f, latch);
            }
            else if (! g && extHeld) { extHeld = false; release (extNote, latch); }

            if (rst.rising (sig (iReset, i))) restart();
            bool fire = false;

            if (! active || count == 0)
            {
                restart();
                if (ext) { clock.rising (sig (iClock, i)); ++since; }
            }
            else if (ext)
            {
                ++since;
                if (clock.rising (sig (iClock, i))) { period = since; since = 0; fire = true; }
                ph = period > 0 ? std::min (0.999f, (float) since / (float) period) : 0.0f;
            }
            else if (song)
            {
                const double pos = songPos (div, i);
                const long long at = (long long) std::floor (pos);
                ph = (float) (pos - (double) at);
                if (at != songStep || fresh) { songStep = at; fire = true; }
            }
            else
            {
                if (fresh) { ph = 0.0f; fire = true; }
                else
                {
                    ph += (float) (hz / sampleRate);
                    if (ph >= 1.0f) { ph -= std::floor (ph); fire = true; }
                }
            }

            if (fire)
            {
                fresh = false;
                const int note = juce::jlimit (0, 127, pick (step++, mode, octs) + trans);
                pitch = (float) (note - 60) / 12.0f;
                trigLeft = (int) (0.002 * sampleRate);
                gap = gateLen >= 0.999f ? (int) (0.001 * sampleRate) : 0;   // auch bei voller Laenge neu anschlagen
            }
            bool gateOn = active && count > 0 && ! fresh && ph < gateLen;
            if (gap > 0) { --gap; gateOn = false; }

            out (oVoct)[i] = pitch;
            out (oGate)[i] = gateOn ? 1.0f : 0.0f;
            out (oVel)[i] = vel;
            out (oClk)[i] = trigLeft > 0 ? 1.0f : 0.0f;
            if (trigLeft > 0) --trigLeft;
        }
        lit.store (count > 0 && active ? 1 : 0);
    }

private:
    void restart() { fresh = true; step = 0; ph = 0.0f; songStep = 0; gap = 0; }
    void press (int note, float v, bool latch)
    {
        if (latch && keys <= 0) count = 0;
        ++keys;
        for (int i = 0; i < count; ++i)
            if (notes[(size_t) i] == note) { vels[(size_t) i] = v; return; }
        if (count < 16) { notes[(size_t) count] = note; vels[(size_t) count] = v; ++count; }
    }
    void release (int note, bool latch)
    {
        keys = std::max (keys - 1, 0);
        if (latch) return;
        for (int i = 0; i < count; ++i)
            if (notes[(size_t) i] == note)
            {
                for (int j = i; j < count - 1; ++j) { notes[(size_t) j] = notes[(size_t) j + 1]; vels[(size_t) j] = vels[(size_t) j + 1]; }
                --count;
                return;
            }
    }
    int pick (int at, int mode, int octs)
    {
        std::array<std::pair<int, float>, 16> s {};
        for (int i = 0; i < count; ++i) s[(size_t) i] = { notes[(size_t) i], vels[(size_t) i] };
        if (mode != 4) std::sort (s.begin(), s.begin() + count);
        const int total = count * octs;
        int i = at % total;
        if (mode == 1) i = total - 1 - i;
        else if (mode == 2)
        {
            const int cycle = std::max (2 * total - 2, 1);
            const int c = at % cycle;
            i = c < total ? c : cycle - c;
        }
        else if (mode == 3) i = std::min (total - 1, (int) (std::abs (noise.next()) * (float) total));
        vel = s[(size_t) (i % count)].second;
        return s[(size_t) (i % count)].first + 12 * (i / count);
    }

    int pOn, pLatch, pMode, pDiv, pSync, pRate, pGate, pOct, pTrans;
    int iClock, iReset, iVoct, iGate, oVoct, oGate, oVel, oClk;
    std::array<int, 16> notes {};
    std::array<float, 16> vels {};
    int count = 0, keys = 0, step = 0, extNote = 0, trigLeft = 0, since = 0, period = 0, gap = 0;
    long long songStep = 0;
    float ph = 0.0f, pitch = 0.0f, vel = 0.0f;
    bool fresh = true, extHeld = false, wasLatched = false;
    Edge clock, rst, extGate;
    Noise noise;
    std::atomic<int> lit { 0 };
};
} // namespace

void registerDeviceNjoMod (std::vector<ModuleType>& list)
{
    more::addType<NjoLfo> (list, "x_nj_lfo", "NJ LFO", "Njohrr Modulation");
    more::addType<NjoEnv> (list, "x_nj_env", "NJ Envelope", "Njohrr Modulation");
    more::addType<NjoSeq> (list, "x_nj_seq", "NJ Step Sequencer", "Njohrr Modulation");
    more::addType<NjoArp> (list, "x_nj_arp", "NJ Arpeggiator", "Njohrr Modulation");
}
} // namespace mod
