/*
    Weitere Module (Paket 4b): drei grosse halbmodulare Synthesizer.
    Nur die Anordnung der Bedienelemente folgt Vorbildern; Grafik, Namen und DSP sind eigene Näherungen.
*/
#include "ModuleFactory.h"
#include "PanelHelpers.h"
#include "PlayBlocks.h"

#include <array>
#include <vector>

namespace mod
{
namespace
{
using namespace blocks;
using namespace panels;

constexpr uint32_t kDark = 0xff1d1d21, kGold = 0xffd8b84a, kSilver = 0xffd9dade, kWhite = 0xfff2f2f4, kBlue = 0xff123f86;

/** Alle Parameter, Ein- und Ausgaenge werden ueber eine feste Reihenfolge (enum) angesprochen. */
struct BigSynth : public Module
{
    using Module::Module;
    const PanelLayout* customPanel() const override { return &panel; }
    PanelLayout panel;

    void kn (const char* id, const char* name, float lo, float hi, float def, const char* unit = "", float skew = 0.0f)
    {
        addParam (ParamInfo::knob (id, name, lo, hi, def, unit, skew));
    }
    void k01 (const char* id, const char* name, float def) { kn (id, name, 0.0f, 1.0f, def); }
    void bi (const char* id, const char* name, float def = 0.0f) { kn (id, name, -1.0f, 1.0f, def); }
    void sec (const char* id, const char* name, float def) { kn (id, name, 0.001f, 10.0f, def, "s", 0.3f); }
    void sw (const char* id, const char* name, juce::StringArray items, int def = 0) { addParam (ParamInfo::choice (id, name, items, def)); }
    void offOn (const char* id, const char* name, int def = 0) { sw (id, name, { "Off", "On" }, def); }
    int sel (int i) const { return (int) std::lround (p (i)); }
    float cv (int i, int s) const { return in (i)[s]; }
    float cv (int i, int s, float normal) const { return isConnected (i) ? in (i)[s] : normal; }

    // Beschriftete Bedienelemente (Koordinaten in Vorlagen-Pixeln)
    static void knob (Abs& a, const char* id, int x, int y, int d, const char* label, uint32_t cap = kDark, uint32_t ptr = kSilver)
    {
        a.knob (id, x, y, d, cap, ptr);
        a.text (x, y + d / 2 + 14, label, 6);
    }
    static void rot (Abs& a, const char* id, int x, int y, int d, const char* label)
    {
        a.rotary (id, x, y, d, kDark);
        a.text (x, y + d / 2 + 14, label, 6);
    }
    static void btn (Abs& a, const char* id, int x, int y, const char* label, uint32_t cap = kSilver)
    {
        a.button (id, x, y, 40, false, cap);
        a.text (x, y + 32, label, 6);
    }
    static void jin (Abs& a, const char* id, int x, int y, const char* label) { a.text (x, y - 34, label, 6); a.in (id, x, y); }
    static void jout (Abs& a, const char* id, int x, int y, const char* label) { a.pill (x, y - 34, label); a.out (id, x, y); }
};

struct DcBlock
{
    float x1 = 0.0f, y1 = 0.0f;
    float process (float x) { y1 = x - x1 + 0.995f * y1; x1 = x; return y1; }
    void reset() { x1 = y1 = 0.0f; }
};

// ================================================================ Zwei-Filter-Monosynth
class DualFilterMono : public BigSynth
{
public:
    enum P { Wave1, Pw, Scale1, Wave2, Pitch2, Scale2, Porta, Tune, Lvl1, Lvl2, HpCut, HpPeak, FType, LpCut, LpPeak,
             FmMg, FmEg, HpMg, HpEg, LpMg, LpEg, MgWave, MgFreq, Delay, Att1, Rel1, Hold, Att2, Dec2, Sus2, Rel2,
             Volume, SigLvl, LowCut, HighCut, CvAdj, Thresh, TrigBtn };
    enum In { ITotal, IPitch, IExt, IHpCv, ILpCv, IGain, IClock, ICtl, ITrig1, ICv2, ITrig, ISh, IVca, ISig, IKbd };
    enum Out { OSignal, OPhones, OMgSaw, OMgSq, ORev2, OKbd, ORev1, OSh, OVcaOut, OPink, OWhite, OTrig, OTrigSw, OAmp, OBpf, OCvOut, OEnv, OTrigOut, ORevOut };

    DualFilterMono() : BigSynth ("x_dualfilter")
    {
        const char* ins[][2] = { { "total", "Total (FM)" }, { "pitch", "Frequency (1V/Oct)" }, { "ext", "Ext Signal" }, { "hpcv", "HP Cutoff CV" },
            { "lpcv", "LP Cutoff CV" }, { "gain", "Initial Gain" }, { "clock", "S&H Clock" }, { "ctl", "VCA Control" }, { "trig1", "EG1 Trig" },
            { "cv2", "VCO 2 CV" }, { "trig", "Trig In" }, { "sh", "S&H In" }, { "vca", "VCA In" }, { "sig", "Processor In" }, { "kbd", "VCO 1+2 CV" } };
        for (auto& i : ins) addInput (i[0], i[1]);
        const char* outs[][2] = { { "signal", "Signal Out" }, { "phones", "Phones" }, { "mgtri", "MG Tri/Saw" }, { "mgsq", "MG Square" },
            { "rev2", "EG2 Rev" }, { "kbdcv", "Keyboard CV" }, { "rev1", "EG1 Rev" }, { "shout", "S&H Out" }, { "vcaout", "VCA Out" },
            { "pink", "Pink Noise" }, { "white", "White Noise" }, { "trigout", "Trig Out" }, { "trigsw", "Trig Switch" }, { "amp", "Amp Out" },
            { "bpf", "Band Pass" }, { "cvout", "Pitch CV" }, { "env", "Env Out" }, { "ptrig", "Processor Trig" }, { "eg1", "EG1 Out" } };
        for (auto& o : outs) addOutput (o[0], o[1]);

        sw ("wave1", "VCO 1 Wave", { "Triangle", "Saw", "Pulse", "Noise" }, 1);
        k01 ("pw", "Pulse Width", 0.5f);
        sw ("scale1", "VCO 1 Scale", { "32'", "16'", "8'", "4'" }, 2);
        sw ("wave2", "VCO 2 Wave", { "Saw", "Square", "Pulse", "Ring" }, 0);
        kn ("pitch2", "VCO 2 Pitch", -5.0f, 5.0f, 0.08f, "st");
        sw ("scale2", "VCO 2 Scale", { "16'", "8'", "4'", "2'" }, 1);
        kn ("porta", "Portamento", 0.0f, 10.0f, 0.0f, "s", 0.8f);
        kn ("tune", "Master Tune", -5.0f, 5.0f, 0.0f, "st");
        k01 ("lvl1", "VCO 1 Level", 0.8f); k01 ("lvl2", "VCO 2 Level", 0.5f);
        k01 ("hpcut", "HP Cutoff", 0.091f); k01 ("hppeak", "HP Peak", 0.1f);
        sw ("ftype", "Filter Type", { "Filter 1", "Filter 2" }, 0);
        k01 ("lpcut", "LP Cutoff", 0.636f); k01 ("lppeak", "LP Peak", 0.35f);
        k01 ("fmmg", "Freq Mod MG", 0.0f); k01 ("fmeg", "Freq Mod EG1", 0.0f);
        k01 ("hpmg", "HP Mod MG", 0.0f); bi ("hpeg", "HP Mod EG2");
        k01 ("lpmg", "LP Mod MG", 0.0f); bi ("lpeg", "LP Mod EG2", 0.4f);
        k01 ("mgwave", "MG Waveform", 0.5f); kn ("mgfreq", "MG Frequency", 0.1f, 22.0f, 4.0f, "Hz", 3.0f);
        kn ("delay", "EG1 Delay", 0.001f, 10.0f, 0.001f, "s", 0.5f); kn ("att1", "EG1 Attack", 0.003f, 16.0f, 0.05f, "s", 0.5f); kn ("rel1", "EG1 Release", 0.003f, 10.0f, 0.2f, "s", 0.5f);
        kn ("hold", "EG2 Hold", 0.001f, 20.0f, 0.001f, "s", 0.8f); kn ("att2", "EG2 Attack", 0.0054f, 9.0f, 0.0054f, "s", 0.4f);
        sec ("dec2", "EG2 Decay", 0.5f);
        k01 ("sus2", "EG2 Sustain", 0.6f); sec ("rel2", "EG2 Release", 0.25f);
        k01 ("volume", "Volume", 0.7f);
        k01 ("siglvl", "Signal Level", 0.5f); k01 ("lowcut", "Low Cut", 0.2f); k01 ("highcut", "High Cut", 0.7f);
        bi ("cvadj", "CV Adjust"); k01 ("thresh", "Threshold", 0.3f);
        offOn ("trigbtn", "Trigger Switch");
        build();
    }

    void reset() override
    {
        midi.reset(); v1.reset(); v2.reset(); lfo = {}; eg1.reset(); eg2.reset(); hp.reset(); lp.reset(); bpLo.reset(); bpHi.reset(); dc.reset();
        clkEdge = {}; zc = {}; glide = 0.0f; sh = 0.0f; holdLeft = 0; gateWas = false; zcCount = 0; pitchCv = 0.0f; follow = 0.0f;
    }

