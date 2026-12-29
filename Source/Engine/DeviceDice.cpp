/* Stochastik-Sequencer, Zehnspur-Rhythmus-Sequencer und Stereo-Verzerrer als Rack-Module (eigene Naeherungen). */
#include "DeviceMore.h"
#include "ModuleFactory.h"

#include <atomic>

namespace mod
{
namespace
{
using namespace more;
using blocks::Svf;

inline juce::String num (const char* stem, int i) { return juce::String (stem) + juce::String (i); }

// ================================================================ Stochastischer Melodie- und Rhythmusgenerator
class Melodice : public Panel
{
public:
    Melodice() : Panel ("x_melodice_seq", 930, 696, 3)
    {
        face (0xff25262a, 0xff17181b, true);
        tint (270, 18, "melo DICE", 11, kWht);
        text (580, 18, "STOCHASTIC PATTERN GENERATOR / CV QUANTIZER", 4);
        pValue = rot ("notevalue", "Note Value", { "1", "1/2", "1/4", "1/4T", "1/8", "1/8T", "1/16", "1/32" }, 6, 95, 103, 100, kCrm);
        pVar = k ("variation", "Variation", 0.5f, 252, 103, 100, nullptr, kCrm, kBlk);
        pLeg = k ("legato", "Legato", 0.2f, 413, 103, 100, nullptr, kCrm, kBlk);
        pRest = k ("rest", "Rest", 0.15f, 568, 103, 100, nullptr, kCrm, kBlk);
        text (100, 185, "NOTE VALUE", 5); text (255, 185, "VARIATION", 5); text (413, 185, "LEGATO", 5); text (568, 185, "REST", 5);
        pTempo = k ("tempo", "Internal Tempo", 0.45f, 749, 127, 50, nullptr, kBlk);
        for (int i = 0; i < 16; ++i)
        {
            const float w = kTwoPi * (float) i / 16.0f;
            led (749.0f + 62.0f * std::sin (w), 127.0f - 62.0f * std::cos (w), 13, i % 4 == 0 ? kRd : kGn, num ("@step", i).toRawUTF8(), 1);
        }
        pFirst = knob ("first", "First Step", 1.0f, 16.0f, 1.0f, 887, 100, 36, nullptr, 0.0f, kBlk, kWht);
        pLast = knob ("last", "Last Step", 1.0f, 16.0f, 16.0f, 887, 153, 36, nullptr, 0.0f, kBlk, kWht);
        text (845, 100, "FIRST", 4); text (845, 153, "LAST", 4);
        pMode = push ("mode", "Mode", { "A Sequencer", "B Seq+Gate", "C Quantizer 1", "D Quantizer 2" }, 0, 887, 210, 40, kWht, 10);
        text (826, 210, "EDIT / MODE", 4);
        static const char* const mn[4] = { "A", "B", "C", "D" };
        for (int m = 0; m < 4; ++m)
        {
            const float y = 265.0f + 56.0f * (float) m;
            text (820, y, mn[m], 6); led (848, y, 14, kYl, "mode", m);
        }
        static const char* const note[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "Bb", "B" };
        for (int i = 0; i < 12; ++i)
        {
            const float x = 48.0f + 52.0f * (float) i;
            const bool scale = i == 0 || i == 2 || i == 4 || i == 5 || i == 7 || i == 9 || i == 11;
            pNote[i] = fader (num ("note", i).toRawUTF8(), (juce::String ("Note ") + note[i]).toRawUTF8(), scale ? 0.6f : 0.0f, x, 252, 440, kRd);
            text (x, 228, note[i], 6);
            led (x, 462, 9, kRd, "@note", i);
        }
        pLo = fader ("rangelo", "Range Low", 0.35f, 725, 252, 440, kRd);
        pHi = fader ("rangehi", "Range High", 0.65f, 777, 252, 440, kRd);
        text (751, 228, "RANGE", 5);

        led (44, 490, 12, kGn, "@clk", 1); led (111, 490, 12, kYl, "@g1", 1); led (180, 490, 12, kYl, "@g2", 1);
        iClk = ji ("clk", "Clock In", 41, 532, "CLK IN", 28); iG1 = ji ("gate1", "Gate In 1", 111, 532, "GATE IN 1", 28); iG2 = ji ("gate2", "Gate In 2", 180, 532, "GATE IN 2", 28);
        pTap = btn ("tap", "Tap Tempo", 41, 603, 38, kWht); text (41, 640, "TAP", 4);
        iCv1 = ji ("cv1", "CV In 1", 111, 603, "CV IN 1", 30); iCv2 = ji ("cv2", "CV In 2", 180, 603, "CV IN 2", 30);
        static const char* const tbl[6] = { "CV IN 1: TRANSPOSE", "CV IN 2: NOTE VALUE", "GATE 1: DICE RHYTHM", "GATE 2: DICE MELODY",
                                            "B: GATE 1 = TIMING", "C/D: CV IN 2 QUANTIZE" };
        for (int i = 0; i < 6; ++i) text (420, 505.0f + 24.0f * (float) i, tbl[i], 4);
        led (646, 560, 14, kGn, "@diceR", 1); led (714, 560, 14, kGn, "@diceM", 1);
        text (646, 535, "RHYTHM", 4); text (714, 535, "MELODY", 4);
        pDiceR = btn ("dicer", "Dice Rhythm (hold: realtime)", 646, 603, 40, kWht);
        pDiceM = btn ("dicem", "Dice Melody (hold: realtime)", 714, 603, 40, kWht);
        text (680, 642, "DICE", 5);
        pLock = btn ("lock", "Lock", 817, 600, 40, kSil, false); led (817, 558, 12, kRd, "lock", 1); text (817, 642, "LOCK", 5);
        led (885, 490, 12, kYl, "@gate", 1);
        oGate = jo ("gate", "Gate Out", 887, 532, "GATE OUT", 28); oPitch = jo ("pitch", "1V/Oct Out", 887, 603, "1V/OCT", 30);
        reset();
    }
    void reset() override
    {
        dice (true); dice (false);
        pos = 0.0; noteEnd = 0.0; since = 0; period = 6000.0; volts = 2.0f; gateOn = false; gateFrac = 0.6f; noteLen = 0.25; noteStart = 0.0;
        clk = {}; g1 = {}; g2 = {}; tapEdge = {}; holdR = holdM = 0; realR = realM = false; tapSince = 1 << 30; started = false; curNote = 0;
    }
    int panelState (const juce::String& key) const override
    {
        if (key == "@note") return shownNote.load();
        if (key == "@gate") return shownGate.load();
        if (key == "@diceR") return shownR.load();
        if (key == "@diceM") return shownM.load();
        if (key == "@clk") return (shownStep.load() % 4) == 0 ? 1 : 0;
        if (key == "@g1") return shownG1.load();
        if (key == "@g2") return shownG2.load();
        if (key.startsWith ("@step")) return key.substring (5).getIntValue() == shownStep.load() ? 1 : 0;
        return -1;
    }
    void process (int n) override
    {
        const float sr = (float) sampleRate;
        const int mode = sel (pMode);
        for (int i = 0; i < n; ++i)
        {
            button (pDiceR, holdR, realR, true, sr);
            button (pDiceM, holdM, realM, false, sr);
            if (tapEdge.rising (p (pTap)))
            {
                if (tapSince < (int) (2.0f * sr) && tapSince > (int) (0.2f * sr))
                    setParamNow (pTempo, clampv ((60.0f * sr / (float) tapSince - 40.0f) / 200.0f, 0.0f, 1.0f));
                tapSince = 0;
            }
            if (tapSince < (1 << 30)) ++tapSince;
            if (! on (pLock) || ! started) latch();

            const float gate1 = sig (iG1, i), gate2 = sig (iG2, i);
            const bool r1 = g1.rising (gate1), r2 = g2.rising (gate2);
            if (mode != 1 && r1) dice (true);
            if (r2) dice (false);

            // Position in Vierteln
            const bool ext = isConnected (iClk);
            const bool pulse = ext && clk.rising (sig (iClk, i));
            const double first = (lFirst - 1) * 0.25, end = std::max (first + 0.25, lLast * 0.25);
            double inc = 0.0;
            if (! ext)
            {
                const double bpm = ctx != nullptr && ctx->hostPlaying ? ctx->bpm : 40.0 + 200.0 * p (pTempo);
                inc = bpm / 60.0 / sampleRate;
                pos += inc;
            }
            else
            {
                ++since;
                if (pulse) { period = (double) since; since = 0; grid += 0.25; pos = std::max (pos, grid); }
                else pos = std::min (grid + 0.2499, pos + 0.25 / std::max (1.0, period));
            }

            bool newNote = false;
            if (mode == 1) newNote = r1;
            else if (! started || pos >= noteEnd || pos < noteStart) newNote = true;
            if (pos >= end || pos < first) { pos = first; grid = first; newNote = mode != 1; }

            if (newNote && mode < 2) startNote (i);
            if (mode >= 2)      // Quantisierer: auf dem Sechzehntelraster abtasten
            {
                const int cell = (int) (pos * 4.0);
                if (cell != lastCell && (mode == 2 || gate2 > 0.5f))
                {
                    volts = quantise (clampv (sig (iCv2, i) * 5.0f, 0.0f, 5.0f));
                    noteStart = pos; noteEnd = pos + 0.25; noteLen = 0.25; gateFrac = 0.5f; gateOn = true;
                }
                lastCell = cell;
            }
            started = true;

            bool g = gateOn && (pos - noteStart) < noteLen * gateFrac;
            if (mode == 1) g = gateOn && gate1 > 0.5f;
            out (oGate)[i] = g ? 1.0f : 0.0f;
            float v = volts - 2.0f;
            if (mode < 2) v += sig (iCv1, i);
            out (oPitch)[i] = v;

            if ((i & 63) == 0)
            {
                shownStep.store ((int) (pos * 4.0) % 16); shownNote.store (curNote); shownGate.store (g ? 1 : 0);
                shownR.store (realR ? ((blink++ / 40) & 1) : 1); shownM.store (realM ? ((blink / 40) & 1) : 1);
                shownG1.store (gate1 > 0.5f); shownG2.store (gate2 > 0.5f);
            }
        }
    }
private:
    void dice (bool rhythm)
    {
        for (int s = 0; s < 32; ++s)
        {
            if (rhythm) { rv[s] = uni(); rl[s] = uni(); rr[s] = uni(); rs[s] = uni(); }
            else rm[s] = uni();
        }
    }
    float uni() { return 0.5f * (noise.next() + 1.0f); }
    void button (int param, int& hold, bool& realtime, bool rhythm, float sr)
    {
        if (p (param) > 0.5f) { if (hold < (1 << 28)) ++hold; return; }
        if (hold > 0)
        {
            if (realtime) realtime = false;
            else if ((float) hold > sr) realtime = true;
            else dice (rhythm);
        }
        hold = 0;
    }
    void latch()
    {
        lValue = sel (pValue); lVar = p (pVar); lLeg = p (pLeg); lRest = p (pRest);
        lFirst = (int) std::lround (p (pFirst)); lLast = std::max (lFirst, (int) std::lround (p (pLast)));
        for (int k2 = 0; k2 < 12; ++k2) lNote[k2] = p (pNote[k2]);
        lLo = 5.0f * std::min (p (pLo), p (pHi)); lHi = 5.0f * std::max (p (pLo), p (pHi));
    }
    float quantise (float v) const
    {
        float best = v, dist = 100.0f;
        for (int semi = 0; semi <= 60; ++semi)
            if (lNote[semi % 12] > 0.02f && std::abs ((float) semi / 12.0f - v) < dist)
            {
                dist = std::abs ((float) semi / 12.0f - v);
                best = (float) semi / 12.0f;
            }
        return best;
    }
    void startNote (int i)
    {
        static const double beats[8] = { 4.0, 2.0, 1.0, 2.0 / 3.0, 0.5, 1.0 / 3.0, 0.25, 0.125 };
        const int slot = ((int) std::lround (pos * 8.0)) & 31;
        const float a = realR ? uni() : rv[slot], c = realR ? uni() : rr[slot], how = realR ? uni() : rs[slot];
        int idx = clampv (lValue + (int) std::lround (sig (iCv2, i) * 7.0f), 0, 7);
        const float amount = std::abs (lVar - 0.5f) * 2.0f;
        if (amount > 0.04f && a < amount)
        {
            const int dir = lVar > 0.5f ? 1 : -1;
            int steps = how < 0.7f ? 1 : 2;
            while (steps > 0 && idx + dir >= 0 && idx + dir <= 6)   // Triolen und 1/32 bleiben aussen vor
            {
                idx += dir;
                if (idx != 3 && idx != 5) --steps;
            }
        }
        noteStart = pos;
        noteLen = beats[idx];
        noteEnd = pos + noteLen;
        const int nextSlot = ((int) std::lround (noteEnd * 8.0)) & 31;
        const bool tie = lLeg > 0.985f || (realR ? uni() : rl[nextSlot]) < lLeg;
        gateFrac = tie ? 1.01f : 0.6f;
        gateOn = ! (c < lRest || lRest > 0.985f);
        if (! gateOn) return;

        float total = 0.0f;
        const int lo = (int) std::lround (lLo * 12.0f), hi = std::max (lo, (int) std::lround (lHi * 12.0f));
        for (int semi = lo; semi <= hi; ++semi) total += lNote[semi % 12] > 0.02f ? lNote[semi % 12] : 0.0f;
        if (total <= 0.0f) return;
        float pick = (realM ? uni() : rm[slot]) * total;
        for (int semi = lo; semi <= hi; ++semi)
        {
            const float w = lNote[semi % 12] > 0.02f ? lNote[semi % 12] : 0.0f;
            if (w > 0.0f && (pick -= w) <= 0.0f) { volts = (float) semi / 12.0f; curNote = semi % 12; return; }
        }
    }

