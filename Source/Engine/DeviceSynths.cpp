/* Roehren-VCO und vierstimmiger Synthesizer als Rack-Module (eigene Naeherungen). */
#include "DeviceCommon.h"
#include "MidiUtil.h"

namespace mod
{
namespace
{
using namespace dev;

constexpr uint32_t kBlackCap = 0xff101114, kDarkCap = 0xff1c1d21, kWhite = 0xfff4f4f6, kGreen = 0xff3fe06a, kBlue = 0xff2a7fe0,
                   kRed = 0xffe04a30, kGrey = 0xff9a9ba0;

// ================================================================ Roehren-VCO mit zwei Suboszillatoren
class TubeVco : public Dev
{
public:
    TubeVco() : Dev ("x_dev_tubevco", 654, 696, 3)
    {
        auto k = [this] (const char* id, const char* name, float def, float x, float y, const char* label, float d = 92)
        { return knob (id, name, 0.0f, 1.0f, def, x, y, d, label, -(d * 0.5f + 16), kBlackCap, kWhite); };
        pFreq = k ("freq", "Frequency", 0.33f, 327, 132, "FREQUENCY", 108);
        pWave = lever ("wave", "Waveform", { "Pulse", "Triangle", "Sine" }, 1, 237, 193, 24);
        text (207, 172, "SIN", 5); text (207, 193, "TRI", 5); text (207, 214, "PLS", 5);
        pShape = k ("shape", "Waveshape", 0.5f, 258, 298, "WAVESHAPE"); pFm = k ("fmlevel", "FM Level", 0.0f, 393, 275, "FM LEVEL");
        pMix = k ("drywet", "Dry / Wet", 0.5f, 327, 418, "DRY/WET");
        pSw1 = k ("subwave1", "Subwave -1", 0.5f, 85, 497, "SUBWAVE1"); pSubMix = k ("submix", "Sub Mix", 0.5f, 218, 497, "SUB MIX");
        pColour = k ("colour", "Colour", 0.6f, 435, 497, "COLOUR"); pSw2 = k ("subwave2", "Subwave -2", 0.5f, 570, 497, "SUBWAVE2");
        text (178, 548, "-1", 5); text (258, 548, "-2", 5);
        iAudio = jackIn ("audio", "Audio In", 52, 605, "AUDIO IN"); iSubCv = jackIn ("submixcv", "Sub Mix CV", 143, 605, "SUBMIX CV");
        iVoct = jackIn ("voct", "1V/Oct", 235, 605, "1V/OCT"); iFm = jackIn ("fm", "FM In", 327, 605, "FM IN");
        iWave = jackIn ("wavecv", "Wave CV", 418, 605, "WAVE CV"); oVco = jackOut ("vco", "VCO Out", 510, 605, "VCO OUT"); oMix = jackOut ("mix", "Mix Out", 602, 605, "MIX OUT");
        text (327, 20, "TUBE  VCO", 9);
        text (327, 665, "ROEHRENKLANG", 6);
        // zwei Roehren und die Leitungen dazwischen
        for (float cx : { 138.0f, 517.0f })
        {
            box (cx - 40, 168, cx + 40, 345); box (cx - 24, 150, cx + 24, 168); box (cx - 26, 215, cx + 26, 285);
            led (cx, 250, 26, 0xa0ff7a18);
        }
        for (int i = 0; i < 3; ++i)
        {
            const float o = 12.0f * i;
            a.poly ({ X (300 - o), X (48 + o), X (90 - o), X (110 + o), X (40 + o), X (260), X (80 + o), X (360), X (245 - o), X (410 + o) });
            a.poly ({ X (354 + o), X (48 + o), X (564 + o), X (110 + o), X (614 - o), X (260), X (574 - o), X (360), X (409 + o), X (410 + o) });
        }
    }
    void reset() override { ph = 0.0; flip = 0; lpz = 0.0f; hpz = 0.0f; }
    void process (int n) override
    {
        const int wave = sel (pWave);
        for (int i = 0; i < n; ++i)
        {
            const float oct = p (pFreq) * 9.0f + sig (iVoct, i) + sig (iFm, i) * p (pFm) * 4.0f;
            const double f = clampv (16.35 * std::exp2 ((double) oct), 0.01, 0.45 * sampleRate);
            const double dt = f / sampleRate;
            ph += dt;
            if (ph >= 1.0) { ph -= 1.0; flip = (flip + 1) & 3; }
            const float t = (float) ph, d = (float) dt;
            const float shp = clampv (p (pShape) + sig (iWave, i) * 0.5f, 0.0f, 1.0f);
            float y;
            if (wave == 2)          // Sinus -> Haifischflosse
            {
                const float warp = t < 0.5f + 0.45f * shp ? t * 0.5f / (0.5f + 0.45f * shp) : 0.5f + (t - 0.5f - 0.45f * shp) * 0.5f / (0.5f - 0.45f * shp);
                y = std::sin (kTwoPi * warp);
            }
            else if (wave == 1)     // Saegezahn - Dreieck - Rampe
            {
                const float peak = clampv (shp, 0.01f, 0.99f);
                y = t < peak ? -1.0f + 2.0f * t / peak : 1.0f - 2.0f * (t - peak) / (1.0f - peak);
            }
            else
            {
                const float pw = 0.05f + 0.9f * shp;
                float t2 = t - pw; if (t2 < 0.0f) t2 += 1.0f;
                y = (t < pw ? 1.0f : -1.0f) + polyBlep (t, d) - polyBlep (t2, d);
            }
            // Suboszillatoren: geteilte Frequenz, durch die Roehre geformt
            const float u1 = ((float) (flip & 1) + t) * 0.5f, u2 = ((float) flip + t) * 0.25f;
            auto tube = [] (float u, float form)
            {
                const float s = std::sin (kTwoPi * u);
                const float drive = 0.6f + form * form * 8.0f;
                return (std::tanh (s * drive + 0.35f) - 0.3364f) / std::tanh (drive);
            };
            const float m = clampv (p (pSubMix) + sig (iSubCv, i), 0.0f, 1.0f);
            float sub = tube (u1, p (pSw1)) * (1.0f - m) + tube (u2, p (pSw2)) * m;
            sub += (std::tanh (sig (iAudio, i) * 2.0f + 0.35f) - 0.3364f) * 0.9f;
            const float a_ = clampv (0.01f + p (pColour) * p (pColour), 0.0f, 1.0f);   // passiver Tiefpass
            lpz += a_ * (sub - lpz);
            hpz += 0.0008f * (lpz - hpz);
            out (oVco)[i] = y;
            out (oMix)[i] = y + (lpz - hpz - y) * p (pMix);
        }
    }
private:
    int pFreq, pWave, pShape, pFm, pMix, pSw1, pSubMix, pColour, pSw2, iAudio, iSubCv, iVoct, iFm, iWave, oVco, oMix;
    double ph = 0.0;
    int flip = 0;
    float lpz = 0, hpz = 0;
};

// ================================================================ Synthesizer "System 1m"
struct Env
{
    float v = 0.0f;
    int stage = 0;          // 0 Ruhe, 1 Attack, 2 Decay/Sustain
    void gateOn() { stage = 1; }
    float process (bool gate, float aC, float dC, float sus, float rC)
    {
        if (! gate) { stage = 0; v += rC * (0.0f - v); }
        else if (stage == 1) { v += aC * (1.3f - v); if (v >= 1.0f) { v = 1.0f; stage = 2; } }
        else { stage = 2; v += dC * (sus - v); }
        return v;
    }
};

struct Voice
{
    int note = 60;
    bool gate = false;
    uint32_t age = 0;
    float pitch = 60.0f;
    double p1 = 0.0, p2 = 0.0, psub = 0.0;
    float noiseHold = 0.0f, last2 = 0.0f;
    Env amp, filt, pitchEnv;
    Pole4 lad;
    Svf hp;
};

class System1m : public Dev
{
public:
    System1m() : Dev ("x_dev_sys1m", 1678, 504, 3)
    {
        auto k = [this] (const char* id, const char* name, float def, float x, float y, const char* label, float lo = 0.0f)
        {
            led (x, y, 66, 0x6030e060);
            return knob (id, name, lo, 1.0f, def, x, y, 52, label, -40.0f, kDarkCap, kGreen);
        };
        auto f = [this] (const char* id, const char* name, float def, float x, const char* label)
        { if (label != nullptr) text (x, 247, label, 5); return fader (id, name, def, x, 262, 418, kGreen); };
        auto b = [this] (const char* id, const char* name, juce::StringArray items, int def, float x, float y, const char* label, int style = 6)
        { if (label != nullptr) text (x, y - 24, label, 5); return push (id, name, items, def, x, y, 40, 0xff2b2e33, style); };
        const juce::StringArray onOff { "Off", "On" }, waves { "Saw", "Square", "Triangle", "Noise Saw", "Logic", "FM" },
                                feet { "64", "32", "16", "8", "4", "2" }, mods { "Manual", "LFO", "P.Env", "F.Env", "A.Env", "Sub Osc" };

        // Buchsenreihe (blau: CV, rot: Audio)
        auto oj = [this] (const char* id, const char* name, float x, const char* label, uint32_t c) { led (x, 87, 46, c); return jackOut (id, name, x, 87, label, -38.0f); };
        auto ij = [this] (const char* id, const char* name, float x, const char* label, uint32_t c) { led (x, 87, 46, c); return jackIn (id, name, x, 87, label, -38.0f); };
        oPhones = oj ("phones", "Phones", 55, "PHONES", kRed); oLfo = oj ("lfo", "LFO", 101, "LFO", kBlue);
        pKeyTrig = b ("keytrig", "LFO Key Trigger", onOff, 0, 161, 87, "KEY TRIG");
        oSyncOut = oj ("sync1", "Osc 1 Sync", 233, "O1 SYNC", kBlue); iSync = ij ("sync2", "Osc 2 Sync", 283, "O2 SYNC", kBlue);
        pTempoSync = b ("temposync", "Tempo Sync", onOff, 0, 347, 87, "TEMPO SYNC");
        pTempo = k ("tempo", "Tempo", 0.4f, 418, 87, "TEMPO");
        iRing = ij ("ring", "Ring In", 494, "RING", kRed); oO1 = oj ("osc1", "Osc 1", 540, "OSC1", kRed); oO2 = oj ("osc2", "Osc 2", 588, "OSC2", kRed);
        iExt = ij ("ext", "Ext In", 635, "EXT IN", kRed); oMixOut = oj ("mixout", "Mix Out", 682, "MIX OUT", kRed);
        iPEnv = ij ("penv", "Pitch Env In", 747, "ENV", kBlue);
        iFEnv = ij ("fenvin", "Filter Env In", 1029, "ENV IN", kBlue); oFEnv = oj ("fenv", "Filter Env", 1078, "ENV", kBlue);
        iFLfo = ij ("flfo", "Filter LFO In", 1124, "LFO", kBlue);
        iGate = ij ("gate", "Gate", 1183, "GATE", kBlue); iCv = ij ("cv", "CV (1V/Oct)", 1231, "CV", kBlue);
        pPitch = k ("pitch", "Pitch", 0.0f, 1300, 87, "PITCH", -1.0f);
        pGateBtn = b ("gatebtn", "Gate Button", onOff, 0, 1345, 100, nullptr, 7);
        iAEnv = ij ("aenvin", "Amp Env In", 1388, "ENV IN", kBlue); oAEnv = oj ("aenv", "Amp Env", 1434, "ENV", kBlue);
        oL = oj ("outl", "Output L/Mono", 1482, "L/MONO", kRed); oR = oj ("outr", "Output R", 1530, "R", kRed);

        // LFO
        pLfoWave = rot ("lfowave", "LFO Wave", { "Sine", "Triangle", "Saw Up", "Saw Down", "Square", "S&H", "Random" }, 0, 78, 182, 52, kDarkCap); led (78, 182, 66, 0x6030e060);
        pLfoPitch = k ("lfopitch", "LFO to Pitch", 0.0f, 163, 182, "PITCH", -1.0f);
        pFade = k ("fade", "LFO Fade Time", 0.0f, 78, 281, "FADE TIME"); pLfoFilt = k ("lfofilter", "LFO to Filter", 0.0f, 163, 281, "FILTER", -1.0f);
        pRate = k ("rate", "LFO Rate", 0.5f, 78, 380, "RATE"); pLfoAmp = k ("lfoamp", "LFO to Amp", 0.0f, 163, 380, "AMP", -1.0f);
        // Oszillatoren
        pW1 = rot ("wave1", "Osc 1 Wave", waves, 0, 249, 182, 52, kDarkCap); pOct1 = rot ("oct1", "Osc 1 Octave", feet, 3, 335, 182, 52, kDarkCap);
        led (249, 182, 66, 0x6030e060); led (335, 182, 66, 0x6030e060);
        pCol1 = k ("color1", "Osc 1 Color", 0.0f, 249, 281, "COLOR"); pCross = k ("cross", "Cross Mod", 0.0f, 335, 281, "CROSS MOD");
        pMod1 = rot ("mod1", "Osc 1 Color Mod", mods, 0, 249, 380, 52, kDarkCap); led (249, 380, 66, 0x6030e060); text (249, 340, "MOD", 5);
        pW2 = rot ("wave2", "Osc 2 Wave", waves, 1, 419, 182, 52, kDarkCap); pOct2 = rot ("oct2", "Osc 2 Octave", feet, 3, 505, 182, 52, kDarkCap);
        led (419, 182, 66, 0x6030e060); led (505, 182, 66, 0x6030e060);
        pCol2 = k ("color2", "Osc 2 Color", 0.0f, 419, 281, "COLOR"); pFine = k ("fine", "Fine Tune", 0.08f, 505, 281, "FINE TUNE", -1.0f);
        pMod2 = rot ("mod2", "Osc 2 Color Mod", mods, 0, 419, 380, 52, kDarkCap); led (419, 380, 66, 0x6030e060); text (419, 340, "MOD", 5);
        pRing = b ("ringon", "Ring Mod", onOff, 0, 505, 352, "RING"); pSync = b ("syncon", "Osc Sync", onOff, 0, 505, 406, "SYNC");
        // Mischer
        pL1 = k ("lev1", "Osc 1 Level", 0.8f, 589, 182, "OSC 1"); pL2 = k ("lev2", "Osc 2 Level", 0.5f, 673, 182, "OSC 2");
        pSub = k ("sub", "Sub Osc Level", 0.3f, 589, 281, "SUB OSC"); pNoise = k ("noise", "Noise Level", 0.0f, 673, 281, "NOISE");
        pSubType = b ("subtype", "Sub Octave", { "-1 Oct", "-2 Oct" }, 0, 590, 352, "OSC TYPE");
        pNoiseType = b ("noisetype", "Noise Type", { "White", "Pink" }, 0, 673, 352, "NOISE TYPE");
        pLegato = b ("legato", "Legato", onOff, 0, 590, 406, "LEGATO");
        pVoices = b ("voices", "Voice Mode", { "Mono", "Unison", "Poly" }, 2, 673, 406, "MONO/UNI/POLY", 10);
        // Tonhoehe
        pPorta = k ("porta", "Portamento", 0.0f, 763, 184, "PORTAMENTO"); pPEnv = k ("penvamt", "Pitch Env Depth", 0.0f, 848, 184, "ENV", -1.0f);
        pPA = f ("pa", "Pitch Attack", 0.0f, 765, "A"); pPD = f ("pd", "Pitch Decay", 0.4f, 836, "D");
        // Filter
        pCut = k ("cutoff", "LPF Cutoff", 0.65f, 930, 184, "LPF CUTOFF"); pReso = k ("reso", "Resonance", 0.2f, 1025, 184, "RESO");
        pFAmt = k ("fenvamt", "Filter Env Depth", 0.35f, 1116, 184, "ENV", -1.0f); pKey = k ("key", "Key Follow", 0.3f, 1211, 184, "KEY", -1.0f);
        pType = b ("lpftype", "LPF Type", { "-24 dB", "-12 dB" }, 0, 926, 280, "LPF TYPE");
        pHpf = k ("hpf", "HPF Cutoff", 0.0f, 926, 380, "HPF CUTOFF");
        pFA = f ("fa", "Filter Attack", 0.0f, 1006, "A"); pFD = f ("fd", "Filter Decay", 0.45f, 1077, "D");
        pFS = f ("fs", "Filter Sustain", 0.3f, 1143, "S"); pFR = f ("fr", "Filter Release", 0.3f, 1212, "R");
        // Verstaerker
        pTone = k ("tone", "Tone", 0.0f, 1308, 184, "TONE", -1.0f); pCrush = k ("crusher", "Crusher", 0.0f, 1408, 184, "CRUSHER");
        pVol = k ("volume", "Volume", 0.6f, 1509, 184, "VOLUME");
        pAA = f ("aa", "Amp Attack", 0.0f, 1295, "A"); pAD = f ("ad", "Amp Decay", 0.5f, 1372, "D");
        pAS = f ("as", "Amp Sustain", 0.8f, 1444, "S"); pAR = f ("ar", "Amp Release", 0.25f, 1510, "R");
        // Effekte
        pRev = k ("reverb", "Reverb", 0.0f, 1600, 182, "REVERB"); pDel = k ("delay", "Delay Level", 0.0f, 1600, 281, "DELAY");
        pDTime = k ("dtime", "Delay Time", 0.4f, 1600, 380, "TIME");

        const struct { float x; const char* t; } heads[] = { { 120, "LFO" }, { 292, "OSC 1" }, { 462, "OSC 2" }, { 630, "MIXER" }, { 800, "PITCH" }, { 1070, "FILTER" }, { 1408, "AMP" }, { 1600, "EFX" } };
        for (const auto& h : heads) text (h.x, 126, h.t, 8);
        for (float x : { 206.0f, 376.0f, 546.0f, 718.0f, 884.0f, 1266.0f, 1560.0f }) line (x, 122, x, 455);
        text (1420, 470, "SYSTEM 1m", 12); text (220, 470, "SEMI-MODULAR SYNTHESIZER", 6);
        for (float x : { 78.0f, 249.0f, 419.0f }) text (x, 146, "WAVE", 5);
        for (float x : { 335.0f, 505.0f }) text (x, 146, "OCTAVE", 5);
    }