    void process (int n) override
    {
        std::array<MidiEv, 64> events;
        const int numEv = collectMidi (ctx, n, events);
        int ev = 0;
        const float sr = (float) sampleRate;
        const int w1 = sel (Wave1), w2 = sel (Wave2);
        const float o1 = (float) (sel (Scale1) - 2), o2 = (float) (sel (Scale2) - 1);
        const bool second = sel (FType) == 1;

        for (int i = 0; i < n; ++i)
        {
            while (ev < numEv && events[(size_t) ev].pos <= i) midi.handle (events[(size_t) ev++]);
            const float kbNote = ((float) midi.note - 60.0f) / 12.0f + midi.bend / 6.0f;
            glide = slewStep (glide, kbNote, p (Porta), sampleRate);
            const float kb = cv (IKbd, i, glide);
            const bool gate = midi.gate || cv (ITrig, i) > 0.5f || sel (TrigBtn) == 1;

            float ls, lt, lw, lq;
            lfo.tick (p (MgFreq), sampleRate, ls, lt, lw, lq);
            const float mg = lt + (lw - lt) * std::abs (p (MgWave) - 0.5f) * 2.0f * (p (MgWave) > 0.5f ? 1.0f : -1.0f);

            const float e1 = eg1.process (cv (ITrig1, i, gate ? 1.0f : 0.0f), p (Att1), 0.001f, 1.0f, p (Rel1), p (Delay), sampleRate);
            // Hold: Gate bleibt nach dem Loslassen noch kurz stehen
            if (gate) holdLeft = (int) (p (Hold) * sr);
            const bool held = gate || holdLeft > 0;
            if (! gate && holdLeft > 0) --holdLeft;
            const float e2 = eg2.process (held ? 1.0f : 0.0f, p (Att2), p (Dec2), p (Sus2), p (Rel2), 0.0f, sampleRate);

            const float fmOct = mg * p (FmMg) * 0.5f + e1 * p (FmEg) * 2.0f + cv (ITotal, i) * 2.0f;
            const float base = kb + p (Tune) / 12.0f + fmOct + cv (IPitch, i);
            const float f1 = octToHz (base + o1);
            const float f2 = octToHz (base + o2 + p (Pitch2) / 12.0f + cv (ICv2, i));
            float s, t, w, q;
            const float noise = rng.white();
            v1.tick (f1, sampleRate, 0.5f + p (Pw) * 0.45f, false, s, t, w, q);
            const float a = w1 == 0 ? t : w1 == 1 ? w : w1 == 2 ? q : noise;
            const float sq1 = v1.ph < 0.5 ? 1.0f : -1.0f;
            v2.tick (f2, sampleRate, w2 == 2 ? 0.2f : 0.5f, false, s, t, w, q);
            const float b = w2 == 0 ? w : w2 == 3 ? q * sq1 : q;

            float x = a * p (Lvl1) * 0.5f + b * p (Lvl2) * 0.5f + cv (IExt, i);

            float low, band, high;
            const float hpOct = p (HpCut) * 11.0f + mg * p (HpMg) * 2.0f + e2 * p (HpEg) * 5.0f + cv (IHpCv, i) * 5.0f;
            hp.process (x, 10.0f * std::exp2 (hpOct), 0.6f + p (HpPeak) * (second ? 14.0f : 8.0f), sampleRate, low, band, high);
            x = std::tanh (high);
            const float lpOct = p (LpCut) * 11.0f + mg * p (LpMg) * 2.0f + e2 * p (LpEg) * 5.0f + cv (ILpCv, i) * 5.0f;
            lp.process (x, 10.0f * std::exp2 (lpOct), 0.6f + p (LpPeak) * (second ? 18.0f : 9.0f), sampleRate, low, band, high);
            x = std::tanh (low * (second ? 1.3f : 1.0f));

            const float amp = clampv (e2 + cv (IGain, i), 0.0f, 1.0f);
            const float sig = dc.process (x * amp) * p (Volume);

            // Sample & Hold, Spannungsverstaerker
            const float white = rng.white();
            if (clkEdge.rising (cv (IClock, i, lq * 0.5f + 0.5f))) sh = cv (ISh, i, white);

            // Signalprozessor: Verstaerker, Bandpass, Tonhoehen- und Huellkurvenfolger
            const float amped = std::tanh (cv (ISig, i) * (1.0f + p (SigLvl) * 15.0f));
            float l1, bp1, h1, l2, bp2, h2;
            bpLo.process (amped, 30.0f * std::exp2 (p (LowCut) * 8.0f), 0.7f, sampleRate, l1, bp1, h1);
            bpHi.process (h1, 100.0f * std::exp2 (p (HighCut) * 7.0f), 0.7f, sampleRate, l2, bp2, h2);
            ++zcCount;
            if (zc.rising (l2 > 0.02f ? 1.0f : 0.0f))
            {
                const float hz = sr / (float) std::max (1, zcCount);
                if (hz > 20.0f && hz < 5000.0f) pitchCv = std::log2 (hz / kC4Hz);
                zcCount = 0;
            }
            follow = slewStep (follow, std::abs (l2), std::abs (l2) > follow ? 0.004f : 0.12f, sampleRate);

            out (OSignal)[i] = sig;
            out (OPhones)[i] = sig;
            out (OMgSaw)[i] = mg;
            out (OMgSq)[i] = lq;
            out (ORev2)[i] = -e2;
            out (OKbd)[i] = glide;
            out (ORev1)[i] = -e1;
            out (OSh)[i] = sh;
            out (OVcaOut)[i] = cv (IVca, i) * clampv (cv (ICtl, i, e1), 0.0f, 1.0f);
            out (OPink)[i] = pink.process (white);
            out (OWhite)[i] = white;
            out (OTrig)[i] = gate ? 1.0f : 0.0f;
            out (OTrigSw)[i] = sel (TrigBtn) == 1 ? 1.0f : 0.0f;
            out (OAmp)[i] = amped;
            out (OBpf)[i] = l2;
            out (OCvOut)[i] = pitchCv + p (CvAdj);
            out (OEnv)[i] = clampv (follow * 1.5f, 0.0f, 1.0f);
            out (OTrigOut)[i] = follow > 0.02f + p (Thresh) * 0.5f ? 1.0f : 0.0f;
            out (ORevOut)[i] = e1;
        }
    }

private:
    void build()
    {
        Abs a (panel, 80, 3);
        panel.dials = 2;
        auto kg = [&a] (const char* id, int x, int y, int d, const char* l) { knob (a, id, x, y, d, l, kDark, kGold); };
        a.text (110, 20, "VCO 1", 9); a.text (318, 20, "VCO 2", 9); a.text (492, 20, "VCO MIXER", 8); a.text (668, 20, "HIGHPASS", 8);
        a.text (850, 20, "LOWPASS", 8); a.text (1375, 20, "ENVELOPE GEN. 2", 7);
        rot (a, "wave1", 140, 135, 80, "WAVE FORM"); kg ("pw", 140, 305, 64, "PW"); rot (a, "scale1", 140, 472, 80, "SCALE");
        rot (a, "wave2", 315, 135, 80, "WAVE FORM"); kg ("pitch2", 315, 305, 64, "PITCH"); rot (a, "scale2", 315, 472, 80, "SCALE");
        kg ("porta", 142, 645, 64, "PORTAMENTO"); kg ("tune", 315, 645, 64, "MASTER TUNE");
        kg ("lvl1", 492, 135, 64, "VCO 1 LEVEL"); kg ("lvl2", 492, 305, 64, "VCO 2 LEVEL");
        kg ("hpcut", 668, 135, 86, "CUTOFF FREQUENCY"); kg ("hppeak", 668, 305, 64, "PEAK");
        a.lever ("ftype", 758, 282, 330, false); a.text (758, 260, "FILTER 1", 5); a.text (758, 352, "FILTER 2", 5);
        kg ("lpcut", 848, 135, 86, "CUTOFF FREQUENCY"); kg ("lppeak", 848, 305, 64, "PEAK");
        a.text (492, 420, "FREQUENCY MOD", 7); a.text (668, 420, "HPF CUTOFF MOD", 7); a.text (848, 420, "LPF CUTOFF MOD", 7);
        kg ("fmmg", 492, 510, 62, "MG"); kg ("fmeg", 492, 645, 62, "EG1");
        kg ("hpmg", 668, 510, 62, "MG"); kg ("hpeg", 668, 645, 62, "EG2");
        kg ("lpmg", 848, 510, 62, "MG"); kg ("lpeg", 848, 645, 62, "EG2");
        a.text (1108, 190, "VOLTAGE CONTROLLED AMPLIFIER", 7); a.text (1108, 218, "EG2 & EXT", 6);
        a.text (1022, 420, "MODULATION GEN.", 7); kg ("mgwave", 1022, 510, 66, "WAVE FORM"); kg ("mgfreq", 1022, 645, 66, "FREQUENCY");
        a.text (1200, 306, "ENVELOPE GEN. 1", 7);
        kg ("delay", 1200, 375, 62, "DELAY TIME"); kg ("att1", 1200, 510, 62, "ATTACK TIME"); kg ("rel1", 1200, 645, 62, "RELEASE TIME");
        kg ("hold", 1375, 108, 62, "HOLD TIME"); kg ("att2", 1375, 240, 62, "ATTACK TIME"); kg ("dec2", 1375, 375, 62, "DECAY TIME");
        kg ("sus2", 1375, 510, 62, "SUSTAIN LEVEL"); kg ("rel2", 1375, 645, 62, "RELEASE TIME");
        for (int x : { 228, 405, 580, 756, 934, 1110, 1288, 1465 }) a.vline (x, x == 756 ? 358 : 8, x == 756 ? 740 : 740);
        a.hline (1472, 2390, 462);
        jin (a, "total", 1515, 158, "TOTAL"); jin (a, "pitch", 1612, 158, "FREQ"); jin (a, "ext", 1710, 158, "EXT SIGNAL");
        jin (a, "hpcv", 1807, 158, "HPF CUTOFF"); jin (a, "lpcv", 1905, 158, "LPF CUTOFF"); jin (a, "gain", 2003, 158, "INIT GAIN");
        kg ("volume", 2170, 130, 100, "VOLUME");
        jout (a, "signal", 2298, 92, "SIGNAL"); jout (a, "phones", 2298, 184, "PHONES");
        jout (a, "mgtri", 1598, 268, "MG TRI"); jout (a, "mgsq", 1697, 268, "MG SQR"); jout (a, "eg1", 1515, 268, "EG1");
        jout (a, "rev2", 2050, 268, "REV EG2"); jin (a, "kbd", 2218, 268, "VCO 1+2 CV"); jout (a, "kbdcv", 2298, 268, "KBD CV");
        jin (a, "clock", 1598, 346, "CLOCK"); jout (a, "rev1", 1762, 346, "REV EG1"); jin (a, "ctl", 1845, 346, "CONTROL");
        jin (a, "trig1", 1968, 346, "EG1 TRIG"); jin (a, "cv2", 2135, 346, "VCO 2 CV"); jin (a, "trig", 2218, 346, "TRIG IN"); jout (a, "trigout", 2298, 346, "TRIG OUT");
        jin (a, "sh", 1515, 426, "S&H IN"); jout (a, "shout", 1680, 426, "S&H OUT"); jin (a, "vca", 1762, 426, "VCA IN"); jout (a, "vcaout", 1887, 426, "VCA OUT");
        jout (a, "pink", 1968, 426, "PINK"); jout (a, "white", 2135, 426, "WHITE"); jout (a, "trigsw", 2218, 426, "TRIG SW"); btn (a, "trigbtn", 2298, 424, "TRIG", kDark);
        a.text (1720, 478, "EXTERNAL SIGNAL PROCESSOR", 7);
        jin (a, "sig", 1515, 534, "SIGNAL IN"); jout (a, "amp", 1720, 534, "AMP"); jout (a, "bpf", 1887, 534, "BAND PASS");
        jout (a, "cvout", 2050, 534, "F>V CV"); jout (a, "env", 2218, 534, "ENV"); jout (a, "ptrig", 2298, 534, "TRIG");
        kg ("siglvl", 1550, 645, 66, "SIGNAL LEVEL"); kg ("lowcut", 1720, 645, 66, "LOW CUT"); kg ("highcut", 1896, 645, 66, "HIGH CUT");
        kg ("cvadj", 2072, 645, 66, "CV ADJUST"); kg ("thresh", 2245, 645, 66, "THRESHOLD");
    }

