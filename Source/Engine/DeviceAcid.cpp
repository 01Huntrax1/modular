/*
    Zwei Desktop-Synthesizer mit Schrittsequencer: semimodular (nach Art des Crave) und
    Acid-Bassline mit Umbauten (nach Art der TD-3-MO). Grafik, Namen und DSP sind eigene Naeherungen.
*/
#include "DeviceMore.h"
#include "ModuleFactory.h"

namespace mod
{
namespace
{
using namespace more;

inline float pole (float hz, double sr) { return 1.0f - std::exp (-kTwoPi * std::min (hz, 0.45f * (float) sr) / (float) sr); }

/** 16 Schritte je Muster, vier Muster; wird mit dem Patch gespeichert. */
struct Pattern
{
    struct Step { int note = 0; int flags = 0; };          // Note in Halbtoenen um C; flags: 1 Pause, 2 Akzent, 4 Slide, 8 Tie
    static constexpr int kSteps = 16, kBanks = 4;
    std::array<std::array<Step, kSteps>, kBanks> data {};
    std::array<int, kBanks> len {};
    std::atomic<int> version { 0 };

    Pattern()
    {
        static const int n[kSteps] = { 0, 0, 12, 0, 3, 0, 10, 12, 0, 0, 7, 0, 15, 0, 3, 5 };
        static const int f[kSteps] = { 2, 0, 4, 1, 0, 2, 4, 0, 0, 1, 2, 4, 0, 0, 4, 0 };
        for (int b = 0; b < kBanks; ++b)
        {
            for (int i = 0; i < kSteps; ++i) data[(size_t) b][(size_t) i] = { n[(i + 3 * b) % kSteps], f[(i + 5 * b) % kSteps] };
            len[(size_t) b] = kSteps;
        }
    }
    juce::String save() const
    {
        juce::String s;
        for (int b = 0; b < kBanks; ++b)
        {
            s << len[(size_t) b];
            for (auto& st : data[(size_t) b]) s << "," << st.note << "," << st.flags;
            s << ";";
        }
        return s;
    }
    void load (const juce::String& s)
    {
        const auto banks = juce::StringArray::fromTokens (s, ";", "");
        for (int b = 0; b < juce::jmin (kBanks, banks.size()); ++b)
        {
            const auto v = juce::StringArray::fromTokens (banks[b], ",", "");
            if (v.size() < 1 + 2 * kSteps) continue;
            len[(size_t) b] = juce::jlimit (1, kSteps, v[0].getIntValue());
            for (int i = 0; i < kSteps; ++i)
                data[(size_t) b][(size_t) i] = { juce::jlimit (-36, 48, v[1 + 2 * i].getIntValue()), v[2 + 2 * i].getIntValue() & 15 };
        }
        ++version;
    }
};

/** Bedienung und Ablauf, fuer beide Geraete gleich. */
class SeqSynth : public Panel
{
public:
    using Panel::Panel;
    juce::String getExtraState() const override { return pat.save(); }
    void setExtraState (const juce::String& s) override { pat.load (s); }
    int getStateVersion() const override { return pat.version.load(); }
    int panelState (const juce::String& key) const override
    {
        if (key == "@step") return shownStep.load();
        if (key == "@run") return shownRun.load();
        return -1;
    }

protected:
    /** 13 Tasten, Start/Stop, Aufnahme, Pause, Akzent, Slide, Tie, Loeschen. */
    void buildSequencer (float left, float right, float yKeys, float yRow)
    {
        static const char* names[13] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B", "C'" };
        const float step = (right - left) / 13.0f;
        for (int i = 0; i < 13; ++i)
        {
            const bool black = i == 1 || i == 3 || i == 6 || i == 8 || i == 10;
            const float x = left + step * ((float) i + 0.5f);
            pKey[(size_t) i] = btn (("key" + juce::String (i)).toRawUTF8(), names[i], x, yKeys, 46, black ? kBlk : kSil);
            text (x, yKeys + 36, names[i], 4);
        }
        const char* ids[7] = { "play", "rec", "rest", "acc_btn", "slide_btn", "tie", "clear" };
        const char* lbl[7] = { "PLAY/STOP", "REC", "REST", "ACCENT", "SLIDE", "TIE", "CLEAR" };
        for (int i = 0; i < 7; ++i)
        {
            const float x = left + (right - left) * ((float) i + 0.5f) / 7.0f;
            const bool latch = i == 0 || i == 1 || i == 3 || i == 4;
            pCmd[(size_t) i] = btn (ids[i], lbl[i], x, yRow, 42, i == 0 ? kRd : (i == 1 ? kOr : kWht), ! latch);
            text (x, yRow + 34, lbl[i], 4);
        }
    }
    void resetSeq()
    {
        clk.reset(); midi.reset(); keyE = {}; restE = {}; tieE = {}; clearE = {}; runE = false;
        pos = -1; rec = 0; recPrev = false; gateSeq = false; note = 0; accent = slide = false; clkPhase = 0.0;
    }

