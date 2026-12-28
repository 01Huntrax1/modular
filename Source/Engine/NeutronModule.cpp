/*
    Semi-modularer Analog-Synth im Stil eines Desktop-Synths mit zwei Oszillatoren, Mixer,
    Multimode-Filter, zwei Huellkurven, LFO, Delay und Patchfeld. Eigene Implementierung und
    eigenes Frontplatten-Design; "Neutron" ist eine Marke ihres Inhabers und wird hier nur
    beschreibend verwendet.

    Normalisierung wie bei Semi-Modularen: Ist ein Eingang im Patchfeld nicht belegt, gilt die
    interne Verdrahtung (MIDI -> Pitch/Gate, Env 2 -> VCA). Ein Kabel ueberschreibt sie.
*/

#include "ModuleFactory.h"
#include "A100Common.h"
#include "Dsp.h"
#include "MidiUtil.h"

#include <algorithm>
#include <vector>

namespace mod
{
namespace
{
struct Adsr
{
    enum class Stage { Idle, Attack, Decay, Sustain, Release };
    Stage stage = Stage::Idle;
    float value = 0.0f;
    bool gateHigh = false;

    void reset() { stage = Stage::Idle; value = 0.0f; gateHigh = false; }

    float next (bool gate, float aC, float dC, float rC, float sus)
    {
        if (gate && ! gateHigh) stage = Stage::Attack;
        else if (! gate && gateHigh) stage = Stage::Release;
        gateHigh = gate;

        switch (stage)
        {
            case Stage::Idle: value = 0.0f; break;
            case Stage::Attack:
                value += aC * (1.3f - value);
                if (value >= 1.0f) { value = 1.0f; stage = Stage::Decay; }
                break;
            case Stage::Decay:
                value += dC * (sus - value);
                if (std::abs (value - sus) < 1e-4f) stage = Stage::Sustain;
                break;
            case Stage::Sustain: value += dC * (sus - value); break;
            case Stage::Release:
                value += rC * (0.0f - value);
                if (value < 1e-5f) { value = 0.0f; stage = Stage::Idle; }
                break;
        }
        return value;
    }
};

inline float coefAttack (float t, float sr) { return 1.0f - std::exp (-1.0f / (std::max (0.0001f, t / 1.466f) * sr)); }
inline float coefDecay (float t, float sr)  { return 1.0f - std::exp (-1.0f / (std::max (0.0001f, t / 4.6f) * sr)); }

class NeutronModule : public Module
{
public:
    // Parameter-Indizes entsprechen der Reihenfolge in addParam
    enum P { V1Tune, V1Wave, V1Pw, V2Tune, V2Fine, V2Wave, V2Pw, Sync, Glide,
             L1, L2, LNoise, LExt,
             Cutoff, Res, FMode, Drive, EnvAmt, LfoAmt, KeyTrk,
             A1, D1, S1, R1, A2, D2, S2, R2, Drone,
             LRate, LWave, LPitch,
             DTime, DFb, DMix, Level,
             OscMix, Range1, Range2, Para, LKeySync, VcaBias, OdDrive, OdTone, OdLevel,
             ShRate, ShGlide, Slew, Att1, Att2 };
    enum In { InPitch, InGate, InFm1, InFm2, InPwm, InCutoff, InVca, InExt, InLfoRate,
              InInv, InShape1, InShape2, InPw2, InRes, InOd, InVcaSig, InDelay, InDelayTime, InGate2, InShIn, InShClk,
              InLfoShape, InLfoTrig, InMult, InAtt1, InAtt1Cv, InAtt2, InSlew, InSum1a, InSum1b, InSum2a, InSum2b };
    enum Out { OVco1, OVco2, ONoise, OLfo, OEnv1, OEnv2, OMix, OFilter, OOut, OPitch, OGate,
               OVcf2, OOd, OVca, OInv, OLfoUni, OSh, OMult1, OMult2, OAtt1, OAtt2, OSlew, OSum1, OSum2 };