    MonoMidi midi;
    Vco v1, v2;
    Lfo lfo;
    Adsr eg1, eg2;
    Svf hp, lp, bpLo, bpHi;
    DcBlock dc;
    Pink pink;
    Rng rng;
    EdgeDetector clkEdge, zc;
    float glide = 0.0f, sh = 0.0f, pitchCv = 0.0f, follow = 0.0f;
    int holdLeft = 0, zcCount = 0;
    bool gateWas = false;
};

// ================================================================ Halbmodularer Klassiker mit Arpeggiator
class Studio15 : public BigSynth
{
public:
    enum P { ArpRate, ArpMode, ArpDir, ArpOct, Glide, Play, Hold, Tap, LfoRate, PitchAmt, PwAmt, CutAmt, LfoWave,
             Oct1, Oct2, Sync, Freq2, Wave1, Wave2, Fine, Mix1, Mix2, Noise, Hpf, Atten, ModLvl, Cutoff, KbTrack,
             Res, EnvAmt, Att, Dec, Sus, Rel, Volume, VcaMode, Reverb };
    enum In { IAudio, IM1, IM2, IM3, IRevIn, IFiltIn, IHpIn, IPwm, IFiltEnv, ICut, IFm2, ICv1, ICv2, IEnvTrig, IVcaIn, IVcaCv,
              ILfoTrig, ILfoRate, IAttIn, ISync, IArpClk, IArpOn, IMult1, IMult2 };
    enum Out { OAudio, OVca, OMixer, OHp, OFilter, OReverb, OWhite, OPink, OOsc1, OSaw1, OOsc2, OEnv, OSh, OEnvInv, OAtt, OLfo, OVel,
               ONote, OGate, OTrigS, OM1a, OM1b, OM2a, OM2b };

    Studio15() : BigSynth ("x_studio15")
    {
        const char* ins[][2] = { { "audio", "Audio In" }, { "mix1", "Mix 1" }, { "mix2", "Mix 2" }, { "mix3", "Mix 3" }, { "revin", "Reverb In" },
            { "filtin", "Filter In" }, { "hpin", "Highpass In" }, { "pwm", "Osc 1 PWM" }, { "filtenv", "Filter Env Amount" }, { "cutcv", "Cutoff CV" },
            { "fm2", "Osc 2 FM" }, { "cv1", "Osc 1 CV" }, { "cv2", "Osc 2 CV" }, { "envtrig", "Env Trig" }, { "vcain", "VCA In" }, { "vcacv", "VCA CV" },
            { "lfotrig", "LFO Trig" }, { "lforate", "LFO Rate" }, { "attin", "Attenuator In" }, { "sync", "Sync" }, { "arpclk", "Arp Clock/Reset" },
            { "arpon", "Arp On" }, { "mult1", "Multiple 1" }, { "mult2", "Multiple 2" } };
        for (auto& i : ins) addInput (i[0], i[1]);
        const char* outs[][2] = { { "audio", "Audio Out" }, { "vca", "VCA" }, { "mixer", "Mixer" }, { "hp", "Highpass" }, { "filter", "Filter" },
            { "reverb", "Reverb" }, { "white", "White Noise" }, { "pink", "Pink Noise" }, { "osc1", "Osc 1" }, { "saw1", "Osc 1 Saw" },
            { "osc2", "Osc 2" }, { "env", "Envelope" }, { "sh", "S&H" }, { "envinv", "Env Inverted" }, { "att", "Attenuator" }, { "lfo", "LFO" },
            { "vel", "Velocity" }, { "note", "Note CV" }, { "gate", "Gate" }, { "strig", "S-Trig" }, { "m1a", "Multi 1 A" }, { "m1b", "Multi 1 B" },
            { "m2a", "Multi 2 A" }, { "m2b", "Multi 2 B" } };
        for (auto& o : outs) addOutput (o[0], o[1]);

        kn ("arprate", "Arp Rate", 30.0f, 300.0f, 120.0f, "bpm");
        sw ("arpmode", "Arp Mode", { "Arp", "Seq", "Rec" }, 0);
        sw ("arpdir", "Direction", { "Order", "Fwd/Rev", "Random" }, 0);
        sw ("arpoct", "Oct/Seq", { "1", "2", "3" }, 0);
        kn ("glide", "Glide", 0.0f, 1.5f, 0.0f, "s", 0.3f);
        offOn ("play", "Play"); offOn ("hold", "Hold"); offOn ("tap", "Tap");
        kn ("lforate", "LFO Rate", 0.05f, 40.0f, 5.0f, "Hz", 3.0f);
        k01 ("pitchamt", "Pitch Amount", 0.0f); k01 ("pwamt", "PW Amount", 0.0f); k01 ("cutamt", "Cutoff Amount", 0.0f);
        sw ("lfowave", "LFO Wave", { "Sine", "Saw", "Ramp", "Square" }, 0);
        sw ("oct1", "Osc 1 Octave", { "32'", "16'", "8'", "4'" }, 2);
        sw ("oct2", "Osc 2 Octave", { "16'", "8'", "4'", "2'" }, 1);
        offOn ("syncsw", "Sync");
        kn ("freq2", "Osc 2 Frequency", -7.0f, 7.0f, 0.1f, "st");
        sw ("wave1", "Osc 1 Wave", { "Triangle", "Saw", "Square", "Pulse" }, 1);
        sw ("wave2", "Osc 2 Wave", { "Triangle", "Saw", "Square", "Pulse", "Sub" }, 1);
        kn ("fine", "Fine Tune", -1.0f, 1.0f, 0.0f, "st");
        k01 ("m1", "Oscillator 1", 0.8f); k01 ("m2", "Oscillator 2", 0.6f); k01 ("noise", "Noise", 0.0f);
        k01 ("hpf", "High Pass", 0.0f); bi ("atten", "Attenuator", 0.5f); k01 ("modlvl", "Modulation", 1.0f);
        kn ("cutoff", "Cutoff", 20.0f, 20000.0f, 900.0f, "Hz", 640.0f);
        sw ("kbtrack", "Filter Key Track", { "1:2", "Off", "1:1" }, 0);
        k01 ("res", "Resonance", 0.3f); bi ("envamt", "Envelope Amount", 0.5f);
        kn ("att", "Attack", 0.002f, 16.0f, 0.005f, "s", 0.5f); kn ("dec", "Decay", 0.002f, 40.0f, 0.4f, "s", 1.0f); k01 ("sus", "Sustain", 0.6f);
        kn ("rel", "Release", 0.002f, 20.0f, 0.3f, "s", 0.6f);
        k01 ("volume", "Volume", 0.7f);
        sw ("vcamode", "VCA Mode", { "Env", "KB Release", "Drone" }, 0);
        k01 ("revmix", "Reverb Mix", 0.15f);
        build();
    }

    void prepare (double sr) override
    {
        Module::prepare (sr);
        const double times[4] = { 0.0253, 0.0269, 0.0307, 0.0353 };
        for (size_t k = 0; k < 4; ++k) comb[k].assign ((size_t) (times[k] * sr) + 1, 0.0f);
        reset();
    }

    void reset() override
    {
        midi.reset(); latched.reset(); v1.reset(); v2.reset(); env.reset(); lad.reset(); hpf.reset(); clk.reset(); dc.reset();
        for (auto& c : comb) std::fill (c.begin(), c.end(), 0.0f);
        combPos = {}; combLp = {}; lfoPh = 0.0; glideZ = 0.0f; sh = 0.0f; sub = 1.0f; arpIdx = -1; arpNote = 60; up = true;
        lfoEdge = {}; lfoWrapped = false;
    }