    int pValue, pVar, pLeg, pRest, pTempo, pFirst, pLast, pMode, pNote[12], pLo, pHi, pTap, pDiceR, pDiceM, pLock;
    int iClk, iG1, iG2, iCv1, iCv2, oGate, oPitch;
    float rv[32], rl[32], rr[32], rs[32], rm[32];
    int lValue = 6, lFirst = 1, lLast = 16, lastCell = -1, holdR = 0, holdM = 0, tapSince = 1 << 30, curNote = 0, blink = 0;
    float lVar = 0.5f, lLeg = 0.2f, lRest = 0.1f, lNote[12] = {}, lLo = 2.0f, lHi = 3.0f, volts = 2.0f, gateFrac = 0.6f;
    double pos = 0.0, grid = 0.0, noteStart = 0.0, noteEnd = 0.0, noteLen = 0.25, period = 6000.0;
    long long since = 0;
    bool realR = false, realM = false, gateOn = false, started = false;
    EdgeDetector clk, g1, g2, tapEdge;
    Noise noise;
    std::atomic<int> shownStep { 0 }, shownNote { 0 }, shownGate { 0 }, shownR { 1 }, shownM { 1 }, shownG1 { 0 }, shownG2 { 0 };
};

// ================================================================ Zehnspur-Rhythmus-Sequencer
class Rhythm9 : public Panel
{
    static constexpr int kTracks = 10, kPatterns = 4;
    enum Btn { bSel = 0, bPad = 10, bAccent = 26, bStop, bCopy, bErase, bPrev, bNext, bR1, bR2, bR4, bR8, bStepRpt, bNoteRpt, bMute, bSolo, bRand, bCount };

public:
    Rhythm9() : Panel ("x_rx9_seq", 950, 464, 3)
    {
        face (0xffd9dade, 0xffbfc1c6, false);
        tint (660, 20, "RX-9", 13, 0xff17181c); text (795, 22, "RHYTHM SEQUENCER", 5);
        for (int t = 0; t < kTracks; ++t)
        {
            const float x = 54.0f + 50.4f * (float) t;
            text (x, 18, juce::String (t + 1).toRawUTF8(), 5);
            oTrig[t] = jo (num ("trig", t + 1).toRawUTF8(), num ("Trigger ", t + 1).toRawUTF8(), x, 52);
            oAcc[t] = jo (num ("acc", t + 1).toRawUTF8(), num ("Accent ", t + 1).toRawUTF8(), x, 93);
            led (x, 118, 8, kRd, "@track", t);
            button (bSel + t, num ("sel", t + 1), num ("Select Track ", t + 1), x, 138, 20, kSil);
        }
        text (20, 52, "TRIG", 4); text (20, 93, "ACC", 4);
        iSync = ji ("syncin", "Sync In", 556, 52, "IN", -24); oSync = jo ("syncout", "Sync Out", 556, 93, "OUT", 24);
        oCv = jo ("cv", "CV Out", 607, 52, "CV", 24); iReset = ji ("reset", "Reset", 657, 52, "RESET", 24);

        pAccLvl = k ("acclevel", "Accent Level", 0.6f, 54, 212, 48, "LEVEL", kBlk, kOr);
        button (bAccent, "accent", "Accent Edit", 54, 278, 22, kSil, "ACCENT");
        a.display (X (117), X (175), X (279), X (247));
        pTempo = k ("tempo", "Tempo", 0.4f, 343, 212, 62, nullptr, kBlk);
        pRun = push ("run", "Play / Pause", { "Pause", "Play" }, 1, 367, 278, 30, kGn, 6);
        pRec = push ("rec", "Record", { "Off", "Rec" }, 0, 214, 278, 30, kRd, 6);
        button (bStop, "stop", "Stop", 292, 278, 30, kSil, "STOP");
        text (214, 300, "REC", 4); text (367, 300, "PLAY", 4);
        button (bCopy, "copy", "Copy Page", 445, 214, 22, kSil, "COPY");
        button (bErase, "erase", "Erase Track", 445, 250, 22, kSil, "ERASE");
        pSync = push ("sync", "Sync Source", { "Internal", "MIDI (Host)", "USB (Host)", "Trigger" }, 0, 556, 182, 24, kBlk, 10);
        text (556, 164, "SYNC", 4);
        static const char* const sn[4] = { "INT", "MIDI", "USB", "TRIG" };
        for (int i = 0; i < 4; ++i) { led (556, 214.0f + 24.0f * (float) i, 8, kRd, "sync", i); text (556, 225.0f + 24.0f * (float) i, sn[i], 3); }
        pSwing = k ("swing", "Swing", 0.0f, 507, 190, 26, "SWING");
        pProb = k ("prob", "Probability (Track)", 1.0f, 507, 235, 26, "PROB");
        pFlam = k ("flam", "Flam (Track)", 0.0f, 507, 280, 26, "FLAM");

        pScroll = push ("autoscroll", "Autoscroll", { "Off", "On" }, 1, 54, 357, 24, kWht, 6);
        text (54, 338, "SCROLL", 4);
        button (bPrev, "prevpage", "Page Back", 106, 357, 22, kBlk, "<<");
        button (bNext, "nextpage", "Page Forward", 211, 357, 22, kBlk, ">>");
        pLen = knob ("length", "Pattern Length", 1.0f, 64.0f, 16.0f, 158, 362, 30, "LENGTH", -22.0f, kBlk, kWht);
        for (int i = 0; i < 4; ++i) { const float x = 54.0f + 52.3f * (float) i; led (x, 320, 8, kRd, "@page", i); text (x, 308, juce::String ((i + 1) * 16).toRawUTF8(), 3); }
        static const char* const rn[4] = { "1", "2", "4", "8" };
        static const char* const rid[4] = { "rpt1", "rpt2", "rpt4", "rpt8" };
        for (int i = 0; i < 4; ++i)
        {
            const float x = 286.0f + 52.3f * (float) i;
            button (bR1 + i, rid[i], juce::String ("Repeat Size ") + rn[i], x, 357, 22, kBlk, rn[i]);
            led (x, 322, 8, kRd, "@rpt", i);
        }
        button (bStepRpt, "steprpt", "Step Repeat", 496, 357, 22, kSil, "STEP RPT");
        button (bNoteRpt, "noterpt", "Note Repeat", 548, 357, 22, kWht, "NOTE RPT");
        pPattern = push ("pattern", "Pattern", { "A", "B", "C", "D" }, 0, 66, 405, 26, kSil, 10);
        text (66, 428, "PATTERN", 3);
        pSize = push ("stepsize", "Step Size", { "1/8", "1/8T", "1/16", "1/16T", "1/32" }, 2, 200, 405, 26, kOr, 10);
        text (200, 428, "STEP SIZE", 3);
        pFill = push ("autofill", "Autofill", { "Off", "On" }, 0, 458, 405, 26, kSil, 6); text (458, 428, "AUTOFILL", 3);
        button (bMute, "mute", "Mute Track", 298, 405, 26, kSil, "MUTE");
        button (bSolo, "solo", "Solo Track", 376, 405, 26, kSil, "SOLO");
        button (bRand, "rand", "Random Track", 538, 405, 26, kSil, "RAND");
        led (298, 386, 8, kRd, "@mute", 1); led (376, 386, 8, kYl, "@solo", 1);
        for (int s = 0; s < 16; ++s)
        {
            const float x = 643.0f + 73.0f * (float) (s % 4), y = 137.0f + 81.0f * (float) (s / 4);
            button (bPad + s, num ("pad", s + 1), num ("Step ", s + 1), x, y, 56, kCrm);
            led (x, y - 34.0f, 11, kRd, num ("@pad", s).toRawUTF8(), 1);
            led (x, y - 34.0f, 11, kYl, num ("@pad", s).toRawUTF8(), 2);
            text (x, y + 38.0f, juce::String (s + 1).toRawUTF8(), 4);
        }
        // Startmuster: Grundschlag
        trig[0][0] = 0x1111u; trig[0][1] = 0x1010u; trig[0][2] = 0x5555u; trig[0][3] = 0x0080u;
        acc[0][0] = 0x0001u;
        reset();
    }