    NeutronModule() : Module ("neutron")
    {
        addInput ("pitch", "Pitch");
        addInput ("gate", "Gate");
        addInput ("fm1", "FM 1");
        addInput ("fm2", "FM 2");
        addInput ("pwm", "PWM");
        addInput ("cutoff", "Cutoff");
        addInput ("vca", "VCA");
        addInput ("ext", "Ext In");
        addInput ("lforate", "LFO Rate");
        for (auto& pt : std::initializer_list<std::pair<const char*, const char*>> {
                 { "invin", "Invert In" }, { "shape1", "Shape 1" }, { "shape2", "Shape 2" }, { "pw2", "PW 2" }, { "res", "Resonance" },
                 { "odin", "Overdrive In" }, { "vcain", "VCA In" }, { "delayin", "Delay In" }, { "delaytime", "Delay Time" }, { "gate2", "Env Gate 2" },
                 { "shin", "S&H In" }, { "shclock", "S&H Clock" }, { "lfoshape", "LFO Shape" }, { "lfotrig", "LFO Trig" }, { "mult", "Mult" },
                 { "att1in", "Att 1 In" }, { "att1cv", "Att 1 CV" }, { "att2in", "Att 2 In" }, { "slewin", "Slew In" },
                 { "sum1a", "Sum 1 A" }, { "sum1b", "Sum 1 B" }, { "sum2a", "Sum 2 A" }, { "sum2b", "Sum 2 B" } })
            addInput (pt.first, pt.second);

        addOutput ("vco1", "VCO 1");
        addOutput ("vco2", "VCO 2");
        addOutput ("noise", "Noise");
        addOutput ("lfo", "LFO");
        addOutput ("env1", "Env 1");
        addOutput ("env2", "Env 2");
        addOutput ("mix", "Mix");
        addOutput ("filter", "Filter");
        addOutput ("out", "Out");
        addOutput ("pitch", "Pitch");
        addOutput ("gate", "Gate");
        for (auto& pt : std::initializer_list<std::pair<const char*, const char*>> {
                 { "vcf2", "VCF 2 (HP)" }, { "od", "Overdrive" }, { "vca", "VCA" }, { "inv", "Invert" }, { "lfouni", "LFO Uni" }, { "sh", "S&H" },
                 { "mult1", "Mult 1" }, { "mult2", "Mult 2" }, { "att1", "Att 1" }, { "att2", "Att 2" }, { "slew", "Slew" },
                 { "sum1", "Sum 1" }, { "sum2", "Sum 2" } })
            addOutput (pt.first, pt.second);

        addParam (ParamInfo::knob ("v1tune", "Tune 1", -24.0f, 24.0f, 0.0f, "st", 0.0f, 1.0f));
        addParam (ParamInfo::knob ("v1wave", "Wave 1", 0.0f, 1.0f, 0.5f));
        addParam (ParamInfo::knob ("v1pw", "PW 1", 0.05f, 0.95f, 0.5f));
        addParam (ParamInfo::knob ("v2tune", "Tune 2", -24.0f, 24.0f, 0.0f, "st", 0.0f, 1.0f));
        addParam (ParamInfo::knob ("v2fine", "Fine 2", -100.0f, 100.0f, 7.0f, "ct"));
        addParam (ParamInfo::knob ("v2wave", "Wave 2", 0.0f, 1.0f, 0.5f));
        addParam (ParamInfo::knob ("v2pw", "PW 2", 0.05f, 0.95f, 0.5f));
        addParam (ParamInfo::toggle ("sync", "Sync", false));
        addParam (ParamInfo::knob ("glide", "Glide", 0.0f, 10000.0f, 0.0f, "ms", 500.0f));

        addParam (ParamInfo::knob ("l1", "VCO 1", 0.0f, 1.0f, 0.8f));
        addParam (ParamInfo::knob ("l2", "VCO 2", 0.0f, 1.0f, 0.6f));
        addParam (ParamInfo::knob ("lnoise", "Noise", 0.0f, 1.0f, 0.0f));
        addParam (ParamInfo::knob ("lext", "Ext", 0.0f, 1.0f, 0.0f));

        addParam (ParamInfo::knob ("cutoff", "Cutoff", 20.0f, 18000.0f, 900.0f, "Hz", 800.0f));
        addParam (ParamInfo::knob ("res", "Reso", 0.0f, 1.0f, 0.3f));
        addParam (ParamInfo::knob ("fmode", "LP-BP-HP", 0.0f, 1.0f, 0.0f));
        addParam (ParamInfo::knob ("drive", "Drive", 0.0f, 1.0f, 0.2f));
        addParam (ParamInfo::knob ("envamt", "Env Amt", 0.0f, 6.0f, 2.0f, "oct"));
        addParam (ParamInfo::knob ("lfoamt", "LFO Amt", 0.0f, 4.0f, 0.0f, "oct"));
        addParam (ParamInfo::knob ("keytrk", "Key Trk", 0.0f, 1.0f, 0.5f));

        addParam (ParamInfo::knob ("a1", "Flt A", 0.0003f, 5.0f, 0.005f, "s", 0.3f));
        addParam (ParamInfo::knob ("d1", "Flt D", 0.0024f, 10.0f, 0.35f, "s", 0.5f));
        addParam (ParamInfo::knob ("s1", "Flt S", 0.0f, 1.0f, 0.2f));
        addParam (ParamInfo::knob ("r1", "Flt R", 0.0015f, 6.0f, 0.3f, "s", 0.5f));
        addParam (ParamInfo::knob ("a2", "Amp A", 0.0003f, 5.0f, 0.003f, "s", 0.3f));
        addParam (ParamInfo::knob ("d2", "Amp D", 0.0024f, 10.0f, 0.4f, "s", 0.5f));
        addParam (ParamInfo::knob ("s2", "Amp S", 0.0f, 1.0f, 0.7f));
        addParam (ParamInfo::knob ("r2", "Amp R", 0.0015f, 6.0f, 0.25f, "s", 0.5f));
        addParam (ParamInfo::toggle ("drone", "Drone", false));

        addParam (ParamInfo::knob ("lrate", "Rate", 0.01f, 10000.0f, 4.0f, "Hz", 8.0f));
        addParam (ParamInfo::choice ("lwave", "LFO Wave", { "Sine", "Triangle", "Saw", "Square", "S&H" }, 1));
        addParam (ParamInfo::knob ("lpitch", "Pitch Mod", 0.0f, 12.0f, 0.0f, "st"));

        addParam (ParamInfo::knob ("dtime", "Time", 24.0f, 640.0f, 320.0f, "ms", 200.0f));
        addParam (ParamInfo::knob ("dfb", "Feedback", 0.0f, 0.95f, 0.35f));
        addParam (ParamInfo::knob ("dmix", "Mix", 0.0f, 1.0f, 0.0f));
        addParam (ParamInfo::knob ("level", "Level", 0.0f, 1.0f, 0.8f));

        addParam (ParamInfo::knob ("oscmix", "Osc Mix", 0.0f, 1.0f, 0.5f));
        addParam (ParamInfo::choice ("range1", "Range 1", { "32'", "16'", "8'" }, 1));
        addParam (ParamInfo::choice ("range2", "Range 2", { "32'", "16'", "8'" }, 1));
        addParam (ParamInfo::toggle ("para", "Paraphonic", false));
        addParam (ParamInfo::toggle ("lfosync", "LFO Key Sync", false));
        addParam (ParamInfo::knob ("vcabias", "VCA Bias", 0.0f, 1.0f, 0.0f));
        addParam (ParamInfo::knob ("oddrive", "OD Drive", 0.0f, 1.0f, 0.0f));
        addParam (ParamInfo::knob ("odtone", "OD Tone", 0.0f, 1.0f, 0.5f));
        addParam (ParamInfo::knob ("odlevel", "OD Level", 0.0f, 1.0f, 1.0f));
        addParam (ParamInfo::knob ("shrate", "S&H Rate", 0.1f, 100.0f, 6.0f, "Hz", 6.0f));
        addParam (ParamInfo::knob ("shglide", "S&H Glide", 0.0f, 1.0f, 0.0f));
        addParam (ParamInfo::knob ("slew", "Slew", 0.0f, 1.0f, 0.3f));
        addParam (ParamInfo::knob ("att1", "Attenuator 1", 0.0f, 1.0f, 0.5f));
        addParam (ParamInfo::knob ("att2", "Attenuator 2", 0.0f, 1.0f, 0.5f));

        buildPanel();
        stack.reserve (128);
    }