    void process (int n) override
    {
        std::array<MidiEv, 64> events;
        const int numEv = collectMidi (ctx, n, events);
        int ev = 0;
        const bool hold = sel (Hold) == 1, play = sel (Play) == 1;
        const int w1 = sel (Wave1), w2 = sel (Wave2), lw = sel (LfoWave);
        const float o1 = (float) (sel (Oct1) - 2), o2 = (float) (sel (Oct2) - 1);
        const float track = sel (KbTrack) == 0 ? 0.5f : sel (KbTrack) == 1 ? 0.0f : 1.0f;

        for (int i = 0; i < n; ++i)
        {
            while (ev < numEv && events[(size_t) ev].pos <= i)
            {
                const auto& e = events[(size_t) ev++];
                const bool wasIdle = ! midi.gate;
                midi.handle (e);
                if ((e.status & 0xF0) == 0x90 && e.d2 > 0)
                {
                    if (wasIdle) latched.reset();      // neuer Akkord ersetzt den gehaltenen
                    latched.handle (e);
                    velocity = (float) e.d2 / 127.0f;
                    // Rec: gespielte Noten nacheinander aufnehmen
                    if (sel (ArpMode) == 2)
                    {
                        if (! wasRecording) { seqLen.store (0); wasRecording = true; }
                        const int len = seqLen.load();
                        if (len < (int) seq.size()) { seq[(size_t) len] = e.d1; seqLen.store (len + 1); }
                    }
                }
            }
            if (sel (ArpMode) != 2) wasRecording = false;

            // Tap: Abstand zweier Tastendruecke bestimmt das Tempo, bis der Rate-Regler bewegt wird
            if (sinceTap < 1 << 30) ++sinceTap;
            if (tapEdge.rising ((float) sel (Tap)))
            {
                const double seconds = sinceTap / sampleRate;
                if (seconds > 0.2 && seconds < 2.0) { tapBpm = (float) (60.0 / seconds); rateAtTap = p (ArpRate); }
                sinceTap = 0;
            }
            if (tapBpm > 0.0f && std::abs (p (ArpRate) - rateAtTap) > 0.01f) tapBpm = 0.0f;

            if (! hold && ! midi.gate) latched.reset();

            const bool arp = play || cv (IArpOn, i) > 0.5f;
            const auto& notes = hold ? latched.stack : midi.stack;
            const bool useSeq = sel (ArpMode) == 1 && seqLen.load() > 0;
            // eine Sequenz laeuft auch ohne gehaltene Taste, eine Taste transponiert sie
            const bool running = arp && (useSeq || (sel (ArpMode) != 2 && ! notes.empty()));
            const bool fire = clk.tick (isConnected (IArpClk), cv (IArpClk, i), tapBpm > 0.0f ? tapBpm : p (ArpRate), 4.0f, 0.0f, running, sampleRate);
            if (fire)
            {
                if (useSeq) stepSeq (notes.empty() ? 0 : notes.back() - seq[0]);
                else stepArp (notes);
            }
            const bool arpActive = running;
            const int note = arpActive ? arpNote : midi.note;
            const bool gate = arpActive ? clk.gateOn (0.55f) : (midi.gate || (hold && ! latched.stack.empty()));
            const float target = ((float) note - 60.0f) / 12.0f + midi.bend / 6.0f;
            glideZ = slewStep (glideZ, target, p (Glide), sampleRate);

            // LFO
            const float rate = p (LfoRate) * std::exp2 (cv (ILfoRate, i) * 3.0f);
            if (lfoEdge.rising (cv (ILfoTrig, i))) lfoPh = 0.0;
            lfoPh += (double) rate / sampleRate;
            lfoWrapped = lfoPh >= 1.0;
            lfoPh -= std::floor (lfoPh);
            const float ph = (float) lfoPh;
            const float lfo = lw == 0 ? std::sin (kTwoPi * ph) : lw == 1 ? 1.0f - 2.0f * ph : lw == 2 ? 2.0f * ph - 1.0f : (ph < 0.5f ? 1.0f : -1.0f);
            const float modv = lfo * p (ModLvl);
            const float white = rng.white();
            if (lfoWrapped) sh = white;

            const float envGate = cv (IEnvTrig, i, gate ? 1.0f : 0.0f);
            const float e = env.process (envGate, p (Att), p (Dec), p (Sus), p (Rel), 0.0f, sampleRate);

            // Oszillatoren
            const float base = glideZ + p (Fine) / 12.0f + modv * p (PitchAmt) * 0.5f;
            const float pw = 0.5f + modv * p (PwAmt) * 0.4f + cv (IPwm, i) * 0.4f;
            float s, t, w, q;
            v1.tick (octToHz (base + o1 + cv (ICv1, i)), sampleRate, w1 == 3 ? pw * 0.4f : pw, false, s, t, w, q);
            const float a = w1 == 0 ? t : w1 == 1 ? w : q;
            const float saw1 = w;
            if (v1.wrapped) sub = -sub;
            const bool sync = (sel (Sync) == 1 && v1.wrapped) || syncEdge.rising (cv (ISync, i));
            v2.tick (octToHz (base + o2 + p (Freq2) / 12.0f + cv (ICv2, i) + cv (IFm2, i) * 2.0f), sampleRate, w2 == 3 ? 0.2f : 0.5f, sync, s, t, w, q);
            const float b = w2 == 0 ? t : w2 == 1 ? w : w2 == 4 ? sub : q;

            const float mixer = a * p (Mix1) * 0.45f + b * p (Mix2) * 0.45f + white * p (Noise) * 0.4f
                              + (cv (IM1, i) + cv (IM2, i) + cv (IM3, i) + cv (IAudio, i)) * 0.5f;

            // Hochpass und Leiterfilter
            float low, band, high;
            hpf.process (cv (IHpIn, i, mixer), 16.0f * std::exp2 (p (Hpf) * 9.0f), 0.7f, sampleRate, low, band, high);
            const float envOct = e * clampv (p (EnvAmt) + cv (IFiltEnv, i), -1.0f, 1.0f) * 6.0f;
            const float fc = p (Cutoff) * std::exp2 (envOct + glideZ * track + modv * p (CutAmt) * 3.0f + cv (ICut, i) * 5.0f);
            const float filt = lad.process (cv (IFiltIn, i, high), fc, p (Res) * 1.05f, 1.0f, sampleRate);

            const int vm = sel (VcaMode);
            const float ampEnv = vm == 2 ? 1.0f : vm == 1 ? std::max (e, gate ? 1.0f : 0.0f) : e;
            const float vca = cv (IVcaIn, i, filt) * clampv (cv (IVcaCv, i, ampEnv), 0.0f, 1.0f);
            const float wet = reverb (cv (IRevIn, i, vca));
            const float output = dc.process (std::tanh ((vca + wet * p (Reverb) * 1.5f) * p (Volume) * 1.4f));

            out (OAudio)[i] = output;
            out (OVca)[i] = vca;
            out (OMixer)[i] = mixer;
            out (OHp)[i] = high;
            out (OFilter)[i] = filt;
            out (OReverb)[i] = wet;
            out (OWhite)[i] = white;
            out (OPink)[i] = pink.process (white);
            out (OOsc1)[i] = a;
            out (OSaw1)[i] = saw1;
            out (OOsc2)[i] = b;
            out (OEnv)[i] = e;
            out (OSh)[i] = sh;
            out (OEnvInv)[i] = -e;
            out (OAtt)[i] = cv (IAttIn, i, 1.0f) * p (Atten);
            out (OLfo)[i] = lfo;
            out (OVel)[i] = velocity;
            out (ONote)[i] = glideZ;
            out (OGate)[i] = gate ? 1.0f : 0.0f;
            out (OTrigS)[i] = gate ? 0.0f : 1.0f;
            out (OM1a)[i] = cv (IMult1, i); out (OM1b)[i] = cv (IMult1, i);
            out (OM2a)[i] = cv (IMult2, i); out (OM2b)[i] = cv (IMult2, i);
        }
    }

private:
    void stepSeq (int transpose)
    {
        const int count = seqLen.load();
        const int dir = sel (ArpDir);
        if (dir == 2) arpIdx = (int) ((rng.white() * 0.5f + 0.5f) * (float) count);
        else if (dir == 1 && count > 1)
        {
            if (arpIdx >= count - 1) up = false;
            if (arpIdx <= 0) up = true;
            arpIdx += up ? 1 : -1;
        }
        else ++arpIdx;
        arpIdx = ((arpIdx % count) + count) % count;
        arpNote = seq[(size_t) arpIdx] + transpose;
    }

    void stepArp (const std::vector<int>& held)
    {
        const int count = (int) held.size();
        const int total = count * (1 + sel (ArpOct));
        const int dir = sel (ArpDir);
        if (dir == 2) arpIdx = (int) ((rng.white() * 0.5f + 0.5f) * (float) total);
        else if (dir == 1 && total > 1)
        {
            if (arpIdx >= total - 1) up = false;
            if (arpIdx <= 0) up = true;
            arpIdx += up ? 1 : -1;
        }
        else ++arpIdx;
        arpIdx = ((arpIdx % total) + total) % total;
        arpNote = held[(size_t) (arpIdx % count)] + 12 * (arpIdx / count);
    }

    float reverb (float x)
    {
        float sum = 0.0f;
        for (size_t k = 0; k < 4; ++k)
        {
            if (comb[k].empty()) return 0.0f;
            const float y = comb[k][combPos[k]];
            combLp[k] += 0.4f * (y - combLp[k]);
            comb[k][combPos[k]] = x + combLp[k] * 0.82f;
            combPos[k] = (combPos[k] + 1) % comb[k].size();
            sum += y;
        }
        return sum * 0.25f;
    }