    void reset() override
    {
        step = -1; phase = 1.0; since = 0; period = 6000.0; held = {}; syncEdge = {}; resetEdge = {}; track = 0; page = 0; rptSize = 0;
        for (auto& v : pulse) v = 0; for (auto& v : accPulse) v = 0; for (auto& v : flamWait) v = 0;
        rptAnchor = -1; rptPhase = 0.0;
    }

    juce::String getExtraState() const override
    {
        juce::String s;
        for (int pt = 0; pt < kPatterns; ++pt)
            for (int t = 0; t < kTracks; ++t)
                s << juce::String::toHexString ((juce::int64) trig[pt][t].load()) << ":" << juce::String::toHexString ((juce::int64) acc[pt][t].load()) << ";";
        s << "|" << (int) muted.load() << "|" << (int) soloed.load();
        return s;
    }
    void setExtraState (const juce::String& state) override
    {
        if (state.isEmpty()) return;
        const auto parts = juce::StringArray::fromTokens (state, "|", "");
        const auto cells = juce::StringArray::fromTokens (parts[0], ";", "");
        for (int i = 0; i < std::min (cells.size(), kTracks * kPatterns); ++i)
        {
            trig[i / kTracks][i % kTracks] = (uint64_t) cells[i].upToFirstOccurrenceOf (":", false, false).getHexValue64();
            acc[i / kTracks][i % kTracks] = (uint64_t) cells[i].fromFirstOccurrenceOf (":", false, false).getHexValue64();
        }
        muted = (uint32_t) parts[1].getIntValue();
        soloed = (uint32_t) parts[2].getIntValue();
    }
    int getStateVersion() const override { return version.load(); }

