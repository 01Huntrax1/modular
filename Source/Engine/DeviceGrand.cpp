/* Zwei grosse semi-modulare Synthesizer mit Arpeggiator/Sequencer als Rack-Module (eigene Naeherungen). */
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
using blocks::Svf;
using blocks::Vco;

inline juce::String nm (const char* stem, int i) { return juce::String (stem) + juce::String (i); }

/** Gehaltene Tasten, Arpeggiator und Schrittsequencer mit zwoelf Speicherplaetzen. */
struct ArpSeq
{
    static constexpr int kSlots = 12, kSteps = 256;
    enum { Rest = -1, Tie = -2 };
    std::array<std::array<std::atomic<int>, kSteps>, kSlots> data {};
    std::array<std::atomic<int>, kSlots> len {};
    std::atomic<int> version { 0 };
    std::array<int, 128> held {};
    int count = 0, note = 60, velocity = 100, idx = 0, dir = 1, lastMode = -1, recSlot = -1;
    float wheel = 1.0f, bend = 0.0f;
    bool gate = false, trigger = false;
    double phase = 1.0;
    bool fresh = false;
    uint32_t rnd = 9157u;

    void reset() { count = 0; gate = trigger = false; idx = 0; dir = 1; phase = 1.0; note = 60; bend = 0.0f; recSlot = -1; }

    void midi (const MidiEv& e, int mode, int slot)
    {
        const int type = e.status & 0xF0;
        if (type == 0x90 && e.d2 > 0)
        {
            remove (e.d1);
            if (count < 128) held[(size_t) count++] = e.d1;
            velocity = e.d2;
            fresh = true;
            if (mode == 2) record (slot, e.d1);
        }
        else if (type == 0x80 || type == 0x90) remove (e.d1);
        else if (type == 0xE0) bend = ((float) (e.d1 | (e.d2 << 7)) - 8192.0f) / 8192.0f;
        else if (type == 0xB0 && e.d1 == 1) wheel = (float) e.d2 / 127.0f;
        else if (type == 0xB0 && (e.d1 == 123 || e.d1 == 120)) count = 0;
    }
    void remove (int n)
    {
        int w = 0;
        for (int i = 0; i < count; ++i) if (held[(size_t) i] != n) held[(size_t) w++] = held[(size_t) i];
        count = w;
    }
    /** Beim Wechsel nach REC wird der Platz mit der ersten Eingabe neu begonnen. */
    void record (int slot, int value)
    {
        if (recSlot != slot) { recSlot = slot; len[(size_t) slot] = 0; }
        const int n = len[(size_t) slot].load();
        if (n < kSteps) { data[(size_t) slot][(size_t) n] = value; len[(size_t) slot] = n + 1; ++version; }
    }

    /** Liefert Note und Gate; hz ist die Schrittfrequenz. */
    void tick (bool play, int mode, int direction, int octaves, int slot, double hz, bool extPatched, bool extPulse, bool ratchet, double sr)
    {
        trigger = false;
        if (mode != lastMode) { lastMode = mode; if (mode != 2) recSlot = -1; idx = 0; }
        const bool running = play && mode != 2 && (mode == 0 ? count > 0 : len[(size_t) slot].load() > 0);
        if (! running)
        {
            if (fresh) trigger = true;
            fresh = false;
            gate = count > 0;
            if (count > 0) note = held[(size_t) count - 1];
            phase = 1.0; idx = 0;
            return;
        }
        fresh = false;
        bool step = false;
        if (extPatched) { step = extPulse; phase += hz / sr; }
        else
        {
            phase += hz / sr;
            if (phase >= 1.0) { phase -= std::floor (phase); step = true; }
        }
        if (step)
        {
            if (extPatched) phase = 0.0;
            if (mode == 0) arpStep (direction, octaves); else seqStep (slot);
        }
        const double pos = ratchet ? std::fmod (phase * 2.0, 1.0) : phase;
        if (ratchet && ! step && pos < hz * 2.0 / sr) trigger = true;
        const bool tieNext = mode == 1 && data[(size_t) slot][(size_t) (idx % std::max (1, len[(size_t) slot].load()))].load() == Tie;
        gate = sounding && (tieNext || pos < 0.55);
    }

    bool sounding = true;
    void arpStep (int direction, int octaves)
    {
        const int total = count * octaves;
        if (direction == 2) { rnd = rnd * 1664525u + 1013904223u; idx = (int) ((rnd >> 8) % (uint32_t) total); }
        else if (direction == 1 && total > 1)
        {
            idx += dir;
            if (idx >= total) { idx = total - 2; dir = -1; }
            else if (idx < 0) { idx = 1; dir = 1; }
        }
        else idx = (idx + 1) % total;
        idx = clampv (idx, 0, total - 1);
        note = held[(size_t) (idx % count)] + 12 * (idx / count);
        sounding = true; trigger = true;
    }
    void seqStep (int slot)
    {
        const int n = len[(size_t) slot].load();
        const int v = data[(size_t) slot][(size_t) (idx % n)].load();
        idx = (idx + 1) % n;
        if (v >= 0) { note = v; sounding = true; trigger = true; }
        else if (v == Rest) sounding = false;
    }

    juce::String save() const
    {
        juce::String s;
        for (int k2 = 0; k2 < kSlots; ++k2)
        {
            for (int i = 0; i < len[(size_t) k2].load(); ++i) s << data[(size_t) k2][(size_t) i].load() << ",";
            s << ";";
        }
        return s;
    }
    void load (const juce::String& state)
    {
        const auto slots = juce::StringArray::fromTokens (state, ";", "");
        for (int k2 = 0; k2 < std::min (slots.size(), kSlots); ++k2)
        {
            const auto steps = juce::StringArray::fromTokens (slots[k2], ",", "");
            int n = 0;
            for (auto& t : steps) if (t.isNotEmpty() && n < kSteps) data[(size_t) k2][(size_t) n++] = t.getIntValue();
            len[(size_t) k2] = n;
        }
    }
};

/** Gemeinsames Geruest beider Geraete. */
class MoogBase : public Panel
{
public:
    using Panel::Panel;
    juce::String getExtraState() const override { return seq.save(); }
    void setExtraState (const juce::String& s) override { seq.load (s); }
    int getStateVersion() const override { return seq.version.load(); }

protected:
    ArpSeq seq;
    Noise noise;

    int kn (const char* id, const char* name, float def, float x, float y, const char* label, float d = 52.0f)
    {
        const int i = k (id, name, def, x, y, d, nullptr, kBlk, kWht);
        if (label != nullptr) text (x, y + d * 0.5f + 18.0f, label, 4);
        return i;
    }
    int in_ (const char* id, const char* name, float x, float y, const char* label) { return ji (id, name, x, y, label, 26); }
    int out_ (const char* id, const char* name, float x, float y, const char* label) { return jo (id, name, x, y, label, 26); }