    void build()
    {
        Abs a (panel, 80, 3);
        auto ks = [&a] (const char* id, int x, int y, int d, const char* l) { knob (a, id, x, y, d, l, kSilver, kDark); };
        auto box = [&a] (int x0, int x1, int y0, int y1, int tx, const char* t)
        {
            a.hline (x0, x1, y0); a.hline (x0, x1, y1); a.vline (x0, y0, y1); a.vline (x1, y0, y1);
            if (t != nullptr) a.text (tx, y0 + 20, t, 9);
        };
        box (68, 232, 26, 720, 150, "ARP/SEQ"); box (248, 590, 26, 572, 420, "MODULATION"); box (248, 590, 584, 720, 0, nullptr);
        box (604, 918, 26, 720, 760, "1 - OSC - 2"); box (934, 1098, 26, 565, 1016, "MIXER"); box (1112, 1276, 26, 392, 1194, "UTILITIES");
        box (1112, 1276, 404, 565, 0, nullptr); box (1290, 1486, 26, 720, 1388, "FILTER"); box (1502, 1662, 26, 720, 1582, "ENVELOPE");
        box (1678, 1842, 26, 522, 1760, "CONTROL"); box (1678, 1842, 536, 720, 1760, "REVERB");
        box (1856, 2084, 26, 720, 1972, "INPUTS"); box (2098, 2326, 26, 720, 2212, "OUTPUTS");
        a.text (1100, 620, "SEMI-MODULAR ANALOG SYNTHESIZER", 7); a.text (1100, 682, "STUDIO 15", 26);

        ks ("arprate", 148, 145, 78, "RATE");
        rot (a, "arpmode", 148, 290, 46, "MODE"); rot (a, "arpdir", 148, 388, 46, "DIRECTION"); rot (a, "arpoct", 148, 488, 46, "OCT / SEQ");
        ks ("glide", 148, 630, 78, "GLIDE");
        btn (a, "play", 335, 650, "PLAY"); btn (a, "hold", 420, 650, "HOLD"); a.button ("tap", 503, 650, 40, true, kSilver); a.text (503, 682, "TAP", 6);
        ks ("lforate", 418, 145, 104, "RATE");
        ks ("pitchamt", 330, 310, 76, "PITCH AMT"); ks ("pwamt", 508, 310, 76, "PULSE WIDTH AMT");
        ks ("cutamt", 330, 470, 76, "CUTOFF AMT"); rot (a, "lfowave", 508, 470, 82, "WAVEFORM");
        rot (a, "oct1", 687, 145, 82, "OCTAVE"); rot (a, "oct2", 835, 145, 82, "OCTAVE");
        btn (a, "syncsw", 687, 308, "SYNC"); ks ("freq2", 835, 310, 76, "FREQUENCY");
        rot (a, "wave1", 687, 470, 82, "WAVEFORM"); rot (a, "wave2", 835, 470, 82, "WAVEFORM");
        ks ("fine", 760, 630, 78, "FINE TUNE");
        ks ("m1", 1015, 145, 76, "OSCILLATOR 1"); ks ("m2", 1015, 310, 76, "OSCILLATOR 2"); ks ("noise", 1015, 470, 76, "NOISE");
        ks ("hpf", 1193, 145, 76, "HIGH PASS"); ks ("atten", 1193, 310, 76, "ATTENUATOR"); ks ("modlvl", 1193, 470, 76, "MODULATION");
        ks ("cutoff", 1388, 145, 104, "CUTOFF"); rot (a, "kbtrack", 1388, 305, 46, "KBD TRACK");
        ks ("res", 1388, 470, 76, "RESONANCE"); ks ("envamt", 1388, 630, 76, "ENVELOPE AMT");
        ks ("att", 1582, 145, 76, "ATTACK"); ks ("dec", 1582, 310, 76, "DECAY"); ks ("sus", 1582, 470, 76, "SUSTAIN"); ks ("rel", 1582, 630, 76, "RELEASE");
        a.text (1760, 190, "MIDI", 8); ks ("volume", 1760, 310, 76, "VOLUME");
        rot (a, "vcamode", 1760, 450, 46, "ENV / REL / DRONE"); ks ("revmix", 1760, 630, 76, "MIX");

        const int ix[3] = { 1890, 1972, 2052 }, ox[3] = { 2132, 2212, 2292 };
        const int y[9] = { 102, 164, 233, 304, 376, 447, 519, 591, 662 };
        jin (a, "audio", ix[1], y[0], "AUDIO");
        const char* ig[7][3] = { { "mix1", "mix2", "mix3" }, { "revin", "filtin", "hpin" }, { "pwm", "filtenv", "cutcv" }, { "fm2", "cv1", "cv2" },
                                 { "envtrig", "vcain", "vcacv" }, { "lfotrig", "lforate", "attin" }, { "sync", "arpclk", "arpon" } };
        const char* il[7][3] = { { "MIX 1", "MIX 2", "MIX 3" }, { "REVERB", "FILTER", "HIPASS" }, { "OSC1 PWM", "ENV AMT", "CUTOFF" },
                                 { "OSC2 FM", "OSC1 CV", "OSC2 CV" }, { "ENV TRIG", "VCA IN", "VCA CV" }, { "LFO TRIG", "LFO RATE", "ATT IN" },
                                 { "SYNC", "ARP CLK", "ARP ON" } };
        for (int r = 0; r < 7; ++r)
            for (int c = 0; c < 3; ++c)
                jin (a, ig[r][c], ix[c], y[r + 1], il[r][c]);
        jin (a, "mult1", ix[0], y[8], "MULTI 1"); jout (a, "m1a", ix[1], y[8], "1A"); jout (a, "m1b", ix[2], y[8], "1B");
        jout (a, "audio", ox[1], y[0], "AUDIO");
        jout (a, "vca", ox[0], y[1], "VCA"); jout (a, "mixer", ox[2], y[1], "MIXER");
        jout (a, "hp", ox[0], y[2], "HIPASS"); jout (a, "filter", ox[1], y[2], "FILTER"); jout (a, "reverb", ox[2], y[2], "REVERB");
        jout (a, "white", ox[0], y[3], "WHITE"); jout (a, "pink", ox[2], y[3], "PINK");
        jout (a, "osc1", ox[0], y[4], "OSC 1"); jout (a, "saw1", ox[1], y[4], "OSC1 SAW"); jout (a, "osc2", ox[2], y[4], "OSC 2");
        jout (a, "env", ox[0], y[5], "ENV"); jout (a, "sh", ox[1], y[5], "S&H"); jout (a, "envinv", ox[2], y[5], "ENV INV");
        jout (a, "att", ox[0], y[6], "ATT"); jout (a, "lfo", ox[1], y[6], "LFO"); jout (a, "vel", ox[2], y[6], "VELOCITY");
        jout (a, "note", ox[0], y[7], "NOTE CV"); jout (a, "gate", ox[1], y[7], "GATE"); jout (a, "strig", ox[2], y[7], "S-TRIG");
        jin (a, "mult2", ox[0], y[8], "MULTI 2"); jout (a, "m2a", ox[1], y[8], "2A"); jout (a, "m2b", ox[2], y[8], "2B");
    }

    MonoMidi midi, latched;
    Vco v1, v2;
    Adsr env;
    Ladder lad;
    Svf hpf;
    StepClock clk;
    DcBlock dc;
    Pink pink;
    Rng rng;
    EdgeDetector lfoEdge, syncEdge;
    std::array<std::vector<float>, 4> comb;
    std::array<size_t, 4> combPos {};
    std::array<float, 4> combLp {};
    double lfoPh = 0.0;
    float glideZ = 0.0f, sh = 0.0f, sub = 1.0f, velocity = 0.0f;
    int arpIdx = -1, arpNote = 60;
    bool up = true, lfoWrapped = false;
    std::array<int, 32> seq {};
    std::atomic<int> seqLen { 0 };
    bool wasRecording = false;
    EdgeDetector tapEdge;
    int sinceTap = 1 << 30;
    float tapBpm = 0.0f, rateAtTap = 0.0f;

public:
    int getStateVersion() const override
    {
        int h = seqLen.load();
        for (int k = 0; k < seqLen.load(); ++k) h = h * 31 + seq[(size_t) k];
        return h;
    }
    juce::String getExtraState() const override
    {
        juce::StringArray s;
        for (int k = 0; k < seqLen.load(); ++k) s.add (juce::String (seq[(size_t) k]));
        return s.joinIntoString (",");
    }
    void setExtraState (const juce::String& state) override
    {
        const auto s = juce::StringArray::fromTokens (state, ",", "");
        const int len = std::min (s.size(), (int) seq.size());
        for (int k = 0; k < len; ++k) seq[(size_t) k] = juce::jlimit (0, 127, s[k].getIntValue());
        seqLen.store (len);
    }
};

// ================================================================ Paraphoner Doppelsynth
class AzureDuo : public BigSynth
{
public:
    enum P { Tune1, Tune2, Range1, Para, Sync, Range2, Shape1, Shape2, Width1, Width2, Sub1, OscMix, Sub2,
             Freq1, Mode1, Res1, ModD1, EnvD1, FltMix, Link, Soft, Key, Freq2, Mode2, Res2, ModD2, EnvD2, Noise,
             Sym, Folds, WaveMode, A1, D1, S1, R1, A2, D2, S2, R2, FastSlow, Retrig,
             Rate1, Depth1, OneShot, LfoSync, LShape1, XMod, LShape2, LRetrig, Shift, Rate2, Depth2,
             Bias1, Bias2, Volume, ExtLvl, Atk1, Atk2, Rel1, Rel2, Loop, Bounce, Sust, Inv, Rev, AsrRetrig,
             CvMix, Porta, Att1, Att2 };
    enum In { IOsc1, IOsc2, IOsc12, IPw1, IPw2, IShape1, IShape2, IWfIn, IWfSym, IWfFolds, IF1In, IF1Freq, IF1Res, IF2In, IF2Freq,
              IF2Res, IV1In, IV1Cv, IExt, IExtGain, ILt1, ILt2, ILr1, ILr2, ILs1, ILs2, IAd1, IAd2, IAs1, IAs2,
              IV2In, IV2Cv, IAtt1, IAtt2, IMult, ICm1, ICm2, IAssign, ISumA, ISumB };
    enum Out { OOsc1, OOsc2, OOscMix, OWf, OF1, OF2, OFMix, OV1, OV2, OMult1, OMult2, OAtt1, OCvMix, OSum, OAtt2,
               OAd1, OAd2, OAs1, OAs2, OL1u, OL1b, OL2u, OL2b, OAssign };