    juce::String displayText() const override
    {
        return juce::String (shownBpm.load()) + "  T" + juce::String (shownTrack.load() + 1) + " P" + juce::String (shownPage.load() + 1);
    }
    int panelState (const juce::String& key) const override
    {
        if (key == "@track") return shownTrack.load();
        if (key == "@page") return shownPage.load();
        if (key == "@rpt") return shownRpt.load();
        if (key == "@mute") return (int) ((muted.load() >> shownTrack.load()) & 1u);
        if (key == "@solo") return (int) ((soloed.load() >> shownTrack.load()) & 1u);
        if (key.startsWith ("@pad"))
        {
            const int s = key.substring (4).getIntValue() + shownPage.load() * 16;
            if (s == shownStep.load()) return 2;
            const auto& lane = shownAccent.load() != 0 ? acc : trig;
            return (int) ((lane[shownPattern.load()][shownTrack.load()].load() >> s) & 1u);
        }
        return -1;
    }

    void process (int n) override
    {
        const float sr = (float) sampleRate;
        const int pattern = sel (pPattern), source = sel (pSync), length = clampv ((int) std::lround (p (pLen)), 1, 64);
        const int pulseLen = (int) (0.005f * sr);
        static const double perBeat[5] = { 2.0, 3.0, 4.0, 6.0, 8.0 };
        const double spb = perBeat[sel (pSize)];
        controls (pattern, length);

        for (int i = 0; i < n; ++i)
        {
            const bool run = on (pRun);
            const bool host = source == 1 || source == 2;
            const double bpm = host && ctx != nullptr ? ctx->bpm : 40.0 + 200.0 * p (pTempo);
            if (resetEdge.rising (sig (iReset, i))) { step = -1; phase = 1.0; }

            bool fire = false;
            ++since;
            if (source == 3)
                fire = syncEdge.rising (sig (iSync, i)) && run;
            else if (run && (! host || (ctx != nullptr && ctx->hostPlaying)))
            {
                phase += bpm / 60.0 * spb / sampleRate;
                const double swing = (double) p (pSwing) * 0.33;
                const double len = (step >= 0 && (step & 1) == 0) ? 1.0 + swing : 1.0 - swing;
                if (phase >= len || step < 0) { phase = step < 0 ? 0.0 : phase - len; fire = true; }
            }
            if (fire)
            {
                period = (double) since; since = 0;
                step = step + 1 >= length ? 0 : step + 1;
                if (step == 0) ++bar;
                if (on (pScroll)) page = step / 16;
                int play = step;
                if (p (btnParam[bStepRpt]) > 0.5f)
                {
                    const int size = 1 << rptSize;
                    if (rptAnchor < 0) rptAnchor = step;
                    play = (rptAnchor + repeatCount++ % size) % length;
                }
                else { rptAnchor = -1; repeatCount = 0; }
                current = play;
                rptPhase = 0.0;
                trigger (pattern, play, length, pulseLen, sr);
            }
            else if (p (btnParam[bNoteRpt]) > 0.5f && step >= 0)
            {
                rptPhase += (double) (1 << rptSize) / std::max (1.0, period);
                if (rptPhase >= 1.0) { rptPhase -= 1.0; trigger (pattern, current, length, std::min (pulseLen, (int) period / 16 + 1), sr); }
            }

            float cv = 0.0f;
            for (int t = 0; t < kTracks; ++t)
            {
                if (flamWait[t] > 0 && --flamWait[t] == 0) pulse[t] = pulseLen;
                out (oTrig[t])[i] = pulse[t] > 0 ? 1.0f : 0.0f;
                out (oAcc[t])[i] = accPulse[t] > 0 ? 1.0f : 0.0f;
                if (pulse[t] > 0) --pulse[t];
                if (accPulse[t] > 0) --accPulse[t];
                if (t == track && current >= 0 && ((acc[pattern][t].load (std::memory_order_relaxed) >> current) & 1u) != 0) cv = p (pAccLvl);
            }
            out (oCv)[i] = cv;
            out (oSync)[i] = step >= 0 && since < pulseLen ? 1.0f : 0.0f;
            if ((i & 63) == 0) shownBpm.store ((int) std::lround (bpm));
        }
        shownStep.store (run_ () ? current : -1); shownTrack.store (track); shownPage.store (page); shownRpt.store (rptSize);
        shownPattern.store (pattern); shownAccent.store (accentEdit ? 1 : 0);
    }

private:
    bool run_() const { return sel (pRun) == 1; }