    void prepare (double sr) override
    {
        Module::prepare (sr);
        for (auto& l : echo) l.prepare ((size_t) (2.1 * sr) + 8);
        hall.prepare (sr);
        reset();
    }
    void reset() override
    {
        voices = {}; stack.clear(); for (auto& l : echo) l.clear(); hall.clear();
        lfoPh = 0.0; lfoHold = lfoRand = 0.0f; fade = 1.0f; gateWas = false; counter = 0; bend = 0.0f;
        crushCount = 0; crushHeld = 0.0f; toneZ = 0.0f; pink = 0.0f; dlyT = 0.0f;
    }

    void process (int n) override
    {
        if (echo[0].d.empty()) prepare (sampleRate);
        const float sr = (float) sampleRate;
        std::array<MidiEv, 64> events;
        const int numEv = collectMidi (ctx, n, events);
        int ev = 0;
        const int mode = sel (pVoices);
        const bool ext = isConnected (iGate) || isConnected (iCv);
        const bool synced = sel (pTempoSync) == 1;
        const float bpm = ctx != nullptr && ctx->hostPlaying ? (float) ctx->bpm : 40.0f + p (pTempo) * 200.0f;
        static const float divs[6] = { 4.0f, 2.0f, 1.0f, 0.5f, 0.25f, 0.125f };     // Viertel
        const float beat = 60.0f / bpm;
        const float lfoRate = synced ? 1.0f / (beat * divs[(int) (p (pRate) * 5.99f)]) : 0.05f * std::pow (600.0f, p (pRate));
        const float dTarget = sr * clampv (synced ? beat * divs[5 - (int) (p (pDTime) * 4.99f)] : 0.01f + p (pDTime) * p (pDTime) * 1.5f, 0.005f, 2.0f);
        auto coef = [sr] (float t) { return 1.0f - std::exp (-1.0f / (t * sr)); };
        const float pA = coef (0.001f + p (pPA) * p (pPA) * 4.0f), pD = coef (0.002f + p (pPD) * p (pPD) * 2.0f);
        const float fA = coef (0.001f + p (pFA) * p (pFA) * 4.0f), fD = coef (0.003f + p (pFD) * p (pFD) * 3.0f), fR = coef (0.003f + p (pFR) * p (pFR) * 3.0f);
        const float aA = coef (0.001f + p (pAA) * p (pAA) * 4.0f), aD = coef (0.003f + p (pAD) * p (pAD) * 3.0f), aR = coef (0.003f + p (pAR) * p (pAR) * 3.0f);
        const float glide = p (pPorta) <= 0.001f ? 1.0f : coef (p (pPorta) * p (pPorta) * 0.6f);

        for (int i = 0; i < n; ++i)
        {
            while (ev < numEv && events[(size_t) ev].pos <= i) midi (events[(size_t) ev++], mode);
            const bool extGate = sel (pGateBtn) == 1 || (ext && sig (iGate, i) > 0.5f);
            if (ext || extGate || gateWas)
            {
                if (ext) voices[0].note = 60 + (int) std::lround (sig (iCv, i) * 12.0f);
                if (extGate && ! gateWas) trigger (voices[0]);
                if (ext || extGate || gateWas) voices[0].gate = extGate;
                gateWas = extGate;
            }

            // LFO
            lfoPh += lfoRate / sr;
            if (lfoPh >= 1.0) { lfoPh -= 1.0; lfoHold = noise.next(); }
            const float t = (float) lfoPh;
            const int lw = sel (pLfoWave);
            lfoRand += 0.002f * (lfoHold - lfoRand);
            fade = std::min (1.0f, fade + 1.0f / (0.001f + p (pFade) * 4.0f) / sr);
            const float lfo = fade * (lw == 0 ? std::sin (kTwoPi * t) : lw == 1 ? 1.0f - 4.0f * std::abs (t - 0.5f) : lw == 2 ? 2 * t - 1 : lw == 3 ? 1 - 2 * t
                                      : lw == 4 ? (t < 0.5f ? 1.0f : -1.0f) : lw == 5 ? lfoHold : lfoRand * 1.6f);
            out (oLfo)[i] = lfo;

            const float white = noise.next();
            pink += 0.12f * (white - pink);
            const float nz = sel (pNoiseType) == 1 ? pink * 2.6f : white;

            float mixSum = 0.0f, o1Sum = 0.0f, o2Sum = 0.0f, voiceSum = 0.0f, fEnvOut = 0.0f, aEnvOut = 0.0f, sync1 = -1.0f;
            const int count = mode == 0 ? 1 : 4;
            for (int v = 0; v < 4; ++v)
            {
                Voice& s = voices[(size_t) v];
                if (v >= count) continue;
                Voice& src = mode == 1 ? voices[0] : s;          // Unison: alle folgen Stimme 0
                if (&src == &s)                                  // Huellkurven nur einmal je Sample weiterrechnen
                {
                    src.pitchEnv.process (src.gate, pA, pD, 0.0f, pD);
                    src.filt.process (src.gate, fA, fD, p (pFS), fR);
                    src.amp.process (src.gate, aA, aD, p (pAS), aR);
                }
                const float pe = src.pitchEnv.v, fe = src.filt.v, ae = src.amp.v;
                const float fEnv = sig (iFEnv, i, fe), aEnv = sig (iAEnv, i, ae), pEnv = sig (iPEnv, i, pe);
                if (v == 0) { fEnvOut = fe; aEnvOut = ae; }
                if (aEnv < 1.0e-4f && ! src.gate) continue;

                s.pitch += glide * ((float) src.note - s.pitch);
                const float detune = mode == 1 ? ((float) v - 1.5f) * 0.09f : 0.0f;
                const float semis = s.pitch - 60.0f + detune + bend * 2.0f + p (pPitch) * 12.0f + lfo * p (pLfoPitch) * std::abs (p (pLfoPitch)) * 24.0f
                                  + pEnv * p (pPEnv) * 36.0f;
                const float base = 261.63f * std::exp2 (semis / 12.0f);
                const float subSig = s.psub < 0.5 ? 1.0f : -1.0f;
                auto colour = [&] (int param, int modParam)
                {
                    const int m = sel (modParam);
                    const float c = p (param);
                    return m == 0 ? c : m == 1 ? c * (0.5f + 0.5f * lfo) : m == 2 ? c * pe : m == 3 ? c * fe : m == 4 ? c * ae : c * (0.5f + 0.5f * subSig);
                };
                const float f2 = clampv (base * std::exp2 ((float) (sel (pOct2) - 3) + p (pFine) / 12.0f), 1.0f, 0.45f * sr);
                const float f1 = clampv (base * std::exp2 ((float) (sel (pOct1) - 3)) * (1.0f + p (pCross) * s.last2 * 0.9f), -0.45f * sr, 0.45f * sr);
                const double dt1 = std::abs (f1) / sr, dt2 = f2 / sr;
                s.p1 += dt1;
                const bool wrap1 = s.p1 >= 1.0;
                if (wrap1) s.p1 -= std::floor (s.p1);
                s.p2 += dt2;
                if (s.p2 >= 1.0) { s.p2 -= std::floor (s.p2); s.noiseHold = noise.next(); }
                if (wrap1 && sel (pSync) == 1) s.p2 = 0.0;
                if (sig (iSync, i) > 0.5f && ! syncWas) s.p2 = 0.0;
                s.psub += dt1 * (sel (pSubType) == 0 ? 0.5 : 0.25);
                if (s.psub >= 1.0) s.psub -= 1.0;

                const float o1 = wave (sel (pW1), (float) s.p1, (float) dt1, colour (pCol1, pMod1), s.noiseHold);
                const float o2 = wave (sel (pW2), (float) s.p2, (float) dt2, colour (pCol2, pMod2), s.noiseHold);
                s.last2 = o2;
                float mix = o1 * p (pL1) + o2 * p (pL2) + subSig * p (pSub) + nz * p (pNoise);
                if (sel (pRing) == 1) mix += o1 * sig (iRing, i, o2);
                mix += sig (iExt, i);
                mix *= 0.45f;
                o1Sum += o1; o2Sum += o2; mixSum += mix;
                if (v == 0) sync1 = s.p1 < 0.5 ? 1.0f : 0.0f;

                const float key = p (pKey) * (s.pitch - 60.0f) / 12.0f;
                const float oct = p (pCut) * 10.0f + fEnv * p (pFAmt) * 7.0f + key + (lfo * p (pLfoFilt) + sig (iFLfo, i)) * 4.0f;
                const float fc = 20.0f * std::exp2 (clampv (oct, 0.0f, 10.0f));
                s.lad.process (mix, fc, p (pReso), sampleRate);
                float y = sel (pType) == 0 ? s.lad.y[4] : s.lad.y[2];
                if (p (pHpf) > 0.001f)
                {
                    float lp, bp, hp;
                    s.hp.process (y, 20.0f * std::pow (300.0f, p (pHpf)), 0.7f, sampleRate, lp, bp, hp);
                    y = hp;
                }
                voiceSum += y * aEnv;
            }
            syncWas = sig (iSync, i) > 0.5f;
            const float uni = mode == 1 ? 0.5f : 1.0f;
            float y = voiceSum * uni * (mode == 2 ? 0.6f : 1.0f);
            y *= std::max (0.0f, 1.0f + p (pLfoAmp) * lfo);

            // Ton, Crusher, Effekte
            toneZ += 0.12f * (y - toneZ);
            const float tone = p (pTone);
            y = tone < 0 ? y + (toneZ - y) * -tone : y + (y - toneZ) * tone;
            const float cr = p (pCrush);
            if (cr > 0.001f)
            {
                if (++crushCount >= 1 + (int) (cr * cr * 24.0f))
                {
                    crushCount = 0;
                    const float steps = 2.0f + (1.0f - cr) * (1.0f - cr) * 200.0f;
                    crushHeld = std::round (y * steps) / steps;
                }
                y = crushHeld;
            }
            y = std::tanh (y * p (pVol) * 1.8f);

            if (dlyT <= 0.0f) dlyT = dTarget;
            dlyT += (dTarget - dlyT) * 0.0005f;
            const float d0 = echo[0].read (dlyT), d1 = echo[1].read (dlyT);
            echo[0].write (y + d1 * 0.45f); echo[1].write (d0 * 0.45f);
            float wl = y + d0 * p (pDel), wr = y + d1 * p (pDel);
            float rl, rr;
            hall.process (wl, wr, 0.55f, 2.5f, 0.3f, 0.4f, 0.2f, false, rl, rr);
            wl += rl * p (pRev) * 0.7f; wr += rr * p (pRev) * 0.7f;

            out (oL)[i] = clampv (wl, -2.0f, 2.0f);
            out (oR)[i] = clampv (wr, -2.0f, 2.0f);
            out (oPhones)[i] = clampv ((wl + wr) * 0.5f, -2.0f, 2.0f);
            out (oSyncOut)[i] = sync1 > 0.0f ? 1.0f : 0.0f;
            out (oO1)[i] = std::tanh (o1Sum * 0.6f); out (oO2)[i] = std::tanh (o2Sum * 0.6f); out (oMixOut)[i] = std::tanh (mixSum);
            out (oFEnv)[i] = fEnvOut; out (oAEnv)[i] = aEnvOut;
        }
    }

private:
    /** Grundwellen plus die drei Zusatzformen; color veraendert den Klang je nach Welle. */
    static float wave (int type, float t, float dt, float color, float held)
    {
        dt = std::min (dt, 0.45f);
        auto saw = [dt] (float x) { return 2.0f * x - 1.0f - polyBlep (x, dt); };
        auto pulse = [dt] (float x, float pw)
        {
            float x2 = x - pw; if (x2 < 0.0f) x2 += 1.0f;
            return (x < pw ? 1.0f : -1.0f) + polyBlep (x, dt) - polyBlep (x2, dt);
        };
        switch (type)
        {
            case 0: { float t2 = t + 0.5f; if (t2 >= 1.0f) t2 -= 1.0f; return saw (t) + (saw (t2) - saw (t)) * 0.5f * color; }
            case 1: return pulse (t, 0.5f - 0.45f * color);
            case 2:     // Dreieck, mit color gefaltet
            {
                const float tri = 1.0f - 4.0f * std::abs (t - 0.5f);
                const float folded = std::sin (tri * 1.5707963f * (1.0f + color * 3.0f));
                return tri + (folded - tri) * std::min (1.0f, color * 3.0f);
            }
            case 3: return saw (t) * (1.0f - color) + held * color + saw (t) * held * color * 0.5f;
            case 4: { float t2 = t * (2.0f + color * 5.0f); t2 -= std::floor (t2); return pulse (t, 0.5f) * (t2 < 0.5f ? 1.0f : -1.0f); }
            default: return std::sin (kTwoPi * t + color * 6.0f * std::sin (kTwoPi * 2.0f * t));
        }
    }