    AzureDuo() : BigSynth ("x_azure")
    {
        const char* ins[][2] = { { "osc1", "Osc 1 CV" }, { "osc2", "Osc 2 CV" }, { "osc12", "Osc 1+2 CV" }, { "pw1", "PW 1" }, { "pw2", "PW 2" },
            { "shape1", "Shape 1" }, { "shape2", "Shape 2" }, { "wfin", "Wavefolder In" }, { "wfsym", "WF Symmetry" }, { "wffolds", "WF Folds" },
            { "f1in", "VCF 1 In" }, { "f1freq", "VCF 1 Freq" }, { "f1res", "VCF 1 Res" }, { "f2in", "VCF 2 In" }, { "f2freq", "VCF 2 Freq" },
            { "f2res", "VCF 2 Res" }, { "v1in", "VCA 1 In" }, { "v1cv", "VCA 1 CV" }, { "ext", "Ext In" }, { "extgain", "Ext Gain" },
            { "lt1", "LFO 1 Trig" }, { "lt2", "LFO 2 Trig" }, { "lr1", "LFO 1 Rate" }, { "lr2", "LFO 2 Rate" }, { "ls1", "LFO 1 Shape" },
            { "ls2", "LFO 2 Shape" }, { "ad1", "ADSR 1 Gate" }, { "ad2", "ADSR 2 Gate" }, { "as1", "ASR 1 Gate" }, { "as2", "ASR 2 Gate" },
            { "v2in", "VCA 2 In" }, { "v2cv", "VCA 2 CV" }, { "att1in", "Atten 1 In" }, { "att2in", "Atten 2 In" }, { "multin", "Multiple In" },
            { "cm1", "CV Mix 1" }, { "cm2", "CV Mix 2" }, { "assign", "Assign In" }, { "suma", "Sum A" }, { "sumb", "Sum B" } };
        for (auto& i : ins) addInput (i[0], i[1]);
        const char* outs[][2] = { { "osc1", "Osc 1" }, { "osc2", "Osc 2" }, { "oscmix", "Osc Mix" }, { "wf", "Wavefolder" }, { "f1", "VCF 1" },
            { "f2", "VCF 2" }, { "fmix", "VCF Mix" }, { "v1", "VCA 1" }, { "v2", "VCA 2" }, { "mult1", "Mult 1" }, { "mult2", "Mult 2" },
            { "att1", "Atten 1" }, { "cvmix", "CV Mix" }, { "sum", "Sum" }, { "att2", "Atten 2" }, { "adsr1", "ADSR 1" }, { "adsr2", "ADSR 2" },
            { "asr1", "ASR 1" }, { "asr2", "ASR 2" }, { "l1u", "LFO 1 Uni" }, { "l1b", "LFO 1 Bi" }, { "l2u", "LFO 2 Uni" }, { "l2b", "LFO 2 Bi" },
            { "assign", "Assign" } };
        for (auto& o : outs) addOutput (o[0], o[1]);

        const juce::StringArray waves { "Sine", "Triangle", "Saw", "Square", "Ramp", "Random" };
        kn ("tune1", "Tune 1", -12.0f, 12.0f, 0.0f, "st"); kn ("tune2", "Tune 2", -12.0f, 12.0f, 0.1f, "st");
        sw ("range1", "Range 1", { "32'", "16'", "8'" }, 2); offOn ("para", "Paraphonic"); offOn ("syncsw", "Sync");
        sw ("range2", "Range 2", { "32'", "16'", "8'" }, 1);
        k01 ("shape1", "Shape 1", 0.5f); k01 ("shape2", "Shape 2", 0.75f); k01 ("width1", "Width 1", 0.0f); k01 ("width2", "Width 2", 0.0f);
        k01 ("sub1", "Sub Mix 1", 0.2f); k01 ("oscmix", "Osc Mix", 0.5f); k01 ("sub2", "Sub Mix 2", 0.0f);
        const juce::StringArray modes { "Low Pass", "Band Pass", "High Pass" };
        k01 ("freq1", "Filter 1 Freq", 0.616f); sw ("mode1", "Filter 1 Mode", modes, 0); k01 ("res1", "Reso 1", 0.3f);
        bi ("modd1", "Mod Depth 1"); bi ("envd1", "Env Depth 1", 0.45f); k01 ("fltmix", "Filter Mix", 0.0f);
        offOn ("link", "Link"); offOn ("soft", "Soft"); offOn ("key", "Key Track", 1);
        k01 ("freq2", "Filter 2 Freq", 0.663f); sw ("mode2", "Filter 2 Mode", modes, 2); k01 ("res2", "Reso 2", 0.2f);
        bi ("modd2", "Mod Depth 2"); bi ("envd2", "Env Depth 2"); k01 ("noise", "Noise", 0.0f);
        k01 ("sym", "Symmetry", 0.0f); k01 ("folds", "Folds", 0.2f); sw ("wavemode", "Wave Mode", { "AM", "Half", "Full", "Bypass" }, 3);
        kn ("a1", "Attack 1", 0.0003f, 7.0f, 0.005f, "s", 0.3f); kn ("d1", "Decay 1", 0.0024f, 20.0f, 0.4f, "s", 0.6f); k01 ("s1", "Sustain 1", 0.5f);
        kn ("r1", "Release 1", 0.0024f, 20.0f, 0.3f, "s", 0.6f);
        kn ("a2", "Attack 2", 0.0003f, 7.0f, 0.005f, "s", 0.3f); kn ("d2", "Decay 2", 0.0024f, 20.0f, 0.3f, "s", 0.6f); k01 ("s2", "Sustain 2", 0.7f);
        kn ("r2", "Release 2", 0.0024f, 20.0f, 0.3f, "s", 0.6f);
        offOn ("fs", "Slow Envelopes"); offOn ("retrig", "Env Retrigger", 1);
        kn ("rate1", "LFO 1 Rate", 0.01f, 200.0f, 4.0f, "Hz", 3.0f); bi ("depth1", "LFO 1 Depth", 0.0f);
        offOn ("oneshot", "One Shot"); offOn ("lfosync", "LFO Sync");
        sw ("lshape1", "LFO 1 Wave", waves, 1); k01 ("xmod", "LFO Cross Mod", 0.0f); sw ("lshape2", "LFO 2 Wave", waves, 0);
        offOn ("lretrig", "LFO Retrigger"); offOn ("shift", "LFO 2 x10");
        kn ("rate2", "LFO 2 Rate", 0.01f, 200.0f, 0.5f, "Hz", 3.0f); bi ("depth2", "LFO 2 Depth", 0.0f);
        k01 ("bias1", "VCA 1 Bias", 0.0f); k01 ("bias2", "VCA 2 Bias", 0.0f); k01 ("volume", "Main Volume", 0.7f); k01 ("extlvl", "Ext Level", 0.5f);
        kn ("atk1", "ASR Attack 1", 0.001f, 8.0f, 0.2f, "s", 0.3f); kn ("atk2", "ASR Attack 2", 0.001f, 8.0f, 0.5f, "s", 0.3f); sec ("rel1", "ASR Release 1", 0.4f); sec ("rel2", "ASR Release 2", 1.0f);
        offOn ("loop", "Loop"); offOn ("bounce", "Bounce"); offOn ("sust", "Sustain", 1); offOn ("inv", "Invert"); offOn ("rev", "Reverse"); offOn ("asrretrig", "ASR Retrigger");
        k01 ("cvmixk", "CV Mix", 0.5f); kn ("porta", "Portamento", 0.0f, 1.5f, 0.0f, "s", 0.3f); bi ("att1k", "Atten 1", 0.5f); bi ("att2k", "Atten 2", 0.5f);
        build();
    }

    void reset() override
    {
        midi.reset(); v1.reset(); v2.reset(); e1.reset(); e2.reset(); f1.reset(); f2.reset(); dc.reset();
        l1 = {}; l2 = {}; asr = {}; glide1 = glide2 = 0.0f; sub1 = sub2 = 1.0f; lastNote = -1;
    }