    void button (int idx, const juce::String& id, const juce::String& name, float x, float y, float d, uint32_t cap, const char* label = nullptr)
    {
        btnParam[idx] = btn (id.toRawUTF8(), name.toRawUTF8(), x, y, d, cap);
        if (label != nullptr) text (x, y + d * 0.5f + 10.0f, label, 3);
    }

    float uni() { return 0.5f * (noise.next() + 1.0f); }

    void trigger (int pattern, int s, int length, int pulseLen, float sr)
    {
        const bool fill = on (pFill) && (bar % 4) == 3 && s >= length - 4;
        const uint32_t solo = soloed.load(), mute = muted.load();
        for (int t = 0; t < kTracks; ++t)
        {
            bool hit = ((trig[pattern][t].load (std::memory_order_relaxed) >> s) & 1u) != 0;
            if (fill && t == 1) hit = hit || uni() < 0.6f;
            if (! hit || (mute >> t & 1u) != 0 || (solo != 0 && (solo >> t & 1u) == 0)) continue;
            if (uni() > probability[t]) continue;
            pulse[t] = pulseLen;
            if (((acc[pattern][t].load (std::memory_order_relaxed) >> s) & 1u) != 0) accPulse[t] = pulseLen;
            if (flam[t] > 0.02f) flamWait[t] = pulseLen + (int) (flam[t] * 0.045f * sr);
        }
    }

