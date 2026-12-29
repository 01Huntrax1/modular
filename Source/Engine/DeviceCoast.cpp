/* Drei kleine semi-modulare Geraete: West/Ost-Stimme, Hexen-Echo und offener Baukasten (eigene Naeherungen). */
#include "DeviceMore.h"
#include "ModuleFactory.h"

#include <atomic>

namespace mod
{
namespace
{
using namespace more;
using blocks::Adsr;
using blocks::Ladder;
using blocks::MonoMidi;
using blocks::Svf;
using blocks::Vco;

constexpr uint32_t kGold = 0xffd9b85a, kLil = 0xffd9b6f2;

class Desk : public Panel
{
public:
    using Panel::Panel;

protected:
    Noise noise;

    int kn (const char* id, const char* name, float def, float x, float y, float d, const char* label = nullptr, uint32_t cap = kWht, uint32_t ptr = kBlk)
    {
        const int i = k (id, name, def, x, y, d, nullptr, cap, ptr);
        if (label != nullptr) text (x, y + d * 0.5f + 20.0f, label, 4);
        return i;
    }
    int in_ (const char* id, const char* name, float x, float y, const char* label = nullptr) { return ji (id, name, x, y, label, 48); }
    int out_ (const char* id, const char* name, float x, float y, const char* label = nullptr) { return jo (id, name, x, y, label, 48); }
};

// ================================================================ Oszillator, Faltung, Slope, Contour, Tiefpassgatter
class NoShore : public Desk
{
public:
    NoShore() : Desk ("x_noshore_synth", 1600, 907, 3)
    {
        face (0xff161618, 0xff0d0d0f, true);
        for (float x : { 432.0f, 645.0f, 880.0f, 1095.0f, 1308.0f }) line (x, 40, x, 735);
        box (698, 90, 868, 388); box (690, 430, 862, 712); box (1362, 357, 1550, 532);
        tint (90, 115, "NO-SHORE", 8, kWht);

        text (97, 215, "MIDI", 5); led (97, 267, 30, 0xff5a5c60); led (165, 315, 50, 0xff7a8a5a);
        pTempo = kn ("tempo", "Tempo", 0.45f, 325, 213, 76, "TEMPO", kBlk, kWht);
        led (395, 285, 16, kOr, "@clk", 1);
        oClk = out_ ("clkout", "Clock Out", 328, 310, nullptr); text (270, 290, "CLK", 4);
        oRnd = out_ ("rndout", "Random Out", 328, 405, nullptr); text (262, 405, "RND", 4);
        iA = in_ ("math1", "Math 1 In", 235, 512, nullptr); iB = in_ ("math2", "Math 2 In", 327, 512, nullptr);
        text (281, 465, "VOLT MATH", 4);
        pMath = kn ("mathamt", "Math 2 Attenuverter", 0.5f, 316, 650, 55, "- / +");
        oCv = out_ ("cvout", "CV Out", 63, 795, "CV"); oGate = out_ ("gateout", "Gate Out", 155, 795, "GATE");
        oSum = out_ ("sumout", "Sum Out", 282, 795, "SUM"); oInv = out_ ("invout", "Inverted Sum Out", 373, 795, "INV");

        oTri = out_ ("triout", "Triangle Out", 505, 108, "TRI"); oSqr = out_ ("sqrout", "Square Out", 603, 108, "SQR");
        pPitch = kn ("pitch", "Pitch", 0.5f, 548, 275, 115, nullptr, kBlk, kWht); text (550, 385, "PITCH", 5);
        pFine = kn ("fine", "Fine", 0.5f, 548, 488, 56, "FINE", kBlk, kWht);
        pFm = kn ("linfmamt", "Lin FM Amount", 0.0f, 550, 652, 55);
        iVoct = in_ ("voct", "1V/Oct In", 490, 795, "1V/OCT"); iFm = in_ ("linfm", "Lin FM In", 588, 795, "LIN FM");

        text (762, 112, "OVERTONE", 5);
        pOver = kn ("overtone", "Overtone", 0.3f, 803, 195, 62);
        pOverAtt = kn ("overatt", "Overtone CV Attenuator", 0.0f, 800, 338, 55);
        text (720, 500, "MULTIPLY", 4);
        pMul = kn ("multiply", "Multiply", 0.2f, 803, 495, 62);
        pMulAtt = kn ("mulatt", "Multiply CV Attenuverter", 0.5f, 803, 650, 55, "- / +");
        iOver = in_ ("overin", "Overtone CV In", 695, 795, "OVRTN"); iMul = in_ ("mulin", "Multiply CV In", 805, 795, "MLTPLY");

        text (953, 48, "SLOPE", 5);
        pCycle = push ("cycle", "Slope Cycle", { "Off", "On" }, 0, 1015, 110, 36, kWht, 6); text (965, 110, "CYCLE", 3); led (1015, 165, 12, kYl, "@slope", 1);
        pRise = kn ("rise", "Slope Rise", 0.3f, 1017, 243, 66, "RISE");
        pFall = kn ("fall", "Slope Fall", 0.45f, 1017, 410, 66, "FALL");
        pShape = kn ("shape", "Slope Response", 0.5f, 1015, 578, 55, "LOG  EXP");
        iTime = in_ ("timein", "Slope Time CV In", 930, 705, "TIME"); oEoc = out_ ("eocout", "Slope EOC Out", 1022, 705, "EOC");
        iTrig = in_ ("trigin", "Slope Trig In", 930, 800, "TRIG"); oSlope = out_ ("slopeout", "Slope Out", 1022, 800, "SLOPE");

        text (1148, 48, "CONTOUR", 5);
        pOnset = kn ("onset", "Contour Onset", 0.05f, 1235, 152, 66, "ONSET");
        pSus = kn ("sustain", "Contour Sustain", 0.6f, 1235, 317, 55, "SUSTAIN");
        pDec = kn ("decay", "Contour Decay", 0.4f, 1235, 485, 66, "DECAY");
        pCShape = kn ("cshape", "Contour Response", 0.5f, 1232, 652, 55, "LIN  EXP");
        iDecCv = in_ ("decayin", "Contour Decay CV In", 1138, 705, "DCY");
        iGate = in_ ("gatein", "Contour Gate In", 1138, 800, "GATE"); oEon = out_ ("eonout", "End Of Onset Out", 1230, 800, "EON");
        oCont = out_ ("contout", "Contour Out", 1323, 800, "CONTR");

        iCh1 = in_ ("balin", "Balance Signal In", 1368, 110, nullptr); iBal = in_ ("balcv", "Balance CV In", 1532, 110, "BALNC");
        pBal = kn ("balance", "Balance", 0.6f, 1450, 248, 58, "FUND  OVTN");
        text (1412, 380, "DYNAMICS", 5);
        pDyn = kn ("dynamics", "Dynamics", 0.0f, 1450, 485, 58);
        pVol = kn ("volume", "Line Volume", 0.7f, 1442, 640, 62, "LINE", kBlk, kWht);
        oLine = out_ ("lineout", "Line Out", 1535, 705, "OUT");
        iDyn = in_ ("dynin", "Dynamics CV In", 1433, 800, "DYNMC"); oDyn = out_ ("dynout", "Dynamics Out", 1520, 800, "DYNMC");
    }