    void process (int n) override
    {
        std::array<MidiEv, 64> events;
        const int numEv = collectMidi (ctx, n, events);
        int ev = 0;
        const float timeScale = sel (FastSlow) == 1 ? 5.0f : 1.0f;
        const int m1 = sel (Mode1), m2 = sel (Mode2), wm = sel (WaveMode);

        for (int i = 0; i < n; ++i)
        {
            while (ev < numEv && events[(size_t) ev].pos <= i) midi.handle (events[(size_t) ev++]);
            const bool newNote = midi.gate && midi.note != lastNote;
            lastNote = midi.gate ? midi.note : -1;

            // Paraphonie: Osc 1 folgt der tiefsten, Osc 2 der hoechsten gehaltenen Taste
            float n1 = (float) midi.note, n2 = (float) midi.note;
            if (sel (Para) == 1 && ! midi.stack.empty())
            {
                const auto mm = std::minmax_element (midi.stack.begin(), midi.stack.end());
                n1 = (float) *mm.first; n2 = (float) *mm.second;
            }
            glide1 = slewStep (glide1, (n1 - 60.0f) / 12.0f + midi.bend / 6.0f, p (Porta), sampleRate);
            glide2 = slewStep (glide2, (n2 - 60.0f) / 12.0f + midi.bend / 6.0f, p (Porta), sampleRate);

            // LFOs
            const float white = rng.white();
            const float lfo2 = l2.tick (p (Rate2) * (sel (Shift) == 1 ? 10.0f : 1.0f) * std::exp2 (cv (ILr2, i) * 3.0f),
                                        shapeSel (sel (LShape2), cv (ILs2, i)), cv (ILt2, i), newNote && sel (LRetrig) == 1, false, white, sampleRate);
            const float r1hz = sel (LfoSync) == 1 ? p (Rate2) * std::round (clampv (p (Rate1), 1.0f, 40.0f)) : p (Rate1) * std::exp2 (cv (ILr1, i) * 3.0f + lfo2 * p (XMod) * 3.0f);
            const float lfo1 = l1.tick (r1hz, shapeSel (sel (LShape1), cv (ILs1, i)), cv (ILt1, i), newNote && sel (LRetrig) == 1,
                                        sel (OneShot) == 1, white, sampleRate);
            const float mod1 = lfo1 * p (Depth1), mod2 = lfo2 * p (Depth2);

            // Huellkurven
            const float gate = midi.gate ? 1.0f : 0.0f;
            const float kill = newNote && sel (Retrig) == 1 ? 0.0f : 1.0f;
            const float env1 = e1.process (cv (IAd1, i, gate * kill), p (A1) * timeScale, p (D1) * timeScale, p (S1), p (R1) * timeScale, 0.0f, sampleRate);
            const float env2 = e2.process (cv (IAd2, i, gate * kill), p (A2) * timeScale, p (D2) * timeScale, p (S2), p (R2) * timeScale, 0.0f, sampleRate);
            const float asr1 = asr[0].tick (cv (IAs1, i, gate), p (Atk1), p (Rel1), sel (Loop) == 1, sel (Sust) == 1, sel (AsrRetrig) == 1 && newNote, sampleRate);
            const float asr2 = asr[1].tick (cv (IAs2, i, sel (Bounce) == 1 ? (asr1 > 0.5f ? 1.0f : 0.0f) : gate), sel (Rev) == 1 ? p (Rel2) : p (Atk2),
                                            sel (Rev) == 1 ? p (Atk2) : p (Rel2), sel (Loop) == 1, sel (Sust) == 1, sel (AsrRetrig) == 1 && newNote, sampleRate);

            // Oszillatoren
            const float both = cv (IOsc12, i);
            const float oct1 = glide1 + (float) (sel (Range1) - 2) + p (Tune1) / 12.0f + both + cv (IOsc1, i);
            const float oct2 = glide2 + (float) (sel (Range2) - 2) + p (Tune2) / 12.0f + both + cv (IOsc2, i);
            const float a = osc (v1, sub1, octToHz (oct1), clampv (p (Shape1) + cv (IShape1, i), 0.0f, 1.0f),
                                 0.5f + p (Width1) * 0.45f + cv (IPw1, i) * 0.45f, false, p (Sub1));
            const float b = osc (v2, sub2, octToHz (oct2), clampv (p (Shape2) + cv (IShape2, i), 0.0f, 1.0f),
                                 0.5f + p (Width2) * 0.45f + cv (IPw2, i) * 0.45f, sel (Sync) == 1 && v1.wrapped, p (Sub2));
            const float mix = a * (1.0f - p (OscMix)) + b * p (OscMix) + white * p (Noise) * 0.5f
                            + cv (IExt, i) * p (ExtLvl) * 2.0f * clampv (1.0f + cv (IExtGain, i), 0.0f, 2.0f);

            // Wellenfalter
            const float wfIn = cv (IWfIn, i, mix);
            const float folds = clampv (p (Folds) + cv (IWfFolds, i), 0.0f, 1.0f);
            const float sym = clampv (p (Sym) + cv (IWfSym, i), -1.0f, 1.0f) * 0.6f;
            const float folded = std::sin ((wfIn * (1.0f + folds * 4.0f) + sym) * 1.5707963f) - std::sin (sym * 1.5707963f);
            const float wf = wm == 3 ? wfIn : wm == 0 ? folded * (0.5f + 0.5f * b) : wm == 1 ? 0.5f * (folded + wfIn) : folded;

            // Filter
            const float keyOct = sel (Key) == 1 ? glide1 : 0.0f;
            const float soft = sel (Soft) == 1 ? 0.5f : 1.0f;
            const float c1 = p (Freq1) * 10.55f + keyOct + env1 * p (EnvD1) * 6.0f + mod1 * 3.0f + lfo2 * p (ModD1) * 3.0f + cv (IF1Freq, i) * 5.0f;
            const float c2 = sel (Link) == 1 ? c1 + (p (Freq2) - 0.5f) * 6.0f
                                             : p (Freq2) * 10.55f + keyOct + env1 * p (EnvD2) * 6.0f + mod2 * 3.0f + lfo2 * p (ModD2) * 3.0f + cv (IF2Freq, i) * 5.0f;
            float low, band, high;
            f1.process (cv (IF1In, i, wf), 10.0f * std::exp2 (c1), 0.6f + clampv (p (Res1) + cv (IF1Res, i), 0.0f, 1.0f) * 16.0f * soft, sampleRate, low, band, high);
            const float y1 = std::tanh (m1 == 0 ? low : m1 == 1 ? band : high);
            f2.process (cv (IF2In, i, wf), 10.0f * std::exp2 (c2), 0.6f + clampv (p (Res2) + cv (IF2Res, i), 0.0f, 1.0f) * 16.0f * soft, sampleRate, low, band, high);
            const float y2 = std::tanh (m2 == 0 ? low : m2 == 1 ? band : high);
            const float fmix = y1 * (1.0f - p (FltMix) * 0.5f) + y2 * p (FltMix);

            const float amp1 = clampv (p (Bias1) + cv (IV1Cv, i, env2), 0.0f, 1.0f);
            const float amp2 = clampv (p (Bias2) + cv (IV2Cv, i, asr1), 0.0f, 1.0f);
            const float o1v = cv (IV1In, i, fmix) * amp1;
            const float o2v = cv (IV2In, i, y2) * amp2;

            out (OOsc1)[i] = a;
            out (OOsc2)[i] = b;
            out (OOscMix)[i] = mix;
            out (OWf)[i] = wf;
            out (OF1)[i] = y1;
            out (OF2)[i] = y2;
            out (OFMix)[i] = fmix;
            out (OV1)[i] = dc.process (std::tanh (o1v * p (Volume) * 1.4f));
            out (OV2)[i] = o2v;
            out (OMult1)[i] = cv (IMult, i); out (OMult2)[i] = cv (IMult, i);
            out (OAtt1)[i] = cv (IAtt1, i, 1.0f) * p (Att1);
            out (OCvMix)[i] = cv (ICm1, i, lfo1) * (1.0f - p (CvMix)) + cv (ICm2, i, lfo2) * p (CvMix);
            out (OSum)[i] = cv (ISumA, i) + cv (ISumB, i);
            out (OAtt2)[i] = cv (IAtt2, i, 1.0f) * p (Att2);
            out (OAd1)[i] = env1;
            out (OAd2)[i] = env2;
            out (OAs1)[i] = sel (Inv) == 1 ? 1.0f - asr1 : asr1;
            out (OAs2)[i] = sel (Inv) == 1 ? 1.0f - asr2 : asr2;
            out (OL1u)[i] = lfo1 * 0.5f + 0.5f;
            out (OL1b)[i] = lfo1;
            out (OL2u)[i] = lfo2 * 0.5f + 0.5f;
            out (OL2b)[i] = lfo2;
            out (OAssign)[i] = cv (IAssign, i, ((float) midi.note - 60.0f) / 12.0f);
        }
    }

private:
    struct Lfo6
    {
        double ph = 0.0;
        float held = 0.0f;
        bool done = false;
        EdgeDetector edge;

        float tick (float hz, int shape, float trig, bool restart, bool oneShot, float white, double sr)
        {
            if (edge.rising (trig) || restart) { ph = 0.0; done = false; }
            if (! (oneShot && done))
            {
                ph += (double) hz / sr;
                if (ph >= 1.0) { ph -= std::floor (ph); held = white; done = true; if (oneShot) ph = 0.999999; }
            }
            const float t = (float) ph;
            switch (shape)
            {
                case 0: return std::sin (kTwoPi * t);
                case 1: return 1.0f - 4.0f * std::abs (t - 0.5f);
                case 2: return 1.0f - 2.0f * t;
                case 3: return t < 0.5f ? 1.0f : -1.0f;
                case 4: return 2.0f * t - 1.0f;
                default: return held;
            }
        }
    };

    struct Asr
    {
        float v = 0.0f;
        bool rising = false;

        float tick (float gate, float att, float rel, bool loop, bool sustain, bool restart, double sr)
        {
            const bool g = gate > 0.5f;
            if (restart) v = 0.0f;
            if (loop) { if (v >= 1.0f) rising = false; else if (v <= 0.0f) rising = true; }
            else if (! g) rising = false;
            else if (v <= 0.0f || restart) rising = true;
            else if (v >= 1.0f && ! sustain) rising = false;
            v += rising ? (float) (1.0 / (att * sr)) : (float) (-1.0 / (rel * sr));
            v = clampv (v, 0.0f, 1.0f);
            return v;
        }
    };

    static int shapeSel (int knobShape, float mod) { return juce::jlimit (0, 5, knobShape + (int) std::lround (mod * 5.0f)); }

    float osc (Vco& v, float& sub, float hz, float shape, float pw, bool sync, float subMix)
    {
        float s, t, w, q;
        v.tick (hz, sampleRate, pw, sync, s, t, w, q);
        if (v.wrapped) sub = -sub;
        const float x = shape * 3.0f;
        const float y = x < 1.0f ? s + (t - s) * x : x < 2.0f ? t + (w - t) * (x - 1.0f) : w + (q - w) * (x - 2.0f);
        return y * (1.0f - subMix * 0.5f) + sub * subMix * 0.5f;
    }

