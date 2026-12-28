/* Sechs Analog-Synthesizer als Rack-Module (eigene Naeherungen nach Funktionsbeschreibungen). */
#include "DeviceMore.h"
#include "ModuleFactory.h"

namespace mod
{
namespace
{
using namespace more;
using blocks::Ladder;
using blocks::Adsr;
using blocks::Svf;
using blocks::Vco;

inline float envTime (float k) { return 0.001f * std::pow (8000.0f, k); }
inline float hz (float oct, double sr) { return clampv (kC4Hz * std::exp2 (clampv (oct, -8.0f, 8.0f)), 0.5f, 0.45f * (float) sr); }
inline float cutoffHz (float knob, float mod) { return clampv (16.0f * std::exp2 (knob * 10.2f + mod), 10.0f, 20000.0f); }

/** MIDI fuer einstimmige Geraete: letzte, tiefste und hoechste gehaltene Note, Bend und Modulationsrad. */
struct Keys
{
    MonoMidi m;
    float wheel = 0.0f;
    std::array<MidiEv, 64> ev;
    int num = 0, at = 0;
    void reset() { m.reset(); wheel = 0.0f; num = at = 0; }
    void begin (const ProcessContext* ctx, int n) { num = collectMidi (ctx, n, ev); at = 0; }
    /** @return Anzahl neu angeschlagener Noten in diesem Sample. */
    int step (int i)
    {
        int hits = 0;
        while (at < num && ev[(size_t) at].pos <= i)
        {
            const auto& e = ev[(size_t) at++];
            if ((e.status & 0xF0) == 0xB0 && e.d1 == 1) wheel = (float) e.d2 / 127.0f;
            if ((e.status & 0xF0) == 0x90 && e.d2 > 0) { ++hits; lastHit = e.d1; }
            m.handle (e);
        }
        return hits;
    }
    int lastHit = 60;
    int low() const { return m.stack.empty() ? m.note : *std::min_element (m.stack.begin(), m.stack.end()); }
    int high() const { return m.stack.empty() ? m.note : *std::max_element (m.stack.begin(), m.stack.end()); }
    static float oct (int note) { return (float) (note - 60) / 12.0f; }
    float bend() const { return m.bend / 6.0f; }
};

inline float glideCoef (float knob, double sr) { return knob < 0.005f ? 1.0f : 1.0f - std::exp (-1.0f / (knob * knob * 1.2f * (float) sr)); }

// ================================================================ Mono-Synth mit Modulationsmatrix
class ProOne : public Panel
{
public:
    ProOne() : Panel ("x_pro1_synth", 721, 235, 3)
    {
        face (0xff1c1d20, 0xff121316, true);
        static const char* const amt[3] = { "amtenv", "amtoscb", "amtlfo" };
        static const char* const rte[3] = { "rteenv", "rteoscb", "rtelfo" };
        static const char* const amtName[3] = { "Filter-Env Amount", "Osc B Amount", "LFO Amount" };
        const float my[3] = { 68, 130, 195 };
        for (int i = 0; i < 3; ++i)
        {
            pAmt[i] = k (amt[i], amtName[i], i == 2 ? 0.2f : 0.0f, 30, my[i], 30, i == 0 ? "FIL ENV" : (i == 1 ? "OSC B" : "LFO"));
            pRoute[i] = sw (rte[i], "Route", { "Direct", "Wheel" }, i == 2 ? 1 : 0, 70, my[i]);
        }
        static const char* const dst[5] = { "dfreqa", "dpwa", "dfreqb", "dpwb", "dfilt" };
        static const char* const dstName[5] = { "OSC A FREQ", "OSC A PW", "OSC B FREQ", "OSC B PW", "FILTER" };
        const float dy[5] = { 42, 78, 112, 150, 192 };
        for (int i = 0; i < 5; ++i)
        {
            pDest[i] = sw (dst[i], dstName[i], { "Direct", "Off", "Wheel" }, 1, 100, dy[i]);
            text (100, dy[i] + 17.0f, dstName[i], 4);
        }
        box (6, 12, 120, 228); text (58, 7, "MODULATION", 5);
        const float jx[18] = { 143, 178, 210, 244, 279, 313, 348, 383, 418, 452, 487, 520, 553, 587, 620, 650, 683, 704 };
        iWheel = ji ("wheelcv", "Mod Wheel CV", jx[0], 24, "WHL CV"); iCv = ji ("osccv", "Osc CV", jx[1], 24, "OSC CV");
        iClk = ji ("gateclk", "Gate / Clock In", jx[2], 24, "GT/CLK"); iLfoCv = ji ("lfocv", "LFO CV", jx[3], 24, "LFO CV");
        oLfo = jo ("lfoout", "LFO Out", jx[4], 24, "LFO OUT"); oKbd = jo ("kbdcv", "Keyboard CV", jx[5], 24, "KYBD"); oGate = jo ("gateout", "Gate Out", jx[6], 24, "GATE");
        iExt = ji ("ext", "Ext Audio", jx[7], 24, "EXT"); oMixer = jo ("mixer", "Mixer Out", jx[8], 24, "MIXER");
        iCut = ji ("cutcv", "Cutoff CV", jx[9], 24, "CUT CV"); iRes = ji ("rescv", "Reso CV", jx[10], 24, "RES CV");
        iFEnv = ji ("fenvcv", "Filter Env CV", jx[11], 24, "F ENV"); iAEnv = ji ("aenvcv", "Amp Env CV", jx[12], 24, "A ENV");
        oPh = jo ("phones", "Phones", jx[13], 24, "PHONES"); oOut = jo ("out", "Audio Out", jx[14], 24, "OUT");
        pFreqA = k ("freqa", "Osc A Frequency", 0.5f, 148, 70, 30, "FREQUENCY");
        pOctA = rot ("octa", "Osc A Octave", { "0", "1", "2", "3" }, 1, 198, 70, 28, kBlk); text (198, 48, "OCTAVE", 4);
        pSawA = sw ("sawa", "Saw A", { "Off", "On" }, 1, 234, 68); pPulA = sw ("pulsea", "Pulse A", { "Off", "On" }, 0, 254, 68);
        pPwA = k ("pwa", "Pulse Width A", 0.5f, 287, 70, 30, "PULSE WIDTH"); pSync = sw ("sync", "Sync", { "Off", "On" }, 0, 320, 68); text (320, 48, "SYNC", 4);
        text (190, 42, "OSCILLATOR A", 5); box (124, 37, 332, 96);
        pFreqB = k ("freqb", "Osc B Frequency", 0.52f, 148, 130, 30, "FREQUENCY");
        pOctB = rot ("octb", "Osc B Octave", { "0", "1", "2", "3" }, 1, 198, 130, 28, kBlk);
        pSawB = sw ("sawb", "Saw B", { "Off", "On" }, 1, 232, 128); pTriB = sw ("trib", "Triangle B", { "Off", "On" }, 0, 252, 128); pPulB = sw ("pulseb", "Pulse B", { "Off", "On" }, 0, 272, 128);
        pPwB = k ("pwb", "Pulse Width B", 0.5f, 303, 130, 30, "PULSE WIDTH");
        pLoB = sw ("lofreq", "LO Freq B", { "Normal", "Lo" }, 0, 340, 128); pKbB = sw ("kbdb", "Keyboard B", { "Off", "On" }, 1, 370, 128);
        text (340, 110, "LO FRQ", 4); text (370, 110, "KYBD", 4); text (230, 102, "OSCILLATOR B", 5);
        pLevA = k ("mixa", "Mix Osc A", 0.7f, 356, 70, 28, "OSC A"); pLevB = k ("mixb", "Mix Osc B", 0.5f, 392, 70, 28, "OSC B"); pLevN = k ("mixn", "Noise / Ext", 0.0f, 428, 70, 28, "NOISE/EXT");
        pGlide = k ("glide", "Glide Rate", 0.0f, 410, 130, 30, "GLIDE"); pGlideAuto = sw ("glauto", "Glide Auto", { "Normal", "Auto" }, 0, 444, 128);
        pCut = k ("cutoff", "Cutoff", 0.6f, 493, 70, 30, "CUTOFF"); pRes = k ("reso", "Resonance", 0.25f, 540, 70, 30, "RESONANCE");
        pEnvAmt = k ("envamt", "Envelope Amount", 0.45f, 588, 70, 30, "ENV AMT"); pKbd = k ("kbdamt", "Keyboard Amount", 0.3f, 635, 70, 30, "KBD AMT");
        static const char* const fid[4] = { "fa", "fd", "fs", "fr" };
        static const char* const aid[4] = { "aa", "ad", "as", "ar" };
        static const char* const en[4] = { "ATTACK", "DECAY", "SUSTAIN", "RELEASE" };
        const float fdef[4] = { 0.05f, 0.45f, 0.3f, 0.3f }, adef[4] = { 0.02f, 0.4f, 0.8f, 0.3f };
        for (int i = 0; i < 4; ++i)
        {
            pF[i] = k (fid[i], "Filter Env", fdef[i], 493 + 47.0f * (float) i, 128, 26, en[i]);
            pA[i] = k (aid[i], "Amp Env", adef[i], 493 + 47.0f * (float) i, 196, 26, en[i]);
        }
        text (565, 42, "FILTER", 5); text (565, 170, "AMPLIFIER", 5); box (466, 37, 658, 160); box (466, 165, 658, 228);
        pRate = k ("rate", "LFO / Clock Frequency", 0.4f, 148, 197, 30, "FREQUENCY");
        pLSaw = sw ("lfosaw", "LFO Saw", { "Off", "On" }, 0, 200, 197); pLTri = sw ("lfotri", "LFO Triangle", { "Off", "On" }, 1, 222, 197); pLPul = sw ("lfopulse", "LFO Square", { "Off", "On" }, 0, 244, 197);
        text (185, 170, "LFO / CLOCK", 5);
        pSeq = sw ("seq", "Sequence", { "Seq 2", "Off", "Seq 1" }, 1, 292, 197); pRec = sw ("record", "Record / Play", { "Play", "Off", "Record" }, 1, 326, 197);
        text (309, 170, "SEQUENCER", 5);
        pArp = sw ("arp", "Arpeggiator", { "Up/Down", "Off", "Up" }, 1, 362, 197); text (362, 170, "ARP", 5);
        pPoly = sw ("poly", "Poly / Mono", { "Mono", "Poly (2)" }, 0, 394, 197); pRetrig = sw ("retrig", "Retrig", { "Normal", "Retrig" }, 1, 416, 197);
        pRepeat = sw ("repeat", "Repeat / Ext", { "Normal", "Repeat" }, 0, 436, 197); pDrone = sw ("drone", "Drone", { "Off", "On" }, 0, 454, 197);
        text (428, 170, "MODE", 5);
        pTune = k ("tune", "Master Tune", 0.5f, 690, 128, 28, "MASTER TUNE"); pVol = k ("volume", "Volume", 0.7f, 690, 198, 30, "VOLUME");
        tint (58, 20, "PRO-1", 8, kWht);
    }
    void prepare (double s) override { Module::prepare (s); reset(); }
    void reset() override
    {
        keys.reset(); va.reset(); vb.reset(); flt.reset(); fe.reset(); ae.reset(); clk = {}; lfoPh = 0.0; pitchA = pitchB = 0.0f;
        arpPos = 0; arpDir = 1; seqPos = 0; arpNote = 60; retrigGap = 0;
    }
    void process (int n) override
    {
        const float sr = (float) sampleRate;
        keys.begin (ctx, n);
        const int arp = sel (pArp) - 1, seqSel = sel (pSeq) - 1, rec = sel (pRec) - 1;
        const int bank = seqSel < 0 ? 1 : 0;
        const bool playing = rec < 0 && seqSel != 0, recording = rec > 0 && seqSel != 0, poly = on (pPoly);
        const float rate = 0.1f * std::pow (300.0f, p (pRate));
        if (! recording) wasRecording = false;
        else if (! wasRecording) { seqLen[bank] = 0; wasRecording = true; }
        for (int i = 0; i < n; ++i)
        {
            const int hits = keys.step (i);
            if (hits > 0 && recording && seqLen[bank] < 64) seq[bank][seqLen[bank]++] = keys.lastHit;
            const float lph = wrapPh (lfoPh, rate / sr);
            float lfo = 0.0f;
            if (on (pLSaw)) lfo += 2.0f * lph - 1.0f;
            if (on (pLTri)) lfo += 4.0f * std::abs (lph - 0.5f) - 1.0f;
            if (on (pLPul)) lfo += lph < 0.5f ? 1.0f : -1.0f;
            lfo += sig (iLfoCv, i);
            const bool ext = isConnected (iClk);
            const bool clockHigh = ext ? sig (iClk, i) > 0.5f : lph < 0.5f;
            const bool tick = clk.rising (clockHigh ? 1.0f : 0.0f);

            int note = keys.m.note;
            bool gate = keys.m.gate || (ext && ! on (pRepeat) && arp == 0 && ! playing && sig (iClk, i) > 0.5f);
            if (arp != 0 && keys.m.gate)
            {
                if (tick)
                {
                    std::array<int, 32> held {};
                    int cnt = 0;
                    for (int v : keys.m.stack) if (cnt < 32) held[(size_t) cnt++] = v;
                    std::sort (held.begin(), held.begin() + cnt);
                    if (cnt > 0)
                    {
                        if (arp > 0) arpPos = (arpPos + 1) % cnt;
                        else
                        {
                            arpPos += arpDir;
                            if (arpPos >= cnt - 1) { arpPos = cnt - 1; arpDir = -1; }
                            else if (arpPos <= 0) { arpPos = 0; arpDir = 1; }
                        }
                        arpNote = held[(size_t) clampv (arpPos, 0, cnt - 1)];
                    }
                }
                note = arpNote; gate = clockHigh;
            }
            else if (playing && seqLen[bank] > 0)
            {
                if (tick) seqPos = (seqPos + 1) % seqLen[bank];
                note = seq[bank][seqPos % seqLen[bank]] + (keys.m.gate ? keys.m.note - 60 : 0);
                gate = clockHigh;
            }
            if (on (pRepeat)) gate = clockHigh && (keys.m.gate || ext);
            if (hits > 0 && on (pRetrig) && keys.m.gate && arp == 0) retrigGap = (int) (0.002f * sr);
            if (retrigGap > 0) { --retrigGap; gate = false; }
            if (on (pDrone)) gate = true;

            const float kbdOct = Keys::oct (poly ? keys.high() : note) + keys.bend() + sig (iCv, i);
            const float kbdOctB = poly ? Keys::oct (keys.low()) + keys.bend() + sig (iCv, i) : kbdOct;
            const float gk = (on (pGlideAuto) && keys.m.stack.size() < 2) ? 1.0f : glideCoef (p (pGlide), sampleRate);
            pitchA += (kbdOct - pitchA) * gk; pitchB += (kbdOctB - pitchB) * gk;

            const float g = gate ? 1.0f : 0.0f;
            const float fenv = isConnected (iFEnv) ? sig (iFEnv, i) : fe.process (g, envTime (p (pF[0])), envTime (p (pF[1])), p (pF[2]), envTime (p (pF[3])), 0.0f, sampleRate);
            const float aenv = isConnected (iAEnv) ? sig (iAEnv, i) : ae.process (g, envTime (p (pA[0])), envTime (p (pA[1])), p (pA[2]), envTime (p (pA[3])), 0.0f, sampleRate);

            // Modulationsmatrix: drei Quellen, je Direkt- oder Modwheel-Bus
            const float wheel = clampv (keys.wheel + sig (iWheel, i), 0.0f, 1.0f);
            float bus[2] = { 0.0f, 0.0f };
            bus[sel (pRoute[0])] += fenv * p (pAmt[0]);
            bus[sel (pRoute[1])] += lastB * p (pAmt[1]);
            bus[sel (pRoute[2])] += lfo * p (pAmt[2]) * 0.5f;
            bus[1] *= wheel;
            auto dest = [&] (int d) { const int s = sel (pDest[d]); return s == 1 ? 0.0f : bus[s == 0 ? 0 : 1]; };

            const float tune = (p (pTune) - 0.5f) / 6.0f;
            const float octA = pitchA + (float) (sel (pOctA) - 1) + (p (pFreqA) - 0.5f) / 6.0f * 7.0f * 0.3f + tune + dest (0) * 2.0f;
            float octB = (on (pKbB) ? pitchB : 0.0f) + (float) (sel (pOctB) - 1) + (p (pFreqB) - 0.5f) * 0.6f + tune + dest (2) * 2.0f;
            if (on (pLoB)) octB -= 8.0f;
            float sn, tr, sw_, pu;
            vb.tick (on (pLoB) ? clampv (kC4Hz * std::exp2 (octB), 0.05f, 50.0f) : hz (octB, sampleRate), sampleRate, clampv (p (pPwB) + dest (3) * 0.5f, 0.05f, 0.95f), false, sn, tr, sw_, pu);
            float b = 0.0f;
            if (on (pSawB)) b += sw_;
            if (on (pTriB)) b += tr;
            if (on (pPulB)) b += pu;
            lastB = b * 0.5f;
            const bool syncNow = on (pSync) && vb.wrapped;
            va.tick (hz (octA, sampleRate), sampleRate, clampv (p (pPwA) + dest (1) * 0.5f, 0.05f, 0.95f), syncNow, sn, tr, sw_, pu);
            float a = 0.0f;
            if (on (pSawA)) a += sw_;
            if (on (pPulA)) a += pu;

            const float nz = isConnected (iExt) ? sig (iExt, i) : noise.next();
            const float mix = a * p (pLevA) * 0.45f + b * p (pLevB) * 0.45f + nz * p (pLevN) * 0.5f;
            const float fc = cutoffHz (p (pCut), fenv * p (pEnvAmt) * 7.0f + pitchA * p (pKbd) + dest (4) * 4.0f + sig (iCut, i) * 2.0f);
            const float res = clampv (p (pRes) * 1.1f + sig (iRes, i), 0.0f, 1.12f);
            const float y = sat (flt.process (mix + noise.next() * 1.0e-4f, fc, res, 1.1f, sampleRate) * aenv * p (pVol) * 1.4f);

            out (oOut)[i] = y; out (oPh)[i] = y; out (oMixer)[i] = mix;
            out (oLfo)[i] = lfo; out (oKbd)[i] = pitchA; out (oGate)[i] = g;
        }
    }
private:
    int pAmt[3], pRoute[3], pDest[5], pFreqA, pOctA, pSawA, pPulA, pPwA, pSync, pFreqB, pOctB, pSawB, pTriB, pPulB, pPwB, pLoB, pKbB,
        pLevA, pLevB, pLevN, pGlide, pGlideAuto, pCut, pRes, pEnvAmt, pKbd, pF[4], pA[4], pRate, pLSaw, pLTri, pLPul, pSeq, pRec, pArp,
        pPoly, pRetrig, pRepeat, pDrone, pTune, pVol;
    int iWheel, iCv, iClk, iLfoCv, oLfo, oKbd, oGate, iExt, oMixer, iCut, iRes, iFEnv, iAEnv, oPh, oOut;
    Keys keys;
    Vco va, vb;
    Ladder flt;
    Adsr fe, ae;
    EdgeDetector clk;
    Noise noise;
    double lfoPh = 0.0;
    float pitchA = 0.0f, pitchB = 0.0f, lastB = 0.0f;
    int arpPos = 0, arpDir = 1, arpNote = 60, seqPos = 0, retrigGap = 0;
    int seq[2][64] = { { 48, 60, 55, 60, 51, 63, 58, 60 }, { 36, 36, 48, 36, 39, 36, 46, 48 } };
    int seqLen[2] = { 8, 8 };
    bool wasRecording = false;
};

// ================================================================ 8-stimmiger Poly-Synth
class ProPoly : public Panel
{
public:
    ProPoly() : Panel ("x_pro800_synth", 733, 232, 3)
    {
        face (0xff232428, 0xff151619, true);
        a.display (X (28), X (26), X (142), X (60));
        for (int d = 0; d < 10; ++d)
        {
            const float x = d == 9 ? 69.0f : 36.0f + 33.0f * (float) (d % 3), y = 82.0f + 28.0f * (float) (d / 3);
            box (x - 9, y - 9, x + 9, y + 9);
            text (x, y, juce::String (d == 9 ? 0 : d + 1).toRawUTF8(), 7);
        }
        text (70, 197, "PROGRAM = DAW", 4);
        pSrc = sw ("syncsrc", "Sync Source", { "Intern", "Host", "Sync In" }, 0, 160, 118, 12); text (160, 100, "SYNC SRC", 4);
        pSeqOn = sw ("seqplay", "Sequencer", { "Off", "Seq 1", "Seq 2" }, 0, 160, 165, 12); text (160, 147, "SEQ", 4);
        pRec = sw ("rec", "Record", { "Off", "Rec" }, 0, 186, 118, 12); text (186, 100, "REC", 4);
        pArp = sw ("arp", "Arpeggiator", { "Off", "Up", "Up/Down", "Random" }, 0, 186, 165, 12); text (186, 147, "ARP", 4);
        pTempo = k ("tempo", "Clock Tempo", 0.45f, 172, 205, 22, "TEMPO");
        auto ko = [this] (const char* id, const char* name, float def, float x, float y, const char* label) { return k (id, name, def, x, y, 26, label); };
        pFreqA = ko ("freqa", "Osc A Frequency", 0.5f, 240, 40, "FREQUENCY");
        pSync = sw ("sync", "Sync", { "Off", "On" }, 0, 282, 40); text (282, 22, "SYNC", 4);
        pSawA = sw ("sawa", "Saw A", { "Off", "On" }, 1, 316, 40); pTriA = sw ("tria", "Triangle A", { "Off", "On" }, 0, 341, 40); pPulA = sw ("pulsea", "Pulse A", { "Off", "On" }, 0, 366, 40);
        pPwA = ko ("pwa", "Pulse Width A", 0.5f, 400, 40, "PW"); pLevA = ko ("levela", "Level A", 0.7f, 437, 40, "LEVEL");
        pFreqB = ko ("freqb", "Osc B Frequency", 0.5f, 240, 93, "FREQUENCY"); pFine = ko ("fine", "Osc B Fine", 0.56f, 284, 93, "FINE");
        pSawB = sw ("sawb", "Saw B", { "Off", "On" }, 1, 316, 93); pTriB = sw ("trib", "Triangle B", { "Off", "On" }, 0, 341, 93); pPulB = sw ("pulseb", "Pulse B", { "Off", "On" }, 0, 366, 93);
        pPwB = ko ("pwb", "Pulse Width B", 0.5f, 400, 93, "PW"); pLevB = ko ("levelb", "Level B", 0.6f, 437, 93, "LEVEL");
        pPmEnv = ko ("pmenv", "Poly-Mod Filter Env", 0.0f, 240, 145, "FIL ENV"); pPmB = ko ("pmoscb", "Poly-Mod Osc B", 0.0f, 284, 145, "OSC B");
        pPmF = sw ("pmfreqa", "Poly-Mod Freq A", { "Off", "On" }, 0, 328, 145); pPmC = sw ("pmfilter", "Poly-Mod Filter", { "Off", "On" }, 0, 356, 145);
        pUni = sw ("unison", "Unison Track", { "Off", "On" }, 0, 400, 145);
        text (328, 127, "FREQ A", 4); text (356, 127, "FILT", 4); text (400, 127, "UNISON", 4);
        pLfoF = ko ("lfofreq", "LFO Frequency", 0.4f, 240, 197, "FREQUENCY");
        pLfoS = sw ("lfoshape", "LFO Shape", { "Triangle", "Square" }, 0, 276, 197);
        pLfoA = ko ("lfoamt", "LFO Initial Amount", 0.0f, 306, 197, "AMOUNT");
        pLfoFr = sw ("lfofreqab", "LFO to Freq A-B", { "Off", "On" }, 1, 346, 197); pLfoPw = sw ("lfopw", "LFO to PW", { "Off", "On" }, 0, 374, 197); pLfoFl = sw ("lfofilt", "LFO to Filter", { "Off", "On" }, 0, 402, 197);
        text (346, 179, "FREQ", 4); text (374, 179, "PW", 4); text (402, 179, "FILT", 4);
        pNoise = ko ("noise", "Noise", 0.0f, 437, 145, "NOISE"); pGlide = ko ("glide", "Glide", 0.0f, 437, 197, "GLIDE");
        pCut = ko ("cutoff", "Cutoff", 0.55f, 494, 93, "CUTOFF"); pRes = ko ("reso", "Resonance", 0.2f, 537, 93, "RESO");
        pEnvAmt = k ("envamt", "Envelope Amount", 0.7f, 578, 93, 26, "ENV AMT");
        pKbd = sw ("keyboard", "Keyboard Tracking", { "Off", "1/2", "Full" }, 1, 622, 93, 14); text (622, 72, "KBD", 4);
        static const char* const fid[4] = { "fa", "fd", "fs", "fr" };
        static const char* const aid[4] = { "aa", "ad", "as", "ar" };
        static const char* const en[4] = { "ATTACK", "DECAY", "SUSTAIN", "RELEASE" };
        const float fdef[4] = { 0.05f, 0.5f, 0.25f, 0.4f }, adef[4] = { 0.05f, 0.4f, 0.8f, 0.35f };
        for (int i = 0; i < 4; ++i)
        {
            pF[i] = ko (fid[i], "Filter Env", fdef[i], 494 + 43.0f * (float) i, 145, en[i]);
            pA[i] = ko (aid[i], "Amp Env", adef[i], 494 + 43.0f * (float) i, 197, en[i]);
        }
        iSync = ji ("syncin", "Sync In", 500, 42, "SYNC IN"); iCut = ji ("filtercv", "Filter CV In", 533, 42, "FILT CV");
        oPh = jo ("phones", "Phones", 566, 42, "PHONES"); oOut = jo ("out", "Audio Out", 598, 42, "OUT");
        text (560, 13, "ANALOG 8-VOICE", 5);
        pTune = k ("tune", "Master Tune", 0.5f, 703, 93, 28, "MASTER TUNE"); pVol = k ("volume", "Volume", 0.7f, 703, 197, 28, "VOLUME");
        box (212, 16, 457, 66); box (212, 69, 457, 119); box (212, 122, 418, 170); box (212, 173, 418, 222); box (470, 69, 646, 170); box (470, 173, 646, 222);
        tint (84, 14, "PRO-800", 9, kWht);
    }
    juce::String displayText() const override { return "P800  " + juce::String (active) + "/8"; }
    void prepare (double s) override { Module::prepare (s); reset(); }
    void reset() override
    {
        for (auto& v : voice) v = {};
        held.clear(); held.reserve (128); latch = {}; lfoPh = 0.0; acc = 1.0; arpPos = seqPos = 0; arpDir = 1; wheel = 0.0f; bend = 0.0f; age = 0; active = 0;
        stepNote = -1; unisonOn = false;
    }
    void process (int n) override
    {
        const float sr = (float) sampleRate;
        std::array<MidiEv, 64> events;
        const int numEv = collectMidi (ctx, n, events);
        int ev = 0;
        const int arp = sel (pArp), src = sel (pSrc), seqSel = sel (pSeqOn);
        const bool recording = on (pRec) && seqSel > 0, uni = on (pUni);
        const int bank = seqSel == 2 ? 1 : 0;
        if (! recording) wasRecording = false;
        else if (! wasRecording) { seqLen[bank] = 0; wasRecording = true; }
        if (uni != unisonOn) { unisonOn = uni; for (auto& v : voice) v.gate = false; }
        const bool clocked = arp > 0 || (seqSel > 0 && ! recording);
        if (clocked != wasClocked) { wasClocked = clocked; for (auto& v : voice) v.gate = false; stepNote = -1; }
        double stepHz = 1.0 + 15.0 * (double) (p (pTempo) * p (pTempo));
        if (src == 1 && ctx != nullptr) stepHz = ctx->bpm / 60.0 * 4.0;
        const float lfoHz = 0.08f * std::pow (250.0f, p (pLfoF));
        for (int i = 0; i < n; ++i)
        {
            while (ev < numEv && events[(size_t) ev].pos <= i)
            {
                const auto& e = events[(size_t) ev++];
                const int type = e.status & 0xF0;
                if (type == 0x90 && e.d2 > 0)
                {
                    held.erase (std::remove (held.begin(), held.end(), (int) e.d1), held.end());
                    if (held.size() < 128) held.push_back (e.d1);
                    if (recording && seqLen[bank] < 64) seq[bank][seqLen[bank]++] = e.d1;
                    if (! clocked) noteOn (e.d1, (float) e.d2 / 127.0f, uni);
                }
                else if (type == 0x80 || type == 0x90)
                {
                    held.erase (std::remove (held.begin(), held.end(), (int) e.d1), held.end());
                    if (! clocked) noteOff (e.d1, uni);
                }
                else if (type == 0xE0) bend = ((float) (e.d1 | (e.d2 << 7)) - 8192.0f) / 8192.0f / 6.0f;
                else if (type == 0xB0 && e.d1 == 1) wheel = (float) e.d2 / 127.0f;
                else if (type == 0xB0 && (e.d1 == 123 || e.d1 == 120)) { held.clear(); for (auto& v : voice) v.gate = false; }
            }
            if (clocked)
            {
                bool fire = false;
                if (src == 2) fire = latch.rising (sig (iSync, i));
                else if (src == 0 || (ctx != nullptr && ctx->hostPlaying)) { acc += stepHz / sr; if (acc >= 1.0) { acc -= std::floor (acc); fire = true; } }
                if (src == 2) acc = 0.0; else if (fire) sinceStep = 0;
                if (fire)
                {
                    if (stepNote >= 0) noteOff (stepNote, uni);
                    stepNote = -1;
                    if (arp > 0 && ! held.empty())
                    {
                        std::array<int, 32> s {};
                        int cnt = 0;
                        for (int v : held) if (cnt < 32) s[(size_t) cnt++] = v;
                        std::sort (s.begin(), s.begin() + cnt);
                        if (arp == 1) arpPos = (arpPos + 1) % cnt;
                        else if (arp == 3) arpPos = clampv ((int) ((noise.next() * 0.5f + 0.5f) * (float) cnt), 0, cnt - 1);
                        else { arpPos += arpDir; if (arpPos >= cnt - 1) { arpPos = cnt - 1; arpDir = -1; } else if (arpPos <= 0) { arpPos = 0; arpDir = 1; } }
                        stepNote = s[(size_t) clampv (arpPos, 0, cnt - 1)];
                    }
                    else if (arp == 0 && seqSel > 0 && seqLen[bank] > 0)
                    {
                        seqPos = (seqPos + 1) % seqLen[bank];
                        stepNote = seq[bank][seqPos] + (held.empty() ? 0 : held.back() - 60);
                        stepNote = clampv (stepNote, 0, 127);
                    }
                    if (stepNote >= 0) noteOn (stepNote, 0.8f, uni);
                }
                else if (stepNote >= 0 && ++sinceStep > (int) (0.6 * (double) sr / std::max (0.5, stepHz))) { noteOff (stepNote, uni); stepNote = -1; }
            }

            const float lph = wrapPh (lfoPh, lfoHz / sr);
            const float lfo = on (pLfoS) ? (lph < 0.5f ? 1.0f : -1.0f) : 4.0f * std::abs (lph - 0.5f) - 1.0f;
            const float lfoAmt = clampv (p (pLfoA) + wheel, 0.0f, 1.0f) * lfo;
            const float tune = (p (pTune) - 0.5f) / 6.0f + bend;
            const float offA = std::round ((p (pFreqA) - 0.5f) * 48.0f) / 12.0f + tune + (on (pLfoFr) ? lfoAmt * 0.3f : 0.0f);
            const float offB = std::round ((p (pFreqB) - 0.5f) * 48.0f) / 12.0f + (p (pFine) - 0.5f) / 6.0f + tune + (on (pLfoFr) ? lfoAmt * 0.3f : 0.0f);
            const float pwm = on (pLfoPw) ? lfoAmt * 0.45f : 0.0f;
            const float gk = glideCoef (p (pGlide), sampleRate);
            const int kbd = sel (pKbd);
            const float fa = envTime (p (pF[0])), fd = envTime (p (pF[1])), fr = envTime (p (pF[3]));
            const float aa = envTime (p (pA[0])), ad = envTime (p (pA[1])), ar = envTime (p (pA[3]));
            float sum = 0.0f;
            int count = 0;
            for (auto& v : voice)
            {
                if (! v.gate && v.ae.v <= 0.0f && v.ae.st == Adsr::St::Idle) continue;
                ++count;
                const float g = v.gate && v.retrig == 0 ? 1.0f : 0.0f;
                if (v.retrig > 0) --v.retrig;
                const float fenv = v.fe.process (g, fa, fd, p (pF[2]), fr, 0.0f, sampleRate);
                const float aenv = v.ae.process (g, aa, ad, p (pA[2]), ar, 0.0f, sampleRate);
                v.pitch += (v.target - v.pitch) * gk;
                float sn, tr, sw_, pu;
                v.b.tick (hz (v.pitch + offB + v.detune, sampleRate), sampleRate, clampv (p (pPwB) + pwm, 0.05f, 0.95f), false, sn, tr, sw_, pu);
                float b = 0.0f;
                if (on (pSawB)) b += sw_;
                if (on (pTriB)) b += tr;
                if (on (pPulB)) b += pu;
                const float polyMod = fenv * p (pPmEnv) + b * 0.5f * p (pPmB);
                v.a.tick (hz (v.pitch + offA + v.detune + (on (pPmF) ? polyMod * 2.0f : 0.0f), sampleRate), sampleRate, clampv (p (pPwA) + pwm, 0.05f, 0.95f), on (pSync) && v.b.wrapped, sn, tr, sw_, pu);
                float au = 0.0f;
                if (on (pSawA)) au += sw_;
                if (on (pTriA)) au += tr;
                if (on (pPulA)) au += pu;
                const float mix = au * p (pLevA) * 0.4f + b * p (pLevB) * 0.4f + noise.next() * (p (pNoise) * 0.5f + 1.0e-4f);
                const float mod = fenv * p (pEnvAmt) * 7.0f + (kbd == 0 ? 0.0f : v.pitch * (kbd == 1 ? 0.5f : 1.0f)) + (on (pLfoFl) ? lfoAmt * 3.0f : 0.0f)
                                  + (on (pPmC) ? polyMod * 4.0f : 0.0f) + sig (iCut, i) * 2.0f;
                sum += v.flt.process (mix, cutoffHz (p (pCut), mod), p (pRes) * 1.1f, 1.0f, sampleRate) * aenv * (0.5f + 0.5f * v.vel);
            }
            active = count;
            const float y = sat (sum * p (pVol) * (uni ? 0.28f : 0.55f));
            out (oOut)[i] = y; out (oPh)[i] = y;
        }
    }
private:
    struct Voice
    {
        Vco a, b;
        Ladder flt;
        Adsr fe, ae;
        int note = -1, retrig = 0;
        bool gate = false;
        long long stamp = 0;
        float pitch = 0.0f, target = 0.0f, vel = 0.8f, detune = 0.0f;
    };
    void start (Voice& v, int note, float vel)
    {
        if (v.gate) v.retrig = 64;
        v.note = note; v.gate = true; v.vel = vel; v.stamp = ++age;
        v.target = (float) (note - 60) / 12.0f;
    }
    void noteOn (int note, float vel, bool uni)
    {
        if (uni)
        {
            for (int k_ = 0; k_ < 8; ++k_) { voice[(size_t) k_].detune = ((float) k_ - 3.5f) * 0.0022f; start (voice[(size_t) k_], note, vel); }
            return;
        }
        // freie Stimme, sonst die am laengsten klingende
        Voice* best = nullptr;
        for (auto& v : voice) if (! v.gate && (best == nullptr || v.stamp < best->stamp)) best = &v;
        if (best == nullptr) for (auto& v : voice) if (best == nullptr || v.stamp < best->stamp) best = &v;
        best->detune = 0.0f;
        start (*best, note, vel);
    }
    void noteOff (int note, bool uni)
    {
        if (uni && ! held.empty() && ! wasClocked) { for (auto& v : voice) v.target = (float) (held.back() - 60) / 12.0f; return; }
        for (auto& v : voice) if (v.note == note || uni) v.gate = false;
    }
    int pSrc, pSeqOn, pRec, pArp, pTempo, pFreqA, pSync, pSawA, pTriA, pPulA, pPwA, pLevA, pFreqB, pFine, pSawB, pTriB, pPulB, pPwB, pLevB,
        pPmEnv, pPmB, pPmF, pPmC, pUni, pLfoF, pLfoS, pLfoA, pLfoFr, pLfoPw, pLfoFl, pNoise, pGlide, pCut, pRes, pEnvAmt, pKbd, pF[4], pA[4], pTune, pVol;
    int iSync, iCut, oPh, oOut;
    std::array<Voice, 8> voice;
    std::vector<int> held;
    EdgeDetector latch;
    Noise noise;
    double lfoPh = 0.0, acc = 1.0;
    int arpPos = 0, arpDir = 1, seqPos = 0, stepNote = -1, sinceStep = 0, active = 0;
    int seq[2][64] = { { 48, 55, 60, 63, 67, 63, 60, 55 }, { 60, 64, 67, 71, 72, 71, 67, 64 } };
    int seqLen[2] = { 8, 8 };
    bool wasRecording = false, wasClocked = false, unisonOn = false;
    float wheel = 0.0f, bend = 0.0f;
    long long age = 0;
};

// ================================================================ Duophoner Synth mit Schiebereglern
class DuoCat : public Panel
{
public:
    DuoCat() : Panel ("x_cat_synth", 640, 232, 3)
    {
        face (0xff55575e, 0xff3c3e44, true);
        pBend = fader ("bend", "Pitch Bend", 0.5f, 16, 165, 212, kRd); text (16, 222, "BEND", 4);
        pOct = sw ("octave", "Octave Shift", { "-2", "0", "+1" }, 1, 45, 188, 16); text (45, 222, "OCTAVE", 4);
        pGlide = fader ("glide", "Glide", 0.0f, 72, 165, 212, kRd); text (72, 222, "GLIDE", 4);
        pLfoF = fader ("lfofreq", "LFO Frequency", 0.45f, 101, 165, 212, kRd); text (101, 222, "LFO FREQ", 4);
        pFine = k ("fine", "Fine Tune", 0.5f, 163, 38, 28, "FINE"); pCoarse = k ("coarse", "Coarse Frequency", 0.5f, 210, 38, 28, "COARSE");
        pKbd = sw ("kbdctl", "Keyboard Control", { "Mono", "Off", "Poly" }, 2, 246, 40, 12); text (246, 16, "KBD CTL", 4);
        const juce::StringArray m1 { "S+H", "Square", "Sine" }, m2 { "DC", "Env", "VCO 2" };
        pM1a = sw ("mod1a", "VCO 1 FM Source", m1, 2, 163, 85); pM1b = sw ("mod1b", "VCO 1 PWM Source", m2, 0, 210, 85);
        pD1a = k ("fm1", "VCO 1 FM Depth", 0.0f, 163, 118, 24, "FM"); pD1b = k ("pwmd", "VCO 1 PWM Depth", 0.0f, 210, 118, 24, "PWM");
        pPw = k ("pw", "Pulse Width", 0.5f, 246, 118, 24, "WIDTH");
        static const char* const id1[4] = { "sub1", "saw1", "tri1", "pulse1" };
        static const char* const n1[4] = { "SUB", "SAW", "TRI", "PUL" };
        const float x1[4] = { 163, 189, 213, 238 }, d1[4] = { 0.0f, 0.7f, 0.0f, 0.0f };
        for (int i = 0; i < 4; ++i) { p1[i] = fader (id1[i], n1[i], d1[i], x1[i], 162, 212, kWht); text (x1[i], 221, n1[i], 4); }
        pFine2 = k ("fine2", "VCO 2 Tune", 0.53f, 298, 38, 28, "FINE TUNE");
        pSync = sw ("sync", "Sync", { "Mode B", "Off", "Mode A" }, 1, 348, 40, 12); text (348, 16, "SYNC", 4);
        pM2a = sw ("mod2a", "VCO 2 FM Source", m1, 2, 298, 85); pM2b = sw ("mod2b", "VCO 2 Mod Source", m2, 1, 348, 85);
        pD2a = k ("fm2", "VCO 2 FM Depth", 0.0f, 298, 118, 24, "FM"); pD2b = k ("mod2", "VCO 2 Mod Depth", 0.0f, 348, 118, 24, "MOD");
        static const char* const id2[3] = { "sub2", "square2", "saw2" };
        static const char* const n2[3] = { "SUB", "SQR", "SAW" };
        const float x2[3] = { 294, 322, 350 }, d2[3] = { 0.0f, 0.0f, 0.5f };
        for (int i = 0; i < 3; ++i) { p2[i] = fader (id2[i], n2[i], d2[i], x2[i], 162, 212, kWht); text (x2[i], 221, n2[i], 4); }
        pAud = sw ("vco1audio", "VCO 1 to VCF", { "Off", "On" }, 0, 396, 38, 12); text (396, 14, "VCO1 AUDIO", 4);
        pTrack = k ("vcfkbd", "VCF Keyboard", 0.3f, 432, 38, 28, "KBD");
        pFm1 = sw ("vcfm1", "VCF Mod Source", m1, 2, 396, 85); pFm2 = sw ("vcfm2", "VCF Env Source", { "AR", "ADSR", "VCO 1" }, 1, 432, 85);
        pFd1 = k ("vcfd1", "VCF LFO Depth", 0.0f, 396, 118, 24, "MOD"); pFd2 = k ("vcfd2", "VCF Env Depth", 0.5f, 432, 118, 24, "ENV");
        pFc = fader ("fc", "Filter Cutoff", 0.5f, 396, 162, 212, kRd); pQ = fader ("q", "Resonance", 0.2f, 432, 162, 212, kRd);
        text (396, 221, "Fc", 5); text (432, 221, "Q", 5);
        i1cv = ji ("vco1cv", "VCO 1 CV", 468, 30, "VCO1 CV"); iGate = ji ("gate", "Gate", 492, 30, "GATE"); iKb = ji ("kbcv", "KB CV", 518, 30, "KB CV");
        oGate = jo ("gateout", "Gate Out", 543, 30, "GATE"); oAdsr = jo ("adsrout", "ADSR Out", 567, 30, "ADSR"); oAr = jo ("arout", "AR Out", 591, 30, "AR");
        i2cv = ji ("vco2cv", "VCO 2 CV", 468, 62, "VCO2 CV"); iFc = ji ("vcfcv", "VCF Fc CV", 492, 62, "VCF Fc"); iQ = ji ("vcfq", "VCF Q CV", 518, 62, "VCF Q");
        iExt = ji ("ext", "Ext Audio", 543, 62, "EXT"); iVca = ji ("vcacv", "VCA CV", 567, 62, "VCA CV");
        oPh = jo ("phones", "Phones", 591, 62, "PHONES"); oOut = jo ("out", "Main Out", 618, 62, "MAIN");
        static const char* const eid[4] = { "a", "d", "s", "r" };
        static const char* const enm[4] = { "A", "D", "S", "R" };
        const float ex[4] = { 465, 488, 510, 534 }, edef[4] = { 0.05f, 0.45f, 0.7f, 0.3f };
        for (int i = 0; i < 4; ++i) { pE[i] = fader (eid[i], enm[i], edef[i], ex[i], 92, 142, kWht); text (ex[i], 82, enm[i], 4); }
        pAa = fader ("ar_a", "AR Attack", 0.05f, 465, 168, 212, kWht); pAr = fader ("ar_r", "AR Release", 0.3f, 488, 168, 212, kWht);
        text (465, 221, "A", 4); text (488, 221, "R", 4);
        pRep = sw ("repeat", "ADSR Repeat", { "Auto", "Off", "Gated" }, 1, 548, 128, 12); text (548, 106, "REPEAT", 4);
        pSh = sw ("shsource", "Sample & Hold Source", { "Noise", "VCO 1" }, 0, 540, 190, 12); text (540, 168, "S+H", 4);
        pDelay = fader ("lfodelay", "LFO Delay", 0.0f, 572, 168, 212, kWht); text (572, 221, "DELAY", 4);
        pByp = sw ("vcabyp", "VCA Bypass", { "Env", "Bypass" }, 0, 620, 105, 10); text (620, 90, "BYPASS", 4);
        pVol = k ("volume", "Volume", 0.7f, 597, 108, 28, "VOLUME");
        pNoise = fader ("noise", "Noise Level", 0.0f, 608, 165, 212, kWht); text (608, 221, "NOISE", 4);
        box (139, 8, 262, 228); box (270, 8, 370, 228); box (378, 8, 450, 228); box (456, 72, 560, 228); box (6, 150, 126, 228);
        tint (66, 112, "CAT", 16, kWht); tint (66, 132, "DUOPHONIC SYNTHESIZER", 4, kWht);
        text (200, 228, "VCO 1", 5); text (322, 228, "VCO 2", 5); text (414, 228, "VCF", 5);
    }
    void prepare (double s) override { Module::prepare (s); reset(); }
    void reset() override { keys.reset(); v1.reset(); v2.reset(); flt.reset(); adsr.reset(); ar.reset(); lfoPh = subPh1 = subPh2 = 0.0; pit1 = pit2 = held = 0.0f; since = 0.0f; repOn = true; shClock = {}; sub1 = sub2 = false; lastV1 = 0.0f; }
    void process (int n) override
    {
        const float sr = (float) sampleRate;
        keys.begin (ctx, n);
        const int kbd = sel (pKbd) - 1, sync = sel (pSync) - 1, rep = sel (pRep) - 1;
        const float lfoHz = 0.03f * std::pow (1000.0f, p (pLfoF));
        for (int i = 0; i < n; ++i)
        {
            keys.step (i);
            const bool gate = keys.m.gate || sig (iGate, i) > 0.5f;
            since = gate ? since + 1.0f / sr : 0.0f;
            const float lph = wrapPh (lfoPh, lfoHz / sr);
            const float fade = p (pDelay) < 0.01f ? 1.0f : clampv (since / (p (pDelay) * 4.0f), 0.0f, 1.0f);
            if (shClock.rising (lph < 0.5f ? 1.0f : 0.0f)) held = on (pSh) ? lastV1 : noise.next();
            const float lfos[3] = { held * fade, (lph < 0.5f ? 1.0f : -1.0f) * fade, sine (lph) * fade };

            // ADSR mit Wiederholung im LFO-Takt
            float eg = gate ? 1.0f : 0.0f;
            if (rep > 0) eg = gate && lph < 0.5f ? 1.0f : 0.0f;
            else if (rep < 0) eg = lph < 0.5f ? 1.0f : 0.0f;
            const float env = adsr.process (eg, envTime (p (pE[0])), envTime (p (pE[1])), p (pE[2]), envTime (p (pE[3])), 0.0f, sampleRate);
            const float arEnv = ar.process (gate ? 1.0f : 0.0f, envTime (p (pAa)), 0.01f, 1.0f, envTime (p (pAr)), 0.0f, sampleRate);

            // Tastatur: Poly = VCO 1 hoechste, VCO 2 tiefste Note; Mono = beide tiefste
            const float shift = (float) (sel (pOct) == 0 ? -2 : (sel (pOct) == 1 ? 0 : 1)) + (p (pBend) - 0.5f) / 3.0f + keys.bend() + sig (iKb, i);
            const float t1 = kbd > 0 ? Keys::oct (keys.high()) : (kbd < 0 ? Keys::oct (keys.low()) : 0.0f);
            const float t2 = kbd != 0 ? Keys::oct (keys.low()) : 0.0f;
            const float gk = glideCoef (p (pGlide), sampleRate);
            pit1 += (t1 - pit1) * gk; pit2 += (t2 - pit2) * gk;
            const float base = (p (pCoarse) - 0.5f) * 4.0f + (p (pFine) - 0.5f) / 6.0f + shift;
            const float modA = (sel (pM1b) == 0 ? 1.0f : (sel (pM1b) == 1 ? env : lastV2));

            float sn, tr, sw_, pu, sn2, tr2, sw2, pu2;
            const float f2 = hz (pit2 + base + (p (pFine2) - 0.5f) / 3.0f + sig (i2cv, i) + lfos[sel (pM2a)] * p (pD2a)
                                 + (sel (pM2b) == 1 ? env * p (pD2b) * 2.0f : (sel (pM2b) == 2 ? lastV1 * p (pD2b) : 0.0f)), sampleRate);
            v2.tick (f2, sampleRate, 0.5f, false, sn2, tr2, sw2, pu2);
            const float f1 = hz (pit1 + base + sig (i1cv, i) + lfos[sel (pM1a)] * p (pD1a), sampleRate);
            v1.tick (f1, sampleRate, clampv (p (pPw) + (modA - 0.5f) * p (pD1b), 0.05f, 0.95f), sync != 0 && v2.wrapped, sn, tr, sw_, pu);
            if (v1.wrapped) sub1 = ! sub1;
            if (v2.wrapped) sub2 = ! sub2;
            // Sync-Art A: VCO 1 ist waehrend jeder zweiten Periode von VCO 2 stumm
            const float mute = sync > 0 && sub2 ? 0.0f : 1.0f;
            const float a = mute * (p (p1[0]) * (sub1 ? 1.0f : -1.0f) * 0.7f + p (p1[1]) * sw_ + p (p1[2]) * tr + p (p1[3]) * pu);
            const float b = p (p2[0]) * (sub2 ? 1.0f : -1.0f) * 0.7f + p (p2[1]) * pu2 + p (p2[2]) * sw2;
            lastV1 = a; lastV2 = sw2;

            const float mix = (a + b) * 0.35f + noise.next() * (p (pNoise) * 0.5f + 1.0e-4f) + sig (iExt, i) * 0.6f + (on (pAud) ? sw_ * 0.3f : 0.0f);
            const float envSrc = sel (pFm2) == 0 ? arEnv : (sel (pFm2) == 1 ? env : lastV1);
            const float mod = lfos[sel (pFm1)] * p (pFd1) * 3.0f + envSrc * p (pFd2) * 6.0f + pit1 * p (pTrack) + sig (iFc, i) * 2.0f;
            const float y0 = flt.process (mix, cutoffHz (p (pFc), mod), clampv (p (pQ) * 1.1f + sig (iQ, i), 0.0f, 1.12f), 1.2f, sampleRate);
            const float amp = on (pByp) ? 1.0f : (isConnected (iVca) ? sig (iVca, i) : env);
            const float y = sat (y0 * amp * p (pVol) * 1.4f);
            out (oOut)[i] = y; out (oPh)[i] = y;
            out (oGate)[i] = gate ? 1.0f : 0.0f; out (oAdsr)[i] = env; out (oAr)[i] = arEnv;
        }
    }
private:
    int pBend, pOct, pGlide, pLfoF, pFine, pCoarse, pKbd, pM1a, pM1b, pD1a, pD1b, pPw, p1[4], pFine2, pSync, pM2a, pM2b, pD2a, pD2b, p2[3],
        pAud, pTrack, pFm1, pFm2, pFd1, pFd2, pFc, pQ, pE[4], pAa, pAr, pRep, pSh, pDelay, pByp, pVol, pNoise;
    int i1cv, iGate, iKb, oGate, oAdsr, oAr, i2cv, iFc, iQ, iExt, iVca, oPh, oOut;
    Keys keys;
    Vco v1, v2;
    Ladder flt;
    Adsr adsr, ar;
    EdgeDetector shClock;
    Noise noise;
    double lfoPh = 0.0, subPh1 = 0.0, subPh2 = 0.0;
    float pit1 = 0, pit2 = 0, held = 0, since = 0, lastV1 = 0, lastV2 = 0;
    bool sub1 = false, sub2 = false, repOn = true;
};

// ================================================================ Doppel-Expander (2 x 2 VCO mit Multimode-Filter)
class TwinSem : public Panel
{
public:
    TwinSem() : Panel ("x_2xm_synth", 733, 232, 3)
    {
        face (0xffefe8d2, 0xffdfd6bc, false);
        static const char* const id[2][27] = {
            { "f1a", "t1a", "sync1", "cut1", "res1", "md1a", "src1a", "dst1a", "pw1a", "md1b", "src1b", "pw1b", "fmd1", "notch1", "fsrc1", "bp1", "wv1a", "wv1b", "ext1", "a1a", "d1a", "s1a", "lfo1", "a1b", "d1b", "s1b", "vca1" },
            { "f2a", "t2a", "sync2", "cut2", "res2", "md2a", "src2a", "dst2a", "pw2a", "md2b", "src2b", "pw2b", "fmd2", "notch2", "fsrc2", "bp2", "wv2a", "wv2b", "ext2", "a2a", "d2a", "s2a", "lfo2", "a2b", "d2b", "s2b", "vca2" } };
        const juce::StringArray src { "Env 1", "Env 2", "LFO" }, dst { "Freq", "PW" };
        for (int m = 0; m < 2; ++m)
        {
            const float o = m == 0 ? 0.0f : 272.0f;
            const char* const* n = id[m];
            auto big = [&] (const char* i, const char* nm, float def, float x, float y, const char* l) { return k (i, nm, def, o + x, y, 30, l, kBlk); };
            auto sm = [&] (const char* i, const char* nm, float def, float x, float y, const char* l) { return k (i, nm, def, o + x, y, 16, l, kBlk); };
            pF1[m] = big (n[0], "VCO 1 Frequency", 0.5f, 30, 47, "FREQUENCY"); pF2[m] = big (n[1], "VCO 2 Frequency", m == 0 ? 0.52f : 0.48f, 104, 47, "FREQUENCY");
            pSync[m] = sw (n[2], "Sync", { "Off", "On" }, 0, o + 68, 62, 8);
            pCut[m] = big (n[3], "VCF Frequency", 0.6f, 186, 47, "FREQUENCY"); pRes[m] = big (n[4], "Resonance", 0.2f, 242, 47, "RESONANCE");
            pMd1[m] = sm (n[5], "VCO 1 Modulation", 0.5f, 30, 87, "MOD"); pDs1[m] = sw (n[7], "VCO 1 Mod Target", dst, 0, o + 56, 90, 7);
            pSr1[m] = sw (n[6], "VCO 1 Mod Source", src, 2, o + 30, 117, 7); pPw1[m] = sm (n[8], "VCO 1 Pulse Width", 0.5f, 30, 148, "PW");
            pMd2[m] = sm (n[9], "VCO 2 Modulation", 0.5f, 104, 87, "MOD"); pSr2[m] = sw (n[10], "VCO 2 Mod Source", src, 2, o + 104, 117, 7);
            pPw2[m] = sm (n[11], "VCO 2 Pulse Width", 0.5f, 104, 148, "PW");
            pFmd[m] = sm (n[12], "VCF Modulation", 0.75f, 186, 87, "MODULATION"); pNotch[m] = sm (n[13], "LP - Notch - HP", 0.0f, 242, 87, "LP-NOTCH-HP");
            pFsr[m] = sw (n[14], "VCF Mod Source", src, 1, o + 186, 117, 7); pBp[m] = sw (n[15], "Band Pass", { "LP-HP", "BP" }, 0, o + 242, 117, 7);
            pW1[m] = sm (n[16], "VCO 1 Saw - Pulse", 0.0f, 172, 148, "VCO1"); pW2[m] = sm (n[17], "VCO 2 Saw - Pulse", m == 0 ? 0.0f : 1.0f, 208, 148, "VCO2");
            pExt[m] = sm (n[18], "Ext - Noise", 0.5f, 244, 148, "IN-NOISE");
            pA1[m] = sm (n[19], "Env 1 Attack", 0.05f, 30, 200, "ATTACK"); pD1[m] = sm (n[20], "Env 1 Decay", 0.45f, 68, 200, "DECAY"); pS1[m] = sm (n[21], "Env 1 Sustain", 0.8f, 104, 200, "SUSTAIN");
            pLfo[m] = sm (n[22], "LFO Frequency", m == 0 ? 0.45f : 0.55f, 137, 180, "LFO");
            pA2[m] = sm (n[23], "Env 2 Attack", 0.1f, 172, 200, "ATTACK"); pD2[m] = sm (n[24], "Env 2 Decay", 0.5f, 208, 200, "DECAY"); pS2[m] = sm (n[25], "Env 2 Sustain", 0.3f, 244, 200, "SUSTAIN");
            pVca[m] = sw (n[26], "VCA", { "Env", "On / Ext" }, 0, o + 137, 208, 7);
            box (o + 4, 16, o + 268, 226); box (o + 6, 172, o + 120, 222); box (o + 154, 172, o + 265, 222);
            text (o + 136, 7, m == 0 ? "EXPANDER MODULE 1" : "EXPANDER MODULE 2", 5);
            text (o + 68, 182, "ENV 1 (VCA)", 5); text (o + 206, 182, "ENV 2", 5); text (o + 30, 14, "VCO 1", 4); text (o + 104, 14, "VCO 2", 4); text (o + 214, 14, "VCF", 4);
        }
        oL = jo ("outl", "Stereo Out L", 556, 36, "OUT L"); oR = jo ("outr", "Stereo Out R", 556, 62, "R", -10);
        pAssign = sw ("assign", "Assign", { "Uni", "Split", "Duo" }, 0, 602, 68, 10); text (602, 52, "ASSIGN", 4);
        pMaster = k ("master", "Master", 0.7f, 556, 88, 18, "MASTER", kBlk);
        for (int m = 0; m < 2; ++m)
        {
            static const char* const mid[2][4] = { { "level1", "pan1", "extlvl1", "porta1" }, { "level2", "pan2", "extlvl2", "porta2" } };
            const float x = m == 0 ? 566.0f : 604.0f;
            pLevel[m] = k (mid[m][0], "Level", 0.8f, x, 122, 16, "LEVEL", kBlk); pPan[m] = k (mid[m][1], "Pan", m == 0 ? 0.3f : 0.7f, x, 148, 16, "PAN", kBlk);
            pExtL[m] = k (mid[m][2], "Ext Level", 0.5f, x, 176, 16, "EXT", kBlk); pPorta[m] = k (mid[m][3], "Portamento", 0.0f, x, 206, 16, "PORTA", kBlk);
            static const char* const iid[2][8] = {
                { "ext1in", "vcfcv1", "vcacv1", "vco2cv1", "vco1cv1", "lfotrig1", "gatein1", "cvin1" },
                { "ext2in", "vcfcv2", "vcacv2", "vco2cv2", "vco1cv2", "lfotrig2", "gatein2", "cvin2" } };
            static const char* const oid[2][8] = {
                { "vca1out", "vcf1out", "vco1out1", "vco2out1", "env1out1", "env2out1", "lfoout1", "gateout1" },
                { "vca2out", "vcf2out", "vco1out2", "vco2out2", "env1out2", "env2out2", "lfoout2", "gateout2" } };
            static const char* const il[8] = { "EXT", "VCF", "VCA", "VCO2", "VCO1", "LFO T", "GATE", "CV" };
            static const char* const ol[8] = { "VCA", "VCF", "VCO1", "VCO2", "ENV1", "ENV2", "LFO", "GATE" };
            const float xi = m == 0 ? 646.0f : 691.0f, xo = m == 0 ? 668.0f : 714.0f;
            for (int j = 0; j < 8; ++j)
            {
                const float y = 30.0f + 26.0f * (float) j;
                in_[m][j] = ji (iid[m][j], il[j], xi, y, il[j], -11); out_[m][j] = jo (oid[m][j], ol[j], xo, y, ol[j], -11);
            }
            text (m == 0 ? 657.0f : 702.0f, 7, m == 0 ? "XM-1" : "XM-2", 6);
        }
        tint (582, 14, "2-XM", 9, 0xff14141a);
    }
    void prepare (double s) override { Module::prepare (s); reset(); }
    void reset() override { keys.reset(); for (auto& v : half) v = {}; }
    void process (int n) override
    {
        const float sr = (float) sampleRate;
        keys.begin (ctx, n);
        const int assign = sel (pAssign);
        for (int i = 0; i < n; ++i)
        {
            keys.step (i);
            float left = 0.0f, right = 0.0f;
            for (int m = 0; m < 2; ++m)
            {
                Half& h = half[m];
                int note = keys.m.note;
                bool gate = keys.m.gate;
                if (assign == 1)
                {
                    bool found = false;
                    for (auto it = keys.m.stack.rbegin(); it != keys.m.stack.rend(); ++it)
                        if ((m == 0) == (*it < 60)) { h.note = *it; found = true; break; }
                    note = h.note; gate = found;
                }
                else if (assign == 2) note = m == 0 ? keys.high() : keys.low();
                if (isConnected (in_[m][6])) gate = sig (in_[m][6], i) > 0.5f;
                const float target = isConnected (in_[m][7]) ? sig (in_[m][7], i) : Keys::oct (note) + keys.bend();
                h.pitch += (target - h.pitch) * glideCoef (p (pPorta[m]), sampleRate);
                if (h.trig.rising (sig (in_[m][5], i))) h.lfo = 0.0;
                const float lph = wrapPh (h.lfo, 0.1f * std::pow (300.0f, p (pLfo[m])) / sr);
                const float lfo = 4.0f * std::abs (lph - 0.5f) - 1.0f;
                const float g = gate ? 1.0f : 0.0f;
                const float e1 = h.e1.process (g, envTime (p (pA1[m])), envTime (p (pD1[m])), p (pS1[m]), envTime (p (pD1[m])), 0.0f, sampleRate);
                const float e2 = h.e2.process (g, envTime (p (pA2[m])), envTime (p (pD2[m])), p (pS2[m]), envTime (p (pD2[m])), 0.0f, sampleRate);
                const float src[3] = { e1, e2, lfo };
                const float md1 = (p (pMd1[m]) - 0.5f) * 2.0f * src[sel (pSr1[m])], md2 = (p (pMd2[m]) - 0.5f) * 2.0f * src[sel (pSr2[m])];
                const bool toPw = sel (pDs1[m]) == 1;
                float sn, tr, saw1, pu1, saw2, pu2;
                const float oct1 = h.pitch + (p (pF1[m]) - 0.5f) * 4.0f + sig (in_[m][4], i) + (toPw ? 0.0f : md1);
                const float oct2 = h.pitch + (p (pF2[m]) - 0.5f) * 4.0f + sig (in_[m][3], i) + md2;
                h.o1.tick (hz (oct1, sampleRate), sampleRate, clampv (0.1f + 0.8f * p (pPw1[m]) + (toPw ? md1 * 0.4f : 0.0f), 0.05f, 0.95f), false, sn, tr, saw1, pu1);
                h.o2.tick (hz (oct2, sampleRate), sampleRate, 0.1f + 0.8f * p (pPw2[m]), on (pSync[m]) && h.o1.wrapped, sn, tr, saw2, pu2);
                const float w1 = p (pW1[m]), w2 = p (pW2[m]), x = p (pExt[m]);
                const float v1 = saw1 + (pu1 - saw1) * w1, v2 = saw2 + (pu2 - saw2) * w2;
                const float ext = sig (in_[m][0], i) * (1.0f - x) * p (pExtL[m]) * 2.0f + noise.next() * (std::max (0.0f, x - 0.5f) * p (pExtL[m]) + 1.0e-4f);
                const float mix = (v1 + v2) * 0.32f + ext;
                const float mod = (p (pFmd[m]) - 0.5f) * 2.0f * src[sel (pFsr[m])] * 6.0f + h.pitch * 0.3f + sig (in_[m][1], i) * 2.0f;
                float lp, bp, hp;
                h.flt.process (std::tanh (mix), cutoffHz (p (pCut[m]), mod), 0.55f + p (pRes[m]) * p (pRes[m]) * 14.0f, sampleRate, lp, bp, hp);
                const float t = p (pNotch[m]);
                const float f = on (pBp[m]) ? bp : lp * (1.0f - t) + hp * t;
                const float amp = isConnected (in_[m][2]) ? sig (in_[m][2], i) : (on (pVca[m]) ? 1.0f : e1);
                const float y = sat (f * amp);
                out (out_[m][0])[i] = y; out (out_[m][1])[i] = sat (f); out (out_[m][2])[i] = v1 * 0.8f; out (out_[m][3])[i] = v2 * 0.8f;
                out (out_[m][4])[i] = e1; out (out_[m][5])[i] = e2; out (out_[m][6])[i] = lfo; out (out_[m][7])[i] = g;
                const float pan = p (pPan[m]), lv = y * p (pLevel[m]);
                left += lv * (1.0f - pan); right += lv * pan;
            }
            const float master = p (pMaster) * 1.6f;
            out (oL)[i] = sat (left * master); out (oR)[i] = sat (right * master);
        }
    }
private:
    struct Half { Vco o1, o2; Svf flt; Adsr e1, e2; double lfo = 0.0; EdgeDetector trig; float pitch = 0.0f; int note = 48; };
    int pF1[2], pF2[2], pSync[2], pCut[2], pRes[2], pMd1[2], pDs1[2], pSr1[2], pPw1[2], pMd2[2], pSr2[2], pPw2[2], pFmd[2], pNotch[2], pFsr[2], pBp[2],
        pW1[2], pW2[2], pExt[2], pA1[2], pD1[2], pS1[2], pLfo[2], pA2[2], pD2[2], pS2[2], pVca[2], pLevel[2], pPan[2], pExtL[2], pPorta[2];
    int in_[2][8], out_[2][8], oL, oR, pAssign, pMaster;
    Keys keys;
    Half half[2];
    Noise noise;
};
// ================================================================ Duophoner Ost-Synth
class Poli : public Panel
{
public:
    Poli() : Panel ("x_polivox_synth", 731, 232, 3)
    {
        face (0xffe2e4e6, 0xffc9ccd0, false);
        auto kb = [this] (const char* id, const char* name, float def, float x, float y, const char* l, float d = 24.0f) { return k (id, name, def, x, y, d, l, kBlk); };
        pRate = kb ("rate", "LFO Rate", 0.4f, 17, 42, "RATE"); pWave = rot ("lfowave", "LFO Waveform", { "Triangle", "Square", "Random", "Saw", "Noise", "Saw Down" }, 0, 68, 40, 30, kSil);
        pX10 = sw ("x10", "LFO x10", { "x1", "x10" }, 0, 30, 88, 10); pSlope = kb ("slope", "LFO Delay", 0.0f, 68, 90, "DELAY");
        pTune = kb ("tune", "Tune", 0.5f, 17, 140, "TUNE"); pMode = sw ("mode", "Mono / Duo", { "Duo", "Mono" }, 1, 78, 145, 12); text (78, 128, "MONO/DUO", 4);
        pVol = kb ("volume", "Volume", 0.7f, 17, 200, "VOLUME");
        juce::StringArray feet1 { "32'", "16'", "8'", "4'", "2'" };
        pR1 = rot ("range1", "Osc 1 Range", feet1, 1, 137, 80, 30, kSil); text (137, 58, "RANGE", 4);
        pW1 = rot ("wave1", "Osc 1 Waveform", { "Triangle", "Saw", "Square", "Pulse 25", "Pulse 12" }, 1, 187, 80, 30, kSil); text (187, 58, "WAVE", 4);
        pPwm1 = kb ("pwm1", "Osc 1 PWM Amount", 0.0f, 250, 80, "PWM");
        pMod1 = kb ("lfo1", "Osc 1 LFO Amount", 0.0f, 137, 138, "LFO AMT"); pGlide = kb ("glide", "Glide", 0.0f, 187, 138, "GLIDE");
        pSw1 = sw ("pwmsw1", "Osc 1 PWM", { "Off", "LFO" }, 0, 250, 140, 10); text (250, 122, "PW/PWM", 4);
        pR2 = rot ("range2", "Osc 2 Range", feet1, 2, 302, 80, 30, kSil); text (302, 58, "RANGE", 4);
        pW2 = rot ("wave2", "Osc 2 Waveform", { "Triangle", "Saw", "Square", "Pulse 25", "Pulse 12" }, 1, 352, 80, 30, kSil); text (352, 58, "WAVE", 4);
        pPwm2 = kb ("pwm2", "Osc 2 PWM Amount", 0.0f, 414, 80, "PWM");
        pMod2 = kb ("lfo2", "Osc 2 LFO Amount", 0.0f, 302, 138, "LFO AMT"); pDet = kb ("detune", "Detune", 0.55f, 352, 138, "DETUNE");
        pSw2 = sw ("pwmsw2", "Osc 2 PWM", { "Off", "LFO" }, 0, 414, 140, 10); text (414, 122, "PW/PWM", 4);
        pM1 = kb ("mix1", "Mix Osc 1", 0.7f, 135, 201, "OSC 1"); pM2 = kb ("mix2", "Mix Osc 2", 0.6f, 183, 201, "OSC 2");
        pSub = kb ("sub", "Sub Osc", 0.0f, 229, 201, "SUB"); pFm = kb ("fm", "FM", 0.0f, 277, 201, "FM");
        pNz = kb ("noise", "Noise", 0.0f, 345, 201, "NOISE"); pExt = kb ("extlvl", "External In", 0.5f, 408, 201, "EXT IN");
        pFa = kb ("fa", "Filter Attack", 0.02f, 476, 68, "ATTACK"); pFmode = sw ("fenvmode", "Filter Env Mode", { "ADSR", "Repeat" }, 0, 581, 56, 10); text (581, 38, "ENV MODE", 4);
        pFd = kb ("fd", "Filter Decay", 0.5f, 476, 118, "DECAY"); pFs = kb ("fs", "Filter Sustain", 0.3f, 531, 118, "SUSTAIN"); pFr = kb ("fr", "Filter Release", 0.35f, 581, 118, "RELEASE");
        pCut = kb ("cutoff", "Cutoff", 0.5f, 476, 165, "CUTOFF"); pRes = kb ("reso", "Resonance", 0.4f, 531, 165, "RESO");
        pLpBp = sw ("lpbp", "LP / BP", { "BP", "LP" }, 1, 581, 168, 10); text (581, 150, "LP/BP", 4);
        pFlfo = kb ("flfo", "Filter LFO Amount", 0.0f, 476, 208, "LFO"); pFenv = kb ("fenv", "Filter Env Amount", 0.6f, 531, 208, "ENV AMT");
        pAa = kb ("aa", "Amp Attack", 0.03f, 646, 68, "ATTACK"); pAd = kb ("ad", "Amp Decay", 0.4f, 646, 118, "DECAY");
        pAs = kb ("as", "Amp Sustain", 0.8f, 701, 118, "SUSTAIN"); pAr = kb ("ar", "Amp Release", 0.3f, 701, 68, "RELEASE");
        pAmode = sw ("aenvmode", "Amp Env Mode", { "ADSR", "Repeat" }, 0, 701, 165, 10); text (701, 147, "ENV MODE", 4);
        pAlfo = kb ("alfo", "Amp LFO Amount", 0.0f, 646, 208, "LFO"); pGateOn = sw ("gateon", "Gate On", { "Key", "On" }, 0, 701, 205, 10); text (701, 187, "GATE ON", 4);
        iGate = ji ("gatein", "Gate In", 496, 18, "GATE"); i1 = ji ("osc1cv", "Osc 1 CV", 526, 18, "OSC1"); i2 = ji ("osc2cv", "Osc 2 CV", 552, 18, "OSC2");
        iCut = ji ("cutcv", "Filter Cutoff CV", 585, 18, "CUTOFF"); oLfo = jo ("lfoout", "LFO Out", 612, 18, "LFO"); iAmp = ji ("vcacv", "VCA CV", 642, 18, "VCA");
        iExt = ji ("ext", "Ext In", 673, 18, "EXT IN"); oOut = jo ("out", "Audio Out", 705, 18, "OUT");
        box (4, 6, 100, 108); box (4, 112, 100, 228); box (118, 46, 279, 170); box (283, 46, 446, 170); box (118, 175, 446, 228); box (452, 34, 618, 228); box (622, 34, 728, 228);
        tint (240, 26, "POLIVOKS", 14, 0xff121316);
        text (198, 50, "OSCILLATOR 1", 5); text (364, 50, "OSCILLATOR 2", 5); text (282, 178, "MIXER", 5); text (535, 38, "FILTER", 5); text (675, 38, "AMPLIFIER", 5); text (52, 10, "LFO", 5);
    }
    void prepare (double s) override { Module::prepare (s); reset(); }
    void reset() override { keys.reset(); o1.reset(); o2.reset(); flt.reset(); fe.reset(); ae.reset(); lfoPh = subPh = 0.0; held = since = p1_ = p2_ = lastB = 0.0f; fLoop = aLoop = false; }
    void process (int n) override
    {
        const float sr = (float) sampleRate;
        keys.begin (ctx, n);
        const float rate = 0.05f * std::pow (400.0f, p (pRate)) * (on (pX10) ? 10.0f : 1.0f);
        const bool duo = sel (pMode) == 0;
        for (int i = 0; i < n; ++i)
        {
            keys.step (i);
            const bool gate = keys.m.gate || sig (iGate, i) > 0.5f || on (pGateOn);
            since = gate ? since + 1.0f / sr : 0.0f;
            const double before = lfoPh;
            const float lph = wrapPh (lfoPh, rate / sr);
            if (lfoPh < before) held = noise.next();
            const float waves[6] = { 4.0f * std::abs (lph - 0.5f) - 1.0f, lph < 0.5f ? 1.0f : -1.0f, held, 2.0f * lph - 1.0f, noise.next(), 1.0f - 2.0f * lph };
            const float lfoRaw = waves[sel (pWave)];
            const float lfo = lfoRaw * (p (pSlope) < 0.01f ? 1.0f : clampv (since / (p (pSlope) * 3.0f), 0.0f, 1.0f));

            const float gk = glideCoef (p (pGlide), sampleRate);
            p1_ += (Keys::oct (duo ? keys.low() : keys.m.note) - p1_) * gk;
            p2_ += (Keys::oct (duo ? keys.high() : keys.m.note) - p2_) * gk;
            const float tune = (p (pTune) - 0.5f) / 3.0f + keys.bend();
            auto wave = [] (int w, float tr, float saw, float pu) { return w == 0 ? tr : (w == 1 ? saw : pu); };
            auto width = [&] (int w, float amt, bool mod) { const float base = w == 3 ? 0.25f : (w == 4 ? 0.12f : 0.5f); return clampv (base + (mod ? lfoRaw * amt * 0.4f : amt * -0.4f), 0.05f, 0.95f); };
            const int w1 = sel (pW1), w2 = sel (pW2);
            float sn, tr, saw, pu;
            const float oct2 = p2_ + (float) (sel (pR2) - 2) + tune + (p (pDet) - 0.5f) / 6.0f + lfo * p (pMod2) * 0.5f + sig (i2, i);
            o2.tick (hz (oct2, sampleRate), sampleRate, width (w2, p (pPwm2), on (pSw2)), false, sn, tr, saw, pu);
            const float b = wave (w2, tr, saw, pu);
            const float oct1 = p1_ + (float) (sel (pR1) - 2) + tune + lfo * p (pMod1) * 0.5f + lastB * p (pFm) * 1.5f + sig (i1, i);
            const float f1 = hz (oct1, sampleRate);
            o1.tick (f1, sampleRate, width (w1, p (pPwm1), on (pSw1)), false, sn, tr, saw, pu);
            const float aw = wave (w1, tr, saw, pu);
            lastB = b;
            const float sub = wrapPh (subPh, f1 * 0.5f / sr) < 0.5f ? 1.0f : -1.0f;
            const float mix = aw * p (pM1) * 0.45f + b * p (pM2) * 0.45f + sub * p (pSub) * 0.4f + noise.next() * (p (pNz) * 0.5f + 1.0e-4f) + sig (iExt, i) * p (pExt);

            // Huellkurven, im Repeat-Modus als Schleife solange das Gate anliegt
            auto env = [&] (Adsr& e, bool loop, bool& phase, float a_, float d_, float s_, float r_)
            {
                float g = gate ? 1.0f : 0.0f;
                if (loop && gate)
                {
                    if (e.v >= 0.999f) phase = true; else if (e.v <= 0.02f) phase = false;
                    g = phase ? 0.0f : 1.0f;
                }
                return e.process (g, envTime (a_), envTime (d_), s_, envTime (loop ? d_ : r_), 0.0f, sampleRate);
            };
            const float fenv = env (fe, on (pFmode), fLoop, p (pFa), p (pFd), p (pFs), p (pFr));
            const float aenv = env (ae, on (pAmode), aLoop, p (pAa), p (pAd), p (pAs), p (pAr));
            const float mod = fenv * p (pFenv) * 6.0f + lfo * p (pFlfo) * 3.0f + p1_ * 0.3f + sig (iCut, i) * 2.0f;
            const float r = p (pRes);
            float lp, bp, hp;
            flt.process (std::tanh (mix * 1.2f), cutoffHz (p (pCut), mod), 2.0f * (1.0f - r) * (1.0f - r) - 0.02f, 1.2f, 2.0f, sampleRate, lp, bp, hp);
            const float amp = isConnected (iAmp) ? sig (iAmp, i) : aenv * (1.0f - p (pAlfo) * (0.5f - 0.5f * lfo));
            out (oOut)[i] = sat ((on (pLpBp) ? lp : bp) * amp * p (pVol) * 1.3f);
            out (oLfo)[i] = lfo;
        }
    }
private:
    int pRate, pWave, pX10, pSlope, pTune, pMode, pVol, pR1, pW1, pPwm1, pMod1, pGlide, pSw1, pR2, pW2, pPwm2, pMod2, pDet, pSw2,
        pM1, pM2, pSub, pFm, pNz, pExt, pFa, pFmode, pFd, pFs, pFr, pCut, pRes, pLpBp, pFlfo, pFenv, pAa, pAd, pAs, pAr, pAmode, pAlfo, pGateOn;
    int iGate, i1, i2, iCut, oLfo, iAmp, iExt, oOut;
    Keys keys;
    Vco o1, o2;
    blocks::PolivoksCore flt;
    Adsr fe, ae;
    Noise noise;
    double lfoPh = 0.0, subPh = 0.0;
    float held = 0, since = 0, p1_ = 0, p2_ = 0, lastB = 0;
    bool fLoop = false, aLoop = false;
};

// ================================================================ Semi-modularer Expander mit Wellen-Morphing
class Kobo : public Panel
{
public:
    Kobo() : Panel ("x_kobol_synth", 731, 232, 3)
    {
        face (0xff26272a, 0xff141517, true);
        auto kb = [this] (const char* id, const char* name, float def, float x, float y, const char* l) { return k (id, name, def, x, y, 28, l, kBlk); };
        pRate = kb ("rate", "LFO Rate", 0.45f, 35, 65, "RATE"); pLfoVol = kb ("lfovol", "LFO Volume", 0.5f, 90, 65, "VOLUME"); pTune = kb ("tune", "Tune", 0.5f, 135, 65, "TUNE");
        pF1 = kb ("freq1", "VCO 1 Frequency", 0.5f, 200, 65, "FREQUENCY"); pW1 = kb ("wave1", "VCO 1 Waveform", 0.5f, 265, 65, "WAVEFORM"); pV1 = kb ("vol1", "VCO 1 Volume", 0.8f, 320, 65, "VOLUME");
        pCut = kb ("cutoff", "VCF Frequency", 0.55f, 395, 65, "VCF FREQ"); pRes = kb ("reso", "Resonance", 0.3f, 455, 65, "RESONANCE");
        pA1 = kb ("a1", "ADS 1 Attack", 0.05f, 515, 65, "ATTACK"); pD1 = kb ("d1", "ADS 1 Decay", 0.45f, 570, 65, "DECAY"); pS1 = kb ("s1", "ADS 1 Sustain", 0.5f, 630, 65, "SUSTAIN");
        pVol = kb ("volume", "Volume", 0.7f, 709, 126, "VOLUME");
        pPink = sw ("noisecolor", "Noise", { "Pink", "White" }, 1, 75, 112, 8); text (75, 98, "NOISE", 4);
        pLfoW = sw ("lfowave", "LFO Waveform", { "Triangle", "S&H", "Square" }, 0, 157, 112, 11);
        pModOff = sw ("vco1mod", "VCO 1 Mod", { "Off", "LFO" }, 0, 184, 108, 8); text (184, 93, "MOD 1", 4);
        pVcaMod = sw ("vcamod", "VCO Mod Source", { "LFO", "Both", "ADS" }, 0, 355, 122, 9); text (355, 106, "LFO/ADS", 4);
        pDecOff = sw ("decayoff", "Decay Off", { "Decay", "Off" }, 0, 600, 135, 9); text (600, 119, "DECAY OFF", 4);
        pG1 = kb ("in1gain", "In 1 Gain", 0.5f, 35, 178, "IN 1 GAIN"); pOg = kb ("outgain", "Out Gain", 0.5f, 90, 178, "OUT GAIN"); pBeat = kb ("beat", "VCO 2 Beat", 0.55f, 135, 178, "VCO 2 BEAT");
        pF2 = kb ("freq2", "VCO 2 Frequency", 0.5f, 200, 178, "FREQUENCY"); pW2 = kb ("wave2", "VCO 2 Waveform", 0.6f, 265, 178, "WAVEFORM"); pV2 = kb ("vol2", "VCO 2 Volume", 0.6f, 320, 178, "VOLUME");
        pKeyb = kb ("keyb", "Keyboard Control", 0.4f, 385, 176, "KEYB CTRL"); pAds = kb ("adsctl", "ADS Control", 0.6f, 455, 176, "ADS CTRL");
        pA2 = kb ("a2", "ADS 2 Attack", 0.02f, 515, 178, "ATTACK"); pD2 = kb ("d2", "ADS 2 Decay", 0.4f, 570, 178, "DECAY"); pS2 = kb ("s2", "ADS 2 Sustain", 0.7f, 630, 178, "SUSTAIN");
        iRate = ji ("ratecv", "LFO Rate CV", 35, 22, "LFO RATE"); oLfo1 = jo ("lfo1", "LFO Out 1", 82, 22, "LFO 1"); oLfo2 = jo ("lfo2", "LFO Out 2", 110, 22, "LFO 2");
        iMod = ji ("vcomod", "VCO Mod In", 136, 22, "VCO MOD"); iF1 = ji ("f1cv", "VCO 1 Frequency CV", 200, 22, "FREQ 1"); iW1 = ji ("w1cv", "VCO 1 Waveform CV", 265, 22, "WAVE 1");
        iV1 = ji ("v1cv", "VCO 1 Volume CV", 320, 22, "VOL"); o1_ = jo ("vco1out", "VCO 1 Out", 348, 22, "VCO 1");
        iCut = ji ("cutcv", "VCF Frequency CV", 388, 22, "VCF FREQ"); iRes = ji ("rescv", "Resonance CV", 455, 22, "RES"); iGate = ji ("gate", "Gate In", 485, 22, "GATE");
        iA = ji ("attcv", "Attack CV", 515, 22, "ATT"); iD = ji ("deccv", "Decay CV", 570, 22, "DEC"); iS = ji ("suscv", "Sustain CV", 630, 22, "SUS"); oE1 = jo ("ads1out", "ADS 1 Out", 662, 22, "ADS 1");
        iIn1 = ji ("in1", "Voltage Processor In 1", 35, 220, "IN 1"); iIn2 = ji ("in2", "Voltage Processor In 2", 82, 220, "IN 2"); oProc = jo ("procout", "Voltage Processor Out", 112, 220, "OUT");
        oKey = jo ("keyout", "Keyboard CV Out", 135, 220, "KEY"); oNz = jo ("noiseout", "Noise Out", 160, 220, "NOISE");
        iF2 = ji ("f2cv", "VCO 2 Frequency CV", 200, 220, "FREQ 2"); iW2 = ji ("w2cv", "VCO 2 Waveform CV", 265, 220, "WAVE 2"); iV2 = ji ("v2cv", "VCO 2 Volume CV", 320, 220, "VOL");
        o2_ = jo ("vco2out", "VCO 2 Out", 348, 220, "VCO 2"); iAudio = ji ("vcfin", "VCF Audio In", 382, 220, "VCF IN"); iVoct = ji ("voct", "CV 1V/Oct", 420, 220, "1V/OCT");
        iAdsC = ji ("adscv", "ADS Control CV", 455, 220, "ADS CTL"); oE2 = jo ("ads2out", "ADS 2 Out", 485, 220, "ADS 2");
        iAtt2 = ji ("att2cv", "ADS 2 Attack CV", 515, 220, "ATT"); iDec2 = ji ("dec2cv", "ADS 2 Decay CV", 570, 220, "DEC"); iSus2 = ji ("sus2cv", "ADS 2 Sustain CV", 630, 220, "SUS");
        oPh = jo ("phones", "Phones", 710, 180, "PHONES"); oOut = jo ("out", "Audio Out", 710, 218, "OUT");
        box (197, 84, 260, 106); text (228, 95, "VCO 1", 6); box (197, 130, 260, 152); text (228, 141, "VCO 2", 6);
        box (372, 96, 478, 134); text (425, 108, "VCF", 7); text (425, 124, "24 dB/oct", 4);
        box (490, 96, 556, 120); text (523, 108, "ADS 1", 6); box (490, 122, 556, 146); text (523, 134, "ADS 2", 6); box (582, 100, 640, 122); text (611, 111, "VCA", 6);
        tint (707, 68, "kobol", 9, kWht); text (707, 82, "EXPANDER", 4);
    }
    void prepare (double s) override { Module::prepare (s); reset(); }
    void reset() override { keys.reset(); v1.reset(); v2.reset(); flt.reset(); e1.reset(); e2.reset(); lfoPh = 0.0; held = 0.0f; pink = 0.0f; }
    void process (int n) override
    {
        const float sr = (float) sampleRate;
        keys.begin (ctx, n);
        for (int i = 0; i < n; ++i)
        {
            keys.step (i);
            const bool gate = keys.m.gate || sig (iGate, i) > 0.5f;
            const float rate = clampv (0.01f * std::pow (10000.0f, p (pRate)) * std::exp2 (clampv (sig (iRate, i), -5.0f, 5.0f)), 0.005f, 400.0f);
            const double before = lfoPh;
            const float lph = wrapPh (lfoPh, rate / sr);
            const float white = noise.next();
            if (lfoPh < before) held = white;
            const int lw = sel (pLfoW);
            const float lfoRaw = lw == 0 ? 4.0f * std::abs (lph - 0.5f) - 1.0f : (lw == 1 ? held : (lph < 0.5f ? 1.0f : -1.0f));
            const float lfo = lfoRaw * p (pLfoVol);
            pink += 0.06f * (white - pink);
            const float nz = on (pPink) ? white : pink * 4.0f;
            auto t = [] (float v) { return envTime (clampv (v, 0.0f, 1.0f)); };
            const bool decOff = on (pDecOff);
            const float env1 = e1.process (gate ? 1.0f : 0.0f, t (p (pA1) + sig (iA, i)), t (p (pD1) + sig (iD, i)), clampv (p (pS1) + sig (iS, i), 0.0f, 1.0f), t (decOff ? 0.02f : p (pD1) + sig (iD, i)), 0.0f, sampleRate);
            const float env2 = e2.process (gate ? 1.0f : 0.0f, t (p (pA2) + sig (iAtt2, i)), t (p (pD2) + sig (iDec2, i)), clampv (p (pS2) + sig (iSus2, i), 0.0f, 1.0f), t (decOff ? 0.02f : p (pD2) + sig (iDec2, i)), 0.0f, sampleRate);

            const float kbd = isConnected (iVoct) ? sig (iVoct, i) : Keys::oct (keys.m.note) + keys.bend();
            const float modSrc = isConnected (iMod) ? sig (iMod, i) : (sel (pVcaMod) == 0 ? lfo : (sel (pVcaMod) == 2 ? env1 : lfo + env1));
            const float base = kbd + (p (pTune) - 0.5f) * 2.0f;
            const float o1 = base + (p (pF1) - 0.5f) * 6.0f + sig (iF1, i) + (on (pModOff) ? modSrc * 0.4f : 0.0f);
            const float o2 = base + (p (pF2) - 0.5f) * 6.0f + (p (pBeat) - 0.5f) / 6.0f + sig (iF2, i) + modSrc * (on (pModOff) ? 0.4f : 0.0f);
            const float a = morph (v1, hz (o1, sampleRate), p (pW1) + sig (iW1, i), modSrc);
            const float b = morph (v2, hz (o2, sampleRate), p (pW2) + sig (iW2, i), modSrc);
            const float g1 = clampv (p (pV1) + sig (iV1, i), 0.0f, 1.0f), g2 = clampv (p (pV2) + sig (iV2, i), 0.0f, 1.0f);
            const float mix = a * g1 * 0.45f + b * g2 * 0.45f + nz * 1.0e-4f + sig (iAudio, i);
            const float adsSrc = isConnected (iAdsC) ? sig (iAdsC, i) : env1;
            const float mod = adsSrc * p (pAds) * 6.0f + kbd * p (pKeyb) * 1.5f + sig (iCut, i) * 2.0f;
            const float y0 = flt.process (mix, cutoffHz (p (pCut), mod), clampv (p (pRes) * 1.15f + sig (iRes, i), 0.0f, 1.15f), 1.5f, sampleRate);
            const float y = sat (y0 * env2 * p (pVol) * 1.4f);
            out (oOut)[i] = y; out (oPh)[i] = y;
            out (oLfo1)[i] = lfo; out (oLfo2)[i] = -lfo;
            out (o1_)[i] = a * 0.8f; out (o2_)[i] = b * 0.8f;
            out (oE1)[i] = env1; out (oE2)[i] = env2;
            out (oProc)[i] = clampv (sig (iIn1, i, 1.0f) * (p (pG1) - 0.5f) * 4.0f + sig (iIn2, i) * p (pOg) * 2.0f, -10.0f, 10.0f);
            out (oKey)[i] = kbd; out (oNz)[i] = nz * 0.7f;
        }
    }
private:
    /** Stufenlos: Dreieck - Haifischzahn - Saegezahn - Rechteck - schmaler Puls (Breite dann modulierbar). */
    float morph (Vco& v, float f, float w, float modSrc)
    {
        w = clampv (w, 0.0f, 1.0f);
        const float pw = w < 0.75f ? 0.5f : clampv (0.5f - (w - 0.75f) * 1.7f + modSrc * 0.1f, 0.06f, 0.94f);
        float sn, tr, saw, pu;
        v.tick (f, sampleRate, pw, false, sn, tr, saw, pu);
        if (w < 0.4f) return tr + (saw - tr) * w / 0.4f;
        if (w < 0.55f) return saw;
        if (w < 0.75f) return saw + (pu - saw) * (w - 0.55f) / 0.2f;
        return pu;
    }
    int pRate, pLfoVol, pTune, pF1, pW1, pV1, pCut, pRes, pA1, pD1, pS1, pVol, pPink, pLfoW, pModOff, pVcaMod, pDecOff, pG1, pOg, pBeat, pF2, pW2, pV2, pKeyb, pAds, pA2, pD2, pS2;
    int iRate, oLfo1, oLfo2, iMod, iF1, iW1, iV1, o1_, iCut, iRes, iGate, iA, iD, iS, oE1, iIn1, iIn2, oProc, oKey, oNz, iF2, iW2, iV2, o2_, iAudio, iVoct, iAdsC, oE2, iAtt2, iDec2, iSus2, oPh, oOut;
    Keys keys;
    Vco v1, v2;
    Ladder flt;
    Adsr e1, e2;
    Noise noise;
    double lfoPh = 0.0;
    float held = 0.0f, pink = 0.0f;
};
} // namespace

void registerDeviceKeys (std::vector<ModuleType>& list)
{
    addType<ProOne> (list, "x_pro1_synth", "PRO-1 Mono Synth", "Semi-Modular");
    addType<ProPoly> (list, "x_pro800_synth", "PRO-800 Poly Synth", "Semi-Modular");
    addType<DuoCat> (list, "x_cat_synth", "CAT Duophon Synth", "Semi-Modular");
    addType<TwinSem> (list, "x_2xm_synth", "2-XM Doppel-Expander", "Semi-Modular");
    addType<Poli> (list, "x_polivox_synth", "Polivoks Duophon Synth", "Semi-Modular");
    addType<Kobo> (list, "x_kobol_synth", "Kobol Expander", "Semi-Modular");
}
} // namespace mod