    void prepare (double s) override { sampleRate = s; reset(); }
    void reset() override { midi.reset(); osc.reset(); env.reset(); lpg.reset(); slope = 0.0f; rising = false; active = false; clkPh = 0.0; rnd = 0.0f; lag = 0.0f; trigE = {}; }
    int panelState (const juce::String& key) const override
    {
        if (key == "@clk") return shownClk.load();
        if (key == "@slope") return shownSlope.load();
        return -1;
    }

    void process (int n) override
    {
        std::array<MidiEv, 64> events;
        const int numEv = collectMidi (ctx, n, events);
        int ev = 0;
        const float sr = (float) sampleRate;
        for (int i = 0; i < n; ++i)
        {
            while (ev < numEv && events[(size_t) ev].pos <= i) midi.handle (events[(size_t) ev++]);
            const float key = (float) (midi.note - 60) / 12.0f + midi.bend / 6.0f;
            const float gate = midi.gate ? 1.0f : 0.0f;
            out (oCv)[i] = key;
            out (oGate)[i] = gate;

            clkPh += (double) (0.5f * std::pow (40.0f, p (pTempo))) / sampleRate;
            if (clkPh >= 1.0) { clkPh -= std::floor (clkPh); rnd = noise.next(); }
            out (oClk)[i] = clkPh < 0.5 ? 1.0f : 0.0f;
            out (oRnd)[i] = rnd;
            const float sum = sig (iA, i) + sig (iB, i) * (p (pMath) - 0.5f) * 2.0f;
            out (oSum)[i] = clampv (sum, -5.0f, 5.0f);
            out (oInv)[i] = -out (oSum)[i];

            // Slope: steigt und faellt einmal, im Cycle-Modus fortlaufend
            const float speed = std::exp2 (sig (iTime, i) * 3.0f);
            if (trigE.rising (sig (iTrig, i)) && ! rising) { rising = true; active = true; }
            if (on (pCycle) && ! active) { rising = true; active = true; }
            if (active)
            {
                if (rising)
                {
                    slope += speed / (slopeTime (p (pRise)) * sr);
                    if (slope >= 1.0f) { slope = 1.0f; rising = false; }
                }
                else
                {
                    slope -= speed / (slopeTime (p (pFall)) * sr);
                    if (slope <= 0.0f) { slope = 0.0f; active = false; }
                }
            }
            const float sl = std::pow (slope, std::exp2 ((p (pShape) - 0.5f) * 4.0f));
            out (oSlope)[i] = sl;
            out (oEoc)[i] = active ? 0.0f : 1.0f;

            // Contour
            const float dec = 0.003f + std::pow (clampv (p (pDec) + sig (iDecCv, i) * 0.5f, 0.0f, 1.0f), 3.0f) * 12.0f;
            const float e = env.process (sig (iGate, i, gate), 0.001f + std::pow (p (pOnset), 3.0f) * 8.0f, dec, p (pSus), dec, 0.0f, sampleRate);
            const float cont = std::pow (clampv (e, 0.0f, 1.0f), 1.0f + 2.0f * p (pCShape));
            out (oCont)[i] = cont;
            out (oEon)[i] = env.gate && env.st != Adsr::St::Att ? 1.0f : 0.0f;

            // Oszillator
            const float pitch = sig (iVoct, i, key) + (p (pPitch) - 0.5f) * 8.0f + (p (pFine) - 0.5f) / 6.0f;
            const double f = (double) kC4Hz * std::exp2 (clampv (pitch, -8.0f, 7.0f)) * std::max (0.0f, 1.0f + 2.0f * sig (iFm, i) * p (pFm));
            float s, tri, saw, sqr;
            osc.tick (f, sampleRate, 0.5f, false, s, tri, saw, sqr);
            out (oTri)[i] = tri;
            out (oSqr)[i] = sqr;

            // Obertoene: Rechteck verbiegt das Dreieck, danach Wellenfaltung
            const float ot = clampv (p (pOver) + sig (iOver, i, sl) * p (pOverAtt), 0.0f, 1.0f);
            const float rich = tri * (1.0f - 0.55f * ot) + 0.55f * ot * (sqr * (1.0f - std::abs (tri)) + tri * sqr);
            const float mu = clampv (p (pMul) + sig (iMul, i, sl) * (p (pMulAtt) - 0.5f) * 2.0f, 0.0f, 1.0f);
            const float folded = std::sin (rich * (1.0f + mu * 6.0f) * kPi * 0.5f);

            const float bal = clampv (p (pBal) + sig (iBal, i), 0.0f, 1.0f);
            const float mix = sig (iCh1, i, tri) * (1.0f - bal) + folded * bal;

            // Tiefpassgatter mit traeger Vactrol-Kennlinie
            const float want = clampv (p (pDyn) + sig (iDyn, i, cont), 0.0f, 1.0f);
            lag += (want - lag) * (1.0f - std::exp (-1.0f / ((want > lag ? 0.002f : 0.06f) * sr)));
            float lp, bp, hp;
            lpg.process (mix, 30.0f * std::exp2 (lag * 9.3f), 0.7f, sampleRate, lp, bp, hp);
            const float y = lp * std::min (1.0f, lag * 1.4f);
            out (oDyn)[i] = y;
            out (oLine)[i] = sat (y * p (pVol) * 1.3f);
        }
        shownClk.store (clkPh < 0.5);
        shownSlope.store (slope > 0.5f);
    }

private:
    static float slopeTime (float x) { return 0.0006f + x * x * x * x * 30.0f; }
    int pTempo, oClk, oRnd, iA, iB, pMath, oCv, oGate, oSum, oInv, oTri, oSqr, pPitch, pFine, pFm, iVoct, iFm, pOver, pOverAtt, pMul, pMulAtt,
        iOver, iMul, pCycle, pRise, pFall, pShape, iTime, oEoc, iTrig, oSlope, pOnset, pSus, pDec, pCShape, iDecCv, iGate, oEon, oCont,
        iCh1, iBal, pBal, pDyn, pVol, oLine, iDyn, oDyn;
    MonoMidi midi;
    Vco osc;
    Adsr env;
    Svf lpg;
    EdgeDetector trigE;
    float slope = 0.0f, rnd = 0.0f, lag = 0.0f;
    bool rising = false, active = false;
    double clkPh = 0.0;
    std::atomic<int> shownClk { 0 }, shownSlope { 0 };
};

// ================================================================ Drone-Oszillator in ein Zeit-/Filter-Experiment
class Sorceress : public Desk
{
public:
    Sorceress() : Desk ("x_sorceress_drone", 1600, 909, 3)
    {
        face (0xff111012, 0xff09090a, true);
        line (637, 105, 637, 415); line (1312, 30, 1312, 252); line (1312, 252, 1575, 252);
        box (1128, 606, 1446, 848);
        tint (905, 42, "SORCERESS", 10, kGold);

        iExt = in_ ("extin", "External In", 62, 108, nullptr); oExt = out_ ("preout", "Preamp Out", 188, 108, nullptr);
        iTonMod = in_ ("tonicmod", "Tonic Mod In", 298, 108, nullptr);
        oTri = out_ ("tonesout", "Tones Out", 455, 108, "TONES"); oSub = out_ ("subout", "Sub Out", 552, 108, "SUB");
        iTime = in_ ("timein", "Time/Filter In", 710, 108, nullptr); iBlendCv = in_ ("blendcv", "Blend CV In", 1138, 108, "BLEND");
        oRes = out_ ("result", "Result Out", 1372, 108, "RESULT"); oPh = out_ ("phones", "Phones Out", 1535, 108, "PHONES");

        pGain = kn ("strength", "Strength", 0.4f, 85, 233, 62, "STRENGTH", kBlk, kWht);
        pExtMix = kn ("extsend", "External Send", 0.5f, 75, 355, 52);
        pInterf = kn ("interference", "Interference", 0.2f, 278, 255, 52);
        pConst = kn ("constant", "Activation Constant", 0.6f, 278, 398, 52, "ACTIVATION");
        pTonic = kn ("tonic", "Tonic", 0.3f, 488, 358, 112, "TONIC");
        pTonInt = kn ("tonicint", "Tonic Interference", 0.1f, 585, 212, 60, nullptr, kBlk, kWht);
        pActAtt = kn ("actatt", "Activation Mod", 0.5f, 278, 545, 55); pActCv = kn ("actcvatt", "Activation CV", 0.75f, 278, 688, 55);
        pTones = kn ("tones", "Tones", 0.35f, 427, 540, 55, "TONES"); pTonesAtt = kn ("tonesatt", "Tones CV", 0.5f, 427, 688, 55);
        iAct = in_ ("actcv", "Activation CV In", 285, 800, nullptr); iTones = in_ ("tonescv", "Tones CV In", 428, 800, nullptr);
        iVoct = in_ ("voct", "1V/Oct In", 528, 800, "1V/OCT");

        pTimeIn = kn ("timeinlvl", "Time Input Level", 0.7f, 830, 128, 52);
        pTimeInt = kn ("timeint", "Time Interference", 0.15f, 692, 212, 60, nullptr, kBlk, kWht);
        pTime = kn ("time", "Time", 0.55f, 750, 358, 112, "TIME");
        pDecay = kn ("decay", "Decay", 0.55f, 890, 488, 58, "DECAY");
        pTimeAtt = kn ("timeatt", "Time CV", 0.5f, 750, 688, 55); pDecAtt = kn ("decatt", "Decay CV", 0.5f, 890, 688, 55);
        pAbsorb = kn ("absorb", "Absorb", 0.35f, 1022, 688, 55, nullptr); text (1022, 615, "ABSORB", 4);
        iTimeCv = in_ ("timecv", "Time CV In", 700, 800, nullptr); iTime2 = in_ ("timecv2", "Time Direct CV In", 792, 800, nullptr);
        iDecCv = in_ ("decaycv", "Decay CV In", 887, 800, nullptr); iAbs = in_ ("absorbcv", "Absorb CV In", 1018, 800, nullptr);

        pBlend = kn ("blend", "Blend", 0.65f, 1262, 127, 52);
        pLevel = kn ("level", "Level", 0.7f, 1373, 212, 60, "LEVEL", kBlk, kWht);
        pFilter = kn ("filter", "Filter", 0.45f, 1242, 358, 112, "FILTER");
        pShape = kn ("shape", "Function Shape", 0.5f, 1227, 690, 55); pRate = kn ("lforate", "Function Rate", 0.3f, 1374, 690, 55);
        pFiltAtt = kn ("filtatt", "Filter Mod", 0.6f, 1522, 690, 55, "- / +");
        iTrig = in_ ("trigin", "Function Trig In", 1197, 800, "TRIG"); iRate = in_ ("ratecv", "Function Rate CV In", 1290, 800, "RATE");
        oFn = out_ ("fnout", "Function Out", 1385, 800, "FUNC"); iFilt = in_ ("filtercv", "Filter CV In", 1532, 800, "FILTER");
        oEnv = out_ ("envout", "Input Envelope Out", 62, 800, "CV"); oRnd = out_ ("rndout", "Random Out", 160, 800, "CV");

                const struct { float x, y; const char* t; } marks[] = {
            { 62, 156, "IN" }, { 188, 156, "PRE" }, { 298, 156, "TONIC MOD" }, { 710, 156, "TIME IN" }, { 75, 405, "SEND" }, { 278, 305, "INTERF" },
            { 585, 265, "INTERF" }, { 692, 265, "INTERF" }, { 830, 176, "IN LVL" }, { 278, 596, "ACT MOD" }, { 278, 738, "ACT CV" }, { 427, 738, "TONES CV" },
            { 750, 738, "TIME CV" }, { 890, 738, "DECAY CV" }, { 1262, 177, "BLEND" }, { 1227, 640, "SHAPE" }, { 1374, 640, "RATE" },
            { 285, 848, "ACT" }, { 428, 848, "TONES" }, { 700, 848, "TIME" }, { 792, 848, "TIME 2" }, { 887, 848, "DECAY" }, { 1018, 848, "ABSORB" } };
        for (const auto& m : marks) text (m.x, m.y, m.t, 4);

        static const float tx[11] = { 408, 1003, 918, 1080, 1436, 1519, 1122, 637, 545, 101, 60 };
        static const float ty[11] = { 220, 165, 272, 297, 462, 330, 545, 525, 628, 497, 628 };
        static const char* tn[11] = { "Plate: Tonic Octave", "Plate: Half Time", "Plate: Double Time", "Plate: Filter Open", "Plate: Filter Closed",
                                      "Plate: Full Wet", "Plate: Hold Echo", "Plate: Burst", "Plate: Tones Max", "Plate: Activate", "Plate: Disturb" };
        for (int i = 0; i < 11; ++i)
            touch[(size_t) i] = btn (("plate" + juce::String (i + 1)).toRawUTF8(), tn[i], tx[i], ty[i], i < 5 || i == 10 ? 66.0f : 76.0f, kGold);
    }