    /** Ein Sample. Liefert Tonhoehe (Oktaven), Gate, Akzent und Slide. */
    void sequence (const MidiEv* ev, int numEv, int& e, int i, int bank, bool extClock, float clock, float bpm)
    {
        auto& steps = pat.data[(size_t) bank];
        auto& len = pat.len[(size_t) bank];
        const bool recording = on (pCmd[1]), running = on (pCmd[0]);
        if (recording && ! recPrev) rec = 0;
        recPrev = recording;
        auto write = [&] (int n, int flags)
        {
            steps[(size_t) rec] = { n, flags | (on (pCmd[3]) ? 2 : 0) | (on (pCmd[4]) ? 4 : 0) };
            len = ++rec;
            rec %= Pattern::kSteps;
            ++pat.version;
        };
        bool entered = false;
        int entry = 0;
        while (e < numEv && ev[e].pos <= i)
        {
            const auto& m = ev[e++];
            midi.handle (m);
            if ((m.status & 0xF0) == 0x90 && m.d2 > 0) { entered = true; entry = (int) m.d1 - 48; midiAccent = m.d2 > 105; }
        }
        bool keyHeld = false;
        for (int k = 0; k < 13; ++k)
        {
            const bool down = p (pKey[(size_t) k]) > 0.5f;
            if (down) { keyHeld = true; keyNote = k; }
            if (keyE[(size_t) k].rising (down ? 1.0f : 0.0f)) { entered = true; entry = k; }
        }
        if (recording && entered) write (entry, 0);
        if (restE.rising (p (pCmd[2])) && recording) write (0, 1);
        if (tieE.rising (p (pCmd[5])) && recording) write (note, 8);
        if (clearE.rising (p (pCmd[6])))
        {
            steps.fill ({ 0, 1 });
            len = Pattern::kSteps; rec = 0; ++pat.version;
        }

        if (running && ! runE) { clk.reset(); pos = -1; }
        runE = running;
        const bool fire = clk.tick (extClock, clock, bpm, 4.0f, 0.0f, running, sampleRate);
        if (fire)
        {
            pos = (pos + 1) % juce::jlimit (1, Pattern::kSteps, len);
            const auto& st = steps[(size_t) pos];
            const auto& nx = steps[(size_t) ((pos + 1) % juce::jlimit (1, Pattern::kSteps, len))];
            clkPhase = 0.0;
            if (! (st.flags & 1))
            {
                if (! (st.flags & 8)) note = st.note;
                accent = (st.flags & 2) != 0;
            }
            slide = slideNext;
            slideNext = (st.flags & 4) != 0;
            tieNext = (nx.flags & 8) != 0;
            resting = (st.flags & 1) != 0;
        }
        clkPhase += 1.0 / std::max (200.0, clk.period);
        if (running)
        {
            gateSeq = pos >= 0 && ! resting && (clkPhase < 0.55 || slideNext || tieNext);
            const int transpose = midi.gate ? midi.note - 60 : 0;
            pitch = (float) (note + transpose) / 12.0f + midi.bend / 6.0f;
        }
        else
        {
            gateSeq = midi.gate || keyHeld;
            if (midi.gate) pitch = (float) (midi.note - 48) / 12.0f + midi.bend / 6.0f;
            else if (keyHeld) pitch = (float) keyNote / 12.0f;
            slide = false; slideNext = false;
            accent = (midi.gate && midiAccent) || on (pCmd[3]);
        }
        shownStep.store (running ? pos : (recording ? rec : -1));
        shownRun.store (running ? 1 : 0);
    }