    static float rateHz (float x) { return 0.05f * std::pow (400.0f, x); }
    static float envTime (float x) { return 0.001f + x * x * x * 10.0f; }
};

// ================================================================ Zwei VCOs, Ladder, Federhall
class Matron : public MoogBase
{
public:
    Matron() : MoogBase ("x_matron_synth", 1940, 464, 3)
    {
        face (0xff1a1a1d, 0xff101012, true);
        for (float x : { 207.0f, 502.0f, 800.0f, 955.0f, 1100.0f, 1400.0f, 1690.0f, 1840.0f }) line (x, 6, x, 458);
        tint (1890, 440, "MATRONA", 8, kWht);

        oGate = out_ ("gateout", "Gate Out", 137, 14, "GATE OUT"); oKb = out_ ("kbout", "KB Out", 100, 66, "KB OUT"); oVel = out_ ("kbvel", "KB Vel Out", 174, 66, "KB VEL");
        pRate = kn ("arprate", "Arp/Seq Rate", 0.6f, 128, 155, "RATE");
        pPlay = push ("play", "Arp/Seq Play", { "Off", "Play" }, 0, 180, 215, 28, kGn, 6); text (180, 238, "PLAY", 3);
        led (128, 218, 9, kRd, "@beat", 1);
        pMode = sw ("arpmode", "Mode", { "ARP", "SEQ", "REC" }, 0, 130, 268, 16); text (130, 296, "ARP SEQ REC", 3);
        pDir = sw ("direction", "Direction", { "Order", "Fwd/Bwd", "Random" }, 0, 130, 346, 16); text (130, 374, "DIRECTION", 3);
        pOct = sw ("octseq", "Oct / Seq", { "1", "2", "3" }, 0, 130, 422, 16); text (130, 450, "OCT / SEQ", 3);

        iRate = in_ ("ratein", "Mod Rate In", 256, 14, "RATE IN"); oWave = out_ ("waveout", "Mod Wave Out", 465, 14, "WAVE OUT");
        iSync = in_ ("syncin", "Mod Sync In", 325, 66, "SYNC IN"); oSh = out_ ("shout", "S/H Out", 394, 66, "S/H OUT");
        pLfo = kn ("modrate", "Mod Rate", 0.55f, 352, 155, "RATE"); led (360, 216, 9, kRd, "@lfo", 1);
        pModPitch = kn ("pitchamt", "Pitch Amount", 0.0f, 282, 285, "PITCH AMT"); pModCut = kn ("cutamt", "Cutoff Amount", 0.0f, 424, 285, "CUTOFF AMT");
        pModPw = kn ("pwamt", "Pulse Width Amount", 0.0f, 282, 408, "PW AMT");
        pLfoW = rot ("modwave", "Mod Waveform", { "Sine", "Saw", "Ramp", "Square" }, 0, 425, 408, 52, kBlk); text (425, 448, "WAVEFORM", 4);

        oW1 = out_ ("wave1out", "Osc 1 Out", 581, 14, "WAVE OUT"); oW2 = out_ ("wave2out", "Osc 2 Out", 718, 14, "WAVE OUT");
        iP1 = in_ ("pitch1", "Pitch 1 In", 545, 66, "PITCH IN"); iPwm = in_ ("pwm", "PWM In", 619, 66, "PWM IN");
        iP2 = in_ ("pitch2", "Pitch 2 In", 681, 66, "PITCH IN"); iFm = in_ ("linfm", "Lin FM In", 755, 66, "LIN FM IN");
        pOct1 = rot ("octave1", "Octave 1", { "32'", "16'", "8'", "4'" }, 1, 576, 155, 52, kBlk); text (576, 200, "OCTAVE", 4);
        pOct2 = rot ("octave2", "Octave 2", { "16'", "8'", "4'", "2'" }, 1, 716, 155, 52, kBlk); text (716, 200, "OCTAVE", 4);
        pSync = push ("sync", "Osc Sync", { "Off", "On" }, 0, 581, 288, 54, kRd, 6); text (581, 332, "SYNC", 4);
        pFreq = kn ("frequency", "Osc 2 Frequency", 0.51f, 713, 285, "FREQUENCY");
        const juce::StringArray waves { "Triangle", "Saw", "Square", "Pulse" };
        pW1 = rot ("wave1", "Waveform 1", waves, 1, 577, 408, 52, kBlk); text (577, 448, "WAVEFORM", 4);
        pW2 = rot ("wave2", "Waveform 2", waves, 1, 712, 408, 52, kBlk); text (712, 448, "WAVEFORM", 4);

        iM1 = in_ ("osc1in", "Mixer Osc 1 In", 835, 14, "OSC 1 IN"); iM2 = in_ ("osc2in", "Mixer Osc 2 In", 908, 14, "OSC 2 IN");
        iMn = in_ ("noisein", "Mixer Noise In", 835, 66, "NOISE IN"); oMix = out_ ("mixout", "Mixer Out", 908, 66, "OUTPUT");
        pL1 = kn ("level1", "Oscillator 1", 0.7f, 870, 155, "OSCILLATOR 1"); pL2 = kn ("level2", "Oscillator 2", 0.6f, 870, 285, "OSCILLATOR 2");
        pLn = kn ("noise", "Noise", 0.0f, 870, 408, "NOISE");

        iMult = in_ ("multin", "Mult 1", 987, 14, nullptr); oMu[0] = out_ ("mult2", "Mult 2", 1061, 14, nullptr);
        oMu[1] = out_ ("mult3", "Mult 3", 987, 66, nullptr); oMu[2] = out_ ("mult4", "Mult 4", 1061, 66, nullptr);
        box (987, 14, 1061, 66); text (1024, 90, "MULT", 4);
        pHp = kn ("highpass", "High Pass", 0.2f, 1024, 155, "HIGH PASS");
        iHp = in_ ("hpin", "High Pass In", 988, 244, "INPUT"); oHp = out_ ("hpout", "High Pass Out", 1060, 244, "OUTPUT");
        pAtt = kn ("attenuator", "Attenuator", 0.75f, 1024, 345, "ATTENUATOR");
        iAtt = in_ ("attin", "Attenuator In", 988, 430, "INPUT"); oAtt = out_ ("attout", "Attenuator Out", 1060, 430, "OUTPUT");

        iVcf = in_ ("filterin", "Filter In", 1141, 14, "INPUT"); oVcf = out_ ("filterout", "Filter Out", 1353, 14, "OUTPUT");
        iEa = in_ ("envamtin", "Env Amount In", 1210, 66, "ENV AMT IN"); iCut = in_ ("cutoffin", "Cutoff In", 1283, 66, "CUTOFF IN");
        pCut = k ("cutoff", "Cutoff", 0.55f, 1247, 165, 92, nullptr); text (1247, 228, "CUTOFF", 4);
        pKbd = sw ("kbdtrack", "Keyboard Tracking", { "1:2", "Off", "1:1" }, 1, 1245, 296, 16); text (1245, 328, "1:2 OFF 1:1", 3);
        pEnvAmt = kn ("envamt", "Envelope Amount", 0.7f, 1178, 408, "ENVELOPE AMT"); pRes = kn ("resonance", "Resonance", 0.25f, 1320, 408, "RESONANCE");

        iTrig = in_ ("trigin", "Trigger In", 1538, 14, "TRIGGER IN"); oEnv = out_ ("envout", "+Env Out", 1470, 66, "+ENV OUT"); oInv = out_ ("envinv", "-Env Out", 1607, 66, "-ENV OUT");
        pA = kn ("attack", "Attack", 0.1f, 1470, 155, "ATTACK"); pD = kn ("decay", "Decay", 0.4f, 1470, 285, "DECAY"); pR = kn ("release", "Release", 0.35f, 1470, 408, "RELEASE");
        pS = fader ("sustain", "Sustain", 0.6f, 1605, 160, 410, kWht); text (1605, 445, "SUSTAIN", 4);

        iVcaAmt = in_ ("vcaamtin", "VCA Amount In", 1759, 14, "VCA AMT IN"); iVca = in_ ("vcain", "VCA In", 1723, 66, "VCA IN"); iRev = in_ ("reverbin", "Reverb In", 1795, 66, "REVERB IN");
        pVol = kn ("volume", "Volume", 0.7f, 1767, 155, "VOLUME");
        pVca = sw ("vcamode", "VCA Mode", { "Env", "KB Release", "Drone" }, 0, 1765, 268, 16); text (1765, 298, "VCA MODE", 3);
        box (1700, 340, 1832, 458); text (1765, 362, "SPRING REVERB", 4);
        pMix = kn ("reverbmix", "Spring Reverb Mix", 0.2f, 1765, 408, "MIX");
        oOut = out_ ("out", "Audio Out", 1890, 90, "OUT"); iExt = in_ ("extin", "External Audio In", 1890, 200, "EXT IN");
        reset();
    }