    void prepare (double s) override { sampleRate = s; line_.prepare ((size_t) (sampleRate * 4.5) + 8); reset(); }
    void reset() override { osc.reset(); line_.clear(); absZ = 0.0f; flt.reset(); envF = 0.0f; fnPh = 0.0; fnRun = false; drift = driftT = 0.0f; hold = 0; smT = 0.3f; subFlip = 1.0f; trigE = {}; }

    void process (int n) override
    {
        const float sr = (float) sampleRate;
        for (int i = 0; i < n; ++i)
        {
            auto plate = [&] (int k) { return on (touch[(size_t) k]); };

            // Zufall: gemeinsame Stoerquelle fuer Tonhoehe, Aktivierung und Zeit
            if (--hold <= 0)
            {
                driftT = noise.next();
                hold = (int) (sr * (0.02f + 0.25f * std::abs (noise.next())));
            }
            drift += (driftT - drift) * (60.0f / sr);
            out (oRnd)[i] = drift;

            const float ext = sig (iExt, i) * p (pGain) * 4.0f;
            const float pre = std::tanh (ext);
            envF += (std::abs (pre) - envF) * (std::abs (pre) > envF ? 0.01f : 0.0005f);
            out (oExt)[i] = pre;
            out (oEnv)[i] = envF;

            const float interf = plate (10) ? 1.0f : p (pInterf);
            const float pitch = -3.0f + p (pTonic) * 5.0f + sig (iVoct, i) + drift * p (pTonInt) * 0.4f + sig (iTonMod, i) * p (pTonInt) * 2.0f + (plate (0) ? 1.0f : 0.0f);
            float s, tri, saw, sqr;
            osc.tick ((double) kC4Hz * std::exp2 (clampv (pitch, -8.0f, 6.0f)), sampleRate, 0.5f, false, s, tri, saw, sqr);
            if (osc.wrapped) subFlip = -subFlip;
            const float tn = clampv (plate (8) ? 1.0f : p (pTones) + sig (iTones, i) * (p (pTonesAtt) - 0.5f) * 2.0f, 0.0f, 1.0f);
            const float tones = std::sin ((s * (1.0f - tn) + tri * tn) * (1.0f + tn * tn * 5.0f) * kPi * 0.5f);
            out (oTri)[i] = tones;
            out (oSub)[i] = subFlip * 0.8f;

            // Aktivierung (VCA) mit Aussetzern
            float act = p (pConst) + sig (iAct, i) * (p (pActCv) - 0.5f) * 2.0f + drift * (p (pActAtt) - 0.5f) * interf * 2.0f;
            if (std::abs (noise.next()) > 1.0f - 0.0015f * interf) act += noise.next() * interf;
            if (plate (9) || plate (7)) act = 1.0f;
            const float voice = tones * clampv (act, 0.0f, 1.2f) * 0.6f;

            // Zeit: vier Abgriffe einer Verzoegerung mit Verlust im Kreis
            float tk = clampv (p (pTime) + sig (iTimeCv, i) * (p (pTimeAtt) - 0.5f) * 2.0f + sig (iTime2, i) * 0.5f, 0.0f, 1.0f);
            float seconds = 0.015f * std::pow (130.0f, tk) * (plate (1) ? 0.5f : 1.0f) * (plate (2) ? 2.0f : 1.0f);
            seconds *= 1.0f + drift * p (pTimeInt) * 0.12f;
            smT += (seconds - smT) * (8.0f / sr);
            const float t = smT * sr;
            const float wet = 0.55f * line_.read (t) + 0.3f * line_.read (t * 0.667f) + 0.22f * line_.read (t * 0.431f) + 0.18f * line_.read (t * 0.287f);

            const float ab = clampv (p (pAbsorb) + sig (iAbs, i) * 0.5f, 0.0f, 1.0f);
            absZ += (1.0f - std::exp (-kTwoPi * std::min (16000.0f * std::pow (0.02f, ab), 0.45f * sr) / sr)) * (line_.read (t) - absZ);
            float fb = clampv (p (pDecay) + sig (iDecCv, i) * (p (pDecAtt) - 0.5f) * 2.0f, 0.0f, 1.0f) * 1.12f;
            if (plate (6)) fb = 1.02f;
            const float send = sig (iTime, i, voice) * p (pTimeIn) + pre * p (pExtMix);
            line_.write (std::tanh (send + absZ * fb));

            // Funktionsgenerator: laeuft frei, mit Trigger einmalig
            const bool triggered = isConnected (iTrig);
            if (trigE.rising (sig (iTrig, i))) { fnPh = 0.0; fnRun = true; }
            const float rate = 0.03f * std::pow (1000.0f, p (pRate)) * std::exp2 (sig (iRate, i) * 3.0f);
            if (! triggered || fnRun)
            {
                fnPh += std::min (rate, 0.4f * sr) / sr;
                if (fnPh >= 1.0) { fnPh -= std::floor (fnPh); if (triggered) { fnRun = false; fnPh = 0.0; } }
            }
            const float sh = 0.05f + 0.9f * p (pShape);
            const float ph = (float) fnPh;
            const float fn = ph < sh ? ph / sh : (1.0f - ph) / (1.0f - sh);
            out (oFn)[i] = fn;

            // Hauptfilter: links dunkel (Tiefpass), rechts duenn (Hochpass)
            float fk = p (pFilter) + sig (iFilt, i, fn) * (p (pFiltAtt) - 0.5f) + (plate (3) ? 0.4f : 0.0f) - (plate (4) ? 0.35f : 0.0f);
            fk = clampv (fk, 0.0f, 1.0f);
            float lp, bp, hp;
            const bool high = fk > 0.55f;
            flt.process (wet, high ? 20.0f * std::pow (150.0f, (fk - 0.55f) / 0.45f) : 80.0f * std::pow (220.0f, fk / 0.55f), 1.4f, sampleRate, lp, bp, hp);
            const float filtered = high ? hp : lp;

            const float blend = plate (5) ? 1.0f : clampv (p (pBlend) + sig (iBlendCv, i), 0.0f, 1.0f);
            const float dry = voice + pre * p (pExtMix);
            const float mix = dry * (1.0f - blend) + filtered * blend;
            out (oRes)[i] = sat (mix * p (pLevel) * 1.4f);
            out (oPh)[i] = out (oRes)[i];
        }
    }

private:
    int iExt, oExt, iTonMod, oTri, oSub, iTime, iBlendCv, oRes, oPh, pGain, pExtMix, pInterf, pConst, pTonic, pTonInt, pActAtt, pActCv, pTones,
        pTonesAtt, iAct, iTones, iVoct, pTimeIn, pTimeInt, pTime, pDecay, pTimeAtt, pDecAtt, pAbsorb, iTimeCv, iTime2, iDecCv, iAbs, pBlend,
        pLevel, pFilter, pShape, pRate, pFiltAtt, iTrig, iRate, oFn, iFilt, oEnv, oRnd;
    std::array<int, 11> touch {};
    Vco osc;
    Line line_;
    Svf flt;
    EdgeDetector trigE;
    float absZ = 0.0f, envF = 0.0f, drift = 0.0f, driftT = 0.0f, smT = 0.3f, subFlip = 1.0f;
    int hold = 0;
    double fnPh = 0.0;
    bool fnRun = false;
};

// ================================================================ Dreizehn offene Bausteine
class Dysphony : public Desk
{
public:
    Dysphony() : Desk ("x_dysphony_synth", 1600, 966, 3)
    {
        face (0xff5b5a62, 0xff47464d, true);
        for (float x : { 62.0f, 363.0f, 463.0f, 565.0f, 665.0f, 765.0f }) box (x, 88, x + 80, x == 62.0f ? 458.0f : 418.0f);
        for (float x : { 62.0f, 162.0f, 363.0f, 565.0f, 765.0f, 965.0f, 1267.0f }) line (x, 500, x, 868);
        tint (1300, 180, "DYSPHONY", 14, kLil);
        tint (1360, 320, "OPEN PATCHING", 5, kLil);
        const char* head[] = { "OSCILLATOR", "VCA", "VCA", "VCA", "MULTI", "MIXER" };
        const float hx[] = { 160, 403, 503, 605, 706, 895 };
        for (int i = 0; i < 6; ++i) tint (hx[i], 68, head[i], 5, kLil);

        iCv = in_ ("osccv", "Osc CV In", 100, 125, "CV"); iPw = in_ ("oscpw", "Osc PW In", 100, 212, "PW");
        oSaw = out_ ("sawout", "Saw Out", 100, 300, "SAW"); oNoise = out_ ("noiseout", "Noise Out", 100, 388, "NOISE");
        iCv2 = in_ ("osccv2", "Osc CV 2 In", 200, 125, "CV"); oSqu = out_ ("squout", "Square Out", 200, 212, "SQU");
        oTri = out_ ("triout", "Triangle Out", 200, 300, "TRI");
        pFine = kn ("fine", "Osc Fine", 0.5f, 197, 390, 52, "FINE", kBlk, kWht);
        pTune = fader ("tune", "Osc Tune", 0.5f, 295, 130, 385, kWht); text (295, 432, "TUNE", 4);

        iA1c = in_ ("vca1cv", "VCA 1 CV In", 403, 125, "CV"); iA1a = in_ ("vca1in1", "VCA 1 In A", 403, 212, "IN");
        iA1b = in_ ("vca1in2", "VCA 1 In B", 403, 300, "IN"); oA1 = out_ ("vca1out", "VCA 1 Out", 403, 388, "OUT");
        iA2c = in_ ("vca2cv", "VCA 2 CV In", 503, 125, "CV"); iA2 = in_ ("vca2in", "VCA 2 In", 503, 212, "IN");
        oA2 = out_ ("vca2out", "VCA 2 Out", 503, 300, "OUT"); pInit2 = kn ("vca2init", "VCA 2 Init", 0.0f, 503, 390, 52, "INIT", kBlk, kWht);
        iA3c = in_ ("vca3cv", "VCA 3 CV In", 605, 125, "CV"); iA3 = in_ ("vca3in", "VCA 3 In", 605, 212, "IN");
        oA3 = out_ ("vca3out", "VCA 3 Out", 605, 300, "OUT"); pInit3 = kn ("vca3init", "VCA 3 Init", 0.0f, 605, 390, 52, "INIT", kBlk, kWht);
        iMult = in_ ("multin", "Multi In", 706, 125, "IN");
        oMu[0] = out_ ("mult1", "Multi Out 1", 706, 212, "OUT"); oMu[1] = out_ ("mult2", "Multi Out 2", 706, 300, "OUT"); oMu[2] = out_ ("mult3", "Multi Out 3", 706, 388, "OUT");
        iM[0] = in_ ("mixin1", "Mixer In 1", 805, 125, "IN"); iM[1] = in_ ("mixin2", "Mixer In 2", 805, 212, "IN"); iM[2] = in_ ("mixin3", "Mixer In 3", 805, 300, "IN");
        oMix = out_ ("mixout", "Mixer Out", 805, 388, "OUT");
        pM[0] = kn ("mix1", "Mixer Level 1", 0.8f, 978, 125, 58, nullptr, kBlk, kWht); line (835, 125, 940, 125);
        pM[1] = kn ("mix2", "Mixer Level 2", 0.8f, 903, 212, 58, nullptr, kBlk, kWht); line (835, 212, 866, 212);
        pM[2] = kn ("mix3", "Mixer Level 3", 0.8f, 978, 302, 58, nullptr, kBlk, kWht); line (835, 302, 940, 302);
        pMixL = kn ("mixlevel", "Mixer Level", 0.8f, 903, 390, 52, "LVL", kBlk, kWht);

        text (100, 560, "MIDI", 5);
        pSet = push ("envmode", "Set: Envelope AD/AR", { "AD", "AR" }, 0, 100, 630, 50, kWht, 6); text (100, 672, "SET", 4);
        oCvM = out_ ("cvout", "MIDI CV Out", 100, 718, "CV"); oGate = out_ ("gateout", "MIDI Gate Out", 100, 805, "G");

        pType = push ("modtype", "Mod Type", { "LFO", "S&H", "Envelope", "Wheel", "Velocity", "Pitchbend" }, 0, 200, 545, 50, kWht, 10); text (200, 588, "TYPE", 4);
        oMod = out_ ("modout", "Mod Out", 200, 718, "OUT"); pModL = kn ("modlvl", "Mod Level", 0.8f, 200, 808, 55, "LVL", kBlk, kWht);
        pModR = fader ("modrate", "Mod Rate", 0.3f, 295, 550, 808, kWht); tint (295, 510, "MOD", 5, kLil); text (295, 852, "RATE", 4);
        iTrig = in_ ("envtrig", "Env Trig In", 403, 540, "TRIG"); oEnv = out_ ("envout", "Env Out", 403, 718, "OUT");
        pEnvL = kn ("envlvl", "Env Level", 0.9f, 403, 808, 55, "LVL", kBlk, kWht);
        pFall = fader ("envfall", "Env Fall", 0.35f, 503, 550, 808, kWht); tint (503, 510, "ENV", 5, kLil); text (503, 852, "FALL", 4);
        iLfoCv = in_ ("lfocv", "LFO CV In", 605, 540, "CV"); oLfo = out_ ("lfoout", "LFO Out", 605, 718, "OUT");
        pLfoL = kn ("lfolvl", "LFO Level", 0.8f, 605, 808, 55, "LVL", kBlk, kWht);
        pLfoR = fader ("lforate", "LFO Rate", 0.4f, 705, 550, 808, kWht); tint (705, 510, "LFO", 5, kLil); text (705, 852, "RATE", 4);
        iFc = in_ ("lpfcv", "LPF CV In", 805, 540, "CV"); iFin = in_ ("lpfin", "LPF In", 805, 630, "IN"); oLpf = out_ ("lpfout", "LPF Out", 805, 718, "OUT");
        pRes = kn ("lpfres", "LPF Resonance", 0.2f, 805, 808, 55, "RES", kBlk, kWht);
        pCut = fader ("lpfcut", "LPF Cutoff", 0.7f, 905, 550, 808, kWht); tint (905, 510, "LPF", 5, kLil); text (905, 852, "CUT", 4);
        iSc = in_ ("svfcv", "12dB CV In", 1005, 540, "CV"); iS[0] = in_ ("svfin1", "12dB In 1", 1005, 630, "IN");
        iS[1] = in_ ("svfin2", "12dB In 2", 1005, 718, "IN"); iS[2] = in_ ("svfin3", "12dB In 3", 1005, 805, "IN");
        oLp = out_ ("lpout", "12dB LP Out", 1107, 540, "LP"); oBp = out_ ("bpout", "12dB BP Out", 1107, 630, "BP"); oHp = out_ ("hpout", "12dB HP Out", 1107, 718, "HP");
        pRes2 = kn ("svfres", "12dB Resonance", 0.2f, 1107, 808, 55, "RES", kBlk, kWht);
        pCut2 = fader ("svfcut", "12dB Cutoff", 0.7f, 1208, 550, 808, kWht); tint (1175, 510, "12DB", 5, kLil); text (1208, 852, "CUT", 4);
        iEc = in_ ("echocv", "Echo Time CV In", 1307, 540, "CV"); iEin = in_ ("echoin", "Echo In", 1307, 630, "IN"); oEcho = out_ ("echoout", "Echo Out", 1307, 718, "OUT");
        pTime = kn ("echotime", "Echo Time", 0.5f, 1310, 810, 58, "TIME", kBlk, kWht);
        pFeed = fader ("echofeed", "Echo Feedback", 0.45f, 1405, 550, 808, kWht); text (1405, 852, "FEED", 4);
        pMix = fader ("echomix", "Echo Mix", 0.4f, 1505, 550, 808, kWht); text (1505, 852, "MIX", 4);
        tint (1425, 510, "ECHO", 5, kLil);
    }