    Pattern pat;
    StepClock clk;
    MonoMidi midi;
    std::array<int, 13> pKey {};
    std::array<int, 7> pCmd {};
    std::array<EdgeDetector, 13> keyE;
    EdgeDetector restE, tieE, clearE;
    float pitch = 0.0f;
    bool gateSeq = false, accent = false, slide = false;
    double clkPhase = 0.0;

private:
    int pos = -1, rec = 0, note = 0, keyNote = 0;
    bool recPrev = false, runE = false, slideNext = false, tieNext = false, resting = false, midiAccent = false;
    std::atomic<int> shownStep { -1 }, shownRun { 0 };
};

//======================================================================
class Carve : public SeqSynth
{
public:
    Carve() : SeqSynth ("x_carve", 1500, 760, 0)
    {
        face (0xff23242a, 0xff17181c, true);
        box (8, 8, 1492, 156);
        auto top = [this] (int i) { return 52.0f + 82.0f * (float) i; };
        static const char* inId[18] = { "osc_cv", "osc_fm", "osc_mod", "vcf_cut", "vcf_res", "mix1", "mix2", "vcmix_cv", "mult",
                                        "mix_cv", "ext", "tempo", "playstop", "reset", "hold", "env_gate", "vca_cv", "lfo_rate" };
        static const char* inLb[18] = { "OSC CV", "OSC FM", "OSC MOD", "VCF CUT", "VCF RES", "MIX 1", "MIX 2", "VC MIX", "MULT",
                                        "MIX CV", "EXT IN", "TEMPO", "PLAY", "RESET", "HOLD", "ENV GT", "VCA CV", "LFO RT" };
        for (int i = 0; i < 18; ++i) iJ[(size_t) i] = ji (inId[i], inLb[i], top (i), 52, inLb[i], -30);
        static const char* outId[15] = { "mult1", "mult2", "pulse", "saw", "env", "noise", "out", "phones", "lfo_tri", "lfo_squ", "vcmix", "assign", "kb_cv", "gate", "vcf" };
        static const char* outLb[15] = { "MULT 1", "MULT 2", "PULSE", "SAW", "ENV", "NOISE", "VCA", "PHONES", "LFO TRI", "LFO SQU", "VC MIX", "ASSIGN", "KB CV", "GATE", "VCF" };
        for (int i = 0; i < 15; ++i) oJ[(size_t) i] = jo (outId[i], outLb[i], top (i) + 123, 122, outLb[i], -30);

        text (200, 176, "OSCILLATOR (VCO)", 5); text (860, 176, "FILTER (VCF)", 5); text (1400, 176, "OUTPUT", 5);
        pFreq = k ("frequency", "Frequency", 0.5f, 90, 236, 66, "FREQUENCY");
        pPw = k ("pulse_width", "Pulse Width", 0.5f, 230, 236, 66, "PULSE WIDTH");
        pOsm = k ("osc_mod", "Osc Mod", 0.0f, 370, 236, 66, "OSC MOD");
        pMix = k ("mix", "Mix VCO/Noise", 0.0f, 510, 236, 66, "MIX");
        pShape = sw ("shape", "Shape", { "Pulse", "Saw" }, 1, 230, 310, 14); text (270, 310, "SHAPE", 4);
        pSrc = sw ("mod_source", "VCO Mod Source", { "Env/Osc", "LFO" }, 1, 350, 310, 14); text (390, 310, "SRC", 4);
        pDst = sw ("mod_dest", "VCO Mod Dest", { "Width", "Freq" }, 1, 470, 310, 14); text (512, 310, "DEST", 4);
        pCut = k ("cutoff", "Cutoff", 0.55f, 710, 236, 66, "CUTOFF");
        pRes = k ("resonance", "Resonance", 0.3f, 850, 236, 66, "RESONANCE");
        pVcfMod = k ("vcf_mod", "VCF Mod", 0.35f, 990, 236, 66, "VCF MOD");
        pMode = sw ("vcf_mode", "Mode", { "Low Pass", "High Pass" }, 0, 710, 310, 14); text (750, 310, "LP/HP", 4);
        pVSrc = sw ("vcf_source", "VCF Mod Source", { "Env", "LFO" }, 0, 850, 310, 14); text (890, 310, "SRC", 4);
        pPol = sw ("polarity", "Mod Polarity", { "Negative", "Positive" }, 1, 990, 310, 14); text (1032, 310, "+/-", 4);
        pVol = k ("volume", "Volume", 0.7f, 1400, 236, 66, "VOLUME");
        pVca = sw ("vca_mode", "VCA Mode", { "Env", "On" }, 0, 1400, 310, 14); text (1442, 310, "VCA", 4);

        text (200, 352, "ENVELOPE", 5); text (850, 352, "MODULATION", 5); text (1200, 352, "UTILITY", 5);
        pA = k ("attack", "Attack", 0.05f, 90, 412, 60, "ATTACK"); pD = k ("decay", "Decay", 0.4f, 230, 412, 60, "DECAY");
        pS = k ("sustain", "Sustain", 0.5f, 370, 412, 60, "SUSTAIN"); pSusOn = sw ("sustain_on", "Sustain On/Off", { "Off", "On" }, 1, 510, 412, 20); text (510, 446, "SUSTAIN", 4);
        pLfo = k ("lfo_rate_k", "LFO Rate", 0.4f, 750, 412, 60, "LFO RATE");
        pWave = sw ("lfo_shape", "LFO Shape", { "Square", "Triangle" }, 1, 900, 412, 20); text (900, 446, "SHAPE", 4);
        pGlide = k ("glide", "Glide", 0.0f, 1100, 412, 60, "GLIDE");
        pVcMix = k ("vc_mix", "VC Mix", 0.5f, 1240, 412, 60, "VC MIX");
        pAssign = rot ("assign_sel", "Assign", { "Accent", "Clock", "Clock /2", "Clock /4", "Step Ramp", "Step Saw", "Step Tri", "Random", "Step 1" }, 1, 1400, 412, 52, kBlk); text (1400, 448, "ASSIGN", 4);

        line (8, 470, 1492, 470);
        pTempo = k ("tempo_k", "Tempo / Gate Length", 0.45f, 90, 560, 70, "TEMPO");
        pBank = rot ("pattern", "Pattern", { "1", "2", "3", "4" }, 0, 90, 680, 52, kBlk); text (90, 718, "PATTERN", 4);
        buildSequencer (200, 1490, 540, 660);
        for (int i = 0; i < 16; ++i) led (320.0f + 70.0f * (float) i, 604, 14, kRd, "@step", i);
    }
    void prepare (double s) override { sampleRate = s; reset(); }
    void reset() override
    {
        resetSeq(); vco.reset(); ladder.reset(); hp1 = {}; hp2 = {}; env.reset(); lfoPh = 0.0; glide = 0.0f; stepCount = 0; rnd = 0.0f; lastPos = -1; vcaOn = 0.0f;
    }
    void process (int n) override
    {
        std::array<MidiEv, 64> events;
        const int numEv = collectMidi (ctx, n, events);
        int e = 0;
        const int bank = sel (pBank);
        for (int i = 0; i < n; ++i)
        {
            // Takt: Tempo-Eingang hat Vorrang
            const bool extClk = isConnected (iJ[11]);
            if (isConnected (iJ[12]) && playE.rising (sig (iJ[12], i))) extRun = ! extRun;
            if (isConnected (iJ[13]) && rstE.rising (sig (iJ[13], i))) clk.reset();
            const float holdIn = sig (iJ[14], i);
            sequence (events.data(), numEv, e, i, bank, extClk, holdIn > 0.6f ? 0.0f : sig (iJ[11], i), 30.0f + 270.0f * p (pTempo));

            const float kb = pitch;
            const float g = (p (pGlide) * p (pGlide)) * 2.0f;
            glide += (kb - glide) * (g < 0.001f ? 1.0f : pole (0.7f / g, sampleRate));
            const bool gate = isConnected (iJ[15]) ? sig (iJ[15], i) > 0.5f : (gateSeq || extRun || holdIn > 0.6f);

            const float ev = env.process (gate ? 1.0f : 0.0f, 0.002f * std::pow (1500.0f, p (pA)), 0.002f * std::pow (2500.0f, p (pD)),
                                          on (pSusOn) ? p (pS) : 0.0f, 0.002f * std::pow (2500.0f, p (pD)), 0.0f, sampleRate);

            lfoPh += std::min (0.1f * std::pow (3500.0f, p (pLfo)) * std::exp2 (sig (iJ[17], i) * 3.0f), 0.45f * (float) sampleRate) / sampleRate;
            lfoPh -= std::floor (lfoPh);
            const float tri = 1.0f - 4.0f * std::abs ((float) lfoPh - 0.5f), squ = lfoPh < 0.5 ? 1.0f : -1.0f;
            const float lfo = on (pWave) ? tri : squ;
            const float nz = noise.next();

            const float modSrc = on (pSrc) ? lfo : (isConnected (iJ[2]) ? sig (iJ[2], i) : ev);
            const float modAmt = p (pOsm) * modSrc;
            const float oct = glide + sig (iJ[0], i) + (p (pFreq) - 0.5f) * 2.0f + sig (iJ[1], i) + (on (pDst) ? modAmt * 1.5f : 0.0f);
            const float pw = 0.05f + 0.9f * p (pPw) + (on (pDst) ? 0.0f : modAmt * 0.45f);
            float sn, tr, saw, pls;
            vco.tick (65.406 * std::exp2 (clampv (oct, -5.0f, 8.0f)), sampleRate, pw, false, sn, tr, saw, pls);
            const float osc = on (pShape) ? -saw : pls;
            const float other = isConnected (iJ[10]) ? sig (iJ[10], i) : nz;
            const float mix = clampv (p (pMix) + sig (iJ[9], i), 0.0f, 1.0f);
            const float x = osc * (1.0f - mix) + other * mix;

            const float fmod = (on (pVSrc) ? lfo : ev) * p (pVcfMod) * (on (pPol) ? 6.0f : -6.0f);
            const float fc = 20.0f * std::exp2 (p (pCut) * 10.0f + fmod + sig (iJ[3], i) * 3.0f);
            const float res = clampv (p (pRes) * 1.05f + sig (iJ[4], i), 0.0f, 1.05f);
            float y;
            if (on (pMode))
            {
                float lp, bp, hp, h2;
                hp1.process (x, clampv (fc, 20.0f, 0.4f * (float) sampleRate), 0.6f, sampleRate, lp, bp, hp);
                hp2.process (hp, clampv (fc, 20.0f, 0.4f * (float) sampleRate), 0.7f + 8.0f * res * res, sampleRate, lp, bp, h2);
                y = std::tanh (h2 * 0.8f);
            }
            else
                y = ladder.process (x, fc, res, 1.2f, sampleRate);

            vcaOn += ((on (pVca) ? 1.0f : ev) - vcaOn) * pole (400.0f, sampleRate);
            const float amp = clampv (vcaOn + sig (iJ[16], i), 0.0f, 1.0f);
            const float o = y * amp * p (pVol) * 1.3f;

            const int stepNow = panelState ("@step");
            if (stepNow != lastPos) { lastPos = stepNow; ++stepCount; rnd = 0.5f * (noise.next() + 1.0f); }
            const float ph = (float) std::min (1.0, clkPhase);
            float as = 0.0f;
            switch (sel (pAssign))
            {
                case 0: as = accent && gate ? 1.0f : 0.0f; break;
                case 1: as = clkPhase < 0.5 ? 1.0f : 0.0f; break;
                case 2: as = (stepCount & 1) != 0 ? 1.0f : 0.0f; break;
                case 3: as = (stepCount & 2) != 0 ? 1.0f : 0.0f; break;
                case 4: as = ph; break;
                case 5: as = 1.0f - ph; break;
                case 6: as = 1.0f - std::abs (2.0f * ph - 1.0f); break;
                case 7: as = rnd; break;
                default: as = stepNow == 0 && clkPhase < 0.5 ? 1.0f : 0.0f; break;
            }

            const float m = sig (iJ[8], i);
            const float a1 = sig (iJ[5], i), a2 = sig (iJ[6], i, 1.0f);
            const float t = clampv (p (pVcMix) + sig (iJ[7], i), 0.0f, 1.0f);
            const float values[15] = { m, m, pls, -saw, ev, nz, sat (o), sat (o), tri, squ, a1 * (1.0f - t) + a2 * t, as, glide, gate ? 1.0f : 0.0f, sat (y) };
            for (int c = 0; c < 15; ++c) out (oJ[(size_t) c])[i] = values[c];
        }
    }
private:
    std::array<int, 18> iJ {};
    std::array<int, 15> oJ {};
    int pFreq, pPw, pOsm, pMix, pShape, pSrc, pDst, pCut, pRes, pVcfMod, pMode, pVSrc, pPol, pVol, pVca,
        pA, pD, pS, pSusOn, pLfo, pWave, pGlide, pVcMix, pAssign, pTempo, pBank;
    Vco vco;
    Ladder ladder;
    Svf hp1, hp2;
    Adsr env;
    Noise noise;
    EdgeDetector playE, rstE;
    bool extRun = false;
    double lfoPh = 0.0;
    float glide = 0.0f, rnd = 0.0f, vcaOn = 0.0f;
    int stepCount = 0, lastPos = -1;
};

//======================================================================
class AcidMod : public SeqSynth
{
public:
    AcidMod() : SeqSynth ("x_acidmod", 1500, 760, 0)
    {
        face (0xffc9cbd0, 0xffb4b6bc, false);
        box (8, 8, 1492, 110);
        static const char* inId[8] = { "filter_in", "fm_in", "cutoff_cv", "accent_in", "slide_in", "gate_in", "cv_in", "sync_in" };
        static const char* inLb[8] = { "FILTER IN", "FILTER FM", "FILTER CV", "ACCENT IN", "SLIDE IN", "GATE IN", "CV IN", "SYNC IN" };
        for (int i = 0; i < 8; ++i) iJ[(size_t) i] = ji (inId[i], inLb[i], 70.0f + 110.0f * (float) i, 70, inLb[i], -34);
        static const char* outId[5] = { "accent_out", "gate_out", "cv_out", "filter_out", "out" };
        static const char* outLb[5] = { "ACC OUT", "GATE OUT", "CV OUT", "FILT OUT", "OUTPUT" };
        for (int i = 0; i < 5; ++i) oJ[(size_t) i] = jo (outId[i], outLb[i], 980.0f + 115.0f * (float) i, 70, outLb[i], -34);

        static const char* kid[6] = { "tune", "cutoff", "resonance", "envmod", "decay", "accent" };
        static const char* klb[6] = { "TUNE", "CUTOFF", "RESONANCE", "ENVELOPE", "DECAY", "ACCENT" };
        static const float kdef[6] = { 0.5f, 0.35f, 0.7f, 0.5f, 0.4f, 0.6f };
        for (int i = 0; i < 6; ++i) pMain[(size_t) i] = k (kid[i], klb[i], kdef[i], 75.0f + 118.0f * (float) i, 180, 68, klb[i], kSil, kBlk);
        pSoft = k ("soft_attack", "Soft Attack", 0.0f, 800, 180, 60, "SOFT ATTACK");
        pNDec = k ("normal_decay", "Normal Decay", 0.4f, 915, 180, 60, "NORM DEC");
        pADec = k ("accent_decay", "Accent Decay", 0.2f, 1030, 180, 60, "ACC DEC");
        pTrack = k ("tracking", "Filter Tracking", 0.0f, 1145, 180, 60, "TRACKING");
        pDrive = k ("overdrive", "Overdrive", 0.0f, 1260, 180, 60, "OVERDRIVE");
        pFm = k ("filter_fm", "Filter FM", 0.0f, 1400, 180, 60, "FILTER FM");

        pTempo = k ("tempo_k", "Tempo", 0.45f, 90, 320, 90, "TEMPO");
        pWave = sw ("wave", "Waveform", { "Saw", "Off", "Square" }, 0, 210, 320, 30); text (210, 368, "WAVE", 4);
        pSub = sw ("sub", "Sub Osc", { "Off", "On" }, 0, 300, 320, 20); text (300, 368, "SUB", 4);
        pSubLvl = sw ("sub_level", "Sub Level", { "Low", "Mid", "High" }, 1, 380, 320, 30); text (380, 368, "SUB LVL", 4);
        pBank = rot ("pattern", "Pattern Group", { "I", "II", "III", "IV" }, 0, 500, 320, 80, kBlk); text (500, 374, "PATTERN GROUP", 4);
        pSlideT = k ("slide_time", "Slide Time", 0.3f, 660, 320, 66, "SLIDE TIME");
        pSpeed = sw ("sweep_speed", "Sweep Speed", { "Fast", "Normal", "Slow" }, 1, 780, 320, 30); text (780, 368, "SWEEP SPD", 4);
        pSweep = sw ("accent_sweep", "Accent Sweep", { "Off", "High Res", "Normal" }, 2, 890, 320, 30); text (890, 368, "ACC SWEEP", 4);
        pVol = k ("volume", "Volume", 0.7f, 1150, 320, 90, "VOLUME", kSil, kBlk);
        pMuff = sw ("muffler", "Muffler", { "Off", "1", "2" }, 0, 1300, 320, 30); text (1300, 368, "MUFFLER", 4);

        line (8, 400, 1492, 400);
        for (int i = 0; i < 16; ++i) { led (120.0f + 84.0f * (float) i, 430, 16, kRd, "@step", i); text (120.0f + 84.0f * (float) i, 456, juce::String (i + 1).toRawUTF8(), 4); }
        buildSequencer (20, 1480, 530, 660);
    }
    void prepare (double s) override { sampleRate = s; reset(); }
    void reset() override
    {
        resetSeq(); vco.reset(); subPh = 0.0; ladder.reset(); meg = 0.0f; cap = 0.0f; vca = 0.0f; glide = 0.0f; gatePrev = false;
        dcIn = dcOut = muff = fmState = 0.0f;
    }
    void process (int n) override
    {
        std::array<MidiEv, 64> events;
        const int numEv = collectMidi (ctx, n, events);
        int e = 0;
        const int bank = sel (pBank), wave = sel (pWave);
        const float tune = (p (pMain[0]) - 0.5f) * 2.0f, cut = p (pMain[1]), res = p (pMain[2]), envAmt = p (pMain[3]), accAmt = p (pMain[5]);
        for (int i = 0; i < n; ++i)
        {
            sequence (events.data(), numEv, e, i, bank, isConnected (iJ[7]), sig (iJ[7], i), 40.0f + 260.0f * p (pTempo));
            const bool gate = isConnected (iJ[5]) ? sig (iJ[5], i) > 0.5f : gateSeq;
            const bool acc = isConnected (iJ[3]) ? sig (iJ[3], i) > 0.5f : accent;
            const bool sl = isConnected (iJ[4]) ? sig (iJ[4], i) > 0.5f : slide;
            const float cv = isConnected (iJ[6]) ? sig (iJ[6], i) : pitch;
            glide += (cv - glide) * (sl ? pole (1.0f / (0.02f + 0.5f * p (pSlideT)), sampleRate) : 1.0f);

            if (gate && ! gatePrev) { meg = 1.0f; accentNow = acc; }
            if (gate && sl) accentNow = acc;
            gatePrev = gate;
            // "Decay" gilt fuer normale Noten zusammen mit dem Normal-Decay-Regler, Akzente haben ihren eigenen
            const float decay = accentNow ? 0.05f * std::pow (50.0f, p (pADec))
                                          : 0.1f * std::pow (30.0f, 0.5f * (p (pMain[4]) + p (pNDec)));
            meg *= decayCoef (decay * 1.8f, sampleRate);

            // Akzent-Sweep: Kondensator laedt sich bei Akzenten auf
            static const float sweepT[3] = { 0.04f, 0.1f, 0.25f };
            const int sweep = sel (pSweep);
            const float target = accentNow && sweep != 0 ? meg * accAmt : 0.0f;
            cap += (target - cap) * pole (1.0f / (kTwoPi * sweepT[sel (pSpeed)]), sampleRate);

            const float attack = accentNow ? 0.003f : 0.003f + 0.15f * p (pSoft);
            if (gate) vca += (1.0f - vca) * pole (0.35f / attack, sampleRate);
            else vca *= decayCoef (0.02f, sampleRate);

            const double f = 65.406 * std::exp2 (clampv (glide + tune, -4.0f, 7.0f));
            float sn, tr, saw, pls;
            vco.tick (f, sampleRate, 0.47f, false, sn, tr, saw, pls);
            float osc = wave == 0 ? -saw : (wave == 2 ? pls * 0.8f : 0.0f);
            subPh += std::min (f * 0.5 / sampleRate, 0.45);
            subPh -= std::floor (subPh);
            if (on (pSub)) osc += (subPh < 0.5 ? 1.0f : -1.0f) * (0.25f + 0.25f * (float) sel (pSubLvl));
            const float drive = p (pDrive);
            float x = osc * 0.7f + sig (iJ[0], i);
            if (drive > 0.001f) x = std::tanh (x * (1.0f + 6.0f * drive));

            const float resNow = clampv (res * 0.98f + (sweep == 1 ? cap * 0.25f : 0.0f), 0.0f, 1.02f);
            const float fm = p (pFm) * fmState * 2.0f + sig (iJ[1], i) * p (pFm) * 4.0f;
            const float fc = 40.0f * std::exp2 (cut * 6.5f + envAmt * meg * 4.5f + cap * 2.5f + p (pTrack) * glide + sig (iJ[2], i) * 3.0f + fm);
            float y = ladder.process (x, fc, resNow, 1.1f, sampleRate);
            fmState = y;
            const float hp = y - dcIn + (1.0f - pole (60.0f, sampleRate)) * dcOut;
            dcIn = y; dcOut = hp;

            float o = hp * vca * (1.0f + (accentNow ? accAmt * 0.8f : 0.0f)) * p (pVol) * 1.4f;
            const int m = sel (pMuff);
            if (m > 0)
            {
                o = std::tanh (o * 1.5f) / 1.35f;
                muff += (o - muff) * pole (m == 1 ? 5000.0f : 2200.0f, sampleRate);
                o = muff;
            }
            const float values[5] = { acc && gate ? 1.0f : 0.0f, gate ? 1.0f : 0.0f, glide, sat (hp), sat (o) };
            for (int c = 0; c < 5; ++c) out (oJ[(size_t) c])[i] = values[c];
        }
    }
private:
    std::array<int, 8> iJ {};
    std::array<int, 5> oJ {};
    std::array<int, 6> pMain {};
    int pSoft, pNDec, pADec, pTrack, pDrive, pFm, pTempo, pWave, pSub, pSubLvl, pBank, pSlideT, pSpeed, pSweep, pVol, pMuff;
    Vco vco;
    Ladder ladder;
    double subPh = 0.0;
    float meg = 0.0f, cap = 0.0f, vca = 0.0f, glide = 0.0f, dcIn = 0.0f, dcOut = 0.0f, muff = 0.0f, fmState = 0.0f;
    bool gatePrev = false, accentNow = false;
};
} // namespace

void registerDeviceAcid (std::vector<ModuleType>& list)
{
    more::addType<Carve> (list, "x_carve", "Carve Semimodular-Synth", "Semi-Modular");
    more::addType<AcidMod> (list, "x_acidmod", "Acid Mod 3 Bassline", "Semi-Modular");
}
} // namespace mod
