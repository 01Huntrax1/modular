/* Zweikanal-Filtereffekt mit Huellkurvenfolger und ein String-Ensemble als Rack-Module (eigene Naeherungen). */
#include "DeviceMore.h"
#include "ModuleFactory.h"

namespace mod
{
namespace
{
using namespace more;
using blocks::Ladder;

// ================================================================ Stereo-Filter mit Huellkurve und LFO
class Mutate : public Panel
{
public:
    Mutate() : Panel ("x_mutator_fx", 732, 232, 3)
    {
        face (0xff2c5260, 0xff1d3a46, true);
        static const char* const id[2][14] = {
            { "byp1", "src1", "mode1", "sens1", "att1", "rel1", "rate1", "wave1", "depth1", "target1", "sweep1", "cut1", "res1", "vca1" },
            { "byp2", "src2", "mode2", "sens2", "att2", "rel2", "rate2", "wave2", "depth2", "target2", "sweep2", "cut2", "res2", "vca2" } };
        static const char* const jid[2][6] = { { "gate1", "cutcv1", "vcacv1", "in1", "out1", "ext1" }, { "gate2", "cutcv2", "vcacv2", "in2", "out2", "ext2" } };
        for (int c = 0; c < 2; ++c)
        {
            const float y = c == 0 ? 112.0f : 182.0f, x = c == 0 ? 248.0f : 470.0f;
            const char* const* n = id[c];
            pByp[c] = sw (n[0], "Effect / Bypass", { "Effect", "Bypass" }, 0, 30, y); pSrc[c] = sw (n[1], "Env Source", { "Int", "Ext" }, 0, 57, y);
            pMode[c] = sw (n[2], "Env / Gate", { "Env", "Gate" }, 0, 83, y);
            auto kb = [this, y] (const char* i, const char* nm, float def, float kx, const char* l) { return k (i, nm, def, kx, y, 32, l, kBlk); };
            pSens[c] = kb (n[3], "Sensitivity", 0.5f, 122, "SENS"); pAtt[c] = kb (n[4], "Attack", 0.15f, 167, "ATTACK"); pRel[c] = kb (n[5], "Release", 0.4f, 214, "RELEASE");
            pRate[c] = kb (n[6], "LFO Rate", c == 0 ? 0.35f : 0.42f, 268, "RATE");
            pWave[c] = rot (n[7], "LFO Waveform", { "Triangle", "Square", "Ramp Up", "Ramp Down" }, 0, 316, y, 32, kBlk); text (316, y - 24.0f, "WAVEFORM", 4);
            pDepth[c] = kb (n[8], "LFO Depth", 0.3f, 368, "DEPTH");
            pTarget[c] = sw (n[9], "LFO Target", { "VCF", "Both", "VCA" }, 0, 488, y);
            pSweep[c] = kb (n[10], "Envelope Sweep", 0.75f, 530, "ENV SWEEP"); pCut[c] = kb (n[11], "Cutoff", 0.4f, 580, "CUT OFF"); pRes[c] = kb (n[12], "Resonance", 0.55f, 626, "RESONANCE");
            pVca[c] = sw (n[13], "VCA In / Out", { "Out", "In" }, 0, 675, y); text (675, y - 18.0f, "VCA", 4);
            iGate[c] = ji (jid[c][0], "Gate", x, 38, "GATE"); iCut[c] = ji (jid[c][1], "Cutoff CV", x + 31, 38, "CUT CV"); iVca[c] = ji (jid[c][2], "VCA CV", x + 62, 38, "VCA CV");
            iIn[c] = ji (jid[c][3], "In", x + 93, 38, "IN"); oOut[c] = jo (jid[c][4], "Out", x + 124, 38, "OUT"); iExt[c] = ji (jid[c][5], "Ext", x + 155, 38, "EXT");
            text (x + 77, 12, c == 0 ? "CHANNEL 1" : "CHANNEL 2", 5);
            led (242, y + 12.0f, 7, kRd); text (167, y - 28.0f, "ENV FOLLOWER", 4); text (316, y - 34.0f, "LFO", 4);
        }
        pLink1 = sw ("linkinv", "Link Polarity", { "Normal", "Invert" }, 0, 450, 112); pLink2 = sw ("link", "Link", { "Out", "In" }, 0, 450, 182);
        text (450, 94, "NORM/INV", 4); text (450, 164, "LINK", 4);
        pSync = sw ("lfosync", "LFO Sync", { "2 > 1", "Off", "1 > 2" }, 1, 420, 147, 9); text (420, 132, "SYNC", 4);
        oPh = jo ("phones", "Phones", 656, 38, "PHONES");
        pVol = k ("volume", "Volume", 0.7f, 710, 116, 28, "VOLUME", kBlk);
        tint (90, 40, "MUTATOR", 14, kWht);
    }
    void prepare (double s) override { Module::prepare (s); reset(); }
    void reset() override { for (auto& h : ch) h = {}; }
    void process (int n) override
    {
        const float sr = (float) sampleRate;
        const bool linked = on (pLink2), invert = on (pLink1);
        const int sync = sel (pSync) - 1;
        for (int i = 0; i < n; ++i)
        {
            float lfo[2];
            bool wrapped[2] = { false, false };
            for (int c = 0; c < 2; ++c)
            {
                const double before = ch[c].ph;
                const float ph = wrapPh (ch[c].ph, 0.05f * std::pow (400.0f, p (pRate[c])) / sr);
                wrapped[c] = ch[c].ph < before;
                const int w = sel (pWave[c]);
                lfo[c] = w == 0 ? 4.0f * std::abs (ph - 0.5f) - 1.0f : (w == 1 ? (ph < 0.5f ? 1.0f : -1.0f) : (w == 2 ? 2.0f * ph - 1.0f : 1.0f - 2.0f * ph));
            }
            if (sync > 0 && wrapped[0]) ch[1].ph = 0.0;
            if (sync < 0 && wrapped[1]) ch[0].ph = 0.0;
            if (linked) lfo[1] = lfo[0];
            if (invert) lfo[1] = -lfo[1];

            float mono = 0.0f;
            for (int c = 0; c < 2; ++c)
            {
                Ch& h = ch[c];
                // Kanal 2 wird von Kanal 1 gespeist, solange nichts gesteckt ist
                const float in = sig (iIn[c], i, c == 1 ? sig (iIn[0], i) : 0.0f);
                const float ext = sig (iExt[c], i);
                const float source = on (pSrc[c]) ? ext : in;
                float target = std::abs (source) * (0.5f + 7.0f * p (pSens[c]));
                const bool gateMode = on (pMode[c]);
                if (gateMode) target = isConnected (iGate[c]) ? (sig (iGate[c], i) > 0.5f ? 1.0f : 0.0f) : (target > 0.5f ? 1.0f : 0.0f);
                else if (isConnected (iGate[c])) target = juce::jmax (target, sig (iGate[c], i));
                target = clampv (target, 0.0f, 1.0f);
                const float tau = target > h.env ? 0.001f + p (pAtt[c]) * p (pAtt[c]) * 0.6f : 0.005f + p (pRel[c]) * p (pRel[c]) * 2.0f;
                h.env += (target - h.env) * (1.0f - std::exp (-1.0f / (tau * sr)));

                const int tgt = sel (pTarget[c]);
                const float l = lfo[c] * p (pDepth[c]);
                const float sweep = (p (pSweep[c]) - 0.5f) * 2.0f;
                const float fc = clampv (30.0f * std::exp2 (p (pCut[c]) * 9.0f + sweep * h.env * 6.0f + (tgt < 2 ? l * 3.0f : 0.0f) + sig (iCut[c], i) * 2.0f), 20.0f, 18000.0f);
                float y = h.flt.process (in + noise.next() * 2.0e-4f, fc, p (pRes[c]) * 1.12f, 1.2f, sampleRate);
                float amp = on (pVca[c]) ? (isConnected (iVca[c]) ? sig (iVca[c], i) : h.env) : 1.0f;
                if (tgt > 0) amp *= clampv (1.0f - p (pDepth[c]) * (0.5f - 0.5f * lfo[c]), 0.0f, 1.0f);
                y = on (pByp[c]) ? in : sat (y * amp * p (pVol) * 1.7f);
                out (oOut[c])[i] = y;
                mono += y * 0.5f;
            }
            out (oPh)[i] = mono;
        }
    }
private:
    struct Ch { double ph = 0.0; float env = 0.0f; Ladder flt; };
    int pByp[2], pSrc[2], pMode[2], pSens[2], pAtt[2], pRel[2], pRate[2], pWave[2], pDepth[2], pTarget[2], pSweep[2], pCut[2], pRes[2], pVca[2];
    int iGate[2], iCut[2], iVca[2], iIn[2], oOut[2], iExt[2], oPh, pLink1, pLink2, pSync, pVol;
    Ch ch[2];
    Noise noise;
};

// ================================================================ String-Ensemble
class Strings : public Panel
{
public:
    Strings() : Panel ("x_solina_str", 638, 232, 3)
    {
        face (0xff2a2b2d, 0xff1a1b1d, true);
        oTrig = jo ("trigout", "Trigger Out", 396, 40, "TRIG", -14); oGate = jo ("gateout", "Gate Out", 433, 40, "GATE", -14);
        iPedal = ji ("pedal", "Expression Pedal", 470, 40, "EXP PEDAL", -14); iPhIn = ji ("phaserin", "Phaser In", 515, 40, "PHASER IN", -14);
        oPhOut = jo ("phaserout", "Phaser Out", 553, 40, "PHASER OUT", -14); oOut = jo ("out", "Audio Out", 606, 40, "OUT", -14);
        text (27, 22, "MIDI (HOST)", 4);
        pTune = k ("tune", "Tune", 0.5f, 66, 91, 30, "TUNE", kSil, kBlk);
        static const char* const id[8] = { "contrabass", "cello", "viola", "violin", "trumpet", "horn", "modulation", "phaser" };
        static const char* const nm[8] = { "CONTRABASS", "CELLO", "VIOLA", "VIOLIN", "TRUMPET", "HORN", "MODULATION", "PHASER" };
        const float x[8] = { 148, 189, 235, 283, 327, 373, 424, 494 };
        const int def[8] = { 0, 0, 0, 1, 0, 0, 1, 0 };
        for (int i = 0; i < 8; ++i)
        {
            pBtn[i] = push (id[i], nm[i], { "Off", "On" }, def[i], x[i], 91, 20, kRd);
            text (x[i], 111, nm[i], 4); led (x[i], 70, 7, kRd, id[i], 1);
        }
        pColor = sw ("color", "Phaser Color", { "Off", "On" }, 0, 527, 93, 9); text (527, 75, "COLOR", 4);
        pRate = k ("rate", "Phaser Rate", 0.35f, 567, 91, 30, "RATE", kSil, kBlk);
        auto slider = [this] (const char* i, const char* name, float d, float x0, float x1)
        {
            const int idx = addParam (ParamInfo::knob (i, name, 0.0f, 1.0f, d));
            a.hfader (i, X (x0), X (x1), X (165), kRd);
            text ((x0 + x1) * 0.5f, 190, name, 5);
            return idx;
        };
        pBassVol = slider ("bassvol", "VOLUME BASS", 0.7f, 36, 122); pCresc = slider ("crescendo", "CRESCENDO", 0.25f, 196, 282);
        pSus = slider ("sustain", "SUSTAIN LENGTH", 0.4f, 355, 441); pVol = slider ("volume", "VOLUME", 0.7f, 512, 598);
        tint (133, 40, "solina", 14, 0xffd8d88a); tint (235, 40, "String Ensemble", 9, 0xffd8d88a);
        led (606, 70, 7, kRd);
    }
    void prepare (double s) override
    {
        Module::prepare (s);
        for (auto& d : dl) d.prepare ((size_t) (0.04 * s) + 8);
        reset();
    }
    void reset() override
    {
        for (auto& v : voice) v = {};
        for (auto& d : dl) d.clear();
        lp = {}; hp = {}; ph = {}; phPh = 0.0; apz = {}; fbz = 0.0f; bassEnv = 0.0f; bassPh = 0.0; bassNote = 48; trigLeft = 0; held = 0; bassLp = bassLp2 = 0.0f;
    }
    void process (int n) override
    {
        if (dl[0].d.empty()) prepare (sampleRate);
        const float sr = (float) sampleRate;
        std::array<MidiEv, 64> events;
        const int numEv = collectMidi (ctx, n, events);
        int ev = 0;
        const float att = 1.0f - std::exp (-1.0f / ((0.004f + p (pCresc) * p (pCresc) * 1.6f) * sr));
        const float rel = decayCoef (0.03f + p (pSus) * p (pSus) * 5.0f, sampleRate);
        const float tune = std::exp2 ((p (pTune) - 0.5f) / 6.0f);
        auto pole = [sr] (float f) { return 1.0f - std::exp (-kTwoPi * f / sr); };
        const float kViola = pole (2200.0f), kViolin = pole (900.0f), kHorn = pole (500.0f), kTrLo = pole (1800.0f), kTrHi = pole (350.0f), kBass = pole (420.0f), kCello = pole (1300.0f);
        for (int i = 0; i < n; ++i)
        {
            while (ev < numEv && events[(size_t) ev].pos <= i)
            {
                const auto& e = events[(size_t) ev++];
                const int type = e.status & 0xF0;
                if (type == 0x90 && e.d2 > 0)
                {
                    Voice& v = voice[(size_t) e.d1];
                    if (! v.on) { v.on = true; if (held++ == 0) trigLeft = (int) (0.005f * sr); }
                }
                else if (type == 0x80 || type == 0x90) { Voice& v = voice[(size_t) e.d1]; if (v.on) { v.on = false; --held; } }
                else if (type == 0xB0 && (e.d1 == 123 || e.d1 == 120)) { for (auto& v : voice) v.on = false; held = 0; }
            }
            // oberes Register: alle Noten gleichzeitig
            float saw = 0.0f, saw2 = 0.0f;
            int lowest = -1;
            for (int note = 24; note < 108; ++note)
            {
                Voice& v = voice[(size_t) note];
                if (v.on) { v.env += (1.0f - v.env) * att; if (lowest < 0) lowest = note; }
                else if (v.env > 0.0f) { v.env *= rel; if (v.env < 1.0e-4f) v.env = 0.0f; }
                if (v.env <= 0.0f) continue;
                const float inc = clampv (kC4Hz * std::exp2 ((float) (note - 60) / 12.0f) * tune / sr, 0.0f, 0.22f);
                const float t = wrapPh (v.ph, inc), t2 = wrapPh (v.ph2, inc * 2.0f);
                saw += (2.0f * t - 1.0f - polyBlep (t, inc)) * v.env;
                saw2 += (2.0f * t2 - 1.0f - polyBlep (t2, inc * 2.0f)) * v.env;
            }
            // Bass: tiefste gehaltene Taste unterhalb des eingestrichenen C
            const bool bassGate = lowest >= 0 && lowest < 60;
            if (bassGate) bassNote = lowest;
            if (bassGate) bassEnv += (1.0f - bassEnv) * att; else bassEnv *= rel;
            const float binc = kC4Hz * std::exp2 ((float) (bassNote - 72) / 12.0f) * tune / sr;
            const float bt = wrapPh (bassPh, binc);
            const float bsaw = (2.0f * bt - 1.0f - polyBlep (bt, binc)) * bassEnv;
            float bass = 0.0f;
            bassLp += kBass * (bsaw - bassLp); bassLp2 += kCello * (bsaw - bassLp2);
            if (on (pBtn[0])) bass += bassLp * 1.3f;
            if (on (pBtn[1])) bass += bassLp2;

            float up = 0.0f;
            lp[0] += kViola * (saw - lp[0]);
            lp[1] += kViolin * (saw2 - lp[1]);
            lp[2] += kHorn * (saw - lp[2]); lp[3] += kHorn * (lp[2] - lp[3]);
            lp[4] += kTrLo * (saw - lp[4]); hp[0] += kTrHi * (lp[4] - hp[0]);
            if (on (pBtn[2])) up += lp[0] * 0.8f;
            if (on (pBtn[3])) up += (saw2 - lp[1]) * 0.7f;
            if (on (pBtn[4])) up += (lp[4] - hp[0]) * 1.1f;
            if (on (pBtn[5])) up += lp[3] * 1.4f;
            const float dry = up * 0.16f;

            // Ensemble: drei Eimerketten mit um 120 Grad versetzter, langsamer und schneller Modulation
            float ens = dry;
            const float slow = wrapPh (ph[0], 0.6 / sr), fast = wrapPh (ph[1], 6.1 / sr);
            float wet = 0.0f;
            for (int d = 0; d < 3; ++d)
            {
                const float off = (float) d / 3.0f;
                const float ms = 7.0f + 2.6f * sine (slow + off) + 0.35f * sine (fast + off);
                dl[(size_t) d].write (dry);
                wet += dl[(size_t) d].read (ms * 0.001f * sr);
            }
            if (on (pBtn[6])) ens = wet * 0.45f;

            // Phaser mit sechs Allpaessen
            const float phIn = isConnected (iPhIn) ? sig (iPhIn, i) : ens;
            const float sweep = sine (wrapPh (phPh, 0.05f * std::pow (100.0f, p (pRate)) / sr));
            float x = phIn + fbz * (on (pColor) ? 0.65f : 0.15f);
            const float tn = std::tan (kPi * clampv (600.0f * std::exp2 (sweep * 2.0f), 30.0f, 0.4f * sr) / sr);
            const float c = (tn - 1.0f) / (tn + 1.0f);
            for (auto& z : apz) { const float y = c * x + z; z = x - c * y; x = y; }
            fbz = clampv (x, -4.0f, 4.0f);
            const float phased = sat (0.6f * (phIn + x));
            out (oPhOut)[i] = phased;
            const float upper = on (pBtn[7]) && ! isConnected (iPhIn) ? phased : ens;
            const float pedal = isConnected (iPedal) ? clampv (sig (iPedal, i), 0.0f, 1.0f) : 1.0f;
            out (oOut)[i] = sat ((upper + bass * p (pBassVol) * 0.45f) * p (pVol) * pedal * 1.3f);
            out (oGate)[i] = held > 0 ? 1.0f : 0.0f;
            out (oTrig)[i] = trigLeft > 0 ? 1.0f : 0.0f;
            if (trigLeft > 0) --trigLeft;
        }
    }
private:
    struct Voice { double ph = 0.0, ph2 = 0.0; float env = 0.0f; bool on = false; };
    int pTune, pBtn[8], pColor, pRate, pBassVol, pCresc, pSus, pVol, oTrig, oGate, iPedal, iPhIn, oPhOut, oOut;
    std::array<Voice, 128> voice;
    std::array<Line, 3> dl;
    std::array<float, 5> lp {};
    std::array<float, 1> hp {};
    std::array<double, 2> ph {};
    std::array<float, 6> apz {};
    double phPh = 0.0, bassPh = 0.0;
    float fbz = 0.0f, bassEnv = 0.0f, bassLp = 0.0f, bassLp2 = 0.0f;
    int bassNote = 48, trigLeft = 0, held = 0;
};
} // namespace

void registerDeviceFxStr (std::vector<ModuleType>& list)
{
    addType<Mutate> (list, "x_mutator_fx", "Mutator Stereo-Filter", "Effects");
    addType<Strings> (list, "x_solina_str", "Solina String Ensemble", "Semi-Modular");
}
} // namespace mod