    void controls (int pattern, int length)
    {
        probability[track] = p (pProb);
        flam[track] = p (pFlam);
        for (int b = 0; b < bCount; ++b)
        {
            const bool now = p (btnParam[b]) > 0.5f;
            const bool pressed = now && ! held[(size_t) b];
            held[(size_t) b] = now;
            if (! pressed) continue;
            const uint32_t bit = 1u << track;
            if (b < bPad)
            {
                track = b - bSel;
                setParamNow (pProb, probability[track]);
                setParamNow (pFlam, flam[track]);
            }
            else if (b < bAccent)
            {
                const int pad = b - bPad;
                if (on (pRec) && run_() && current >= 0)     // Echtzeit: Taste = Spur, laufender Schritt
                {
                    if (pad < kTracks) { trig[pattern][pad].fetch_or (1ull << current); ++version; }
                }
                else
                {
                    auto& lane = accentEdit ? acc : trig;
                    lane[pattern][track].fetch_xor (1ull << (page * 16 + pad));
                    ++version;
                }
            }
            else if (b == bAccent) accentEdit = ! accentEdit;
            else if (b == bStop) { step = -1; current = -1; phase = 1.0; setParamNow (pRun, 0.0f); }
            else if (b == bCopy)
            {
                const int to = (page + 1) % 4;
                for (auto* lane : { &trig, &acc })
                    for (int t = 0; t < kTracks; ++t)
                    {
                        const uint64_t v = (*lane)[pattern][t].load(), part = (v >> (page * 16)) & 0xffffull;
                        (*lane)[pattern][t] = (v & ~(0xffffull << (to * 16))) | (part << (to * 16));
                    }
                page = to; ++version;
            }
            else if (b == bErase) { trig[pattern][track] = 0; acc[pattern][track] = 0; ++version; }
            else if (b == bPrev) page = (page + 3) % 4;
            else if (b == bNext) page = (page + 1) % 4;
            else if (b >= bR1 && b <= bR8) rptSize = b - bR1;
            else if (b == bMute) { muted.fetch_xor (bit); ++version; }
            else if (b == bSolo) { soloed.fetch_xor (bit); ++version; }
            else if (b == bRand)
            {
                uint64_t v = 0;
                for (int s = 0; s < length; ++s) if (uni() < (s % 4 == 0 ? 0.6f : 0.25f)) v |= 1ull << s;
                trig[pattern][track] = v; ++version;
            }
        }
    }