    void prepare (double s) override { Module::prepare (s); verb.prepare (s); reset(); }
    void reset() override
    {
        seq.reset(); o1.reset(); o2.reset(); env = {}; ladder.reset(); verb.clear(); lfoPh = 0.0; sh = 0.0f; hpZ = 0.0f; syncE = {}; clkE = {}; vcaRel = 0.0f;
        if (verb.sr != sampleRate) verb.prepare (sampleRate);
    }
    int panelState (const juce::String& key) const override
    {
        if (key == "@lfo") return shownLfo.load();
        if (key == "@beat") return shownBeat.load();
        return -1;
    }

    void process (int n) override
    {
        const float sr = (float) sampleRate;
        std::array<MidiEv, 64> events;
        const int numEv = collectMidi (ctx, n, events);
        int ev = 0;
        const int mode = sel (pMode), octs = sel (pOct), lfoW = sel (pLfoW);
        for (int i = 0; i < n; ++i)
        {
            while (ev < numEv && events[(size_t) ev].pos <= i) seq.midi (events[(size_t) ev++], mode, octs);

            // Modulation
            if (syncE.rising (sig (iSync, i))) lfoPh = 0.0;
            lfoPh += std::min (rateHz (p (pLfo)) * std::exp2 (sig (iRate, i) * 4.0f) * 2.0f, 0.45f * sr) / sr;
            if (lfoPh >= 1.0) { lfoPh -= std::floor (lfoPh); sh = noise.next(); }
            const float ph = (float) lfoPh;
            const float lfo = lfoW == 0 ? sine (ph) : (lfoW == 1 ? 1.0f - 2.0f * ph : (lfoW == 2 ? 2.0f * ph - 1.0f : (ph < 0.5f ? 1.0f : -1.0f)));
            out (oWave)[i] = lfo;
            out (oSh)[i] = sh;

            // Arpeggiator / Sequencer
            seq.tick (on (pPlay), mode, sel (pDir), octs + 1, octs, rateHz (p (pRate)), false, false, false, sampleRate);
            const bool gate = isConnected (iTrig) ? sig (iTrig, i) > 0.5f : seq.gate;
            const float key = (float) (seq.note - 60) / 12.0f + seq.bend / 6.0f;
            out (oKb)[i] = key;
            out (oGate)[i] = seq.gate ? 1.0f : 0.0f;
            out (oVel)[i] = (float) seq.velocity / 127.0f;
            if (seq.trigger && env.gate) env.gate = false;      // jeder neue Schritt loest neu aus
            const float e = env.process (gate ? 1.0f : 0.0f, envTime (p (pA)), envTime (p (pD)), p (pS), envTime (p (pR)), 0.0f, sampleRate);
            out (oEnv)[i] = e;
            out (oInv)[i] = -e;

            // Oszillatoren
            const float pm = lfo * p (pModPitch) * p (pModPitch) * seq.wheel;
            const float pwm = 0.45f * lfo * p (pModPw) * seq.wheel + 0.45f * sig (iPwm, i);
            const float pitch1 = sig (iP1, i, key) + pm + (float) (sel (pOct1) - 2);
            const float pitch2 = sig (iP2, i, key) + pm + (float) (sel (pOct2) - 1) + (p (pFreq) - 0.5f) * (7.0f / 6.0f);
            float s, t, saw, pulse;
            auto pick = [&] (int w) { return w == 0 ? t : (w == 1 ? saw : pulse); };
            const int w1 = sel (pW1), w2 = sel (pW2);
            o1.tick ((double) kC4Hz * std::exp2 (clampv (pitch1, -8.0f, 7.0f)), sampleRate, (w1 == 3 ? 0.25f : 0.5f) + pwm, false, s, t, saw, pulse);
            const float v1 = pick (w1);
            const double f2 = (double) kC4Hz * std::exp2 (clampv (pitch2, -8.0f, 7.0f)) * std::max (0.0f, 1.0f + 2.0f * sig (iFm, i));
            o2.tick (f2, sampleRate, (w2 == 3 ? 0.25f : 0.5f) + pwm, on (pSync) && o1.wrapped, s, t, saw, pulse);
            const float v2 = pick (w2);
            out (oW1)[i] = v1;
            out (oW2)[i] = v2;

            // Mischer, Filter, VCA
            const float white = noise.next();
            const float mix = 0.55f * (sig (iM1, i, v1) * p (pL1) + sig (iM2, i, v2) * p (pL2) + sig (iMn, i, white) * p (pLn)) + sig (iExt, i);
            out (oMix)[i] = mix;
            const float amt = sig (iEa, i, (p (pEnvAmt) - 0.5f) * 2.0f);
            const int kbd = sel (pKbd);
            const float oct = p (pCut) * 10.0f + amt * e * 6.0f + lfo * p (pModCut) * p (pModCut) * 4.0f * seq.wheel + sig (iCut, i) * 2.0f
                              + key * (kbd == 0 ? 0.5f : (kbd == 2 ? 1.0f : 0.0f));
            const float f = ladder.process (sig (iVcf, i, mix), clampv (20.0f * std::exp2 (oct), 10.0f, 20000.0f), p (pRes) * 1.12f, 1.2f, sampleRate);
            out (oVcf)[i] = sat (f * 1.5f);

            const int vca = sel (pVca);
            vcaRel = gate ? 1.0f : vcaRel * decayCoef (envTime (p (pR)), sampleRate);
            float level = vca == 0 ? e : (vca == 1 ? vcaRel : 1.0f);
            level = clampv (level + sig (iVcaAmt, i), 0.0f, 1.3f);
            const float dry = sig (iVca, i, sat (f * 1.5f)) * level;

            float wl = 0.0f, wr = 0.0f;
            verb.process (sig (iRev, i, dry), sig (iRev, i, dry), 0.22f, 2.4f, 0.4f, 0.5f, 0.6f, false, wl, wr);
            out (oOut)[i] = sat ((dry * (1.0f - 0.5f * p (pMix)) + 0.5f * (wl + wr) * p (pMix)) * p (pVol) * 1.3f);

            // Hilfsbausteine
            out (oMu[0])[i] = out (oMu[1])[i] = out (oMu[2])[i] = sig (iMult, i);
            const float hx = sig (iHp, i);
            hpZ += (1.0f - std::exp (-kTwoPi * std::min (20.0f * std::exp2 (p (pHp) * 9.0f), 0.45f * sr) / sr)) * (hx - hpZ);
            out (oHp)[i] = hx - hpZ;
            out (oAtt)[i] = sig (iAtt, i, 1.0f) * (p (pAtt) - 0.5f) * 2.0f;
        }
        shownLfo.store (lfoPh < 0.5); shownBeat.store (seq.gate);
    }

private:
    int oGate, oKb, oVel, pRate, pPlay, pMode, pDir, pOct, iRate, oWave, iSync, oSh, pLfo, pModPitch, pModCut, pModPw, pLfoW, oW1, oW2,
        iP1, iPwm, iP2, iFm, pOct1, pOct2, pSync, pFreq, pW1, pW2, iM1, iM2, iMn, oMix, pL1, pL2, pLn, iMult, oMu[3], pHp, iHp, oHp, pAtt, iAtt, oAtt,
        iVcf, oVcf, iEa, iCut, pCut, pKbd, pEnvAmt, pRes, iTrig, oEnv, oInv, pA, pD, pR, pS, iVcaAmt, iVca, iRev, pVol, pVca, pMix, oOut, iExt;
    Vco o1, o2;
    Adsr env;
    Ladder ladder;
    Fdn verb;
    double lfoPh = 0.0;
    float sh = 0.0f, hpZ = 0.0f, vcaRel = 0.0f;
    EdgeDetector syncE, clkE;
    std::atomic<int> shownLfo { 0 }, shownBeat { 0 };
};