    void trigger (Voice& v)
    {
        v.gate = true;
        v.amp.gateOn(); v.filt.gateOn(); v.pitchEnv.gateOn();
        v.pitchEnv.v = 0.0f;
        fade = p (pFade) <= 0.001f ? 1.0f : 0.0f;
        if (sel (pKeyTrig) == 1) lfoPh = 0.0;
    }

    void midi (const MidiEv& e, int mode)
    {
        const int type = e.status & 0xF0;
        if (type == 0xE0) { bend = ((float) (e.d1 | (e.d2 << 7)) - 8192.0f) / 8192.0f; return; }
        if (type == 0xB0 && (e.d1 == 120 || e.d1 == 123)) { stack.clear(); for (auto& v : voices) v.gate = false; return; }
        const bool on = type == 0x90 && e.d2 > 0;
        if (! on && type != 0x80 && type != 0x90) return;
        const int note = e.d1;
        if (mode == 2)
        {
            if (on)
            {
                Voice* best = &voices[0];
                for (auto& v : voices)
                    if ((! v.gate && best->gate) || (v.gate == best->gate && v.age < best->age)) best = &v;
                best->note = note; best->age = ++counter;
                trigger (*best);
            }
            else
                for (auto& v : voices)
                    if (v.note == note) v.gate = false;
            return;
        }
        stack.erase (std::remove (stack.begin(), stack.end(), note), stack.end());
        if (on)
        {
            const bool legato = sel (pLegato) == 1 && ! stack.empty();
            stack.push_back (note);
            voices[0].note = note;
            if (! legato) trigger (voices[0]);
        }
        else if (stack.empty()) voices[0].gate = false;
        else voices[0].note = stack.back();
    }

