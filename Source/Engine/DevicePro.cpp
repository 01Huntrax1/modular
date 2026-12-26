/* Touch-Modular, Amp-Multieffekt, Effektmatrix und Modular-Delay als Rack-Module (eigene Naeherungen). */
#include "DeviceCommon.h"

#include <atomic>

namespace mod
{
namespace
{
using namespace dev;

constexpr uint32_t kBlack = 0xff101114, kWhite = 0xfff4f4f6, kBlue = 0xff35c8ff, kRed = 0xffff3b30,
                   kGreen = 0xff38e05a, kOrange = 0xffff9a20, kSilver = 0xffb9bcc4;

float softClip (float x)
{
    const float a = std::abs (x);
    return a <= 0.8f ? x : std::copysign (0.8f + 0.2f * std::tanh ((a - 0.8f) * 5.0f), x);
}
float follow (float& e, float x, float up, float down) { e += (x - e) * (x > e ? up : down); return e; }
float wrap01 (double& ph, double inc) { ph += inc; ph -= std::floor (ph); return (float) ph; }
float fold (float x) { return std::sin (x * kPi * 0.5f); }

// ================================================================ Touch-Modular
const char* const kPatch[8] = { "EUCLID BEATS", "ECHO GARTEN", "WOLKENHALL", "KOERNER", "SYNTH STIMME", "META RING", "FALTWERK", "FRIERFACH" };
const char* const kChain[8] = {
    "3x OSC <- EUCLID <- LFO\nA DICHTE1  B DICHTE2\nC DICHTE3  D TONHOEHE",
    "IN -> DELAY -> OUT\nA ZEIT  B FEEDBACK\nC KLANG  D MIX",
    "IN -> REVERB -> OUT\nA RAUM  B HALLZEIT\nC DAEMPFUNG  D MIX",
    "IN -> GRANULAR -> OUT\nA TONHOEHE  B STREUUNG\nC FEEDBACK  D MIX",
    "MIDI -> OSC -> FILTER -> VCA\nA CUTOFF  B RESONANZ\nC FORM  D RELEASE",
    "IN x OSC -> META -> OUT\nA ALGORITHMUS  B FREQUENZ\nC KLANG  D MIX",
    "IN -> FOLD -> FILTER <- LFO\nA FALTUNG  B CUTOFF\nC LFO  D TIEFE",
    "IN -> FREEZE -> OUT\nA LAENGE  B TONHOEHE\nC HALTEN  D MIX" };

class TouchModular : public Dev
{
public:
    TouchModular() : Dev ("x_pro_poly", 968, 826, 3)
    {
        box (46, 40, 922, 530);
        a.display (X (130), X (78), X (840), X (320));
        for (int i = 0; i < 8; ++i) { text (80, 105 + 36.0f * i, juce::String (i + 1).toRawUTF8(), 6); led (100, 105 + 36.0f * i, 10, kBlue); }
        for (int i = 0; i < 6; ++i) { text (890, 105 + 36.0f * i, juce::String (i + 1).toRawUTF8(), 6); led (868, 105 + 36.0f * i, 10, kBlue); }
        text (80, 65, "OUT", 5); text (890, 65, "IN", 5);
        for (int i = 0; i < 8; ++i) led (170 + 90.0f * i, 350, 14, kBlue, "patch", i);
        pPatch = rot ("patch", "Patch", { "Euclid Beats", "Echo Garten", "Wolkenhall", "Koerner", "Synth Stimme", "Meta Ring", "Faltwerk", "Frierfach" }, 0, 120, 450, 84, kBlack);
        text (120, 390, "PATCH", 5);
        auto k = [this] (const char* id, const char* name, float def, float x, const char* label)
        { return knob (id, name, 0.0f, 1.0f, def, x, 450, 84, label, -60, kBlack, kBlue); };
        pA = k ("a", "Parameter A", 0.45f, 240, "A"); pB = k ("b", "Parameter B", 0.4f, 362, "B");
        pC = k ("c", "Parameter C", 0.5f, 484, "C"); pD = k ("d", "Parameter D", 0.5f, 606, "D");
        pTempo = k ("tempo", "Tempo", 0.4f, 728, "TEMPO"); pLevel = k ("level", "Level", 0.7f, 850, "LEVEL");
        in1 = jackIn ("in1", "In 1 (L)", 528, 605, "1"); in2 = jackIn ("in2", "In 2 (R)", 528, 700, "2");
        iClk = jackIn ("in3", "In 3 (Clock)", 592, 605, "3 CLK"); iCv = jackIn ("in4", "In 4 (V/Oct)", 592, 700, "4 V/O");
        iGate = jackIn ("in5", "In 5 (Gate)", 656, 605, "5 GATE"); iMod = jackIn ("in6", "In 6 (CV auf A)", 656, 700, "6 CV");
        static const char* const ids[8] = { "out1", "out2", "out3", "out4", "out5", "out6", "out7", "out8" };
        static const char* const names[8] = { "Out 1 (L)", "Out 2 (R)", "Out 3", "Out 4", "Out 5", "Out 6 (LFO)", "Out 7 (Gate)", "Out 8 (Env)" };
        static const char* const num[8] = { "1", "2", "3", "4", "5", "6", "7", "8" };
        for (int i = 0; i < 8; ++i) o[(size_t) i] = jackOut (ids[i], names[i], 724 + 62.0f * (float) (i / 2), i % 2 == 0 ? 605.0f : 700.0f, num[i]);
        tint (290, 650, "V I E L K L A N G", 9, 0xffe09a80);
        tint (290, 700, "TOUCH MODULAR", 6, kWhite);
        text (600, 770, "IN", 5); text (815, 770, "OUT", 5);
        text (94, 560, "MIDI (HOST)", 5);
    }
    juce::String displayText() const override
    {
        const int n = clampv ((int) std::lround (getParam (pPatch)), 0, 7);
        return juce::String (kPatch[n]) + "\n" + kChain[n];
    }
    void prepare (double sr) override
    {
        Module::prepare (sr);
        for (auto& l : line) l.prepare ((size_t) (2.1 * sr) + 8);
        rev.prepare (sr);
        for (auto& s : sh) s.prepare (sr);
        reset();
    }
    void reset() override
    {
        for (auto& l : line) l.clear();
        rev.clear();
        for (auto& s : sh) s.clear();
        for (auto& f : flt) f.reset();
        midiIn.reset(); clk = {}; gateEdge = {};
        env = {}; lpS = {}; step = 0; frozen = false;
        ph = {}; lfoPh = clockPh = 0.0; synthEnv = 0.0f;
    }
    void process (int n) override
    {
        if (line[0].d.empty()) prepare (sampleRate);
        const float sr = (float) sampleRate;
        std::array<MidiEv, 64> events;
        const int numEv = collectMidi (ctx, n, events);
        int ev = 0;
        const int patch = sel (pPatch);
        const float b = p (pB), c = p (pC), d = p (pD), level = p (pLevel) * 1.4f;
        const float bpm = ctx != nullptr && ctx->hostPlaying ? (float) ctx->bpm : 60.0f + p (pTempo) * 180.0f;
        for (int i = 0; i < n; ++i)
        {
            while (ev < numEv && events[(size_t) ev].pos <= i) midiIn.handle (events[(size_t) ev++]);
            const float A = clampv (p (pA) + sig (iMod, i), 0.0f, 1.0f);
            const float l = sig (in1, i), r = sig (in2, i, l), mono = 0.5f * (l + r);
            const float lfo = std::sin (kTwoPi * wrap01 (lfoPh, (patch == 6 ? 0.05f * std::pow (300.0f, c) : 0.13f) / sr));
            float wl = 0, wr = 0, x3 = 0, x4 = 0, x5 = mono, gateOut = 0, envOut = 0;
            if (patch == 0)
            {
                bool tick = false;
                if (isConnected (iClk)) tick = clk.rising (sig (iClk, i));
                else { clockPh += bpm / 60.0f * 4.0f / sr; if (clockPh >= 1.0) { clockPh -= 1.0; tick = true; } }
                if (tick)
                {
                    const float dens[3] = { A, b, c };
                    for (int v = 0; v < 3; ++v)
                    {
                        const int k = (int) std::lround (dens[v] * 16.0f);
                        if ((((step + v * 3) * k) % 16) < k) env[(size_t) v] = 1.0f;
                    }
                    step = (step + 1) % 16;
                }
                const float tune = std::exp2 ((d - 0.5f) * 2.0f + sig (iCv, i));
                const float s0 = std::sin (kTwoPi * wrap01 (ph[0], 48.0f * tune * (1.0f + 3.0f * env[0] * env[0] * env[0]) / sr));
                const float m = std::sin (kTwoPi * wrap01 (ph[1], 311.0f * tune / sr));
                const float s1 = std::sin (kTwoPi * wrap01 (ph[2], 180.0f * tune / sr) + m * (1.5f + lfo));
                const float s2 = noise.next();
                float lp, bp, hp;
                flt[0].process (s2, 5200.0f * (1.0f + 0.3f * lfo) * tune, 2.0f, sampleRate, lp, bp, hp);
                x3 = s0 * env[0]; x4 = s1 * env[1] * 0.7f; x5 = hp * env[2] * 0.5f;
                wl = x3 + x4 * 0.9f + x5 * 0.6f; wr = x3 + x4 * 0.6f + x5 * 0.9f;
                gateOut = env[0] > 0.5f ? 1.0f : 0.0f; envOut = env[0];
                env[0] *= std::exp (-1.0f / (0.16f * sr)); env[1] *= std::exp (-1.0f / (0.12f * sr)); env[2] *= std::exp (-1.0f / (0.05f * sr));
            }
            else if (patch == 1)
            {
                smooth += ((0.02f + A * A * 1.9f) * sr - smooth) * 0.0004f;
                const float y0 = line[0].read (smooth), y1 = line[1].read (smooth);
                const float g = 0.05f + 0.9f * c;
                lpS[0] += g * (y0 - lpS[0]); lpS[1] += g * (y1 - lpS[1]);
                line[0].write (std::tanh (l + lpS[1] * b * 1.05f));
                line[1].write (std::tanh (lpS[0]));
                wl = l + (lpS[0] - l) * d; wr = r + (lpS[1] - r) * d; x3 = lpS[0]; x4 = lpS[1];
            }
            else if (patch == 2)
            {
                float y0, y1;
                rev.process (l, r, A, 0.2f + b * b * 20.0f, 0.2f, c, 0.4f, false, y0, y1);
                wl = l + (y0 - l) * d; wr = r + (y1 - r) * d; x3 = y0; x4 = y1;
            }
            else if (patch == 3 || patch == 7)
            {
                const bool gran = patch == 3;
                const float ratio = std::exp2 (std::round (((gran ? A : b) - 0.5f) * 24.0f) / 12.0f + sig (iCv, i));
                const float len = (gran ? 0.05f + b * 0.8f : 0.03f + A * A * 1.5f) * sr;
                const bool hold = ! gran && (c > 0.5f || sig (iGate, i) > 0.5f);
                if (hold && ! frozen) loopPos = 0.0f;
                frozen = hold;
                float g0, g1;
                if (frozen)
                {
                    // eingefrorener Ausschnitt: Schreiben anhalten, mit Fenster lesen
                    loopPos += ratio;
                    while (loopPos >= len) loopPos -= len;
                    const float win = std::sin (kPi * loopPos / len);
                    g0 = line[0].read (len - loopPos + 1.0f) * win; g1 = line[1].read (len - loopPos + 1.0f) * win;
                }
                else
                {
                    const float y0 = line[0].read (len), y1 = line[1].read (len * 1.31f);
                    g0 = sh[0].process (y0, ratio, sampleRate); g1 = sh[1].process (y1, ratio, sampleRate);
                    const float fb = gran ? c * 0.9f : 0.0f;
                    line[0].write (softClip (l + g1 * fb)); line[1].write (softClip (r + g0 * fb));
                }
                wl = l + (g0 - l) * d; wr = r + (g1 - r) * d; x3 = g0; x4 = g1;
            }
            else if (patch == 4)
            {
                const bool cable = isConnected (iGate) || isConnected (iCv);
                const bool gate = cable ? sig (iGate, i) > 0.5f : midiIn.gate;
                const float pitch = cable ? sig (iCv, i) : (float) (midiIn.note - 60) / 12.0f + midiIn.bend / 6.0f;
                if (gateEdge.rising (gate ? 1.0f : 0.0f)) attack = true;
                if (! gate) attack = false;
                if (attack) { synthEnv += (1.02f - synthEnv) * 0.01f; if (synthEnv >= 1.0f) attack = false; }
                else synthEnv += ((gate ? 0.6f : 0.0f) - synthEnv) * (1.0f - std::exp (-1.0f / ((0.02f + d * d * 3.0f) * sr)));
                const float f = 261.63f * std::exp2 (clampv (pitch, -5.0f, 5.0f));
                const float t = wrap01 (ph[0], f / sr), inc = f / sr;
                float saw = 2.0f * t - 1.0f;
                if (t < inc) saw -= (t / inc - 1.0f) * -(t / inc - 1.0f);
                else if (t > 1.0f - inc) { const float u = (t - 1.0f) / inc + 1.0f; saw -= u * u; }
                const float sq = std::tanh (std::sin (kTwoPi * t) * 8.0f);
                const float osc = saw + (sq - saw) * c;
                float lp, bp, hp;
                flt[0].process (osc, 40.0f * std::exp2 (A * 8.0f + synthEnv * 2.0f), 0.6f + b * 9.0f, sampleRate, lp, bp, hp);
                wl = wr = std::tanh (lp * synthEnv * 0.8f);
                x3 = osc * 0.6f; x4 = wl; x5 = mono; gateOut = gate ? 1.0f : 0.0f; envOut = synthEnv;
            }
            else if (patch == 5)
            {
                const float car = std::sin (kTwoPi * wrap01 (ph[0], 20.0f * std::pow (200.0f, b) * std::exp2 (sig (iCv, i)) / sr));
                const float x = isConnected (in1) ? mono : std::sin (kTwoPi * wrap01 (ph[1], 110.0f / sr));
                // Ueberblendung: Kreuzfade -> Faltung -> Ringmod -> Diode -> XOR
                const float alg[5] = { 0.5f * (x + car), fold ((x + car) * (1.0f + 3.0f * c)), x * car * (1.0f + 2.0f * c),
                                       0.5f * (std::abs (x + car) - std::abs (x - car)),
                                       (float) (((int) (clampv (x, -1.0f, 1.0f) * 32767.0f)) ^ ((int) (car * 32767.0f))) / 32768.0f };
                const float pos = A * 3.999f;
                const int k = (int) pos;
                const float y = softClip (alg[k] + (alg[k + 1] - alg[k]) * (pos - (float) k));
                wl = wr = x + (y - x) * d; x3 = y; x4 = car * 0.7f;
            }
            else
            {
                const float cut = 60.0f * std::exp2 (b * 8.0f + lfo * d * 3.0f);
                float y[2] = { fold (l * (1.0f + A * 8.0f)), fold (r * (1.0f + A * 8.0f)) };
                for (int ch = 0; ch < 2; ++ch)
                {
                    float lp, bp, hp;
                    flt[(size_t) ch].process (y[ch], cut, 2.0f, sampleRate, lp, bp, hp);
                    y[ch] = softClip (lp);
                }
                wl = y[0]; wr = y[1]; x3 = y[0]; x4 = y[1];
            }
            out (o[0])[i] = softClip (wl * level); out (o[1])[i] = softClip (wr * level);
            out (o[2])[i] = softClip (x3); out (o[3])[i] = softClip (x4); out (o[4])[i] = softClip (x5);
            out (o[5])[i] = lfo; out (o[6])[i] = gateOut; out (o[7])[i] = envOut;
        }
    }
private:
    int pPatch, pA, pB, pC, pD, pTempo, pLevel, in1, in2, iClk, iCv, iGate, iMod;
    std::array<int, 8> o {};
    std::array<Line, 2> line;
    Fdn rev;
    std::array<Shifter, 2> sh;
    std::array<Svf, 2> flt;
    MonoMidi midiIn;
    EdgeDetector clk, gateEdge;
    Noise noise;
    std::array<float, 3> env {};
    std::array<float, 2> lpS {};
    std::array<double, 3> ph {};
    double lfoPh = 0.0, clockPh = 0.0;
    float smooth = 1000.0f, loopPos = 0.0f, synthEnv = 0.0f;
    int step = 0;
    bool attack = false, frozen = false;
};

// ================================================================ Amp-Multieffekt
enum { kComp, kFxa, kDrive, kAmp, kCab, kEq, kNg, kFxb, kDelay, kReverb, kBlocks };

class AmpArena : public Dev
{
public:
    AmpArena() : Dev ("x_pro_arena", 912, 462, 3)
    {
        box (150, 36, 690, 150);
        a.display (X (170), X (48), X (550), X (138));
        text (620, 58, "OUTPUT", 5);
        pOut = knob ("output", "Output", 0.0f, 1.0f, 0.6f, 620, 105, 56, nullptr, 0, kBlack, kWhite);
        pDrum = push ("drum", "Drum Play", { "Off", "On" }, 0, 728, 62, 34, kSilver); text (728, 38, "DRUM", 5);
        pTuner = push ("tuner", "Tuner", { "Off", "On" }, 0, 728, 122, 34, kSilver); text (728, 98, "TUNER", 5);
        pStyle = knob ("style", "Drum Style", 0.0f, 1.0f, 0.0f, 100, 62, 44, nullptr, 0, kBlack, kWhite); text (100, 34, "STYLE", 5);
        pBpm = knob ("bpm", "Drum Tempo", 40.0f, 240.0f, 100.0f, 100, 126, 44, nullptr, 0, kBlack, kWhite); text (100, 98, "BPM", 5);
        pDrumLvl = knob ("drumlvl", "Drum Level", 0.0f, 1.0f, 0.5f, 40, 94, 44, nullptr, 0, kBlack, kWhite); text (40, 62, "D.LVL", 5);

        static const char* const lab[kBlocks] = { "COMP", "FXA", "DRIVE", "AMP", "CAB", "EQ", "NG", "FXB", "DELAY", "REVERB" };
        static const char* const onId[kBlocks] = { "compon", "fxaon", "drvon", "ampon", "cabon", "eqon", "ngon", "fxbon", "dlyon", "revon" };
        static const char* const tyId[kBlocks] = { "comptype", "fxatype", "drvtype", "amptype", "cabtype", "eqtype", "ngtype", "fxbtype", "dlytype", "revtype" };
        static const char* const amId[kBlocks] = { "compamt", "fxaamt", "drvamt", "ampamt", "cabamt", "eqamt", "ngamt", "fxbamt", "dlyamt", "revamt" };
        const juce::StringArray types[kBlocks] = {
            { "Stomp", "Studio", "Limiter" }, { "Wah", "Auto Wah", "Phaser", "Octaver" }, { "Screamer", "Distortion", "Fuzz", "Boost" },
            { "Clean", "Crunch", "British", "Hi-Gain", "Bass" }, { "1x12", "2x12", "4x12", "Bass 4x10" }, { "Scoop", "Mid", "Hell", "Warm" },
            { "Soft", "Hart" }, { "Chorus", "Flanger", "Tremolo", "Vibrato" }, { "Digital", "Analog", "Tape", "Ping-Pong" }, { "Room", "Hall", "Plate", "Spring" } };
        static const int defOn[kBlocks] = { 0, 0, 0, 1, 1, 0, 1, 0, 1, 1 };
        static const float defAm[kBlocks] = { 0.4f, 0.5f, 0.5f, 0.4f, 0.5f, 0.5f, 0.2f, 0.4f, 0.3f, 0.3f };
        for (int i = 0; i < kBlocks; ++i)
        {
            const float x = 48.0f + 76.0f * (float) i;
            pType[i] = rot (tyId[i], (juce::String (lab[i]) + " Typ").toRawUTF8(), types[i], 0, x, 190, 40, kBlack);
            pAmt[i] = knob (amId[i], (juce::String (lab[i]) + " Staerke").toRawUTF8(), 0.0f, 1.0f, defAm[i], x, 248, 46, nullptr, 0, kBlack, kBlue);
            pOn[i] = push (onId[i], (juce::String (lab[i]) + " Ein").toRawUTF8(), { "Off", "On" }, defOn[i], x, 300, 30, kSilver);
            text (x, 326, lab[i], 5);
            led (x, 276, 9, kGreen, onId[i], 1);
        }
        pA = push ("fsa", "Footswitch A (Loop Rec)", { "Off", "On" }, 0, 130, 392, 60, kSilver, 7); text (130, 346, "A  REC/DUB", 5);
        pB = push ("fsb", "Footswitch B (Loop Stop)", { "Off", "On" }, 0, 330, 392, 60, kSilver, 7); text (330, 346, "B  STOP/CLR", 5);
        pC = push ("fsc", "Footswitch C (Tap)", { "Off", "On" }, 0, 530, 392, 60, kSilver, 7); text (530, 346, "C  TAP", 5);
        pExpFn = rot ("expfn", "EXP Funktion", { "Volume", "Wah" }, 0, 650, 392, 46, kBlack); text (650, 352, "EXP FN", 5);
        pExp = fader ("exp", "Expression Pedal", 1.0f, 850, 60, 380, kBlack); text (850, 34, "EXP", 5);
        iIn = jackIn ("in", "In", 772, 80, "IN"); iCv = jackIn ("expcv", "EXP CV", 772, 170, "EXP2"); iClk = jackIn ("clock", "Clock", 772, 260, "CLOCK");
        oL = jackOut ("outl", "Out L", 772, 350, "OUT L"); oR = jackOut ("outr", "Out R", 772, 425, "OUT R");
        tint (250, 437, "A R E N A  2000", 9, kOrange); tint (500, 437, "AMP MODELING / MULTI-EFFEKT", 5, kWhite);
    }
    juce::String displayText() const override
    {
        if (getParam (pTuner) > 0.5f)
        {
            const float f = tunerHz.load();
            if (f <= 0.0f) return "TUNER\n- - -";
            static const char* const nn[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
            const float m = 69.0f + 12.0f * std::log2 (f / 440.0f);
            const int k = (int) std::lround (m);
            return "TUNER\n" + juce::String (nn[((k % 12) + 12) % 12]) + "  " + juce::String ((int) std::lround ((m - (float) k) * 100.0f)) + " ct";
        }
        static const char* const amps[5] = { "CLEAN", "CRUNCH", "BRITISH", "HI-GAIN", "BASS" };
        static const char* const ls[4] = { "LOOP -", "LOOP REC", "LOOP PLAY", "LOOP DUB" };
        return juce::String (amps[clampv ((int) std::lround (getParam (pType[kAmp])), 0, 4)]) + " AMP\n"
             + juce::String ((int) std::lround (getParam (pBpm))) + " BPM   " + ls[clampv (loopShown.load(), 0, 3)];
    }
    void prepare (double sr) override
    {
        Module::prepare (sr);
        for (auto& l : dly) l.prepare ((size_t) (2.1 * sr) + 8);
        modLine.prepare ((size_t) (0.05 * sr) + 8);
        loop.assign ((size_t) (60.0 * sr), 0.0f);
        rev.prepare (sr);
        oct.prepare (sr);
        reset();
    }
    void reset() override
    {
        for (auto& l : dly) l.clear();
        modLine.clear(); rev.clear(); oct.clear();
        for (auto& b : eq) b.reset();
        for (auto& f : flt) f.reset();
        cEnv = wEnv = gEnv = 0.0f; gateG = 1.0f; ap = {}; lpS = {};
        state = 0; loopLen = loopPos = 0; heldB = 0; tapSince = 0; aWas = bWas = cWas = false; clk = {};
        lfoPh = drumPh = 0.0; drumStep = 0; kick = snare = hat = 0.0f; kickPh = 0.0;
        tCount = 0; tLast = 0.0f; tLp = 0.0f; tunerHz.store (0.0f); loopShown.store (0);
    }
    void process (int n) override
    {
        if (loop.empty()) prepare (sampleRate);
        const float sr = (float) sampleRate;
        int ty[kBlocks]; float am[kBlocks]; bool on[kBlocks];
        for (int k = 0; k < kBlocks; ++k) { ty[k] = sel (pType[k]); am[k] = p (pAmt[k]); on[k] = sel (pOn[k]) == 1; }
        // Verstaerker: Vorstufe, Klangregelung, Box
        static const float gains[5] = { 1.5f, 6.0f, 14.0f, 45.0f, 3.0f };
        const float pre = gains[ty[kAmp]] * (0.4f + am[kAmp] * 1.8f);
        eq[0].peak (ty[kAmp] == 4 ? 90.0f : 650.0f, 0.8f, ty[kAmp] == 3 ? -6.0f : ty[kAmp] == 2 ? 4.0f : 1.0f, sampleRate);
        static const float cabLo[4] = { 110.0f, 95.0f, 80.0f, 45.0f }, cabHi[4] = { 5200.0f, 4800.0f, 4300.0f, 3500.0f };
        eq[1].peak (cabLo[ty[kCab]], 1.2f, 2.0f + am[kCab] * 6.0f, sampleRate);
        eq[2].peak (2400.0f, 1.0f, (am[kCab] - 0.5f) * 8.0f + 2.0f, sampleRate);
        static const float eqF[4] = { 700.0f, 900.0f, 4000.0f, 250.0f };
        eq[3].peak (eqF[ty[kEq]], 0.7f, (am[kEq]) * (ty[kEq] == 0 ? -12.0f : 12.0f), sampleRate);
        const float thr = am[kNg] * am[kNg] * 0.12f;
        const bool drumOn = sel (pDrum) == 1, tuner = sel (pTuner) == 1;
        const float bpm = ctx != nullptr && ctx->hostPlaying ? (float) ctx->bpm : p (pBpm);
        const int style = std::min (7, (int) (p (pStyle) * 8.0f));

        for (int i = 0; i < n; ++i)
        {
            const float raw = sig (iIn, i);
            const float exp = clampv (p (pExp) + sig (iCv, i), 0.0f, 1.0f);
            float x = raw;

            if (tuner)
            {
                tLp += 0.08f * (raw - tLp);
                ++tCount;
                if (tLast <= 0.0f && tLp > 0.0f && tCount > (int) (sr / 1500.0f))
                {
                    if (tCount < (int) (sr / 25.0f)) tunerHz.store (sr / (float) tCount);
                    tCount = 0;
                }
                tLast = tLp;
            }
            // Gate
            const float ge = follow (gEnv, std::abs (raw), 0.02f, 0.0008f);
            if (on[kNg])
            {
                const float want = ge >= thr ? 1.0f : ty[kNg] == 1 ? 0.0f : ge / std::max (1.0e-5f, thr);
                gateG += (want - gateG) * (want > gateG ? 0.02f : 0.002f);
                x *= gateG;
            }
            if (on[kComp])
            {
                const float t = ty[kComp] == 2 ? 0.4f : 0.15f, ratio = ty[kComp] == 0 ? 6.0f : ty[kComp] == 1 ? 3.0f : 20.0f;
                const float e = follow (cEnv, std::abs (x), ty[kComp] == 1 ? 0.003f : 0.02f, 0.0006f);
                const float g = e > t ? (t + (e - t) / (1.0f + am[kComp] * ratio)) / e : 1.0f;
                x *= g * (1.0f + am[kComp] * 1.2f);
            }
            const float lfoRate = on[kFxb] ? 0.1f + am[kFxb] * 5.0f : 1.0f;
            const float lfo = std::sin (kTwoPi * wrap01 (lfoPh, lfoRate / sr));
            const bool wahPedal = sel (pExpFn) == 1;
            if (on[kFxa])
            {
                if (ty[kFxa] <= 1)
                {
                    const float pos = ty[kFxa] == 0 ? (wahPedal ? exp : am[kFxa]) : clampv (follow (wEnv, std::abs (x), 0.01f, 0.001f) * (1.0f + am[kFxa] * 6.0f), 0.0f, 1.0f);
                    float lp, bp, hp;
                    flt[0].process (x, 380.0f * std::pow (6.0f, pos), 4.0f, sampleRate, lp, bp, hp);
                    x = softClip (bp * 0.8f + x * 0.2f);
                }
                else if (ty[kFxa] == 2)
                {
                    const float s = std::sin (kTwoPi * (float) lfoPh * 0.5f);
                    const float c = (0.6f + 0.35f * s * s);
                    float y = x + ap[8] * am[kFxa] * 0.6f;
                    for (int k = 0; k < 4; ++k)
                    {
                        const float z = -c * y + ap[(size_t) (2 * k)] + c * ap[(size_t) (2 * k + 1)];
                        ap[(size_t) (2 * k)] = y; ap[(size_t) (2 * k + 1)] = z; y = z;
                    }
                    ap[8] = y;
                    x = softClip (0.6f * (x + y));
                }
                else x = x * (1.0f - am[kFxa] * 0.5f) + oct.process (x, 0.5f, sampleRate) * am[kFxa];
            }
            if (on[kDrive])
            {
                const float g = 1.0f + am[kDrive] * am[kDrive] * (ty[kDrive] == 2 ? 80.0f : ty[kDrive] == 3 ? 4.0f : 30.0f);
                float y = x * g;
                if (ty[kDrive] == 0) y = std::tanh (y) * 0.7f + x * 0.2f;
                else if (ty[kDrive] == 1) y = clampv (y, -0.6f, 0.6f);
                else if (ty[kDrive] == 2) y = std::tanh (y + 0.4f) - 0.38f;
                else y = std::tanh (y * 0.5f) * 1.6f;
                x = y / std::sqrt (std::sqrt (g));
            }
            if (on[kAmp])
            {
                lpS[0] += 0.02f * (x - lpS[0]);
                const float hi = ty[kAmp] >= 2 && ty[kAmp] != 4 ? x - lpS[0] * 0.7f : x;
                x = (std::tanh (hi * pre + 0.15f) - 0.14889f) * (ty[kAmp] == 0 ? 0.6f : 0.55f);
                x = eq[0].process (x);
            }
            if (on[kCab])
            {
                float lp, bp, hp;
                flt[1].process (x, cabHi[ty[kCab]], 0.7f, sampleRate, lp, bp, hp);
                flt[2].process (lp, cabHi[ty[kCab]] * 1.2f, 0.9f, sampleRate, lp, bp, hp);
                flt[3].process (eq[2].process (eq[1].process (lp)), cabLo[ty[kCab]] * 0.7f, 0.7f, sampleRate, lp, bp, hp);
                x = hp;
            }
            if (on[kEq]) x = eq[3].process (x);
            if (on[kFxb])
            {
                modLine.write (x);
                if (ty[kFxb] == 0) x = 0.75f * (x + modLine.read ((0.012f + 0.004f * lfo) * sr));
                else if (ty[kFxb] == 1) x = 0.6f * (x + modLine.read ((0.0025f + 0.002f * lfo) * sr));
                else if (ty[kFxb] == 2) x *= 1.0f - am[kFxb] * (0.5f + 0.5f * lfo);
                else x = modLine.read ((0.006f + 0.0015f * am[kFxb] * lfo) * sr);
            }
            // Tap / Clock stellt das Tempo ein
            const bool cNow = sel (pC) == 1;
            const bool tap = (cNow && ! cWas) || clk.rising (sig (iClk, i));
            cWas = cNow;
            ++tapSince;
            if (tap)
            {
                const float secs = (float) tapSince / sr;
                if (secs > 0.25f && secs < 1.5f) setParamNow (pBpm, 60.0f / secs);
                tapSince = 0;
            }
            float l = x, r = x;
            if (on[kDelay])
            {
                const float target = sr * 60.0f / bpm * 0.75f;
                if (dTime <= 0.0f) dTime = target;
                dTime += (target - dTime) * 0.0005f;
                const float y0 = dly[0].read (dTime), y1 = dly[1].read (dTime);
                const float tone = ty[kDelay] == 0 ? 1.0f : ty[kDelay] == 1 ? 0.25f : 0.45f;
                lpS[1] += tone * (y0 - lpS[1]); lpS[2] += tone * (y1 - lpS[2]);
                const float fb = 0.3f + am[kDelay] * 0.45f;
                if (ty[kDelay] == 3) { dly[0].write (softClip (x + lpS[2] * fb)); dly[1].write (lpS[1]); }
                else
                {
                    const float wow = ty[kDelay] == 2 ? 1.0f + 0.004f * lfo : 1.0f;
                    dly[0].write (softClip (x * wow + lpS[1] * fb)); dly[1].write (softClip (x + lpS[2] * fb));
                }
                l += lpS[1] * am[kDelay]; r += lpS[2] * am[kDelay];
            }
            if (on[kReverb])
            {
                static const float size[4] = { 0.15f, 0.65f, 0.4f, 0.1f }, rt[4] = { 0.6f, 3.5f, 2.0f, 1.6f }, damp[4] = { 0.5f, 0.4f, 0.15f, 0.3f };
                float y0, y1;
                rev.process (l, r, size[ty[kReverb]], rt[ty[kReverb]], 0.3f, damp[ty[kReverb]], ty[kReverb] == 3 ? 1.0f : 0.3f, false, y0, y1);
                l += y0 * am[kReverb] * 0.7f; r += y1 * am[kReverb] * 0.7f;
            }
            // Looper (am Ende der Kette): A Aufnahme/Wiedergabe/Overdub, B Stopp, lang = loeschen
            const bool aNow = sel (pA) == 1, bNow = sel (pB) == 1;
            if (aNow && ! aWas)
            {
                if (state == 0 && loopLen == 0) { state = 1; loopPos = 0; }
                else if (state == 0) { state = 2; loopPos = 0; }
                else if (state == 1) { loopLen = loopPos; loopPos = 0; state = loopLen > 0 ? 2 : 0; }
                else state = state == 2 ? 3 : 2;
            }
            if (bNow && ! bWas) { if (state == 1) loopLen = loopPos; state = 0; heldB = 0; }
            if (bNow && ++heldB == (int) (2.0f * sr)) loopLen = 0;
            aWas = aNow; bWas = bNow;
            float lp = 0.0f;
            if (state == 1)
            {
                loop[(size_t) loopPos] = 0.5f * (l + r);
                if (++loopPos >= (int) loop.size()) { loopLen = loopPos; loopPos = 0; state = 2; }
            }
            else if (state >= 2 && loopLen > 0)
            {
                lp = loop[(size_t) loopPos];
                if (state == 3) loop[(size_t) loopPos] = softClip (lp + 0.5f * (l + r));
                if (++loopPos >= loopLen) loopPos = 0;
            }
            l += lp; r += lp;

            // Drum-Maschine: 8 Muster zu 16 Schritten (Bit = Schritt)
            if (drumOn)
            {
                drumPh += bpm / 60.0f * 4.0f / sr;
                if (drumPh >= 1.0)
                {
                    drumPh -= 1.0;
                    static const uint16_t kk[8] = { 0x0101, 0x1111, 0x0501, 0x0481, 0x0041, 0x2489, 0x0103, 0x0905 };
                    static const uint16_t sn[8] = { 0x1010, 0x1010, 0x1010, 0x1010, 0x0100, 0x1010, 0x9010, 0x5050 };
                    static const uint16_t hh[8] = { 0x5555, 0x4444, 0xffff, 0x5555, 0x1111, 0x5555, 0x9999, 0xdddd };
                    if (kk[style] & (1 << drumStep)) { kick = 1.0f; kickPh = 0.0; }
                    if (sn[style] & (1 << drumStep)) snare = 1.0f;
                    if (hh[style] & (1 << drumStep)) hat = 1.0f;
                    drumStep = (drumStep + 1) % 16;
                }
            }
            else { drumStep = 0; drumPh = 1.0; }
            const float nz = noise.next();
            float hlp, hbp, hhp;
            flt[4].process (nz, 7000.0f, 0.8f, sampleRate, hlp, hbp, hhp);
            const float drums = (std::sin (kTwoPi * wrap01 (kickPh, (45.0f + 120.0f * kick * kick) / sr)) * kick + nz * snare * 0.5f + hhp * hat * 0.3f) * p (pDrumLvl) * 0.8f;
            kick *= 1.0f - 9.0f / sr; snare *= 1.0f - 18.0f / sr; hat *= 1.0f - 60.0f / sr;

            const float vol = p (pOut) * 1.5f * (wahPedal ? 1.0f : exp);
            out (oL)[i] = tuner ? 0.0f : softClip (l * vol + drums);
            out (oR)[i] = tuner ? 0.0f : softClip (r * vol + drums);
        }
        loopShown.store (state);
    }
private:
    int pOut, pDrum, pTuner, pStyle, pBpm, pDrumLvl, pA, pB, pC, pExpFn, pExp, iIn, iCv, iClk, oL, oR;
    int pType[kBlocks], pOn[kBlocks], pAmt[kBlocks];
    std::array<Line, 2> dly;
    Line modLine;
    std::vector<float> loop;
    Fdn rev;
    Shifter oct;
    std::array<Bq, 4> eq;
    std::array<Svf, 5> flt;
    std::array<float, 9> ap {};
    std::array<float, 3> lpS {};
    Noise noise;
    EdgeDetector clk;
    double lfoPh = 0.0, drumPh = 0.0, kickPh = 0.0;
    float cEnv = 0, wEnv = 0, gEnv = 0, gateG = 1, dTime = 0, kick = 0, snare = 0, hat = 0, tLast = 0, tLp = 0;
    int state = 0, loopLen = 0, loopPos = 0, heldB = 0, tapSince = 0, drumStep = 0, tCount = 0;
    bool aWas = false, bWas = false, cWas = false;
    std::atomic<float> tunerHz { 0.0f };
    std::atomic<int> loopShown { 0 };
};

// ================================================================ Effektmatrix (15 Algorithmen)
const char* const kAlg[15] = { "INFIN RVR", "LUSH RVR", "GENER RVR", "GRAN SHMR", "GRAN RVR", "LOFI DELAY", "MICRO LOOP", "MICRO RVR",
                               "FLANGER", "NYQUIST", "OLD TAPE", "PUMP", "MB DRIVE", "WAVEFOLD", "HPF LPF" };
const char* const kKn[15][4] = {
    { "HP", "LP", "DRIVE", "TIME" }, { "HP", "LP", "MOD", "TIME" }, { "HP", "LP", "RES", "TIME" }, { "-OCT", "+OCT", "BLUR", "FB" },
    { "LP-HP", "REVRS", "BLUR", "FB" }, { "LP-HP", "REVRS", "SIZE", "FB" }, { "SIZE 1", "SIZE 2", "SIZE 3", "FB" }, { "SIZE 1", "SIZE 2", "SIZE 3", "FB" },
    { "ENV", "REL", "TIME", "STGS" }, { "BIT", "GLITCH", "FINE", "MULT" }, { "WOW", "NOISE", "FLCKR", "TONE" }, { "BASS", "PUNCH", "TIGHT", "PUMP" },
    { "LOW", "MID", "HIGH", "FAT" }, { "LPF", "LPQ", "SHAPE", "DRIVE" }, { "HPF", "HPQ", "LPF", "LPQ" } };

class WarpMatrix : public Dev
{
public:
    WarpMatrix() : Dev ("x_pro_warp", 939, 693, 3)
    {
        juce::StringArray names;
        for (auto* n : kAlg) names.add (n);
        for (int r = 0; r < 15; ++r)
        {
            const float y = 123.0f + 28.0f * (float) r;
            text (205, y, kAlg[r], 6);
            led (318, y, 11, kWhite, "alg", r);
            for (int c = 0; c < 4; ++c) text (384 + 144.0f * (float) c, y, kKn[r][c], 6);
        }
        auto k = [this] (const char* id, const char* name, float def, float x, float y, float d)
        { return knob (id, name, 0.0f, 1.0f, def, x, y, d, nullptr, 0, kBlack, kWhite); };
        pIn = k ("inlevel", "In Level", 0.5f, 66, 130, 84); text (66, 70, "IN", 6);
        pOut = k ("outlevel", "Out Level", 0.7f, 66, 280, 84); text (66, 222, "OUT", 6);
        pMix = k ("mix", "Mix", 0.5f, 81, 605, 100); text (81, 540, "MIX", 6);
        static const char* const ids[4] = { "p1", "p2", "p3", "p4" };
        static const char* const pn[4] = { "Parameter 1", "Parameter 2", "Parameter 3", "Parameter 4" };
        static const float defs[4] = { 0.2f, 0.8f, 0.2f, 0.5f };
        for (int c = 0; c < 4; ++c) pK[c] = k (ids[c], pn[c], defs[c], 384 + 144.0f * (float) c, 605, 110);
        pUp = push ("up", "Algorithmus hoch", { "Off", "On" }, 0, 190, 575, 40, kSilver, 7); text (190, 545, "UP", 5);
        pDown = push ("down", "Algorithmus runter", { "Off", "On" }, 0, 248, 575, 40, kSilver, 7); text (248, 545, "DOWN", 5);
        pAlg = rot ("alg", "Algorithmus", names, 1, 219, 645, 52, kBlack); text (275, 645, "SEL", 5);
        iL = jackIn ("inl", "In L", 160, 45, "IN L", -30); iCvM = jackIn ("cvmix", "CV Mix", 250, 45, "CV MIX", -30);
        iR = jackIn ("inr", "In R", 66, 390, "IN R");
        static const char* const cid[4] = { "cv1", "cv2", "cv3", "cv4" };
        static const char* const cn[4] = { "CV 1", "CV 2", "CV 3", "CV 4" };
        for (int c = 0; c < 4; ++c) iCv[c] = jackIn (cid[c], cn[c], 384 + 144.0f * (float) c, 45, cn[c], -30);
        oL = jackOut ("outl", "Out L", 66, 455, "OUT L", 30); oR = jackOut ("outr", "Out R", 150, 455, "OUT R", 30);
        tint (120, 675, "W A R P - F E L D", 7, kOrange);
    }
    void prepare (double sr) override
    {
        Module::prepare (sr);
        for (auto& l : line) l.prepare ((size_t) (4.1 * sr) + 8);
        rev.prepare (sr);
        for (auto& s : sh) s.prepare (sr);
        reset();
    }
    void reset() override
    {
        for (auto& l : line) l.clear();
        rev.clear();
        for (auto& s : sh) s.clear();
        for (auto& f : flt) f.reset();
        lp = {}; ap = {}; held = {}; env = {}; fb = {};
        ph = ph2 = 0.0; hold = 0; counter = 0; upWas = downWas = false; last = -1;
    }
    void process (int n) override
    {
        if (line[0].d.empty()) prepare (sampleRate);
        const float sr = (float) sampleRate;
        const bool up = sel (pUp) == 1, down = sel (pDown) == 1;
        if (up && ! upWas) setParamNow (pAlg, (float) ((sel (pAlg) + 14) % 15));
        if (down && ! downWas) setParamNow (pAlg, (float) ((sel (pAlg) + 1) % 15));
        upWas = up; downWas = down;
        const int alg = sel (pAlg);
        if (alg != last) { for (auto& f : flt) f.reset(); lp = {}; ap = {}; env = {}; fb = {}; last = alg; }
        const float inG = p (pIn) * 2.0f, outG = p (pOut) * 1.43f;

        for (int i = 0; i < n; ++i)
        {
            float k[4];
            for (int c = 0; c < 4; ++c) k[c] = clampv (p (pK[c]) + sig (iCv[c], i), 0.0f, 1.0f);
            const float mix = clampv (p (pMix) + sig (iCvM, i), 0.0f, 1.0f);
            const float dryL = sig (iL, i), dryR = sig (iR, i, dryL);
            const float x[2] = { softClip (dryL * inG), softClip (dryR * inG) };
            float w[2] = { x[0], x[1] };

            auto svf = [this] (int slot, float in, float fc, float q, int type)
            {
                float l, b, h;
                flt[(size_t) slot].process (in, fc, q, sampleRate, l, b, h);
                return type == 0 ? l : type == 1 ? b : h;
            };
            auto hz = [] (float v) { return 20.0f * std::exp2 (v * 10.0f); };

            if (alg <= 2)                                   // Hallraeume mit Filtern
            {
                float a0 = x[0], a1 = x[1];
                if (alg == 0) { const float g = 1.0f + k[2] * 8.0f; a0 = std::tanh (a0 * g) / std::sqrt (g); a1 = std::tanh (a1 * g) / std::sqrt (g); }
                const float rt = k[3] > 0.98f ? 1000.0f : 0.15f + k[3] * k[3] * k[3] * (alg == 1 ? 14.0f : 40.0f);
                const float size = alg == 0 ? 0.75f : alg == 1 ? 0.15f + 0.5f * k[3] : 0.9f;
                float y0, y1;
                rev.process (a0 * 0.8f, a1 * 0.8f, size, rt, 0.2f, 0.2f, alg == 1 ? k[2] * 3.0f : 0.4f, false, y0, y1);
                const float q = alg == 2 ? 0.7f + k[2] * 10.0f : 0.7f;
                w[0] = svf (1, svf (0, y0, hz (k[0] * 0.8f), q, 2), hz (0.2f + k[1] * 0.8f), q, 0);
                w[1] = svf (3, svf (2, y1, hz (k[0] * 0.8f), q, 2), hz (0.2f + k[1] * 0.8f), q, 0);
            }
            else if (alg == 3 || alg == 4)                   // Koerner-Hall
            {
                float g0, g1;
                if (alg == 3)
                {
                    g0 = sh[0].process (fb[0], 0.5f, sampleRate) * k[0] + sh[1].process (fb[0], 2.0f, sampleRate) * k[1];
                    g1 = sh[2].process (fb[1], 0.5f, sampleRate) * k[0] + sh[3].process (fb[1], 2.0f, sampleRate) * k[1];
                }
                else
                {
                    // Koerner rueckwaerts gelesen
                    const float len = 0.18f * sr;
                    const float t = wrap01 (ph, 1.0 / len), t2 = t < 0.5f ? t + 0.5f : t - 0.5f;
                    const float wa = std::sin (kPi * t), wb = std::sin (kPi * t2);
                    for (int c = 0; c < 2; ++c) line[(size_t) c].write (x[c]);
                    const float v0 = line[0].read (2.0f * t * len + 2.0f) * wa * wa + line[0].read (2.0f * t2 * len + 2.0f) * wb * wb;
                    const float v1 = line[1].read (2.0f * t * len + 2.0f) * wa * wa + line[1].read (2.0f * t2 * len + 2.0f) * wb * wb;
                    g0 = x[0] + (v0 - x[0]) * k[1]; g1 = x[1] + (v1 - x[1]) * k[1];
                }
                float y0, y1;
                const float inj = alg == 3 ? 1.0f : 0.0f;
                rev.process (x[0] * inj + g0 * (alg == 3 ? k[3] * 0.6f : 1.0f), x[1] * inj + g1 * (alg == 3 ? k[3] * 0.6f : 1.0f),
                             0.35f + k[2] * 0.6f, 0.4f + k[3] * k[3] * 12.0f, 0.3f, 0.3f, k[2] * 2.0f, false, y0, y1);
                fb[0] = softClip (x[0] + y0 * k[3] * 0.5f); fb[1] = softClip (x[1] + y1 * k[3] * 0.5f);
                if (alg == 4)
                {
                    // ein Regler: links Tiefpass, rechts Hochpass
                    if (k[0] < 0.5f) { y0 = svf (0, y0, hz (0.35f + k[0] * 1.3f), 0.7f, 0); y1 = svf (1, y1, hz (0.35f + k[0] * 1.3f), 0.7f, 0); }
                    else { y0 = svf (0, y0, hz ((k[0] - 0.5f) * 1.4f), 0.7f, 2); y1 = svf (1, y1, hz ((k[0] - 0.5f) * 1.4f), 0.7f, 2); }
                }
                w[0] = softClip (alg == 3 ? y0 + 0.5f * g0 : y0); w[1] = softClip (alg == 3 ? y1 + 0.5f * g1 : y1);
            }
            else if (alg == 5)                               // Lo-Fi-Delay
            {
                const float len = (0.02f + k[2] * k[2] * 1.9f) * sr;
                const float t = wrap01 (ph, 1.0 / len);
                const float win = std::sin (kPi * t);
                if (++hold >= 3) { hold = 0; for (int c = 0; c < 2; ++c) held[(size_t) c] = std::round (x[c] * 256.0f) / 256.0f; }
                for (int c = 0; c < 2; ++c)
                {
                    const float fwd = line[(size_t) c].read (len);
                    const float rv = line[(size_t) c].read (2.0f * t * len + 2.0f) * win * win;
                    float y = fwd + (rv - fwd) * k[1];
                    y = k[0] < 0.5f ? svf (c, y, hz (0.35f + k[0] * 1.3f), 0.7f, 0) : svf (c, y, hz ((k[0] - 0.5f) * 1.4f), 0.7f, 2);
                    line[(size_t) c].write (softClip (held[(size_t) c] + y * k[3] * 1.02f));
                    w[c] = y;
                }
            }
            else if (alg == 6 || alg == 7)                   // drei kurze Schleifen
            {
                float s[2] = { 0, 0 };
                for (int v = 0; v < 3; ++v)
                {
                    const float len = (0.004f + k[v] * k[v] * (0.9f + 0.4f * (float) v)) * sr;
                    s[0] += line[0].read (len) * (v == 2 ? 0.25f : 0.375f);
                    s[1] += line[1].read (len) * (v == 0 ? 0.25f : 0.375f);
                }
                for (int c = 0; c < 2; ++c) line[(size_t) c].write (softClip (x[c] + s[c] * k[3] * 1.05f));
                w[0] = s[0]; w[1] = s[1];
                if (alg == 7)
                {
                    float y0, y1;
                    rev.process (s[0], s[1], 0.6f, 3.0f, 0.2f, 0.35f, 0.5f, false, y0, y1);
                    w[0] = softClip (s[0] * 0.6f + y0); w[1] = softClip (s[1] * 0.6f + y1);
                }
            }
            else if (alg == 8)                               // Flanger mit Huellkurve
            {
                const float e = follow (env[0], std::abs (x[0]) + std::abs (x[1]), 0.01f, 0.00002f + (1.0f - k[1]) * (1.0f - k[1]) * 0.004f);
                const float base = 0.0002f + k[2] * k[2] * 0.012f;
                const int stages = 1 + (int) (k[3] * 2.99f);
                for (int c = 0; c < 2; ++c)
                {
                    line[(size_t) c].write (softClip (x[c] + fb[(size_t) c] * 0.6f));
                    const float t = (base * (1.0f + (c == 1 ? 0.07f : 0.0f)) + e * k[0] * 0.006f) * sr;
                    float s = 0.0f;
                    for (int v = 1; v <= stages; ++v) s += line[(size_t) c].read (t * (float) v + 1.0f);
                    fb[(size_t) c] = s / (float) stages;
                    w[c] = 0.6f * (x[c] + fb[(size_t) c]);
                }
            }
            else if (alg == 9)                               // Abtastrate und Bits
            {
                const float rate = 100.0f * std::pow (200.0f, 1.0f - k[2]) * (1.0f + std::floor (k[3] * 7.99f) * 0.25f);
                ph += rate / sr;
                if (ph >= 1.0)
                {
                    ph -= std::floor (ph);
                    const float steps = std::pow (2.0f, 1.0f + (1.0f - k[0]) * 11.0f);
                    const bool glitch = noise.next() * 0.5f + 0.5f < k[1] * 0.3f;
                    for (int c = 0; c < 2; ++c)
                        held[(size_t) c] = glitch ? held[(size_t) (1 - c)] * -1.0f : std::round (x[c] * steps) / steps;
                }
                w[0] = held[0]; w[1] = held[1];
            }
            else if (alg == 10)                              // altes Band
            {
                const float wob = std::sin (kTwoPi * wrap01 (ph, 0.6 / sr)) * 0.004f + std::sin (kTwoPi * wrap01 (ph2, 7.0 / sr)) * 0.0004f;
                if (++counter > (int) (sr * 0.03f)) { counter = 0; flick = noise.next() * 0.5f + 0.5f < k[2] * 0.4f ? 1.0f - k[2] * 0.9f : 1.0f; }
                lp[2] += 0.004f * (flick - lp[2]);
                for (int c = 0; c < 2; ++c)
                {
                    line[(size_t) c].write (std::tanh (x[c] * 1.6f) * 0.8f);
                    float y = line[(size_t) c].read ((0.008f + wob * k[0]) * sr);
                    y += noise.next() * k[1] * k[1] * 0.08f;
                    y = svf (c, y, hz (0.55f + k[3] * 0.4f), 0.7f, 0);
                    w[c] = y * std::min (1.0f, lp[2] > 0.0f ? lp[2] : 1.0f);
                }
            }
            else if (alg == 11)                              // Pumpe
            {
                const float e = follow (env[0], std::max (std::abs (x[0]), std::abs (x[1])), 0.002f + (1.0f - k[1]) * 0.03f, 0.00005f + k[2] * 0.002f);
                const float g = (1.0f + k[3] * 6.0f) / (1.0f + e * k[3] * 24.0f);
                for (int c = 0; c < 2; ++c)
                {
                    lp[(size_t) c] += kTwoPi * 110.0f / sr * (x[c] - lp[(size_t) c]);
                    w[c] = softClip ((x[c] + lp[(size_t) c] * k[0] * 3.0f) * g);
                }
            }
            else if (alg == 12)                              // Dreiband-Verzerrer
            {
                for (int c = 0; c < 2; ++c)
                {
                    lp[(size_t) c] += kTwoPi * 250.0f / sr * (x[c] - lp[(size_t) c]);
                    lp[(size_t) (c + 2)] += std::min (1.0f, kTwoPi * 2500.0f / sr) * (x[c] - lp[(size_t) (c + 2)]);
                    const float band[3] = { lp[(size_t) c], lp[(size_t) (c + 2)] - lp[(size_t) c], x[c] - lp[(size_t) (c + 2)] };
                    float s = 0.0f;
                    for (int b = 0; b < 3; ++b)
                    {
                        const float g = 1.0f + k[b] * k[b] * 30.0f;
                        s += (std::tanh (band[b] * g + k[3] * 0.4f) - std::tanh (k[3] * 0.4f)) / std::sqrt (g);
                    }
                    w[c] = softClip (s);
                }
            }
            else if (alg == 13)                              // Wellenfalter
            {
                for (int c = 0; c < 2; ++c)
                {
                    const float d = x[c] * (1.0f + k[3] * 9.0f);
                    const float tri = 4.0f * std::abs (d * 0.25f - 0.25f - std::floor (d * 0.25f - 0.25f) - 0.5f) - 1.0f;
                    const float s = fold (d) + (tri - fold (d)) * k[2];
                    w[c] = softClip (svf (c, s * 0.8f, hz (0.2f + k[0] * 0.8f), 0.6f + k[1] * 8.0f, 0));
                }
            }
            else                                             // Hoch- und Tiefpass: Reihe, gekreuzt parallel
            {
                for (int c = 0; c < 2; ++c)
                {
                    const float qh = 0.6f + k[1] * 10.0f, ql = 0.6f + k[3] * 10.0f;
                    const float h = svf (c, x[c], hz (k[0]), qh, 2);
                    const float s = k[0] <= k[2] ? svf (c + 2, h, hz (k[2]), ql, 0) : h + svf (c + 2, x[c], hz (k[2]), ql, 0);
                    w[c] = softClip (s);
                }
            }
            out (oL)[i] = softClip ((dryL * (1.0f - mix) + w[0] * mix) * outG);
            out (oR)[i] = softClip ((dryR * (1.0f - mix) + w[1] * mix) * outG);
        }
    }
private:
    int pIn, pOut, pMix, pK[4], pUp, pDown, pAlg, iL, iR, iCvM, iCv[4], oL, oR;
    std::array<Line, 2> line;
    Fdn rev;
    std::array<Shifter, 4> sh;
    std::array<Svf, 4> flt;
    std::array<float, 4> lp {};
    std::array<float, 2> ap {}, held {}, env {}, fb {};
    Noise noise;
    double ph = 0.0, ph2 = 0.0;
    float flick = 1.0f;
    int hold = 0, counter = 0, last = -1;
    bool upWas = false, downWas = false;
};

// ================================================================ Modular-Delay
class ModDelay : public Dev
{
public:
    ModDelay() : Dev ("x_pro_demora", 686, 826, 3)
    {
        auto k = [this] (const char* id, const char* name, float def, float x, float y, float d, const char* label, float ly)
        { return knob (id, name, 0.0f, 1.0f, def, x, y, d, label, ly, kSilver, kBlack); };
        tint (342, 35, "D E M O R O", 9, kBlue);
        pTime = k ("time", "Time", 0.78f, 140, 155, 170, "GRF1  TIME", -118);
        pFb = k ("feedback", "Feedback", 0.4f, 548, 155, 170, "FEEDBACK  GRF2", -118);
        pTimeLvl = k ("timelevel", "Time CV Level", 1.0f, 262, 300, 74, "LEVEL", -52);
        pFbLvl = k ("fblevel", "Feedback CV Level", 1.0f, 424, 300, 74, "LEVEL", -52);
        pWidth = k ("width", "Width", 0.3f, 235, 440, 110, "GRF3 WIDTH", -74);
        pMix = k ("drywet", "Dry/Wet", 0.45f, 450, 440, 110, "DRY/WET GRF4", -74);
        pHold = push ("hold", "Hold", { "Off", "On" }, 0, 258, 590, 50, kRed); text (240, 545, "GRF5 HOLD", 5);
        pByp = push ("bypass", "Bypass", { "Off", "On" }, 0, 432, 590, 50, kRed); text (450, 545, "BYPASS GRF6", 5);
        pVol = k ("volume", "Volume", 0.7f, 345, 700, 74, "VOLUME", -52);
        led (342, 95, 18, kBlue); led (245, 95, 18, kRed, "hold", 1); led (445, 95, 18, kRed, "bypass", 1);
        g1 = jackIn ("grf1", "GRF1 Time CV", 66, 305); g3 = jackIn ("grf3", "GRF3 Width CV", 66, 440); g5 = jackIn ("grf5", "GRF5 Hold Gate", 66, 585);
        g2 = jackIn ("grf2", "GRF2 Feedback CV", 620, 305); g4 = jackIn ("grf4", "GRF4 Dry/Wet CV", 620, 440); g6 = jackIn ("grf6", "GRF6 Bypass Gate", 620, 585);
        i1 = jackIn ("in1", "Input 1", 66, 722, "IN 1"); i2 = jackIn ("in2", "Input 2", 155, 722, "IN 2");
        iRem = jackIn ("remote", "Remote In (Clock)", 240, 722, "REMOTE");
        o1 = jackOut ("out1", "Output 1", 520, 722, "OUT 1"); o2 = jackOut ("out2", "Output 2", 615, 722, "OUT 2");
        text (342, 790, "20 us - 10 s   MODULAR DELAY", 5);
    }
    void prepare (double sr) override { Module::prepare (sr); for (auto& l : line) l.prepare ((size_t) (10.5 * sr) + 8); reset(); }
    void reset() override { for (auto& l : line) l.clear(); t = 0.0f; since = 0; period = 0.0f; lp = {}; clk = {}; }
    void process (int n) override
    {
        if (line[0].d.empty()) prepare (sampleRate);
        const float sr = (float) sampleRate;
        for (int i = 0; i < n; ++i)
        {
            ++since;
            if (clk.rising (sig (iRem, i)))
            {
                const float secs = (float) since / sr;
                if (secs < 10.0f) period = secs;
                since = 0;
            }
            if (! isConnected (iRem)) period = 0.0f;
            const float knobT = clampv (p (pTime) + sig (g1, i) * p (pTimeLvl) * 0.5f, 0.0f, 1.0f);
            // mit Takt: Zeitregler waehlt die Teilung
            static const float divs[7] = { 0.125f, 0.25f, 0.5f, 1.0f, 2.0f, 3.0f, 4.0f };
            const float secs = period > 0.0f ? period * divs[(int) (knobT * 6.999f)] : 0.00002f * std::pow (500000.0f, knobT);
            const float target = clampv (secs * sr, 1.0f, 10.0f * sr);
            if (t <= 0.0f) t = target;
            t += (target - t) * 0.0008f;
            const float fbAmt = clampv (p (pFb) * 1.1f + sig (g2, i) * p (pFbLvl), 0.0f, 1.1f);
            const float width = clampv (p (pWidth) + sig (g3, i), 0.0f, 1.0f);
            const float mix = clampv (p (pMix) + sig (g4, i), 0.0f, 1.0f);
            const bool hold = sel (pHold) == 1 || sig (g5, i) > 0.5f;
            const bool byp = sel (pByp) == 1 || sig (g6, i) > 0.5f;
            const float in[2] = { sig (i1, i), sig (i2, i, sig (i1, i)) };
            float d[2];
            d[0] = line[0].read (t);
            d[1] = line[1].read (t * (1.0f + 0.03f * width));
            for (int c = 0; c < 2; ++c)
            {
                if (hold) line[(size_t) c].write (d[c]);
                else
                {
                    lp[(size_t) c] += 0.85f * (d[c] - lp[(size_t) c]);
                    line[(size_t) c].write (softClip (in[c] + lp[(size_t) c] * fbAmt));
                }
            }
            const float mid = 0.5f * (d[0] + d[1]), side = 0.5f * (d[0] - d[1]) * (1.0f + 2.0f * width);
            const float wet[2] = { mid + side, mid - side };
            const float vol = p (pVol) * 1.43f;
            out (o1)[i] = byp ? in[0] : softClip ((in[0] + (wet[0] - in[0]) * mix) * vol);
            out (o2)[i] = byp ? in[1] : softClip ((in[1] + (wet[1] - in[1]) * mix) * vol);
        }
    }
private:
    int pTime, pFb, pTimeLvl, pFbLvl, pWidth, pMix, pHold, pByp, pVol, g1, g2, g3, g4, g5, g6, i1, i2, iRem, o1, o2;
    std::array<Line, 2> line;
    std::array<float, 2> lp {};
    EdgeDetector clk;
    float t = 0.0f, period = 0.0f;
    int since = 0;
};

template <typename T>
void add (std::vector<ModuleType>& list, const char* id, const char* name, const char* category = "Effects")
{
    addDevice (list, id, name, category, [] { return std::unique_ptr<Module> (new T()); });
}
} // namespace

void registerDevicePro (std::vector<ModuleType>& list)
{
    add<TouchModular> (list, "x_pro_poly", "Vielklang Touch Modular", "Semi-Modular");
    add<AmpArena> (list, "x_pro_arena", "Arena 2000 Amp Multieffekt");
    add<WarpMatrix> (list, "x_pro_warp", "Warp-Feld Multieffekt");
    add<ModDelay> (list, "x_pro_demora", "Demoro Delay");
}
} // namespace mod