// ================================================================ Vier VCOs, Doppelfilter, Stereo-Delay
class Matri : public MoogBase
{
public:
    Matri() : MoogBase ("x_matriarch_synth", 1930, 464, 3)
    {
        face (0xff232326, 0xff151517, true);
        for (float x : { 156.0f, 330.0f, 415.0f, 755.0f, 922.0f, 1155.0f, 1242.0f, 1590.0f, 1757.0f, 1852.0f }) line (x, 6, x, 458);
        tint (1890, 440, "REGINA", 8, kWht);

        iRate = in_ ("ratein", "Arp Rate / Clock In", 30, 50, "RATE IN"); oGate = out_ ("gateout", "Gate Out", 126, 50, "GATE OUT");
        oKb = out_ ("kbout", "KB Out", 56, 95, "KB OUT"); oVel = out_ ("kbvel", "KB Vel Out", 104, 95, "VEL OUT");
        pRate = kn ("arprate", "Arp/Seq Rate", 0.6f, 66, 150, "RATE", 46);
        pMode = sw ("arpmode", "Mode", { "ARP", "SEQ", "REC" }, 0, 40, 212, 16); text (40, 238, "MODE", 3);
        pPlay = push ("play", "Arp/Seq Play", { "Off", "Play" }, 0, 100, 212, 28, kGn, 6); text (100, 235, "PLAY", 3);
        pDir = sw ("direction", "Direction", { "Order", "Fwd/Bwd", "Random" }, 0, 50, 262, 14); text (50, 285, "DIRECTION", 3);
        pSeq = rot ("sequence", "Sequence", { "1", "2", "3", "4" }, 0, 124, 252, 40, kBlk); text (124, 286, "SEQUENCE", 3);
        pOct = sw ("octbank", "Oct / Bank", { "1", "2", "3" }, 0, 50, 310, 14); text (50, 335, "OCT / BANK", 3);
        pRest = btn ("rest", "Rest", 62, 372, 34, kRd); pTie = btn ("tie", "Tie", 102, 372, 34, kRd);
        pRat = push ("ratchet", "Ratchet", { "Off", "On" }, 0, 142, 372, 34, kRd, 6);
        text (62, 405, "REST", 3); text (102, 405, "TIE", 3); text (142, 405, "RATCHET", 3);

        iLfoRate = in_ ("modratein", "Mod Rate In", 212, 46, "RATE IN"); oNoise = out_ ("noiseout", "Noise Out", 268, 46, "NOISE OUT");
        iLfoSync = in_ ("modsyncin", "Mod Sync In", 182, 92, "SYNC IN"); oSh = out_ ("shout", "S/H Out", 240, 92, "S/H OUT"); oWave = out_ ("waveout", "Mod Wave Out", 302, 92, "WAVE OUT");
        pLfo = kn ("modrate", "Mod Rate", 0.55f, 230, 152, "RATE", 46); led (250, 196, 9, kRd, "@lfo", 1);
        pLfoW = rot ("modwave", "Mod Waveform", { "Sine", "Triangle", "Saw", "Ramp", "Square", "S&H" }, 0, 208, 258, 46, kBlk); text (208, 292, "WAVEFORM", 3);
        pModPitch = kn ("pitchamt", "Pitch Amount", 0.0f, 282, 258, "PITCH AMT", 46);
        pAssign = sw ("modassign", "Pitch Mod Assign", { "1", "All", "2-4" }, 1, 248, 310, 14); text (248, 333, "PITCH MOD ASSIGN", 3);
        pModCut = kn ("cutamt", "Cutoff Amount", 0.0f, 204, 374, "CUTOFF AMT", 46); pModPw = kn ("pwamt", "Pulse Width Amount", 0.0f, 284, 374, "PW AMT", 46);

        auto mult = [this] (int set, float x0, float x1)
        {
            const juce::String s = juce::String (set + 1);
            iMult[set] = ji (("mult" + s + "in").toRawUTF8(), ("Mult " + s + " A").toRawUTF8(), x0, 50);
            oMult[set][0] = jo (("mult" + s + "b").toRawUTF8(), ("Mult " + s + " B").toRawUTF8(), x1, 50);
            oMult[set][1] = jo (("mult" + s + "c").toRawUTF8(), ("Mult " + s + " C").toRawUTF8(), x0, 92);
            oMult[set][2] = jo (("mult" + s + "d").toRawUTF8(), ("Mult " + s + " D").toRawUTF8(), x1, 92);
            box (x0, 50, x1, 92);
        };
        auto att = [this] (int a_, float x, float y)
        {
            const juce::String s = juce::String (a_ + 1);
            pAtt[a_] = kn (("att" + s).toRawUTF8(), ("Attenuator " + s).toRawUTF8(), 0.75f, x, y, "ATT", 44);
            iAtt[a_] = ji (("att" + s + "in").toRawUTF8(), ("Attenuator " + s + " In").toRawUTF8(), x - 20.0f, y + 52.0f);
            oAtt[a_] = jo (("att" + s + "out").toRawUTF8(), ("Attenuator " + s + " Out").toRawUTF8(), x + 20.0f, y + 52.0f);
            iAttCv[a_] = ji (("att" + s + "cv").toRawUTF8(), ("Attenuator " + s + " CV").toRawUTF8(), x, y + 86.0f);
        };
        mult (0, 352, 394); att (0, 373, 150); att (1, 373, 302);
        mult (1, 1178, 1220); att (2, 1199, 150);
        pLfo2 = kn ("lfo2rate", "LFO 2 Rate", 0.5f, 1198, 305, "LFO RATE", 44); led (1226, 282, 9, kRd, "@lfo2", 1);
        iLfo2 = ji ("lfo2in", "LFO 2 Rate In", 1178, 360); oTri = jo ("lfo2tri", "LFO 2 Triangle", 1218, 360); oSqu = jo ("lfo2sq", "LFO 2 Square", 1198, 396);

        const juce::StringArray waves { "Triangle", "Saw", "Square", "Pulse" };
        for (int o = 0; o < 4; ++o)
        {
            const float x = 459.0f + 84.0f * (float) o;
            iPitch[o] = ji (nm ("pitch", o + 1).toRawUTF8(), nm ("Pitch In ", o + 1).toRawUTF8(), x - 19.0f, 48);
            oOsc[o] = jo ((nm ("wave", o + 1) + "out").toRawUTF8(), nm ("Wave Out ", o + 1).toRawUTF8(), x + 19.0f, 48);
            iPwm[o] = ji (nm ("pwm", o + 1).toRawUTF8(), nm ("PWM In ", o + 1).toRawUTF8(), x - 19.0f, 92);
            iFm[o] = ji (nm ("linfm", o + 1).toRawUTF8(), nm ("Lin FM In ", o + 1).toRawUTF8(), x + 19.0f, 92);
            text (x, 22, juce::String (o + 1).toRawUTF8(), 6);
            pOctO[o] = rot (nm ("octave", o + 1).toRawUTF8(), nm ("Octave ", o + 1).toRawUTF8(), { "16'", "8'", "4'", "2'" }, 1, x, 152, 44, kBlk);
            text (x, 190, "OCTAVE", 3);
            pWaveO[o] = rot (nm ("waveform", o + 1).toRawUTF8(), nm ("Waveform ", o + 1).toRawUTF8(), waves, 1, x + 6.0f, 372, 46, kBlk);
            text (x, 408, "WAVEFORM", 3);
            if (o > 0)
            {
                pFreq[o] = kn (nm ("freq", o + 1).toRawUTF8(), nm ("Frequency ", o + 1).toRawUTF8(), o == 1 ? 0.51f : (o == 2 ? 0.49f : 0.5f), x, 258, "FREQUENCY", 46);
                pSyncO[o] = push (nm ("sync", o + 1).toRawUTF8(), nm ("Sync Osc ", o + 1).toRawUTF8(), { "Off", "On" }, 0, x + 12.0f, 320, 18, kRd, 6);
            }
        }
        pSyncEn = push ("syncenable", "Sync Enable", { "Off", "On" }, 0, 470, 255, 48, kRd, 6); text (470, 296, "SYNC ENABLE", 3);

        iNoiseIn = ji ("noisein", "Mixer Noise In", 782, 70, "NOISE", 24); oMix = jo ("mixout", "Mixer Out", 896, 70, "OUTPUT", 24);
        static const float mx[4] = { 818, 856, 818, 856 }, my[4] = { 48, 48, 92, 92 }, kx[4] = { 800, 878, 800, 878 }, ky[4] = { 258, 258, 372, 372 };
        pNoise = kn ("noise", "Noise", 0.0f, 838, 152, "NOISE", 46);
        for (int o = 0; o < 4; ++o)
        {
            iMix[o] = ji ((nm ("osc", o + 1) + "in").toRawUTF8(), nm ("Mixer Osc In ", o + 1).toRawUTF8(), mx[o], my[o]);
            pLev[o] = kn (nm ("level", o + 1).toRawUTF8(), nm ("Oscillator ", o + 1).toRawUTF8(), o < 2 ? 0.6f : 0.35f, kx[o], ky[o],
                          (juce::String ("OSC ") + juce::String (o + 1)).toRawUTF8(), 46);
        }

        iF1 = in_ ("vcf1in", "VCF 1 In", 946, 48, "VCF 1 IN"); iF2 = in_ ("vcf2in", "VCF 2 In", 1007, 48, "VCF 2 IN");
        oF1 = out_ ("vcf1out", "VCF 1 Out", 1068, 48, "VCF 1 OUT"); oF2 = out_ ("vcf2out", "VCF 2 Out", 1129, 48, "VCF 2 OUT");
        iC1 = in_ ("cut1in", "Cutoff 1 In", 977, 94, "CUTOFF 1"); iC2 = in_ ("cut2in", "Cutoff 2 In", 1037, 94, "CUTOFF 2"); iEa = in_ ("envamtin", "Env Amount In", 1097, 94, "ENV AMT");
        pCut = k ("cutoff", "Cutoff", 0.55f, 1037, 168, 78, nullptr); text (1037, 220, "CUTOFF", 4);
        pRes1 = kn ("res1", "Resonance 1", 0.2f, 962, 207, "RESONANCE 1", 44); pRes2 = kn ("res2", "Resonance 2", 0.2f, 1111, 207, "RESONANCE 2", 44);
        pFMode = sw ("filtermode", "Filter Mode", { "Series HP/LP", "Stereo LP/LP", "Parallel HP/LP" }, 1, 1037, 258, 15); text (1037, 284, "FILTER MODE", 3);
        pSpace = kn ("spacing", "Filter Spacing", 0.5f, 962, 310, "SPACING", 44); pEnvAmt = kn ("envamt", "Envelope Amount", 0.7f, 1111, 310, "ENVELOPE AMT", 44);
        pKbd = kn ("kbtrack", "Keyboard Tracking", 0.4f, 1037, 375, "KB TRACKING", 44);

        for (int e = 0; e < 2; ++e)
        {
            const float o = e == 0 ? 0.0f : 166.0f;
            const juce::String p_ = e == 0 ? "f" : "a", who = e == 0 ? "Filter " : "Amp ";
            text (1335.0f + o, 20, e == 0 ? "FILTER EG" : "AMPLITUDE EG", 4);
            iTrg[e] = ji ((p_ + "trig").toRawUTF8(), (who + "Trigger In").toRawUTF8(), 1290.0f + o, 46, "TRIG", 24);
            oEg[e] = jo ((p_ + "env").toRawUTF8(), (who + "Env Out").toRawUTF8(), 1375.0f + o, 46, "ENV", 24);
            oEgInv[e] = jo ((p_ + "envinv").toRawUTF8(), (who + "-Env Out").toRawUTF8(), 1332.0f + o, 90, "-ENV", 24);
            pA[e] = kn ((p_ + "attack").toRawUTF8(), (who + "Attack").toRawUTF8(), 0.1f, 1285.0f + o, 148, "ATTACK", 46);
            pD[e] = kn ((p_ + "decay").toRawUTF8(), (who + "Decay").toRawUTF8(), 0.45f, 1285.0f + o, 262, "DECAY", 46);
            pR[e] = kn ((p_ + "release").toRawUTF8(), (who + "Release").toRawUTF8(), 0.35f, 1285.0f + o, 374, "RELEASE", 46);
            pS[e] = fader ((p_ + "sustain").toRawUTF8(), (who + "Sustain").toRawUTF8(), e == 0 ? 0.4f : 0.7f, 1368.0f + o, 165, 385, kWht);
            text (1368.0f + o, 415, "SUSTAIN", 4);
        }

        iDf = ji ("delayfilterin", "Delay Filter In", 1612, 62, "FILTER", 22); iD1 = ji ("delay1in", "Delay 1 In", 1655, 42); iD2 = ji ("delay2in", "Delay 2 In", 1692, 42);
        iT1 = ji ("time1in", "Time 1 In", 1655, 82); iT2 = ji ("time2in", "Time 2 In", 1692, 82); iDm = ji ("mixin", "Delay Mix In", 1732, 62, "MIX", 22);
        pTime = kn ("time", "Delay Time", 0.55f, 1672, 148, "TIME", 48);
        pDSpace = kn ("delayspacing", "Delay Spacing", 0.5f, 1630, 222, "SPACING", 46); pFb = kn ("feedback", "Feedback", 0.35f, 1714, 222, "FEEDBACK", 46);
        pMix = kn ("delaymix", "Delay Mix", 0.25f, 1672, 302, "MIX", 46);
        pTap = btn ("tap", "Sync / Tap", 1630, 372, 34, kRd); text (1630, 406, "SYNC/TAP", 3);
        pPing = push ("pingpong", "Ping Pong", { "Off", "On" }, 0, 1680, 372, 34, kRd, 6); text (1680, 406, "PING PONG", 3);

        iV1 = ji ("vca1in", "VCA 1 In", 1785, 42, "IN 1", -22); iV2 = ji ("vca2in", "VCA 2 In", 1824, 42, "IN 2", -22);
        iCv1 = ji ("vca1cv", "VCA 1 CV", 1785, 86, "CV 1", 22); iCv2 = ji ("vca2cv", "VCA 2 CV", 1824, 86, "CV 2", 22);
        pVol = kn ("volume", "Main Volume", 0.7f, 1805, 150, "MAIN VOLUME", 48);
        pVca = sw ("vcamode", "VCA Mode", { "Amp Env", "KB Release", "Drone" }, 0, 1805, 224, 16); text (1805, 252, "VCA MODE", 3);
        pVoices = sw ("voicemode", "Voice Mode", { "4", "2", "1" }, 2, 1805, 300, 16); text (1805, 272, "PARAPHONY 1 2 4", 3); text (1805, 328, "VOICE MODE", 3);
        pMulti = push ("multitrig", "Multi Trig", { "Off", "On" }, 1, 1805, 372, 36, kRd, 6); text (1805, 406, "MULTI TRIG", 3);
        oL = out_ ("outl", "Audio Out L", 1891, 70, "OUT L"); oR = out_ ("outr", "Audio Out R", 1891, 150, "OUT R"); iExt = in_ ("extin", "External Audio In", 1891, 230, "EXT IN");
        reset();
    }