    void build()
    {
        Abs a (panel, 79, 1);
        panel.top = panel.bottom = 0xff1463b0;
        panel.ink = 0xfff4f6fb; panel.inkDim = 0xffc9d8ef; panel.line = 0xffa9c4ea;
        auto k = [&a] (const char* id, int x, int y, const char* l) { knob (a, id, x, y, 68, l, kDark, kWhite); };
        auto box = [&a] (int x0, int x1, int y0, int y1) { a.hline (x0, x1, y0); a.hline (x0, x1, y1); a.vline (x0, y0, y1); a.vline (x1, y0, y1); };
        a.text (215, 52, "AZURE DUO", 22);
        box (30, 405, 104, 724); box (412, 1278, 30, 266); box (1284, 1408, 30, 266); box (1414, 1656, 30, 266); box (412, 650, 272, 482);
        box (656, 1278, 272, 482); box (412, 1278, 488, 724); box (1284, 1536, 272, 724); box (1544, 1656, 272, 724);
        box (1668, 2066, 30, 724); box (2076, 2318, 30, 724);
        a.text (865, 44, "FILTER 1/2", 8); a.text (1346, 44, "VCA 1/2", 8); a.text (1536, 44, "LEVELS", 8); a.text (606, 284, "WAVE", 8);
        a.text (950, 284, "ENV 1/2", 8); a.text (866, 712, "LFO 1/2", 8); a.text (1410, 712, "ASR ENV 1/2", 8); a.text (1600, 712, "UTILS", 8);
        a.text (215, 712, "OSC 1/2", 8); a.text (1866, 46, "IN", 9); a.text (2196, 46, "OUT", 9);

        knob (a, "tune1", 92, 198, 90, "TUNE 1", kDark, kWhite); knob (a, "tune2", 343, 198, 90, "TUNE 2", kDark, kWhite);
        rot (a, "range1", 92, 318, 40, "RANGE"); btn (a, "para", 175, 318, "PARA"); btn (a, "syncsw", 260, 318, "SYNC"); rot (a, "range2", 343, 318, 40, "RANGE");
        k ("shape1", 92, 424, "SHAPE 1"); k ("shape2", 343, 424, "SHAPE 2"); k ("width1", 92, 530, "WIDTH 1"); k ("width2", 343, 530, "WIDTH 2");
        k ("sub1", 92, 634, "SUB MIX 1"); k ("oscmix", 218, 634, "OSC MIX"); k ("sub2", 343, 634, "SUB MIX 2");

        k ("freq1", 515, 100, "FREQ 1"); rot (a, "mode1", 607, 104, 40, "MODE 1"); k ("res1", 697, 100, "RESO 1");
        k ("modd1", 867, 100, "MOD DEPTH 1"); k ("envd1", 1035, 100, "ENV DEPTH 1"); k ("fltmix", 1217, 100, "FLT MIX");
        btn (a, "link", 782, 158, "LINK"); btn (a, "soft", 950, 158, "SOFT"); btn (a, "key", 1125, 158, "KEY");
        k ("freq2", 515, 207, "FREQ 2"); rot (a, "mode2", 607, 210, 40, "MODE 2"); k ("res2", 697, 207, "RESO 2");
        k ("modd2", 867, 207, "MOD DEPTH 2"); k ("envd2", 1035, 207, "ENV DEPTH 2"); k ("noise", 1217, 207, "NOISE");
        k ("sym", 515, 318, "SYM"); k ("folds", 515, 424, "FOLDS"); rot (a, "wavemode", 607, 372, 40, "MODE");
        k ("a1", 697, 318, "ATTACK 1"); k ("d1", 867, 318, "DECAY 1"); k ("s1", 1035, 318, "SUSTAIN 1"); k ("r1", 1217, 318, "RELEASE 1");
        btn (a, "fs", 782, 372, "F / S"); btn (a, "retrig", 1125, 372, "RETRIG");
        k ("a2", 697, 424, "ATTACK 2"); k ("d2", 867, 424, "DECAY 2"); k ("s2", 1035, 424, "SUSTAIN 2"); k ("r2", 1217, 424, "RELEASE 2");
        k ("rate1", 515, 530, "RATE 1"); k ("depth1", 515, 634, "DEPTH 1"); btn (a, "oneshot", 607, 530, "1 SHOT"); btn (a, "lfosync", 607, 634, "SYNC");
        rot (a, "lshape1", 718, 588, 60, "WAVE 1"); knob (a, "xmod", 867, 594, 104, "CROSS MOD", kDark, kWhite); rot (a, "lshape2", 1016, 588, 60, "WAVE 2");
        btn (a, "lretrig", 1125, 530, "RETRIG"); btn (a, "shift", 1125, 634, "SHIFT"); k ("rate2", 1217, 530, "RATE 2"); k ("depth2", 1217, 634, "DEPTH 2");
        k ("bias1", 1345, 100, "VCA 1 BIAS"); k ("bias2", 1345, 207, "VCA 2 BIAS"); k ("volume", 1472, 100, "MAIN VOL"); k ("extlvl", 1472, 207, "EXT LEVEL");
        a.text (1600, 180, "MIDI", 8);
        k ("atk1", 1345, 318, "ATK 1"); k ("atk2", 1472, 318, "ATK 2"); k ("rel1", 1345, 424, "REL 1"); k ("rel2", 1472, 424, "REL 2");
        btn (a, "loop", 1325, 530, "LOOP"); btn (a, "bounce", 1410, 530, "BOUNCE"); btn (a, "sust", 1495, 530, "SUST");
        btn (a, "inv", 1325, 634, "INV"); btn (a, "rev", 1410, 634, "REV"); btn (a, "asrretrig", 1495, 634, "RETRIG");
        k ("cvmixk", 1600, 318, "CV MIX"); k ("porta", 1600, 424, "PORTA"); k ("att1k", 1600, 530, "ATTEN 1"); k ("att2k", 1600, 634, "ATTEN 2");

        const int ix[5] = { 1706, 1786, 1866, 1946, 2027 }, ox[3] = { 2117, 2197, 2277 };
        const int y[8] = { 124, 200, 277, 353, 430, 506, 583, 659 };
        const char* ig[8][5] = { { "osc1", "osc2", "osc12", "pw1", "pw2" }, { "shape1", "shape2", "wfin", "wfsym", "wffolds" },
            { "f1in", "f1freq", "f1res", "f2in", "f2freq" }, { "f2res", "v1in", "v1cv", "ext", "extgain" }, { "lt1", "lt2", "lr1", "lr2", "ls1" },
            { "ls2", "ad1", "ad2", "as1", "as2" }, { "v2in", "v2cv", "att1in", "att2in", "multin" }, { "cm1", "cm2", "assign", "suma", "sumb" } };
        const char* il[8][5] = { { "OSC1", "OSC2", "OSC1+2", "PW1", "PW2" }, { "SHAPE1", "SHAPE2", "WF IN", "WF SYM", "WF FOLD" },
            { "VCF1 IN", "VCF1 FRQ", "VCF1 RES", "VCF2 IN", "VCF2 FRQ" }, { "VCF2 RES", "VCA1 IN", "VCA1 CV", "EXT IN", "EXT GAIN" },
            { "LFO1 TRG", "LFO2 TRG", "LFO1 RATE", "LFO2 RATE", "LFO1 SHP" }, { "LFO2 SHP", "ADSR1", "ADSR2", "ASR1", "ASR2" },
            { "VCA2 IN", "VCA2 CV", "ATT1 IN", "ATT2 IN", "MULT IN" }, { "CV MIX1", "CV MIX2", "ASSIGN", "SUM A", "SUM B" } };
        for (int r = 0; r < 8; ++r)
            for (int c = 0; c < 5; ++c)
                jin (a, ig[r][c], ix[c], y[r], il[r][c]);
        const char* og[8][3] = { { "osc1", "osc2", "oscmix" }, { "wf", "f1", "f2" }, { "fmix", "v1", "v2" }, { "mult1", "mult2", "att1" },
            { "cvmix", "sum", "att2" }, { "adsr1", "adsr2", "asr1" }, { "asr2", "l1u", "l1b" }, { "l2u", "l2b", "assign" } };
        const char* ol[8][3] = { { "OSC1", "OSC2", "OSC MIX" }, { "WF", "VCF1", "VCF2" }, { "VCF MIX", "VCA1", "VCA2" }, { "MULT1", "MULT2", "ATT1" },
            { "CV MIX", "SUM", "ATT2" }, { "ADSR1", "ADSR2", "ASR1" }, { "ASR2", "LFO1 UNI", "LFO1 BI" }, { "LFO2 UNI", "LFO2 BI", "ASSIGN" } };
        for (int r = 0; r < 8; ++r)
            for (int c = 0; c < 3; ++c)
                jout (a, og[r][c], ox[c], y[r], ol[r][c]);
    }

    MonoMidi midi;
    Vco v1, v2;
    Adsr e1, e2;
    Svf f1, f2;
    DcBlock dc;
    Rng rng;
    Lfo6 l1, l2;
    std::array<Asr, 2> asr {};
    float glide1 = 0.0f, glide2 = 0.0f, sub1 = 1.0f, sub2 = 1.0f;
    int lastNote = -1;
};
} // namespace

void registerExtraModules4 (std::vector<ModuleType>& list)
{
    auto add = [&list] (const char* id, const char* name, auto factory)
    {
        list.push_back ({ id, name, "Semi-Modular", [factory]() { return std::unique_ptr<Module> (factory()); } });
    };
    add ("x_dualfilter", "Dual Filter Mono", [] { return new DualFilterMono(); });
    add ("x_studio15", "Studio 15", [] { return new Studio15(); });
    add ("x_azure", "Azure Duo", [] { return new AzureDuo(); });
}
} // namespace mod
