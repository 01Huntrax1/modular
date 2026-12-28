/* Zwei analoge Schritt-Sequencer und zwei Drum-Synthesizer als Rack-Module (eigene Naeherungen). */
#include "DeviceMore.h"
#include "ModuleFactory.h"

namespace mod
{
namespace
{
using namespace more;

/** Schrittimpulse aus internem Takt, Host-Transport oder Sync-Buchse (PPQ-Teiler). */
struct SyncClock
{
    double acc = 1.0;
    int count = 0;
    long long since = 0;
    double period = 6000.0;
    EdgeDetector ext;
    void reset() { acc = 1.0; count = 0; since = 0; ext = {}; }
    static int divisor (int sel) { return sel == 2 ? 6 : (sel == 3 ? 12 : 1); }
    /** source: 0 intern, 1 USB, 2 MIDI (beide Host), 3 Trigger */
    bool tick (int source, int divider, float pulse, double intervalHz, bool hostPlaying, double bpm, double sr)
    {
        bool fire = false;
        ++since;
        if (source == 3)
        {
            if (ext.rising (pulse) && ++count >= divisor (divider)) { count = 0; fire = true; }
        }
        else
        {
            const bool host = source != 0;
            if (! host || hostPlaying)
            {
                acc += (host ? bpm / 60.0 * 4.0 : intervalHz) / sr;
                if (acc >= 1.0) { acc -= std::floor (acc); fire = true; }
            }
        }
        if (fire) { period = (double) since; since = 0; }
        return fire;
    }
};

const juce::StringArray kSources { "Intern", "USB (Host)", "MIDI (Host)", "Trigger" };
const juce::StringArray kDividers { "1 PPS", "2 PPQ", "24 PPQ", "48 PPQ" };

// ================================================================ 3x8 Sequencer
class Seq38 : public Panel
{
public:
    Seq38() : Panel ("x_bq_seq", 734, 232, 3)
    {
        face (0xff232428, 0xff15161a, true);
        push_ (pRun, "run", "Start / Stop", 22, 23, 24, false, 1);
        pStepBtn = btn ("stepbtn", "Step", 22, 90, 24, kWht);
        text (22, 8, "START/STOP", 5); text (22, 72, "STEP", 5);
        pTempo = k ("tempo", "Clock Speed", 0.45f, 111, 38, 34);
        text (86, 8, "CLOCK GENERATOR", 5); text (92, 60, "SLOW", 4); text (132, 60, "FAST", 4);
        pMode = rot ("mode", "Sequence Mode", { "Parallel", "Rueckwaerts", "Pendel", "Serie A+B", "Serie Pendel", "Wechsel A/B", "Zufall je Reihe", "Zufall" }, 0, 104, 105, 32, kBlk);
        text (104, 80, "SEQUENCE MODE", 5);
        pPortA = k ("porta", "Portamento A", 0.0f, 22, 162, 24, "PORTA A"); pPortB = k ("portb", "Portamento B", 0.0f, 78, 162, 24, "PORTA B");
        pDuty = k ("duty", "Duty", 0.5f, 133, 162, 24, "DUTY");
        oA = jo ("cha", "Channel A CV", 14, 207, "CH A"); oB = jo ("chb", "Channel B CV", 46, 207, "CH B"); oC = jo ("chc", "Channel C CV", 78, 207, "CH C");
        oTrig = jo ("trig", "Multiple Trig Out", 111, 207, "MULTI"); iReset = ji ("reset", "Reset Trig In", 141, 207, "RESET");
        iStep = ji ("stepin", "Step", 176, 26, "STEP"); iStart = ji ("startin", "Start / Stop", 208, 26, "ST/ST");
        iLin = ji ("lin", "Clock Speed Linear", 247, 26, "LINEAR"); iX2 = ji ("x2", "Clock x2/Volt", 289, 26, "x2/V"); iD2 = ji ("d2", "Clock /2/Volt", 329, 26, "/2/V");
        iSync = ji ("syncin", "Sync In", 372, 26, "SYNC IN"); oSync = jo ("syncout", "Sync Out", 405, 26, "OUT");
        pSource = sw ("source", "Sync Source", kSources, 0, 437, 27);
        pDivider = sw ("divider", "Sync Divider", kDividers, 2, 487, 27);
        static const char* const chId[3] = { "rangea", "rangeb", "rangec" };
        static const char* const knobId[3][8] = { { "a1", "a2", "a3", "a4", "a5", "a6", "a7", "a8" },
                                                  { "b1", "b2", "b3", "b4", "b5", "b6", "b7", "b8" },
                                                  { "c1", "c2", "c3", "c4", "c5", "c6", "c7", "c8" } };
        static const char* const stepId[8] = { "t1", "t2", "t3", "t4", "t5", "t6", "t7", "t8" };
        const float xs[8] = { 224, 267, 308, 351, 394, 435, 477, 520 }, ys[3] = { 92, 129, 166 };
        for (int r = 0; r < 3; ++r)
        {
            pRange[r] = sw (chId[r], "Voltage Range", { "1 V", "2 V", "5 V", "8 V (Hz/V)" }, 1, 180, ys[r] + 8.0f, 8);
            text (180, ys[r] - 11.0f, r == 0 ? "CH A" : (r == 1 ? "CH B" : "CH C"), 5);
            for (int s = 0; s < 8; ++s)
                pStep[r][s] = k (knobId[r][s], "Step", 0.2f + 0.09f * (float) ((s * (r + 3)) % 8), xs[s], ys[r], 25);
        }
        for (int s = 0; s < 8; ++s)
        {
            oStep[s] = jo (stepId[s], "Step Trigger", xs[s], 207);
            led (xs[s], 58, 8, kRd, "", 0);
            text (xs[s], 68, juce::String (s + 1).toRawUTF8(), 5);
        }
        pLevel = sw ("tlevel", "Trig Level", { "5 V", "10 V" }, 0, 180, 207, 8); text (180, 192, "TRIG LVL", 4);
        // Trigger-Prozessoren, Wandler und Addierer
        for (int t = 0; t < 2; ++t)
        {
            const float x = t == 0 ? 566.0f : 672.0f;
            pInv[t] = sw (t == 0 ? "inv1" : "inv2", "Trigger Processor", { "Normal", "Reverse" }, 0, t == 0 ? x : 716.0f, 75);
            iProc[t] = ji (t == 0 ? "pin1" : "pin2", "Processor In", t == 0 ? 592 : 656, 75, "IN");
            oProc[t] = jo (t == 0 ? "pout1" : "pout2", "Processor Out", t == 0 ? 622 : 688, 75, "OUT");
        }
        pLogF = k ("logfreq", "Log Amp Frequency", 0.5f, 569, 118, 24, "FREQ"); pLogW = k ("logwidth", "Log Amp Width", 0.5f, 569, 162, 24, "WIDTH");
        pAntiF = k ("antifreq", "Antilog Frequency", 0.5f, 621, 118, 24, "FREQ"); pAntiW = k ("antiwidth", "Antilog Width", 0.5f, 621, 162, 24, "WIDTH");
        pAdd1 = k ("add1", "Adding Amp CH 1", 0.8f, 682, 118, 24, "CH1"); pAdd2 = k ("add2", "Adding Amp CH 2", 0.8f, 682, 162, 24, "CH2");
        iLog = ji ("login", "Log Amp Hz/V In", 558, 207, "Hz/V"); oLog = jo ("logout", "Log Amp Oct/V Out", 584, 207, "OCT");
        iAnti = ji ("antiin", "Antilog Oct/V In", 610, 207, "OCT"); oAnti = jo ("antiout", "Antilog Hz/V Out", 636, 207, "Hz/V");
        iAdd1 = ji ("addin1", "Adding Amp In 1", 662, 207, "CH1"); iAdd2 = ji ("addin2", "Adding Amp In 2", 688, 207, "CH2");
        oAddN = jo ("addneg", "Adding Amp Inverted", 712, 207, "-"); oAddP = jo ("addpos", "Adding Amp Out", 712, 182, "+");
        box (171, 46, 545, 222); box (550, 46, 726, 222);
        text (608, 54, "TRIGGER PROCESSOR", 5); text (569, 96, "LOG AMP", 5); text (621, 96, "ANTILOG", 5); text (682, 96, "ADDING", 5);
        text (660, 24, "BQ-10", 9);
    }
    void prepare (double sr) override { Module::prepare (sr); reset(); }
    void reset() override { clk.reset(); pos = 0; dir = 1; row = 0; halfSince = 1 << 30; lastRun = -1; stepE = startE = resetE = {}; portA = portB = 0.0f; running = true; }
    void process (int n) override
    {
        const float sr = (float) sampleRate;
        const int mode = sel (pMode), src = sel (pSource), divider = sel (pDivider);
        const bool host = ctx != nullptr && ctx->hostPlaying;
        const double bpm = ctx != nullptr ? ctx->bpm : 120.0;
        const bool runNow = on (pRun);
        if ((int) runNow != lastRun) { running = runNow; lastRun = (int) runNow; }
        const float duty = 0.05f + 0.9f * p (pDuty);
        const float trigLevel = sel (pLevel) == 1 ? 2.0f : 1.0f;
        static const float volts[4] = { 1.0f, 2.0f, 5.0f, 8.0f };
        for (int i = 0; i < n; ++i)
        {
            if (startE.rising (sig (iStart, i))) running = ! running;
            if (resetE.rising (sig (iReset, i))) { pos = 0; dir = 1; row = 0; }
            double hz = 20.0 / 60.0 * std::pow (25.0, (double) p (pTempo)) * 4.0;      // 20 .. 500 BPM in Sechzehnteln
            hz *= std::exp2 ((double) clampv (sig (iX2, i), -5.0f, 5.0f) - (double) clampv (sig (iD2, i), -5.0f, 5.0f));
            hz += (double) sig (iLin, i) * 8.0;
            hz = clampv (hz, 0.05, 2000.0);
            bool fire = running && clk.tick (src, divider, sig (iSync, i), hz, host, bpm, sr);
            const bool manual = stepE.rising (juce::jmax (sig (iStep, i), on (pStepBtn) ? 1.0f : 0.0f));
            fire = fire || manual;
            if (fire) { advance (mode); halfSince = 0; }
            else if (halfSince < (1 << 30)) ++halfSince;

            const bool series = mode == 3 || mode == 4;
            const int s = pos % 8;
            const bool secondHalf = series ? pos >= 8 : false;
            float v[3];
            for (int r = 0; r < 3; ++r) v[r] = p (pStep[r][s]) * volts[sel (pRange[r])];
            if (series) v[0] = p (pStep[secondHalf ? 1 : 0][s]) * volts[sel (pRange[secondHalf ? 1 : 0])];
            if (mode == 5) v[0] = row == 0 ? v[0] : v[1];
            if (mode == 6) { v[0] = p (pStep[0][rndA]) * volts[sel (pRange[0])]; v[1] = p (pStep[1][rndB]) * volts[sel (pRange[1])]; }
            const float ga = p (pPortA), gb = p (pPortB);
            portA += (v[0] - portA) * (ga < 0.001f ? 1.0f : 1.0f - std::exp (-1.0f / (ga * ga * 1.5f * sr)));
            portB += (v[1] - portB) * (gb < 0.001f ? 1.0f : 1.0f - std::exp (-1.0f / (gb * gb * 1.5f * sr)));
            out (oA)[i] = portA; out (oB)[i] = portB; out (oC)[i] = v[2];
            const bool gate = (double) halfSince < (double) duty * juce::jmax (48.0, clk.period);
            out (oTrig)[i] = gate ? trigLevel : 0.0f;
            for (int t = 0; t < 8; ++t) out (oStep[t])[i] = gate && t == s ? trigLevel : 0.0f;
            out (oSync)[i] = halfSince < (int) (0.004f * sr) ? 1.0f : 0.0f;
            for (int t = 0; t < 2; ++t)
            {
                const bool g = sig (iProc[t], i) > 0.5f;
                out (oProc[t])[i] = (g != on (pInv[t])) ? 1.0f : 0.0f;
            }
            const float lin = sig (iLog, i);
            out (oLog)[i] = clampv (std::log2 (juce::jmax (0.001f, lin)) * (0.5f + p (pLogW)) + (p (pLogF) - 0.5f) * 4.0f, -10.0f, 10.0f);
            const float oct = sig (iAnti, i);
            out (oAnti)[i] = clampv (std::exp2 (clampv (oct * (0.5f + p (pAntiW)) + (p (pAntiF) - 0.5f) * 4.0f, -10.0f, 3.32f)), 0.0f, 10.0f);
            const float sum = clampv (sig (iAdd1, i) * p (pAdd1) * 1.25f + sig (iAdd2, i) * p (pAdd2) * 1.25f, -10.0f, 10.0f);
            out (oAddP)[i] = sum; out (oAddN)[i] = -sum;
        }
    }
private:
    void push_ (int& idx, const char* id, const char* name, float x, float y, float d, bool momentary, int def)
    {
        idx = push (id, name, { "Stop", "Run" }, def, x, y, d, kWht, momentary ? 7 : 6);
    }
    void advance (int mode)
    {
        const int len = (mode == 3 || mode == 4) ? 16 : 8;
        rndA = (int) (noise.next() * 3.99f + 4.0f); rndB = (int) (noise.next() * 3.99f + 4.0f);
        rndA = clampv (rndA, 0, 7); rndB = clampv (rndB, 0, 7);
        switch (mode)
        {
            case 1: pos = (pos + len - 1) % len; break;
            case 2: case 4: pos += dir; if (pos >= len - 1) { pos = len - 1; dir = -1; } else if (pos <= 0) { pos = 0; dir = 1; } break;
            case 5: pos = (pos + 1) % len; if (pos == 0) row ^= 1; break;
            case 7: pos = clampv ((int) (noise.next() * 3.99f + 4.0f), 0, 7); break;
            default: pos = (pos + 1) % len; break;
        }
    }
    int pRun, pStepBtn, pTempo, pMode, pPortA, pPortB, pDuty, pSource, pDivider, pLevel, pLogF, pLogW, pAntiF, pAntiW, pAdd1, pAdd2;
    int pRange[3], pStep[3][8], pInv[2], iProc[2], oProc[2], oStep[8];
    int oA, oB, oC, oTrig, iReset, iStep, iStart, iLin, iX2, iD2, iSync, oSync, iLog, oLog, iAnti, oAnti, iAdd1, iAdd2, oAddN, oAddP;
    SyncClock clk;
    EdgeDetector stepE, startE, resetE;
    Noise noise;
    int pos = 0, dir = 1, row = 0, rndA = 0, rndB = 0, halfSince = 1 << 30;
    int lastRun = -1; bool running = true;
    float portA = 0.0f, portB = 0.0f;
};

// ================================================================ 16-Schritt-Sequencer
class Seq16 : public Panel
{
public:
    Seq16() : Panel ("x_1601_seq", 735, 232, 3)
    {
        face (0xff202126, 0xff121317, true);
        static const char* const sId[16] = { "s1", "s2", "s3", "s4", "s5", "s6", "s7", "s8", "s9", "s10", "s11", "s12", "s13", "s14", "s15", "s16" };
        static const char* const gId[16] = { "g1", "g2", "g3", "g4", "g5", "g6", "g7", "g8", "g9", "g10", "g11", "g12", "g13", "g14", "g15", "g16" };
        for (int i = 0; i < 16; ++i)
        {
            const float x = i < 8 ? 30.0f + 23.6f * (float) i : 222.0f + 23.6f * (float) (i - 8);
            pGate[i] = sw (gId[i], "Gate Assign", { "Bus 1", "Bus 2", "Bus 3" }, 0, x, 65, 9);
            pStep[i] = fader (sId[i], "Step", 0.25f + 0.05f * (float) ((i * 7) % 11), x, 95, 200, i % 8 < 4 ? kBl : kWht);
            text (x, 85, juce::String (i + 1).toRawUTF8(), 5);
        }
        text (117, 80, "GATE ASSIGN", 5);
        pLen = sw ("length", "16/1 - 8/2", { "16/1", "8/2" }, 0, 90, 215, 8);
        pOrder = sw ("order", "Sequential / Random", { "Sequential", "Random" }, 0, 305, 215, 8);
        text (50, 215, "16/1", 5); text (130, 215, "8/2", 5); text (255, 215, "SEQUENTIAL", 5); text (355, 215, "RANDOM", 5);
        iSync = ji ("syncin", "Sync In", 258, 28, "IN"); oSync = jo ("syncout", "Sync Out", 282, 28, "OUT");
        pSource = sw ("source", "Sync Source", kSources, 0, 341, 28); pDivider = sw ("divider", "Sync Divider", kDividers, 2, 405, 28);
        text (270, 7, "SYNC", 5);
        for (int b = 0; b < 3; ++b)
            oBus[b] = jo (b == 0 ? "bus1" : (b == 1 ? "bus2" : "bus3"), "Gate Bus", 484.0f + 24.0f * (float) b, 29, b == 0 ? "BUS 1" : (b == 1 ? "BUS 2" : "BUS 3"), -16);
        oPos = jo ("pos1", "Position 1 Out", 557, 29, "POS", -16); oCGate = jo ("cgate", "Clocked Gate 1 Out", 611, 29, "CLK G1", -16);
        iStep = ji ("stepin", "Step", 459, 98, "STEP"); pStepBtn = btn ("stepbtn", "Step", 459, 124, 24, kCrm);
        pSkip = sw ("skip", "Bus 3: Skip/Reset", { "Skip", "Off", "Reset" }, 1, 424, 151, 10); text (405, 138, "SKIP", 4); text (405, 166, "RESET", 4);
        pResetBtn = btn ("resetbtn", "Reset", 459, 168, 24, kCrm); iReset = ji ("resetin", "Reset", 459, 197, "RESET", 14);
        iStart = ji ("startin", "Start", 509, 98, "START"); pTrigGate = sw ("trigmode", "Trig / Gate", { "Trig", "Gate" }, 0, 509, 124, 8);
        pStartBtn = btn ("startbtn", "Start / Stop", 509, 152, 22, kRd, false);
        iStSt = ji ("ststin", "Start / Stop", 535, 180, "ST/ST"); iStop = ji ("stopin", "Stop", 509, 207, "STOP", 14); oMidiSw = jo ("midisw", "MIDI Switch Out", 535, 207, "SW", 14);
        oClk = jo ("clkout", "Clock Out", 584, 98, "CLK OUT");
        pFreq = fader ("freq", "Clock Frequency", 0.45f, 561, 115, 180, kRd); pFm = fader ("fm", "Clock FM", 0.0f, 585, 115, 180, kRd);
        pPw = fader ("pw", "Pulse Width", 0.5f, 609, 115, 180, kRd);
        text (561, 108, "FREQ", 4); text (585, 108, "FM", 4); text (609, 108, "PW", 4);
        iBus1 = ji ("clkfm", "Clock FM In", 582, 207, "FM", 14); iPwm = ji ("pwm", "PWM In", 608, 207, "PWM", 14);
        oQA = jo ("qa", "Quantized Out A", 649, 28, "QUANT A", -16); oQB = jo ("qb", "Quantized Out B", 714, 28, "QUANT B", -16);
        iCv = ji ("cvin", "CV Input", 681, 56, "CV IN");
        iA = ji ("ina", "Input A", 649, 147, "IN A"); iB = ji ("inb", "Input B", 714, 147, "IN B");
        oSA = jo ("seqa", "Sequencer Out A", 649, 175, "SEQ A", 14); oSB = jo ("seqb", "Sequencer Out B", 714, 175, "SEQ B", 14);
        iMult = ji ("mult", "Multiple In", 640, 208, "MULT", 14);
        oM1 = jo ("m1", "Multiple 1", 666, 208); oM2 = jo ("m2", "Multiple 2", 692, 208); oM3 = jo ("m3", "Multiple 3", 718, 208);
        box (436, 85, 482, 222); box (486, 85, 545, 222); box (549, 85, 628, 222); box (632, 14, 731, 222);
        tint (80, 22, "1601 SEQUENCER", 9, kOr);
    }
    void prepare (double sr) override { Module::prepare (sr); reset(); }
    void reset() override { clk.reset(); pos = 0; since = 1 << 30; running = true; lastBtn = false; stepE = resetE = startE = ststE = stopE = {}; }
    void process (int n) override
    {
        const float sr = (float) sampleRate;
        const int src = sel (pSource), divider = sel (pDivider), skip = sel (pSkip);
        const bool host = ctx != nullptr && ctx->hostPlaying;
        const double bpm = ctx != nullptr ? ctx->bpm : 120.0;
        const bool dual = on (pLen), random = on (pOrder), gateMode = on (pTrigGate);
        const bool btnNow = on (pStartBtn);
        if (btnNow != lastBtn) { running = ! running; lastBtn = btnNow; }
        for (int i = 0; i < n; ++i)
        {
            const bool startRise = startE.rising (sig (iStart, i));
            if (! gateMode && startRise) running = ! running;
            if (ststE.rising (sig (iStSt, i))) running = ! running;
            if (stopE.rising (sig (iStop, i))) running = false;
            const bool run = gateMode && isConnected (iStart) ? sig (iStart, i) > 0.5f : running;
            if (resetE.rising (juce::jmax (sig (iReset, i), on (pResetBtn) ? 1.0f : 0.0f))) pos = 0;
            const int len = dual ? 8 : 16;
            const float fmIn = isConnected (iBus1) ? sig (iBus1, i) : (sel (pGate[pos % 16]) == 0 ? 1.0f : 0.0f);
            double hz = 0.2 * std::pow (500.0, (double) p (pFreq)) * std::exp2 ((double) clampv (fmIn, -5.0f, 5.0f) * (double) p (pFm) * 2.0);
            hz = clampv (hz, 0.05, 1000.0);
            bool fire = run && clk.tick (src, divider, sig (iSync, i), hz, host, bpm, sr);
            fire = stepE.rising (juce::jmax (sig (iStep, i), on (pStepBtn) ? 1.0f : 0.0f)) || fire;
            if (fire)
            {
                since = 0;
                if (random) pos = clampv ((int) ((noise.next() * 0.5f + 0.5f) * (float) len), 0, len - 1);
                else pos = (pos + 1) % len;
                if (skip == 0)
                    for (int tries = 0; tries < len && sel (pGate[pos]) == 2; ++tries) pos = (pos + 1) % len;
                else if (skip == 2 && sel (pGate[pos]) == 2)
                    pos = 0;
            }
            else if (since < (1 << 30)) ++since;
            pos %= len;
            const float width = clampv (p (pPw) + sig (iPwm, i) * 0.5f, 0.03f, 0.97f);
            const bool clockHigh = run && (double) since < (double) width * juce::jmax (48.0, clk.period);
            const bool gate = (double) since < (double) width * juce::jmax (48.0, clk.period);
            const int bus = sel (pGate[pos]);
            for (int b = 0; b < 3; ++b) out (oBus[b])[i] = bus == b ? 1.0f : 0.0f;
            out (oCGate)[i] = bus == 0 && clockHigh ? 1.0f : 0.0f;
            out (oPos)[i] = pos == 0 && gate ? 1.0f : 0.0f;
            out (oClk)[i] = clockHigh ? 1.0f : 0.0f;
            out (oSync)[i] = since < (int) (0.004f * sr) ? 1.0f : 0.0f;
            out (oMidiSw)[i] = run ? 1.0f : 0.0f;
            const float a = p (pStep[pos]);
            const float b = dual ? p (pStep[8 + pos]) : a;
            out (oSA)[i] = a * 10.0f; out (oSB)[i] = b * 10.0f;
            const float cv = sig (iCv, i);
            const float qa = isConnected (iA) ? sig (iA, i) : a * 2.0f;
            const float qb = isConnected (iB) ? sig (iB, i) : b * 2.0f;
            out (oQA)[i] = std::round (clampv (qa + cv, -10.0f, 10.0f) * 12.0f) / 12.0f;
            out (oQB)[i] = std::round (clampv (qb + cv, -10.0f, 10.0f) * 12.0f) / 12.0f;
            const float m = sig (iMult, i);
            out (oM1)[i] = m; out (oM2)[i] = m; out (oM3)[i] = m;
        }
    }
private:
    int pStep[16], pGate[16], pLen, pOrder, pSource, pDivider, pStepBtn, pSkip, pResetBtn, pTrigGate, pStartBtn, pFreq, pFm, pPw;
    int oBus[3], iSync, oSync, oPos, oCGate, iStep, iReset, iStart, iStSt, iStop, oMidiSw, oClk, iBus1, iPwm, oQA, oQB, iCv, iA, iB, oSA, oSB, iMult, oM1, oM2, oM3;
    SyncClock clk;
    EdgeDetector stepE, resetE, startE, ststE, stopE;
    Noise noise;
    int pos = 0, since = 1 << 30;
    bool running = true, lastBtn = false;
};

// ================================================================ 4-Kanal-Drum-Synth
class Drum4 : public Panel
{
public:
    Drum4() : Panel ("x_sds_drum", 641, 232, 3)
    {
        face (0xff1d1e22, 0xff111215, true);
        static const char* const id[4][12] = {
            { "sens1", "micon1", "click1", "pitch1", "decay1", "tone1", "bend1", "bdir1", "lfo1", "range1", "run1", "level1" },
            { "sens2", "micon2", "click2", "pitch2", "decay2", "tone2", "bend2", "bdir2", "lfo2", "range2", "run2", "level2" },
            { "sens3", "micon3", "click3", "pitch3", "decay3", "tone3", "bend3", "bdir3", "lfo3", "range3", "run3", "level3" },
            { "sens4", "micon4", "click4", "pitch4", "decay4", "tone4", "bend4", "bdir4", "lfo4", "range4", "run4", "level4" } };
        static const char* const jid[4][3] = { { "mic1", "out1", "trig1" }, { "mic2", "out2", "trig2" }, { "mic3", "out3", "trig3" }, { "mic4", "out4", "trig4" } };
        const float defPitch[4] = { 0.15f, 0.35f, 0.5f, 0.75f };
        for (int c = 0; c < 4; ++c)
        {
            const float x = 128.0f * (float) c;
            box (x + 2, 2, x + 126, 228);
            const juce::String num (c + 1);
            tint (x + 28, 35, ("CHANNEL " + num).toRawUTF8(), 6, kWht);
            iMic[c] = ji (jid[c][0], "Mic In", x + 13, 18, "MIC", -13); oCh[c] = jo (jid[c][1], "Channel Out", x + 46, 18, "OUT", -13);
            iTrig[c] = ji (jid[c][2], "Trigger In", x + 79, 18, "TRIG", -13);
            pSens[c] = k (id[c][0], "Mic Sens", 0.5f, x + 82, 45, 17, "SENS", kBlk);
            pMicOn[c] = sw (id[c][1], "Mic", { "Off", "On" }, 0, x + 112, 40);
            pClick[c] = k (id[c][2], "Impact Click", 0.3f, x + 35, 84, 26, "CLICK", kBl);
            pPitch[c] = k (id[c][3], "Pitch", defPitch[c], x + 87, 83, 28, "PITCH", kRd);
            pDecay[c] = k (id[c][4], "Decay Time", 0.35f, x + 35, 126, 26, "DECAY", kBl);
            pTone[c] = k (id[c][5], "Noise / Tone", 0.75f, x + 87, 122, 30, "NOISE-TONE", kBlk);
            pBend[c] = k (id[c][6], "Bend Level", 0.4f, x + 38, 172, 26, "BEND", kBl);
            pBDir[c] = sw (id[c][7], "Bend Up / Down", { "Down", "Up" }, 0, x + 13, 176);
            pLfo[c] = sw (id[c][8], "LFO", { "Off", "On" }, 0, x + 64, 178);
            pRange[c] = k (id[c][9], "Effect Range", 0.3f, x + 89, 168, 26, "EFFECT", kRd);
            pRun[c] = sw (id[c][10], "Run", { "Off", "On" }, 0, x + 115, 178);
            pLevel[c] = addParam (ParamInfo::knob (id[c][11], "Channel Level", 0.0f, 1.0f, 0.7f));
            a.hfader (id[c][11], X (x + 24), X (x + 104), X (208), kWht);
            text (x + 64, 222, ("CHANNEL " + num + " LEVEL").toRawUTF8(), 5);
            led (x + 14, 152, 7, kRd);
        }
        box (514, 2, 638, 228);
        oMix = jo ("mix", "Mix Out", 525, 18, "MIX", -13); iPedal = ji ("pedal", "Pitch Pedal", 553, 18, "PEDAL", -13);
        pOverall = fader ("overall", "Overall Pitch", 0.5f, 553, 70, 160, kWht); text (553, 55, "PITCH", 5);
        pRate = k ("rate", "LFO Rate", 0.3f, 612, 29, 28, "RATE", kRd);
        pFast = sw ("fast", "LFO Range", { "Slow", "Fast" }, 0, 612, 62); pShape = sw ("shape", "LFO Shape", { "Square", "Sine" }, 1, 612, 95);
        pMasterLfo = sw ("lfoon", "LFO On", { "Off", "On" }, 1, 612, 128);
        pRunTime = k ("runtime", "Run Time", 0.5f, 612, 164, 30, "RUN TIME", kRd);
        pMasterRun = sw ("runon", "Run On", { "Off", "On" }, 1, 580, 170);
        pOut = addParam (ParamInfo::knob ("output", "Output Level", 0.0f, 1.0f, 0.8f));
        a.hfader ("output", X (532), X (620), X (208), kWht); text (576, 222, "OUTPUT LEVEL", 5);
        tint (570, 190, "SDS-3", 8, kRd);
        text (586, 8, "MIDI: 36 38 41 43", 4);
    }
    void prepare (double sr) override { Module::prepare (sr); reset(); }
    void reset() override { for (auto& v : voice) v = {}; lfoPh = 0.0; midi = {}; }
    void process (int n) override
    {
        const float sr = (float) sampleRate;
        std::array<MidiEv, 64> events;
        const int numEv = collectMidi (ctx, n, events);
        int ev = 0;
        const bool fast = on (pFast), sineShape = on (pShape);
        const double rate = fast ? 20.0 * std::pow (215.0, (double) p (pRate)) : 0.1 * std::pow (200.0, (double) p (pRate));
        for (int i = 0; i < n; ++i)
        {
            float vel[4] = { 0, 0, 0, 0 };
            while (ev < numEv && events[(size_t) ev].pos <= i)
            {
                const auto& e = events[(size_t) ev++];
                if ((e.status & 0xF0) == 0x90 && e.d2 > 0)
                {
                    const int c = e.d1 == 36 ? 0 : (e.d1 == 38 ? 1 : (e.d1 == 41 ? 2 : (e.d1 == 43 ? 3 : -1)));
                    if (c >= 0) vel[c] = (float) e.d2 / 127.0f;
                }
            }
            const float ph = wrapPh (lfoPh, rate / sr);
            const float lfo = on (pMasterLfo) ? (sineShape ? sine (ph) : (ph < 0.5f ? 1.0f : -1.0f)) : 0.0f;
            const float overall = (p (pOverall) - 0.5f) * 2.0f + sig (iPedal, i);
            float mix = 0.0f;
            for (int c = 0; c < 4; ++c)
            {
                Voice& v = voice[c];
                if (v.trig.rising (sig (iTrig[c], i))) vel[c] = juce::jmax (vel[c], 1.0f);
                // Mikrofon-Eingang: Huellkurve loest beim Ueberschreiten der Schwelle aus
                if (on (pMicOn[c]))
                {
                    const float level = std::abs (sig (iMic[c], i)) * (0.5f + 6.0f * p (pSens[c]));
                    v.follow += (level - v.follow) * (level > v.follow ? 0.05f : 0.001f);
                    if (v.armed && v.follow > 0.35f) { vel[c] = juce::jmax (vel[c], clampv (v.follow, 0.3f, 1.0f)); v.armed = false; }
                    else if (v.follow < 0.15f) v.armed = true;
                }
                if (vel[c] > 0.0f)
                {
                    v.amp = vel[c]; v.bend = 1.0f; v.click = vel[c]; v.ph = 0.0;
                    if (on (pRun[c]) && on (pMasterRun))
                    {
                        if (++v.runCount > 1 + (int) (p (pRunTime) * 15.0f)) v.runCount = 0;
                        v.run = v.runCount == 0 ? 0.0f : noise.next();
                    }
                }
                const float dec = 0.03f + p (pDecay[c]) * p (pDecay[c]) * 3.0f;
                const float range = p (pRange[c]);
                const float dir = on (pBDir[c]) ? -1.0f : 1.0f;
                float oct = dir * p (pBend[c]) * v.bend * 2.0f + overall;
                if (on (pLfo[c])) oct += lfo * range * 1.5f;
                if (on (pRun[c]) && on (pMasterRun)) oct += v.run * range * 2.0f;
                const float f = clampv (35.0f * std::pow (45.0f, p (pPitch[c])) * std::exp2 (oct), 15.0f, 0.4f * sr);
                const float tone = sine (wrapPh (v.ph, f / sr));
                float lp, bp, hp;
                v.svf.process (noise.next(), clampv (f * 6.0f, 80.0f, 14000.0f), 1.2f, sampleRate, lp, bp, hp);
                const float t = p (pTone[c]);
                v.click *= decayCoef (0.008f, sampleRate);
                const float y = sat ((tone * t + bp * (1.0f - t) * 1.4f) * v.amp + (noise.next() * 0.3f + 0.7f) * v.click * p (pClick[c]));
                v.amp *= decayCoef (dec, sampleRate);
                v.bend *= decayCoef (dec * 0.6f, sampleRate);
                if (v.amp < 1.0e-5f) v.amp = 0.0f;
                out (oCh[c])[i] = y * 0.8f;
                mix += y * p (pLevel[c]);
            }
            out (oMix)[i] = sat (mix * p (pOut) * 0.7f);
        }
    }
private:
    struct Voice { double ph = 0.0; float amp = 0, bend = 0, click = 0, follow = 0, run = 0; int runCount = 0; bool armed = true; EdgeDetector trig; blocks::Svf svf; };
    int pSens[4], pMicOn[4], pClick[4], pPitch[4], pDecay[4], pTone[4], pBend[4], pBDir[4], pLfo[4], pRange[4], pRun[4], pLevel[4];
    int iMic[4], oCh[4], iTrig[4], oMix, iPedal, pOverall, pRate, pFast, pShape, pMasterLfo, pRunTime, pMasterRun, pOut;
    Voice voice[4];
    MonoMidi midi;
    Noise noise;
    double lfoPh = 0.0;
};

// ================================================================ Zweikanal-Percussion
class Percussion2 : public Panel
{
public:
    Percussion2() : Panel ("x_syncu_drum", 738, 232, 3)
    {
        face (0xff1b1c1f, 0xff101113, true);
        static const char* const id[2][14] = {
            { "mode1", "trig1b", "tune1", "decay1", "width1", "speed1", "range1", "lspeed1", "depth1", "sweep1", "shape1", "sh1", "vol1", "fine1" },
            { "mode2", "trig2b", "tune2", "decay2", "width2", "speed2", "range2", "lspeed2", "depth2", "sweep2", "shape2", "sh2", "vol2", "fine2" } };
        static const char* const jid[2][4] = { { "out1", "tcv1", "trig1", "sense1" }, { "out2", "tcv2", "trig2", "sense2" } };
        static const float fx[7] = { 89, 123, 150, 180, 208, 238, 268 };
        static const char* const cap[7] = { "TUNE", "DECAY", "WIDTH", "SPEED", "RANGE", "LFO SPD", "DEPTH" };
        for (int c = 0; c < 2; ++c)
        {
            const float x = c == 0 ? 0.0f : 368.0f;
            box (x + 6, 62, x + 362, 226);
            tint (x + 40, 58, c == 0 ? "- CH 1 -" : "- CH 2 -", 6, kWht);
            pMode[c] = rot (id[c][0], "Oscillator Mode", { "A", "B", "C", "D", "E", "F" }, c == 0 ? 0 : 1, x + 43, 131, 40, kBlk);
            text (x + 45, 70, "OSC MODE", 5);
            for (int m = 0; m < 6; ++m) tint (x + 15, 104.0f + 11.0f * (float) m, juce::String::charToString ((juce::juce_wchar) ('A' + m)).toRawUTF8(), 5, kYl);
            pBtn[c] = btn (id[c][1], "Trigger", x + 43, 199, 18, kBlk);
            text (x + 43, 182, c == 0 ? "CH 1 TRIG" : "CH 2 TRIG", 5);
            const float def[7] = { c == 0 ? 0.3f : 0.55f, 0.4f, 0.6f, 0.4f, 0.55f, 0.4f, 0.2f };
            for (int f = 0; f < 7; ++f)
            {
                pF[c][f] = fader (id[c][2 + f], cap[f], def[f], x + fx[f], 90, 176, kRd);
                text (x + fx[f], 72, cap[f], 4);
            }
            pSweep[c] = sw (id[c][9], "Sweep", { "Down", "Off", "Up" }, 1, x + 208, 196, 8); text (x + 208, 183, "UP", 4); text (x + 208, 212, "DOWN", 4);
            pShape[c] = sw (id[c][10], "LFO Shape", { "Square", "Off", "Triangle" }, 1, x + 264, 196, 8);
            pSh[c] = sw (id[c][11], "S/H", { "Off", "On" }, 0, x + 306, 130, 14); text (x + 306, 72, "S/H", 4);
            pVol[c] = fader (id[c][12], "Output", 0.7f, x + 338, 90, 176, kRd); text (x + 338, 72, "OUT", 4);
            pFine[c] = k (id[c][13], "Fine", 0.5f, x + 89, 199, 14, nullptr, kBlk); text (x + 89, 213, "FINE", 4);
            const float jx = c == 0 ? 386.0f : 521.0f;
            oOut[c] = jo (jid[c][0], "Output", jx, 34, "OUTPUT", -15); iTune[c] = ji (jid[c][1], "Tune CV", jx + 34, 34, "TUNE", -15);
            iTrig[c] = ji (jid[c][2], "Trigger In", jx + 68, 34, "TRIG", -15);
            pSense[c] = k (jid[c][3], "Sense", 0.7f, jx + 102, 34, 16, "SENSE", kBlk);
            text (jx + 34, 8, c == 0 ? "- CH 1 -" : "- CH 2 -", 5);
        }
        oPhones = jo ("phones", "Phones / Mix", 655, 34, "PHONES", -15); iMute = ji ("mute", "Mute", 689, 34, "MUTE", -15);
        tint (130, 26, "SYNCUSSION", 14, kOr); tint (290, 30, "SY-1", 9, kWht);
        text (720, 20, "MIDI 36/38", 4);
    }
    void prepare (double sr) override { Module::prepare (sr); reset(); }
    void reset() override { for (auto& v : voice) v = {}; }
    void process (int n) override
    {
        const float sr = (float) sampleRate;
        std::array<MidiEv, 64> events;
        const int numEv = collectMidi (ctx, n, events);
        int ev = 0;
        for (int i = 0; i < n; ++i)
        {
            float vel[2] = { 0, 0 };
            while (ev < numEv && events[(size_t) ev].pos <= i)
            {
                const auto& e = events[(size_t) ev++];
                if ((e.status & 0xF0) == 0x90 && e.d2 > 0 && (e.d1 == 36 || e.d1 == 38)) vel[e.d1 == 36 ? 0 : 1] = (float) e.d2 / 127.0f;
            }
            float mix = 0.0f;
            for (int c = 0; c < 2; ++c)
            {
                Voice& v = voice[c];
                const float in = sig (iTrig[c], i);
                const float thr = 0.9f - 0.85f * p (pSense[c]);
                if (v.armed && in > thr) { vel[c] = juce::jmax (vel[c], clampv (in, 0.3f, 1.0f)); v.armed = false; }
                else if (in < thr * 0.5f) v.armed = true;
                if (v.button.rising (on (pBtn[c]) ? 1.0f : 0.0f)) vel[c] = 1.0f;
                if (vel[c] > 0.0f) { v.amp = vel[c]; v.strength = vel[c]; v.sweep = 1.0f; v.held = noise.next(); }
                const int mode = sel (pMode[c]);
                const float dec = 0.02f + p (pF[c][1]) * p (pF[c][1]) * 2.5f;
                const float speed = p (pF[c][3]), depthSw = p (pF[c][4]);
                const float lfoHz = 0.5f * std::pow (400.0f, p (pF[c][5]));
                const float lph = wrapPh (v.lfo, lfoHz / sr);
                const int shape = sel (pShape[c]);
                float lfo = shape == 0 ? (lph < 0.5f ? 1.0f : -1.0f) : (shape == 2 ? 4.0f * std::abs (lph - 0.5f) - 1.0f : 0.0f);
                if (on (pSh[c])) lfo = v.held;
                const float dir = (float) (sel (pSweep[c]) - 1);
                float amount = dir * depthSw * 3.0f;
                if (mode == 3) amount = (v.strength * 2.0f - 0.6f) * 2.0f;          // D: Sweep folgt der Anschlagstaerke
                const float oct = amount * v.sweep + lfo * p (pF[c][6]) * 1.5f + (p (pFine[c]) - 0.5f) * 0.25f + sig (iTune[c], i);
                const float f = clampv (30.0f * std::pow (80.0f, p (pF[c][0])) * std::exp2 (oct), 15.0f, 0.3f * sr);
                const float o2 = sine (wrapPh (v.ph2, f * 1.483f / sr));
                const float fm = (mode == 1 || mode == 4) ? o2 * 1.6f * v.amp : 0.0f;
                float y = sine (wrapPh (v.ph1, f / sr) + fm * 0.3f);
                if (mode == 2 || mode == 3) y = 0.6f * (y + o2);
                const float nz = noise.next();
                if (mode == 4) y = 0.7f * y + 0.45f * nz;
                if (mode == 5) y = nz;
                float lp, bp, hp;
                v.svf.process (y, clampv (80.0f * std::pow (180.0f, p (pF[c][2])) * std::exp2 (mode == 5 ? amount * v.sweep * 0.5f : 0.0f), 40.0f, 0.4f * sr), 1.4f, sampleRate, lp, bp, hp);
                const float s = isConnected (iMute) && sig (iMute, i) > 0.5f ? 0.0f : sat (lp * v.amp) * p (pVol[c]) * 1.1f;
                v.amp *= decayCoef (dec, sampleRate);
                v.sweep *= decayCoef (0.02f + (1.0f - speed) * (1.0f - speed) * 1.5f, sampleRate);
                if (v.amp < 1.0e-5f) v.amp = 0.0f;
                out (oOut[c])[i] = s;
                mix += s;
            }
            out (oPhones)[i] = sat (mix * 0.7f);
        }
    }
private:
    struct Voice { double ph1 = 0, ph2 = 0, lfo = 0; float amp = 0, strength = 0, sweep = 0, held = 0; bool armed = true; EdgeDetector button; blocks::Svf svf; };
    int pMode[2], pBtn[2], pF[2][7], pSweep[2], pShape[2], pSh[2], pVol[2], pFine[2], pSense[2], oOut[2], iTune[2], iTrig[2], oPhones, iMute;
    Voice voice[2];
    Noise noise;
};
} // namespace

void registerDeviceSeq (std::vector<ModuleType>& list)
{
    addType<Seq38> (list, "x_bq_seq", "BQ-10 3x8 Sequencer", "Modulation");
    addType<Seq16> (list, "x_1601_seq", "1601 Sequencer 16", "Modulation");
    addType<Drum4> (list, "x_sds_drum", "SDS-3 Vierkanal Drum Synth", "Sources");
    addType<Percussion2> (list, "x_syncu_drum", "SY-1 Zweikanal Percussion", "Sources");
}
} // namespace mod