    void prepare (double s) override { sampleRate = s; echo.prepare ((size_t) (sampleRate * 1.3) + 8); reset(); }
    void reset() override { midi.reset(); osc.reset(); env.reset(); menv.reset(); ladder.reset(); svf.reset(); echo.clear(); lfoPh = modPh = 0.0; shv = 0.0f; echoLp = 0.0f; smT = 0.2f; vel = 0.8f; }

    void process (int n) override
    {
        std::array<MidiEv, 64> events;
        const int numEv = collectMidi (ctx, n, events);
        int ev = 0;
        const float sr = (float) sampleRate;
        const int type = sel (pType);
        const bool ar = sel (pSet) == 1;
        for (int i = 0; i < n; ++i)
        {
            while (ev < numEv && events[(size_t) ev].pos <= i)
            {
                const auto& e = events[(size_t) ev++];
                if ((e.status & 0xF0) == 0x90 && e.d2 > 0) vel = (float) e.d2 / 127.0f;
                if ((e.status & 0xF0) == 0xB0 && e.d1 == 1) wheel = (float) e.d2 / 127.0f;
                midi.handle (e);
            }
            const float key = (float) (midi.note - 60) / 12.0f + midi.bend / 6.0f;
            const float gate = midi.gate ? 1.0f : 0.0f;
            out (oCvM)[i] = key;
            out (oGate)[i] = gate;

            // Huellkurve und LFO
            const float fall = 0.002f + std::pow (p (pFall), 3.0f) * 10.0f;
            const float trig = sig (iTrig, i, gate);
            const float ev01 = env.process (trig, 0.001f, fall, ar ? 1.0f : 0.0f, fall, 0.0f, sampleRate);
            out (oEnv)[i] = ev01 * p (pEnvL);
            lfoPh += std::min (0.05f * std::pow (20000.0f, p (pLfoR)) * std::exp2 (sig (iLfoCv, i) * 4.0f), 0.4f * sr) / sr;
            lfoPh -= std::floor (lfoPh);
            const float tri = 1.0f - 4.0f * std::abs ((float) lfoPh - 0.5f);
            out (oLfo)[i] = tri * p (pLfoL);

            // Mod-Sektion mit umschaltbarer Quelle
            modPh += (double) (0.05f * std::pow (20000.0f, p (pModR))) / sampleRate;
            if (modPh >= 1.0) { modPh -= std::floor (modPh); shv = noise.next(); }
            const float me = menv.process (trig, fall, 0.001f + std::pow (1.0f - p (pModR), 3.0f) * 8.0f, 0.0f, 0.05f, 0.0f, sampleRate);
            const float mv = type == 0 ? 1.0f - 4.0f * std::abs ((float) modPh - 0.5f)
                           : type == 1 ? shv : type == 2 ? me : type == 3 ? wheel : type == 4 ? vel : midi.bend;
            out (oMod)[i] = mv * p (pModL);

            // Oszillator
            const float pitch = sig (iCv, i, key) + sig (iCv2, i) + (p (pTune) - 0.5f) * 6.0f + (p (pFine) - 0.5f) / 6.0f;
            float s, t, saw, pulse;
            osc.tick ((double) kC4Hz * std::exp2 (clampv (pitch, -8.0f, 7.0f)), sampleRate, clampv (0.5f + 0.45f * sig (iPw, i), 0.05f, 0.95f), false, s, t, saw, pulse);
            const float white = noise.next();
            out (oSaw)[i] = saw;
            out (oSqu)[i] = pulse;
            out (oTri)[i] = t;
            out (oNoise)[i] = white;

            // Verstaerker, Vervielfacher, Mischer
            out (oA1)[i] = (sig (iA1a, i) + sig (iA1b, i)) * clampv (sig (iA1c, i), 0.0f, 1.3f);
            out (oA2)[i] = sig (iA2, i) * clampv (p (pInit2) + sig (iA2c, i), 0.0f, 1.3f);
            out (oA3)[i] = sig (iA3, i) * clampv (p (pInit3) + sig (iA3c, i), 0.0f, 1.3f);
            out (oMu[0])[i] = out (oMu[1])[i] = out (oMu[2])[i] = sig (iMult, i);
            float mix = 0.0f;
            for (int c = 0; c < 3; ++c) mix += sig (iM[c], i) * p (pM[c]);
            out (oMix)[i] = sat (mix * p (pMixL) * 1.1f);

            // Zwei Filter
            const float f1 = 20.0f * std::exp2 (p (pCut) * 10.0f + sig (iFc, i) * 4.0f);
            out (oLpf)[i] = sat (ladder.process (sig (iFin, i), clampv (f1, 10.0f, 20000.0f), p (pRes) * 1.15f, 1.2f, sampleRate) * 1.4f);
            const float f2 = 20.0f * std::exp2 (p (pCut2) * 10.0f + sig (iSc, i) * 4.0f);
            float lp, bp, hp;
            svf.process (sig (iS[0], i) + sig (iS[1], i) + sig (iS[2], i), clampv (f2, 10.0f, 20000.0f), 0.6f + p (pRes2) * p (pRes2) * 14.0f, sampleRate, lp, bp, hp);
            out (oLp)[i] = sat (lp);
            out (oBp)[i] = sat (bp);
            out (oHp)[i] = sat (hp);

            // Echo
            const float want = 0.02f + 0.8f * clampv (p (pTime) + sig (iEc, i) * 0.5f, 0.0f, 1.0f);
            smT += (want - smT) * (6.0f / sr);
            const float in = sig (iEin, i);
            const float d = echo.read (smT * sr);
            echoLp += (1.0f - std::exp (-kTwoPi * 3200.0f / sr)) * (d - echoLp);
            echo.write (std::tanh (in + echoLp * p (pFeed) * 1.05f));
            out (oEcho)[i] = sat (in * (1.0f - p (pMix)) + echoLp * p (pMix) * 1.2f);
        }
    }

private:
    int iCv, iPw, oSaw, oNoise, iCv2, oSqu, oTri, pFine, pTune, iA1c, iA1a, iA1b, oA1, iA2c, iA2, oA2, pInit2, iA3c, iA3, oA3, pInit3, iMult,
        oMu[3], iM[3], oMix, pM[3], pMixL, pSet, oCvM, oGate, pType, oMod, pModL, pModR, iTrig, oEnv, pEnvL, pFall, iLfoCv, oLfo, pLfoL, pLfoR,
        iFc, iFin, oLpf, pRes, pCut, iSc, iS[3], oLp, oBp, oHp, pRes2, pCut2, iEc, iEin, oEcho, pTime, pFeed, pMix;
    MonoMidi midi;
    Vco osc;
    Adsr env, menv;
    Ladder ladder;
    Svf svf;
    Line echo;
    double lfoPh = 0.0, modPh = 0.0;
    float shv = 0.0f, echoLp = 0.0f, smT = 0.2f, vel = 0.8f, wheel = 0.0f;
};
} // namespace

void registerDeviceCoast (std::vector<ModuleType>& list)
{
    more::addType<NoShore> (list, "x_noshore_synth", "No-Shore Semi-Modular", "Sources");
    more::addType<Sorceress> (list, "x_sorceress_drone", "Sorceress Drone-Echo", "Effects");
    more::addType<Dysphony> (list, "x_dysphony_synth", "Dysphony Baukasten", "Sources");
}
} // namespace mod