    const PanelLayout* customPanel() const override { return &panel; }

    void prepare (double sr) override
    {
        Module::prepare (sr);
        delayBuf.assign ((size_t) (sr * 1.0) + 4, 0.0f);
        reset();
    }

    void reset() override
    {
        ph1 = ph2 = 0.0; lfoPhase = 0.0; shValue = 0.0f;
        env1.reset(); env2.reset();
        ic1 = ic2 = 0.0f;
        std::fill (delayBuf.begin(), delayBuf.end(), 0.0f);
        wPos = 0; fbLp = 0.0f; odLp = shHeld = shOut = slewState = 0.0f; shPhase = 0.0; shClkHigh = trigHigh = gateWas = false;
        stack.clear(); midiGate = false; bend = 0.0f; note = 60; pitchSm.init = false;
    }

    void process (int n) override
    {
        std::array<MidiEv, 64> events;
        const int numEv = collectMidi (ctx, n, events);
        int ev = 0;

        const float sr = (float) sampleRate;
        const bool pitchPatched = isConnected (InPitch);
        const bool gatePatched = isConnected (InGate);
        const bool vcaPatched = isConnected (InVca);
        const bool para = p (Para) > 0.5f, keySync = p (LKeySync) > 0.5f;
        const float oct1 = (float) ((int) p (Range1) - 1), oct2 = (float) ((int) p (Range2) - 1);
        const float mixPos = p (OscMix);
        const float g1 = std::min (1.0f, 2.0f * (1.0f - mixPos)), g2 = std::min (1.0f, 2.0f * mixPos);
        const float shCoef = 1.0f - std::exp (-1.0f / ((0.0001f + p (ShGlide) * p (ShGlide) * 0.6f) * sr));
        const float slewCoef = 1.0f - std::exp (-1.0f / ((0.0001f + p (Slew) * p (Slew) * 2.0f) * sr));
        const float odA = 1.0f - std::exp (-kTwoPi * 1200.0f / sr);
        const float* inPitch = in (InPitch);
        const float* inGate = in (InGate);
        const float* inFm1 = in (InFm1);
        const float* inFm2 = in (InFm2);
        const float* inPwm = in (InPwm);
        const float* inCut = in (InCutoff);
        const float* inVca = in (InVca);
        const float* inExt = in (InExt);
        const float* inLfoRate = in (InLfoRate);

        pitchSm.setTime (p (Glide), sampleRate);
        bendSm.setTime (5.0f, sampleRate);

        const float aC1 = coefAttack (p (A1), sr), dC1 = coefDecay (p (D1), sr), rC1 = coefDecay (p (R1), sr);
        const float aC2 = coefAttack (p (A2), sr), dC2 = coefDecay (p (D2), sr), rC2 = coefDecay (p (R2), sr);
        const bool drone = p (Drone) > 0.5f;
        const bool sync = p (Sync) > 0.5f;
        const int lwave = (int) p (LWave);

        const float res = p (Res);
        
        const float drive = 1.0f + p (Drive) * 6.0f;
        const float mode = p (FMode);

        const float dtime = std::max (1.0f, p (DTime)) * 0.001f * sr;
        const float fb = p (DFb), dmix = p (DMix);
        const float lpA = 1.0f - std::exp (-kTwoPi * 3800.0f / sr);   // Hoehenabfall im Feedback (Eimerkette)
        const int dlen = (int) delayBuf.size();

        for (int i = 0; i < n; ++i)
        {
            while (ev < numEv && events[(size_t) ev].pos <= i) handleMidi (events[(size_t) ev++]);

            // --- Pitch & Gate: intern (MIDI) oder gepatcht
            const float notePitch = ((float) note - 60.0f) / 12.0f;
            const float b = bendSm.next (bend);
            const float pitchV = pitchPatched ? inPitch[i] : pitchSm.next (notePitch) + b * 2.0f / 12.0f;
            const bool gate = gatePatched ? (gateHigh ? inGate[i] > 0.3f : inGate[i] > 0.6f) : midiGate;
            gateHigh = gate;
            const bool trig = in (InLfoTrig)[i] > 0.5f;
            if ((trig && ! trigHigh) || (keySync && gate && ! gateWas)) lfoPhase = 0.0;
            trigHigh = trig; gateWas = gate;
            float pitch1 = pitchV, pitch2 = pitchV;
            if (para && ! pitchPatched && stack.size() > 1)   // tiefste und hoechste Taste
            {
                const auto mm = std::minmax_element (stack.begin(), stack.end());
                pitch1 = ((float) *mm.first - 60.0f) / 12.0f + b * 2.0f / 12.0f;
                pitch2 = ((float) *mm.second - 60.0f) / 12.0f + b * 2.0f / 12.0f;
            }
            out (OPitch)[i] = pitchV;
            out (OGate)[i] = gate ? 1.0f : 0.0f;

            // --- LFO
            const float lr = clampv (p (LRate) * std::exp2 (inLfoRate[i]), 0.01f, std::min (10000.0f, 0.45f * sr));
            lfoPhase += (double) lr / sampleRate;
            float lfo;
            if (lfoPhase >= 1.0)
            {
                lfoPhase -= std::floor (lfoPhase);
                shValue = rng.white();
            }
            const float q = (float) lfoPhase;
            switch (clampv (lwave + (int) std::lround (in (InLfoShape)[i] * 4.0f), 0, 4))
            {
                case 0:  lfo = std::sin (kTwoPi * q); break;
                case 1:  lfo = 1.0f - 4.0f * std::abs (q - 0.5f); break;
                case 2:  lfo = 2.0f * q - 1.0f; break;
                case 3:  lfo = q < 0.5f ? 1.0f : -1.0f; break;
                default: lfo = shValue; break;
            }

            // --- Huellkurven
            const float e1 = env1.next (gate, aC1, dC1, rC1, p (S1));
            const bool gate2 = isConnected (InGate2) ? in (InGate2)[i] > 0.5f : gate;
            const float e2 = env2.next (gate2, aC2, dC2, rC2, p (S2));

            // --- Oszillatoren
            const float pm = p (LPitch) / 12.0f * lfo;
            const float f1 = (float) kC4Hz * std::exp2 (pitch1 + oct1 + p (V1Tune) / 12.0f + pm + inFm1[i]);
            const float f2 = (float) kC4Hz * std::exp2 (pitch2 + oct2 + p (V2Tune) / 12.0f + p (V2Fine) / 1200.0f + pm + inFm2[i]);
            const double d1 = clampv<double> ((double) f1 / sampleRate, 1e-5, 0.45);
            const double d2 = clampv<double> ((double) f2 / sampleRate, 1e-5, 0.45);

            ph1 += d1;
            bool wrapped = false;
            if (ph1 >= 1.0) { ph1 -= std::floor (ph1); wrapped = true; }
            ph2 += d2;
            if (ph2 >= 1.0) ph2 -= std::floor (ph2);
            if (sync && wrapped) ph2 = ph1 * (d2 / d1);

            const float pwm = inPwm[i] * 0.4f;
            const float pwm2 = isConnected (InPw2) ? in (InPw2)[i] * 0.4f : pwm;
            const float v1 = osc ((float) ph1, (float) d1, clampv (p (V1Wave) + in (InShape1)[i], 0.0f, 1.0f), clampv (p (V1Pw) + pwm, 0.05f, 0.95f));
            const float v2 = osc ((float) ph2, (float) d2, clampv (p (V2Wave) + in (InShape2)[i], 0.0f, 1.0f), clampv (p (V2Pw) + pwm2, 0.05f, 0.95f));
            const float noise = rng.white();

            out (OVco1)[i] = v1;
            out (OVco2)[i] = v2;
            out (ONoise)[i] = noise;
            out (OLfo)[i] = lfo;
            out (OEnv1)[i] = e1;
            out (OEnv2)[i] = e2;

            // --- Mixer
            const float mix = v1 * p (L1) * g1 + v2 * p (L2) * g2 + noise * p (LNoise) * 0.7f + inExt[i] * p (LExt);
            out (OMix)[i] = mix;

            // --- Filter (TPT-SVF, 12 dB/Okt)
            const float oct = e1 * p (EnvAmt) + lfo * p (LfoAmt) + pitchV * p (KeyTrk) + inCut[i];
            const float fc = clampv (p (Cutoff) * std::exp2 (oct), 15.0f, 0.45f * sr);
            const float g = std::tan (kPi * fc / sr);
            const float resNow = clampv (res + in (InRes)[i], 0.0f, 1.0f);
            const float k = 2.0f - 1.96f * resNow;
            const float a1 = 1.0f / (1.0f + g * (g + k)), a2 = g * a1, a3 = g * a2;
            const float x = std::tanh (mix * drive) / std::tanh (drive);
            const float v3 = x - ic2;
            const float vb = a1 * ic1 + a2 * v3;
            const float vl = ic2 + a2 * ic1 + a3 * v3;
            ic1 = 2.0f * vb - ic1;
            ic2 = 2.0f * vl - ic2;
            const float vh = x - k * vb - vl;
            float filt;
            if (mode < 0.5f) filt = vl + (vb - vl) * (mode * 2.0f);
            else             filt = vb + (vh - vb) * ((mode - 0.5f) * 2.0f);
            filt *= 1.0f + 0.5f * resNow * (1.0f - mode);   // Pegelausgleich bei hoher Resonanz
            filt = 6.0f * std::tanh (filt / 6.0f);       // hohe Resonanz weich begrenzen
            out (OFilter)[i] = filt;

            out (OVcf2)[i] = 6.0f * std::tanh (vh / 6.0f);

            // --- Overdrive (ohne Drive und in Mittelstellung des Klangreglers neutral)
            float od = isConnected (InOd) ? in (InOd)[i] : filt;
            if (p (OdDrive) > 0.001f)
            {
                const float gain = 1.0f + p (OdDrive) * 14.0f;
                od = std::tanh (od * gain) / std::tanh (std::min (gain, 2.0f));
            }
            odLp += odA * (od - odLp);
            od = (od + (2.0f * p (OdTone) - 1.0f) * (od - odLp)) * p (OdLevel);
            out (OOd)[i] = od;

            // --- VCA
            const float amp = clampv ((vcaPatched ? inVca[i] : (drone ? 1.0f : e2)) + p (VcaBias), 0.0f, 1.0f);
            const float voice = (isConnected (InVcaSig) ? in (InVcaSig)[i] : od) * amp;
            out (OVca)[i] = voice;
            const float dry = voice * p (Level);

            // --- Hilfsfunktionen im Patchfeld
            out (OInv)[i] = -in (InInv)[i];
            out (OLfoUni)[i] = 0.5f * (lfo + 1.0f);
            out (OMult1)[i] = out (OMult2)[i] = in (InMult)[i];
            out (OSum1)[i] = in (InSum1a)[i] + in (InSum1b)[i];
            out (OSum2)[i] = in (InSum2a)[i] + in (InSum2b)[i];
            out (OAtt1)[i] = (isConnected (InAtt1) ? in (InAtt1)[i] : 1.0f) * p (Att1) * (isConnected (InAtt1Cv) ? in (InAtt1Cv)[i] : 1.0f);
            out (OAtt2)[i] = (isConnected (InAtt2) ? in (InAtt2)[i] : 1.0f) * p (Att2);
            slewState += slewCoef * (in (InSlew)[i] - slewState);
            out (OSlew)[i] = slewState;
            bool clock = false;
            if (isConnected (InShClk))
            {
                const bool high = in (InShClk)[i] > 0.5f;
                clock = high && ! shClkHigh;
                shClkHigh = high;
            }
            else
            {
                shPhase += (double) p (ShRate) / sampleRate;
                if (shPhase >= 1.0) { shPhase -= std::floor (shPhase); clock = true; }
            }
            if (clock) shHeld = isConnected (InShIn) ? in (InShIn)[i] : noise;
            shOut += shCoef * (shHeld - shOut);
            out (OSh)[i] = shOut;

            // --- Delay mit gedaempftem Feedback
            const float len = clampv (dtime * std::exp2 (in (InDelayTime)[i]), 1.0f, (float) dlen - 2.0f);
            const float rp = (float) wPos - len;
            const float rpos = rp < 0.0f ? rp + (float) dlen : rp;
            const int i0 = (int) rpos;
            const float fr = rpos - (float) i0;
            const float d0 = delayBuf[(size_t) (i0 % dlen)], d1v = delayBuf[(size_t) ((i0 + 1) % dlen)];
            const float tap = d0 + fr * (d1v - d0);
            fbLp += lpA * (tap - fbLp);
            delayBuf[(size_t) wPos] = std::tanh ((isConnected (InDelay) ? in (InDelay)[i] : dry) + fbLp * fb);
            wPos = (wPos + 1) % dlen;

            out (OOut)[i] = dry + tap * dmix;
        }
    }

private:
    float osc (float t, float dt, float wave, float pw)
    {
        const float tri = blTriangle (t, dt);
        float saw = 2.0f * t - 1.0f;
        saw -= polyBlep (t, dt);

        float pulse = t < pw ? 1.0f : -1.0f;
        pulse += polyBlep (t, dt);
        float t2 = t - pw; if (t2 < 0.0f) t2 += 1.0f;
        pulse -= polyBlep (t2, dt);

        if (wave < 0.5f) return tri + (saw - tri) * (wave * 2.0f);
        return saw + (pulse * 0.8f - saw) * ((wave - 0.5f) * 2.0f);
    }