    void prepare (double s) override
    {
        Module::prepare (s);
        for (auto& d : dl) d.prepare ((size_t) (1.1 * s) + 8);
        reset();
    }
    void reset() override
    {
        seq.reset();
        for (auto& v : vco) v.reset();
        env[0] = {}; env[1] = {}; lad[0].reset(); lad[1].reset(); hpf[0] = {}; hpf[1] = {};
        for (auto& d : dl) d.clear();
        lfoPh = lfo2Ph = 0.0; sh = 0.0f; syncE = {}; clkE = {}; tapE = {}; restE = {}; tieE = {}; vcaRel = 0.0f; fbLp = {}; tapSince = 1 << 30; tapTime = 0.0f; smTime = 0.3f;
        voiceNote = { 60, 60, 60, 60 };
    }
    int panelState (const juce::String& key) const override
    {
        if (key == "@lfo") return shownLfo.load();
        if (key == "@lfo2") return shownLfo2.load();
        return -1;
    }

    void process (int n) override
    {
        if (dl[0].d.empty()) prepare (sampleRate);
        const float sr = (float) sampleRate;
        std::array<MidiEv, 64> events;
        const int numEv = collectMidi (ctx, n, events);
        int ev = 0;
        const int mode = sel (pMode), bank = sel (pOct), slot = bank * 4 + sel (pSeq), lfoW = sel (pLfoW), fmode = sel (pFMode), vm = sel (pVoices);
        const int voices = vm == 0 ? 4 : (vm == 1 ? 2 : 1);
        for (int i = 0; i < n; ++i)
        {
            while (ev < numEv && events[(size_t) ev].pos <= i) seq.midi (events[(size_t) ev++], mode, slot);
            if (restE.rising (p (pRest)) && mode == 2) seq.record (slot, ArpSeq::Rest);
            if (tieE.rising (p (pTie)) && mode == 2) seq.record (slot, ArpSeq::Tie);

            // Modulation und zweiter LFO
            if (syncE.rising (sig (iLfoSync, i))) lfoPh = 0.0;
            lfoPh += std::min (rateHz (p (pLfo)) * std::exp2 (sig (iLfoRate, i) * 4.0f) * 2.0f, 0.45f * sr) / sr;
            if (lfoPh >= 1.0) { lfoPh -= std::floor (lfoPh); sh = noise.next(); }
            const float ph = (float) lfoPh, tri = 1.0f - 4.0f * std::abs (ph - 0.5f);
            const float lfo = lfoW == 0 ? sine (ph) : (lfoW == 1 ? tri : (lfoW == 2 ? 1.0f - 2.0f * ph : (lfoW == 3 ? 2.0f * ph - 1.0f : (lfoW == 4 ? (ph < 0.5f ? 1.0f : -1.0f) : sh))));
            lfo2Ph += std::min (rateHz (p (pLfo2)) * std::exp2 (sig (iLfo2, i) * 4.0f) * 2.0f, 0.45f * sr) / sr;
            lfo2Ph -= std::floor (lfo2Ph);
            out (oWave)[i] = lfo;
            out (oSh)[i] = sh;
            out (oTri)[i] = 1.0f - 4.0f * std::abs ((float) lfo2Ph - 0.5f);
            out (oSqu)[i] = lfo2Ph < 0.5 ? 1.0f : -1.0f;
            const float white = noise.next();
            out (oNoise)[i] = white;

            // Arpeggiator / Sequencer und Stimmenverteilung
            const bool extClk = isConnected (iRate);
            const bool pulse = extClk && clkE.rising (sig (iRate, i));
            seq.tick (on (pPlay), mode, sel (pDir), bank + 1, slot, rateHz (p (pRate)), extClk, pulse, on (pRat), sampleRate);
            const bool arpOn = on (pPlay) && mode != 2;
            if (arpOn || voices == 1 || seq.count == 0)
            {
                if (arpOn || seq.count > 0) voiceNote.fill (seq.note);
            }
            else
                for (int v = 0; v < 4; ++v) voiceNote[(size_t) v] = seq.held[(size_t) ((v % voices) % seq.count)];
            const float bend = seq.bend / 6.0f;
            const float key = (float) (seq.note - 60) / 12.0f + bend;
            out (oKb)[i] = key;
            out (oGate)[i] = seq.gate ? 1.0f : 0.0f;
            out (oVel)[i] = (float) seq.velocity / 127.0f;

            // Huellkurven
            float e[2];
            const bool retrig = seq.trigger && (on (pMulti) || arpOn);
            for (int k2 = 0; k2 < 2; ++k2)
            {
                const bool g = isConnected (iTrg[k2]) ? sig (iTrg[k2], i) > 0.5f : seq.gate;
                if (retrig && env[k2].gate) env[k2].gate = false;
                e[k2] = env[k2].process (g ? 1.0f : 0.0f, envTime (p (pA[k2])), envTime (p (pD[k2])), p (pS[k2]), envTime (p (pR[k2])), 0.0f, sampleRate);
                out (oEg[k2])[i] = e[k2];
                out (oEgInv[k2])[i] = -e[k2];
            }

            // Oszillatoren
            const int assign = sel (pAssign);
            const float pm = lfo * p (pModPitch) * p (pModPitch) * seq.wheel, pwMod = 0.45f * lfo * p (pModPw) * seq.wheel;
            float osc[4];
            bool masterWrap = false;
            for (int o = 0; o < 4; ++o)
            {
                const bool modded = assign == 1 || (assign == 0 ? o == 0 : o > 0);
                float pitch = sig (iPitch[o], i, (float) (voiceNote[(size_t) o] - 60) / 12.0f + bend) + (float) (sel (pOctO[o]) - 1) + (modded ? pm : 0.0f);
                if (o > 0) pitch += (p (pFreq[o]) - 0.5f) * (7.0f / 6.0f);
                const int w = sel (pWaveO[o]);
                const double f = (double) kC4Hz * std::exp2 (clampv (pitch, -8.0f, 7.0f)) * std::max (0.0f, 1.0f + 2.0f * sig (iFm[o], i));
                const bool hard = o > 0 && on (pSyncEn) && on (pSyncO[o]) && masterWrap;
                float s, t, saw, pls;
                vco[o].tick (f, sampleRate, (w == 3 ? 0.25f : 0.5f) + pwMod + 0.45f * sig (iPwm[o], i), hard, s, t, saw, pls);
                masterWrap = vco[o].wrapped;       // jeder Oszillator synchronisiert den naechsten
                osc[o] = w == 0 ? t : (w == 1 ? saw : pls);
                out (oOsc[o])[i] = osc[o];
            }
            float mix = sig (iNoiseIn, i, white) * p (pNoise);
            for (int o = 0; o < 4; ++o) mix += sig (iMix[o], i, osc[o]) * p (pLev[o]);
            mix = mix * 0.4f + sig (iExt, i);
            out (oMix)[i] = mix;

            // Doppelfilter
            const float base = p (pCut) * 10.0f + (sig (iEa, i, (p (pEnvAmt) - 0.5f) * 2.0f)) * e[0] * 6.0f + lfo * p (pModCut) * p (pModCut) * 4.0f * seq.wheel + key * p (pKbd) * 2.0f * 0.5f;
            const float space = (p (pSpace) - 0.5f) * 4.0f;
            const float f1 = clampv (20.0f * std::exp2 (base - space * 0.5f + sig (iC1, i) * 2.0f), 10.0f, std::min (20000.0f, 0.45f * sr));
            const float f2 = clampv (20.0f * std::exp2 (base + space * 0.5f + sig (iC2, i) * 2.0f), 10.0f, 20000.0f);
            float y1, y2;
            auto highpass = [&] (float x)
            {
                float lp, bp, hp;
                hpf[0].process (x, f1, 0.6f + p (pRes1) * p (pRes1) * 12.0f, sampleRate, lp, bp, hp);
                float lp2, bp2, hp2;
                hpf[1].process (hp, f1, 0.6f, sampleRate, lp2, bp2, hp2);
                return sat (hp2);
            };
            const float in1 = sig (iF1, i, mix);
            if (fmode == 1)
            {
                y1 = lad[0].process (in1, f1, p (pRes1) * 1.12f, 1.2f, sampleRate);
                y2 = lad[1].process (sig (iF2, i, mix), f2, p (pRes2) * 1.12f, 1.2f, sampleRate);
            }
            else
            {
                y1 = highpass (in1) * 0.7f;
                y2 = lad[1].process (sig (iF2, i, fmode == 0 ? y1 : mix), f2, p (pRes2) * 1.12f, 1.2f, sampleRate);
            }
            y1 = sat (y1 * 1.4f); y2 = sat (y2 * 1.4f);
            out (oF1)[i] = y1;
            out (oF2)[i] = y2;

            // VCAs
            const int vca = sel (pVca);
            vcaRel = seq.gate ? 1.0f : vcaRel * decayCoef (envTime (p (pR[1])), sampleRate);
            const float level = vca == 0 ? e[1] : (vca == 1 ? vcaRel : 1.0f);
            const float a1 = sig (iV1, i, fmode == 0 ? y2 : y1) * clampv (level + sig (iCv1, i), 0.0f, 1.3f);
            const float a2 = sig (iV2, i, y2) * clampv (level + sig (iCv2, i), 0.0f, 1.3f);

            // Stereo-Delay (Eimerkette: gedaempfte Wiederholungen)
            if (tapE.rising (p (pTap)))
            {
                if (tapSince > (int) (0.05f * sr) && tapSince < (int) (0.75f * sr)) { tapTime = (float) tapSince / sr; tapKnob = p (pTime); }
                tapSince = 0;
            }
            if (tapSince < (1 << 30)) ++tapSince;
            if (tapTime > 0.0f && std::abs (p (pTime) - tapKnob) > 0.02f) tapTime = 0.0f;
            const float target = tapTime > 0.0f ? tapTime : 0.025f + p (pTime) * p (pTime) * 0.675f;
            smTime += (target - smTime) * 0.0005f;
            const float sp = 1.0f + (p (pDSpace) - 0.5f);
            const float t1 = clampv (smTime * std::exp2 (sig (iT1, i)), 0.002f, 1.0f) * sr;
            const float t2 = clampv (smTime * sp * std::exp2 (sig (iT2, i)), 0.002f, 1.0f) * sr;
            const float d1 = dl[0].read (t1), d2 = dl[1].read (t2);
            fbLp[0] += 0.35f * (d1 - fbLp[0]);
            fbLp[1] += 0.35f * (d2 - fbLp[1]);
            const bool ping = on (pPing);
            const float fb = p (pFb) * 1.05f;
            const float send1 = sig (iD1, i, a1) + sig (iDf, i), send2 = sig (iD2, i, a2);
            dl[0].write (std::tanh (ping ? 0.5f * (send1 + send2) + fbLp[1] * fb : send1 + fbLp[0] * fb));
            dl[1].write (std::tanh (ping ? fbLp[0] * fb : send2 + fbLp[1] * fb));
            const float wet = clampv (p (pMix) + sig (iDm, i), 0.0f, 1.0f);
            out (oL)[i] = sat ((a1 * (1.0f - wet * 0.5f) + d1 * wet) * p (pVol) * 1.3f);
            out (oR)[i] = sat ((a2 * (1.0f - wet * 0.5f) + d2 * wet) * p (pVol) * 1.3f);

            // Hilfsbausteine
            for (int m = 0; m < 2; ++m) out (oMult[m][0])[i] = out (oMult[m][1])[i] = out (oMult[m][2])[i] = sig (iMult[m], i);
            for (int a_ = 0; a_ < 3; ++a_)
                out (oAtt[a_])[i] = sig (iAtt[a_], i, 1.0f) * (p (pAtt[a_]) - 0.5f) * 2.0f * sig (iAttCv[a_], i, 1.0f);
        }
        shownLfo.store (lfoPh < 0.5); shownLfo2.store (lfo2Ph < 0.5);
    }

private:
    int iRate, oGate, oKb, oVel, pRate, pMode, pPlay, pDir, pSeq, pOct, pRest, pTie, pRat, iLfoRate, oNoise, iLfoSync, oSh, oWave, pLfo, pLfoW,
        pModPitch, pAssign, pModCut, pModPw, iMult[2], oMult[2][3], pAtt[3], iAtt[3], oAtt[3], iAttCv[3], pLfo2, iLfo2, oTri, oSqu,
        iPitch[4], oOsc[4], iPwm[4], iFm[4], pOctO[4], pWaveO[4], pFreq[4] = {}, pSyncO[4] = {}, pSyncEn, iNoiseIn, oMix, pNoise, iMix[4], pLev[4],
        iF1, iF2, oF1, oF2, iC1, iC2, iEa, pCut, pRes1, pRes2, pFMode, pSpace, pEnvAmt, pKbd, iTrg[2], oEg[2], oEgInv[2], pA[2], pD[2], pR[2], pS[2],
        iDf, iD1, iD2, iT1, iT2, iDm, pTime, pDSpace, pFb, pMix, pTap, pPing, iV1, iV2, iCv1, iCv2, pVol, pVca, pVoices, pMulti, oL, oR, iExt;
    Vco vco[4];
    Adsr env[2];
    Ladder lad[2];
    Svf hpf[2];
    Line dl[2];
    std::array<float, 2> fbLp {};
    std::array<int, 4> voiceNote { 60, 60, 60, 60 };
    double lfoPh = 0.0, lfo2Ph = 0.0;
    float sh = 0.0f, vcaRel = 0.0f, tapTime = 0.0f, tapKnob = 0.0f, smTime = 0.3f;
    int tapSince = 1 << 30;
    EdgeDetector syncE, clkE, tapE, restE, tieE;
    std::atomic<int> shownLfo { 0 }, shownLfo2 { 0 };
};
} // namespace

void registerDeviceGrand (std::vector<ModuleType>& list)
{
    more::addType<Matron> (list, "x_matron_synth", "Matrona Semi-Modular", "Sources");
    more::addType<Matri> (list, "x_matriarch_synth", "Regina Paraphon-Synth", "Sources");
}
} // namespace mod