    int oTrig[kTracks], oAcc[kTracks], iSync, oSync, oCv, iReset, btnParam[bCount];
    int pAccLvl, pTempo, pRun, pRec, pSync, pSwing, pProb, pFlam, pScroll, pLen, pPattern, pSize, pFill;
    std::array<std::array<std::atomic<uint64_t>, kTracks>, kPatterns> trig {}, acc {};
    std::atomic<uint32_t> muted { 0 }, soloed { 0 };
    std::atomic<int> version { 0 }, shownBpm { 120 }, shownTrack { 0 }, shownPage { 0 }, shownStep { -1 }, shownRpt { 0 }, shownPattern { 0 }, shownAccent { 0 };
    std::array<bool, bCount> held {};
    float probability[kTracks] = { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1 }, flam[kTracks] = {};
    int pulse[kTracks] = {}, accPulse[kTracks] = {}, flamWait[kTracks] = {};
    int step = -1, current = -1, track = 0, page = 0, rptSize = 0, rptAnchor = -1, repeatCount = 0, bar = 0;
    double phase = 1.0, period = 6000.0, rptPhase = 0.0;
    long long since = 0;
    bool accentEdit = false;
    EdgeDetector syncEdge, resetEdge;
    Noise noise;
};

// ================================================================ Stereo-Verzerrer
class Ruin : public Panel
{
public:
    Ruin() : Panel ("x_ruin_dist", 360, 928, 3)
    {
        face (0xff17181a, 0xff0c0c0e, true);
        tint (180, 30, "RUIN", 14, kWht); text (180, 62, "STEREO DESTRUCTION", 4);
        auto kb = [this] (const char* id, const char* name, float def, float x, float y, float d, const char* l)
        { const int i = k (id, name, def, x, y, d, nullptr); text (x, y + d * 0.5f + 16.0f, l, 6); return i; };
        pBlend = kb ("blend", "Blend", 1.0f, 52, 128, 72, "BLEND");
        pPhase = kb ("phase", "Phase", 0.5f, 308, 128, 72, "PHASE");
        pCenter = kb ("center", "Center", 0.5f, 180, 192, 82, "CENTER");
        pFold = kb ("fold", "Fold", 0.0f, 52, 278, 72, "FOLD");
        pDrive = kb ("drive", "Drive", 0.5f, 308, 278, 72, "DRIVE");
        pDoom = kb ("doom", "Doom", 0.0f, 180, 345, 80, "DOOM");
        pVize = kb ("vize", "8vize", 0.0f, 308, 432, 72, "8VIZE");
        pFlow = sw ("flow", "Signal Flow", { "OVR", "X", "UND" }, 2, 52, 410, 24);
        pNotch = sw ("notch", "Notch", { "TRK", "ON", "OFF" }, 2, 52, 480, 24);
        text (100, 392, "UND", 4); text (100, 410, "X", 4); text (100, 428, "OVR", 4);
        text (100, 462, "OFF", 4); text (100, 480, "ON", 4); text (100, 498, "TRK", 4);
        pSmoosh = btn ("smoosh", "Smoosh", 180, 440, 36, kWht); text (180, 476, "SMOOSH", 5);
        static const char* const id[8] = { "blendcv", "centercv", "phasecv", "vizecv", "foldcv", "doomcv", "drivecv", "smooshg" };
        static const char* const nm[8] = { "Blend", "Center", "Phase", "8vize", "Fold", "Doom", "Drive", "Smoosh" };
        for (int i = 0; i < 8; ++i)
            iCv[i] = ji (id[i], nm[i], 40.0f + 93.0f * (float) (i % 4), i < 4 ? 598.0f : 697.0f, nm[i], -40);
        iL = ji ("inl", "In L", 40, 800, "IN L", -40); iR = ji ("inr", "In R", 133, 800, "IN R", -40);
        oL = jo ("outl", "Out L", 226, 800, "OUT L", -40); oR = jo ("outr", "Out R", 319, 800, "OUT R", -40);
    }
    void reset() override { for (auto& c : ch) c = {}; chorusPh = 0.0; }
    void prepare (double s) override
    {
        Module::prepare (s);
        reset();
        for (auto& d : dl) d.prepare ((size_t) (0.05 * s) + 8);
    }
    void process (int n) override
    {
        if (dl[0].d.empty()) prepare (sampleRate);
        const double sr2 = sampleRate * 2.0;
        const int flow = sel (pFlow), notchMode = sel (pNotch);
        for (int i = 0; i < n; ++i)
        {
            auto val = [this, i] (int par, int cv) { return clampv (p (par) + sig (iCv[cv], i), 0.0f, 1.0f); };
            const float blend = val (pBlend, 0), center = val (pCenter, 1), phase = val (pPhase, 2), vize = val (pVize, 3),
                        fold = val (pFold, 4), doom = val (pDoom, 5), drive = val (pDrive, 6);
            const bool smoosh = on (pSmoosh) || sig (iCv[7], i) > 0.5f;
            const float fc = 80.0f * std::exp2 (center * 6.5f);
            const float aLo = 1.0f - std::exp (-kTwoPi * fc * 0.5f / (float) sr2), aHi = 1.0f - std::exp (-kTwoPi * std::min (fc * 2.5f, 18000.0f) / (float) sr2);
            chorusPh += 0.37 / sampleRate;
            chorusPh -= std::floor (chorusPh);
            const float inL = sig (iL, i), inR = sig (iR, i, inL);
            float y[2] = { inL, inR };
            for (int c = 0; c < 2; ++c)
            {
                Ch& h = ch[c];
                const float x = y[c];
                // Untersuboktave und Chorus als Grundlage fuer "Doom"
                dl[c].write (x);
                const float mod = std::sin (kTwoPi * ((float) chorusPh + 0.25f * (float) c));
                const float wob = dl[c].read ((0.012f + 0.006f * mod) * (float) sampleRate);
                h.track += 0.08f * (x - h.track);
                if (h.track > 0.02f && ! h.high) { h.high = true; h.flip = ! h.flip; }
                else if (h.track < -0.02f) h.high = false;
                h.env += (std::abs (x) - h.env) * (std::abs (x) > h.env ? 0.02f : 0.0008f);
                const float sub = (h.flip ? h.env : -h.env) * 1.4f;

                float acc_ = 0.0f;
                for (int os = 1; os <= 2; ++os)
                {
                    float v = h.prev + (x - h.prev) * 0.5f * (float) os;
                    auto doFold = [fold] (float s) { return fold <= 0.001f ? s : s + (std::sin (s * (1.0f + fold * 9.0f) * 1.5708f) - s) * std::min (1.0f, fold * 4.0f); };
                    auto doDoom = [&] (float s) { return doom <= 0.001f ? s : s + doom * (std::tanh ((s + sub + wob) * (1.0f + doom * 6.0f)) - s); };
                    auto doRect = [&] (float s)
                    {
                        const float r = std::abs (s);
                        h.dc += 0.002f * (r - h.dc);
                        return s + vize * (2.0f * (r - h.dc) - s);
                    };
                    auto doSat = [&] (float s)
                    {
                        h.lo += aLo * (s - h.lo);
                        h.hi += aHi * (s - h.hi);
                        const float lo = h.lo, mid = h.hi - h.lo, top = s - h.hi;
                        const float g = 0.5f + drive * drive * 30.0f, gm = 0.5f + drive * drive * 60.0f;
                        const float norm = 1.0f / std::tanh (std::min (1.5f, 0.5f + drive * 2.0f));
                        return (std::tanh (lo * g) + std::tanh (mid * gm) + std::tanh (top * g)) * 0.55f * norm;
                    };
                    v = doFold (v);
                    if (flow == 1) v = doDoom (doRect (doSat (v)));
                    else
                    {
                        v = doSat (doRect (doDoom (v)));
                        if (flow == 0) v = doFold (v);
                    }
                    if (smoosh) v = std::tanh (v * 2000.0f) * 0.9f;
                    acc_ += 0.5f * v;
                }
                h.prev = x;

                float v = acc_;
                if (notchMode < 2)
                {
                    float lp, bp, hp;
                    h.notch.process (v, notchMode == 1 ? 1000.0f : fc, 0.8f, sampleRate, lp, bp, hp);
                    v = lp + hp;
                }
                // Phasenversatz: zwei Allpaesse mit kanalweise gegenlaeufiger Frequenz
                const float amt = (phase - 0.5f) * 2.0f;
                if (std::abs (amt) > 0.02f)
                {
                    const float f = 300.0f * std::exp2 ((c == 0 ? amt : -amt) * 3.0f);
                    const float t = std::tan (kPi * std::min (f, 0.45f * (float) sampleRate) / (float) sampleRate);
                    const float a = (t - 1.0f) / (t + 1.0f);
                    for (auto& z : h.ap)
                    {
                        const float o = a * v + z;
                        z = v - a * o;
                        v = o;
                    }
                }
                h.hpZ += 0.0015f * (v - h.hpZ);
                v -= h.hpZ;
                y[c] = x + blend * (sat (v) - x);
            }
            out (oL)[i] = y[0];
            out (oR)[i] = y[1];
        }
    }
private:
    struct Ch
    {
        float prev = 0.0f, track = 0.0f, env = 0.0f, dc = 0.0f, lo = 0.0f, hi = 0.0f, hpZ = 0.0f, ap[2] = {};
        bool high = false, flip = false;
        Svf notch;
    };
    int pBlend, pPhase, pCenter, pFold, pDrive, pDoom, pVize, pFlow, pNotch, pSmoosh, iCv[8], iL, iR, oL, oR;
    Ch ch[2];
    Line dl[2];
    double chorusPh = 0.0;
};
} // namespace

void registerDeviceDice (std::vector<ModuleType>& list)
{
    more::addType<Melodice> (list, "x_melodice_seq", "Melo Dice Stochastik-Sequencer", "Modulation");
    more::addType<Rhythm9> (list, "x_rx9_seq", "RX-9 Rhythmus-Sequencer", "Modulation");
    more::addType<Ruin> (list, "x_ruin_dist", "Ruin Stereo-Verzerrer", "Effects");
}
} // namespace mod