    void handleMidi (const MidiEv& e)
    {
        const int type = e.status & 0xF0;
        if (type == 0x90 && e.d2 > 0)
        {
            stack.erase (std::remove (stack.begin(), stack.end(), (int) e.d1), stack.end());
            stack.push_back (e.d1);
            note = e.d1;
            midiGate = true;
        }
        else if (type == 0x80 || (type == 0x90 && e.d2 == 0))
        {
            stack.erase (std::remove (stack.begin(), stack.end(), (int) e.d1), stack.end());
            if (stack.empty()) midiGate = false; else note = stack.back();
        }
        else if (type == 0xE0)
            bend = ((float) (e.d1 | (e.d2 << 7)) - 8192.0f) / 8192.0f;
        else if (type == 0xB0 && (e.d1 == 123 || e.d1 == 120))
        {
            stack.clear();
            midiGate = false;
        }
    }

    void buildPanel();

    PanelLayout panel;
    Rng rng { 0x2545f491u };
    Adsr env1, env2;
    Smooth pitchSm, bendSm;
    double ph1 = 0.0, ph2 = 0.0, lfoPhase = 0.0;
    float odLp = 0.0f, shHeld = 0.0f, shOut = 0.0f, slewState = 0.0f;
    double shPhase = 0.0;
    bool shClkHigh = false, trigHigh = false, gateWas = false;
    float shValue = 0.0f, ic1 = 0.0f, ic2 = 0.0f, fbLp = 0.0f, bend = 0.0f;
    std::vector<float> delayBuf;
    int wPos = 0;
    std::vector<int> stack;
    int note = 60;
    bool midiGate = false, gateHigh = false;
};

void NeutronModule::buildPanel()
{
    // Koordinaten im Raster 1462 x 464, Anordnung wie beim Vorbild
    static constexpr float sc = 760.0f / 464.0f;
    auto X = [] (float v) { return (int) std::lround (v * sc); };
    panels::Abs a (panel, (int) std::lround (1462.0f * sc / 30.0f), 3);
    panel.light = false;
    panel.top = 0xff8e2226; panel.bottom = 0xff6c181d; panel.ink = 0xfff6eeee;
    panel.dials = 0;

    auto text = [&] (float x, float y, const char* t, int size = 5) { a.text (X (x), X (y), t, size); };
    auto knob = [&] (const char* id, float x, float y, float d, const char* label)
    {
        a.knob (id, X (x), X (y), X (d), 0xffc9cbd2, 0xff17181c);
        if (label != nullptr) text (x, y + d * 0.5f + 9.0f, label);
    };
    auto button = [&] (const char* id, float x, float y, int style, const char* label, float ly)
    {
        const int sz = X (26);
        a.add (panels::Abs::K::Param, id, X (x) / 2 - sz / 4 - 1, X (y) / 2 - sz / 4 - 1, sz / 2 + 2, sz / 2 + 2, style, 0xffd9d9de);
        if (label != nullptr) text (x, y + ly, label, 4);
    };
    auto box = [&] (float x0, float y0, float x1, float y1) { a.frame (X (x0), X (y0), X (x1), X (y1)); };

    a.label (X (68), X (38), "NEURON", 13, 0xffffffff);
    knob ("l1", 162, 36, 28, "VCO 1"); knob ("l2", 208, 36, 28, "VCO 2"); knob ("lext", 254, 36, 28, "EXT"); knob ("v2fine", 300, 36, 28, "FINE 2");

    box (8, 90, 362, 456);
    knob ("v1tune", 97, 158, 80, "TUNE"); knob ("oscmix", 183, 108, 44, "OSC MIX"); knob ("v2tune", 275, 158, 80, "TUNE");
    static const char* const feet[3] = { "8", "16", "32" };
    for (int i = 0; i < 3; ++i)
    {
        const float y = 204.0f + 28.0f * (float) i;
        text (183, y, feet[i], 5);
        a.dot (X (162), X (y), X (8), 0xffff8a1e, "range1", 2 - i);
        a.dot (X (205), X (y), X (8), 0xffff8a1e, "range2", 2 - i);
    }
    button ("range1", 157, 298, 10, "RANGE", 26); button ("range2", 209, 298, 10, "RANGE", 26);
    knob ("v1wave", 95, 284, 46, "SHAPE"); knob ("v2wave", 270, 284, 46, "SHAPE");
    button ("sync", 183, 353, 6, "OSC SYNC", 25); button ("para", 183, 403, 6, "PARAPHONIC", 28);
    knob ("v1pw", 93, 392, 46, "WIDTH"); knob ("v2pw", 270, 392, 46, "WIDTH");
    text (93, 444, "OSC 1", 6); text (270, 444, "OSC 2", 6);

    box (374, 30, 452, 456);
    knob ("cutoff", 410, 70, 46, "FREQ"); knob ("fmode", 345, 74, 26, "MODE");
    knob ("res", 410, 176, 46, "RESO"); knob ("drive", 345, 180, 26, "DRIVE");
    knob ("keytrk", 410, 232, 26, "KEY TRK");
    knob ("lfoamt", 410, 290, 46, "MOD DEPTH"); knob ("envamt", 410, 393, 46, "ENV DEPTH");
    text (410, 444, "VCF", 6);

    box (462, 14, 636, 240);
    button ("lfosync", 501, 71, 6, "KEY SYNC", 29);
    knob ("lrate", 590, 70, 46, "RATE");
    a.rotary ("lwave", X (548), X (165), X (60), 0xffc9cbd2);
    knob ("lpitch", 492, 208, 26, "PITCH");
    text (590, 215, "SHAPE", 5); text (548, 229, "LFO", 6);

    box (462, 250, 540, 343); knob ("lnoise", 501, 288, 46, "NOISE");
    box (462, 351, 540, 456); knob ("vcabias", 501, 393, 46, "VCA BIAS");

    box (642, 14, 908, 132);
    knob ("dtime", 681, 70, 44, "TIME"); knob ("dfb", 774, 70, 44, "REPEATS"); knob ("dmix", 867, 70, 44, "MIX");
    text (774, 122, "DELAY", 6);
    box (642, 140, 908, 240);
    knob ("oddrive", 681, 178, 44, "DRIVE"); knob ("odtone", 774, 178, 44, "TONE"); knob ("odlevel", 867, 178, 44, "LEVEL");
    text (774, 229, "OVERDRIVE", 6);
    box (552, 250, 908, 456);
    static const char* const e1[4] = { "a1", "d1", "s1", "r1" };
    static const char* const e2[4] = { "a2", "d2", "s2", "r2" };
    static const char* const adsr[4] = { "A", "D", "S", "R" };
    for (int i = 0; i < 4; ++i)
    {
        const float x = 583.0f + 94.7f * (float) i;
        knob (e1[i], x, 286, 44, adsr[i]);
        knob (e2[i], x, 393, 44, adsr[i]);
    }
    text (730, 337, "ENVELOPE 1", 6); text (730, 444, "ENVELOPE 2", 6);

    box (916, 14, 1090, 132);
    knob ("level", 957, 70, 44, "VOLUME"); button ("drone", 1048, 70, 6, "DRONE", 34);
    text (957, 122, "OUTPUT", 6); text (1048, 122, "MIDI (HOST)", 4);
    box (916, 140, 1090, 240);
    knob ("shrate", 957, 178, 44, "RATE"); knob ("shglide", 1048, 178, 44, "GLIDE");
    text (1003, 229, "SAMPLE & HOLD", 5);
    box (916, 250, 1090, 343);
    knob ("slew", 957, 290, 44, "SLEW"); knob ("glide", 1048, 290, 44, "PORTA TIME");
    text (1003, 337, "SLEW LIMITER", 4);
    box (916, 351, 1090, 456);
    knob ("att1", 957, 393, 44, "1"); knob ("att2", 1048, 393, 44, "2");
    text (1003, 444, "ATTENUATORS", 5);

    box (1098, 8, 1456, 456);
    a.poly ({ X (1301), X (14), X (1301), X (450) });
    text (1201, 24, "IN", 7); text (1377, 24, "OUT", 7);
    struct Jack { const char* id; const char* label; };
    static const Jack ins[32] = {
        { "fm1", "OSC 1" }, { "fm2", "OSC 2" }, { "pitch", "OSC 1+2" }, { "invin", "INVERT IN" },
        { "shape1", "SHAPE 1" }, { "shape2", "SHAPE 2" }, { "pwm", "PW 1" }, { "pw2", "PW 2" },
        { "ext", "VCF IN" }, { "cutoff", "FREQ MOD" }, { "res", "RES" }, { "odin", "OD IN" },
        { "vcain", "VCA IN" }, { "vca", "VCA CV" }, { "delayin", "DELAY IN" }, { "delaytime", "DELAY TIME" },
        { "gate", "E.GATE 1" }, { "gate2", "E.GATE 2" }, { "shin", "S&H IN" }, { "shclock", "S&H CLOCK" },
        { "lforate", "LFO RATE" }, { "lfoshape", "LFO SHAPE" }, { "lfotrig", "LFO TRIG" }, { "mult", "MULT" },
        { "att1in", "ATT 1 IN" }, { "att1cv", "ATT 1 CV" }, { "att2in", "ATT 2 IN" }, { "slewin", "SLEW IN" },
        { "sum1a", "SUM 1 (A)" }, { "sum1b", "SUM 1 (B)" }, { "sum2a", "SUM 2 (A)" }, { "sum2b", "SUM 2 (B)" } };
    static const Jack outs[24] = {
        { "vco1", "OSC 1" }, { "vco2", "OSC 2" }, { "mix", "OSC MIX" }, { "filter", "VCF 1" }, { "vcf2", "VCF 2" }, { "od", "OVERDRIVE" },
        { "vca", "VCA" }, { "out", "OUTPUT" }, { "noise", "NOISE" }, { "env1", "ENV 1" }, { "env2", "ENV 2" }, { "inv", "INVERT" },
        { "lfo", "LFO" }, { "lfouni", "LFO UNI" }, { "sh", "S&H" }, { "mult1", "MULT 1" }, { "mult2", "MULT 2" }, { "gate", "MIDI GATE" },
        { "att1", "ATT 1" }, { "att2", "ATT 2" }, { "slew", "SLEW" }, { "sum1", "SUM 1" }, { "sum2", "SUM 2" }, { "pitch", "ASSIGN" } };
    for (int i = 0; i < 32; ++i)
    {
        const float x = 1126.0f + 50.0f * (float) (i % 4), y = 62.0f + 49.0f * (float) (i / 4);
        a.in (ins[i].id, X (x), X (y)); text (x, y + 22.0f, ins[i].label, 3);
    }
    for (int i = 0; i < 24; ++i)
    {
        const float x = 1327.0f + 50.0f * (float) (i % 3), y = 62.0f + 49.0f * (float) (i / 3);
        a.out (outs[i].id, X (x), X (y)); text (x, y + 22.0f, outs[i].label, 3);
    }
}
} // namespace

void registerNeutronModule (std::vector<ModuleType>& list)
{
    list.push_back ({ "neutron", "Semi-Modular Synth", "Sources",
                      [] { return std::unique_ptr<Module> (new NeutronModule()); } });
}
} // namespace mod