    int pKeyTrig, pTempoSync, pTempo, pPitch, pGateBtn, pLfoWave, pLfoPitch, pFade, pLfoFilt, pRate, pLfoAmp, pW1, pOct1, pCol1, pCross, pMod1,
        pW2, pOct2, pCol2, pFine, pMod2, pRing, pSync, pL1, pL2, pSub, pNoise, pSubType, pNoiseType, pLegato, pVoices, pPorta, pPEnv, pPA, pPD,
        pCut, pReso, pFAmt, pKey, pType, pHpf, pFA, pFD, pFS, pFR, pTone, pCrush, pVol, pAA, pAD, pAS, pAR, pRev, pDel, pDTime;
    int oPhones, oLfo, oSyncOut, iSync, iRing, oO1, oO2, iExt, oMixOut, iPEnv, iFEnv, oFEnv, iFLfo, iGate, iCv, iAEnv, oAEnv, oL, oR;
    std::array<Voice, 4> voices;
    std::vector<int> stack;
    std::array<Line, 2> echo;
    Fdn hall;
    Noise noise;
    double lfoPh = 0.0;
    float lfoHold = 0, lfoRand = 0, fade = 1, bend = 0, crushHeld = 0, toneZ = 0, pink = 0, dlyT = 0;
    int crushCount = 0;
    uint32_t counter = 0;
    bool gateWas = false, syncWas = false;
};
} // namespace

void registerDeviceSynths (std::vector<ModuleType>& list)
{
    addDevice (list, "x_dev_tubevco", "Tube VCO", "Sources", [] { return std::unique_ptr<Module> (new TubeVco()); });
    addDevice (list, "x_dev_sys1m", "System 1m Synthesizer", "Semi-Modular", [] { return std::unique_ptr<Module> (new System1m()); });
}
} // namespace mod
