/*
    Semi-modularer Analog-Synth im Stil eines Desktop-Synths mit zwei Oszillatoren, Mixer,
    Multimode-Filter, zwei Huellkurven, LFO, Delay und Patchfeld. Eigene Implementierung und
    eigenes Frontplatten-Design; "Neutron" ist eine Marke ihres Inhabers und wird hier nur
    beschreibend verwendet.

    Normalisierung wie bei Semi-Modularen: Ist ein Eingang im Patchfeld nicht belegt, gilt die
    interne Verdrahtung (MIDI -> Pitch/Gate, Env 2 -> VCA). Ein Kabel ueberschreibt sie.
*/

#include "ModuleFactory.h"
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
             DTime, DFb, DMix, Level };
    enum In { InPitch, InGate, InFm1, InFm2, InPwm, InCutoff, InVca, InExt, InLfoRate };
    enum Out { OVco1, OVco2, ONoise, OLfo, OEnv1, OEnv2, OMix, OFilter, OOut, OPitch, OGate };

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
        wPos = 0; fbLp = 0.0f;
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
        const float k = 2.0f - 1.96f * res;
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
            switch (lwave)
            {
                case 0:  lfo = std::sin (kTwoPi * q); break;
                case 1:  lfo = 1.0f - 4.0f * std::abs (q - 0.5f); break;
                case 2:  lfo = 2.0f * q - 1.0f; break;
                case 3:  lfo = q < 0.5f ? 1.0f : -1.0f; break;
                default: lfo = shValue; break;
            }

            // --- Huellkurven
            const float e1 = env1.next (gate, aC1, dC1, rC1, p (S1));
            const float e2 = env2.next (gate, aC2, dC2, rC2, p (S2));

            // --- Oszillatoren
            const float pm = p (LPitch) / 12.0f * lfo;
            const float f1 = (float) kC4Hz * std::exp2 (pitchV + p (V1Tune) / 12.0f + pm + inFm1[i]);
            const float f2 = (float) kC4Hz * std::exp2 (pitchV + p (V2Tune) / 12.0f + p (V2Fine) / 1200.0f + pm + inFm2[i]);
            const double d1 = clampv<double> ((double) f1 / sampleRate, 1e-5, 0.45);
            const double d2 = clampv<double> ((double) f2 / sampleRate, 1e-5, 0.45);

            ph1 += d1;
            bool wrapped = false;
            if (ph1 >= 1.0) { ph1 -= std::floor (ph1); wrapped = true; }
            ph2 += d2;
            if (ph2 >= 1.0) ph2 -= std::floor (ph2);
            if (sync && wrapped) ph2 = ph1 * (d2 / d1);

            const float pwm = inPwm[i] * 0.4f;
            const float v1 = osc ((float) ph1, (float) d1, p (V1Wave), clampv (p (V1Pw) + pwm, 0.05f, 0.95f));
            const float v2 = osc ((float) ph2, (float) d2, p (V2Wave), clampv (p (V2Pw) + pwm, 0.05f, 0.95f));
            const float noise = rng.white();

            out (OVco1)[i] = v1;
            out (OVco2)[i] = v2;
            out (ONoise)[i] = noise;
            out (OLfo)[i] = lfo;
            out (OEnv1)[i] = e1;
            out (OEnv2)[i] = e2;

            // --- Mixer
            const float mix = v1 * p (L1) + v2 * p (L2) + noise * p (LNoise) * 0.7f + inExt[i] * p (LExt);
            out (OMix)[i] = mix;

            // --- Filter (TPT-SVF, 12 dB/Okt)
            const float oct = e1 * p (EnvAmt) + lfo * p (LfoAmt) + pitchV * p (KeyTrk) + inCut[i];
            const float fc = clampv (p (Cutoff) * std::exp2 (oct), 15.0f, 0.45f * sr);
            const float g = std::tan (kPi * fc / sr);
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
            filt *= 1.0f + 0.5f * res * (1.0f - mode);   // Pegelausgleich bei hoher Resonanz
            filt = 6.0f * std::tanh (filt / 6.0f);       // hohe Resonanz weich begrenzen
            out (OFilter)[i] = filt;

            // --- VCA
            const float amp = vcaPatched ? inVca[i] : (drone ? 1.0f : e2);
            const float dry = filt * amp * p (Level);

            // --- Delay mit gedaempftem Feedback
            const float rp = (float) wPos - dtime;
            const float rpos = rp < 0.0f ? rp + (float) dlen : rp;
            const int i0 = (int) rpos;
            const float fr = rpos - (float) i0;
            const float d0 = delayBuf[(size_t) (i0 % dlen)], d1v = delayBuf[(size_t) ((i0 + 1) % dlen)];
            const float tap = d0 + fr * (d1v - d0);
            fbLp += lpA * (tap - fbLp);
            delayBuf[(size_t) wPos] = std::tanh (dry + fbLp * fb);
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
    float shValue = 0.0f, ic1 = 0.0f, ic2 = 0.0f, fbLp = 0.0f, bend = 0.0f;
    std::vector<float> delayBuf;
    int wPos = 0;
    std::vector<int> stack;
    int note = 60;
    bool midiGate = false, gateHigh = false;
};

void NeutronModule::buildPanel()
{
    using K = PanelLayout::Item::Kind;
    constexpr int cw = 58;            // Reglerzelle
    const int rowA = 30, rowH = 132;
    const int rowB = rowA + rowH + 6;

    panel.widthHp = 56;               // 840 px
    panel.title = "SEMI-MODULAR SYNTH";
    panel.subtitle = "2 VCO / MULTIMODE FILTER / DUAL ENV / LFO / DELAY / PATCH BAY";
    panel.accent = 0xffff8a3d;

    auto sec = [this] (int x, int y, int w, int h, const char* t) { panel.sections.push_back ({ x, y, w, h, t }); };
    auto knob = [this] (const char* id, int sx, int sy, int col, int row)
    {
        panel.items.push_back ({ K::Param, id, sx + 6 + col * 58, sy + 16 + row * 58, 0 });
    };

    // Reihe A
    int x = 8;
    sec (x, rowA, 5 * cw + 12, rowH, "OSCILLATORS");
    knob ("v1tune", x, rowA, 0, 0); knob ("v1wave", x, rowA, 1, 0); knob ("v1pw", x, rowA, 2, 0); knob ("glide", x, rowA, 3, 0);
    knob ("v2tune", x, rowA, 0, 1); knob ("v2wave", x, rowA, 1, 1); knob ("v2pw", x, rowA, 2, 1); knob ("v2fine", x, rowA, 3, 1);
    panel.items.push_back ({ K::Param, "sync", x + 6 + 4 * cw + 4, rowA + 16 + 58 + 8, cw - 8 });
    x += 5 * cw + 12 + 6;

    sec (x, rowA, 2 * cw + 12, rowH, "MIXER");
    knob ("l1", x, rowA, 0, 0); knob ("l2", x, rowA, 1, 0); knob ("lnoise", x, rowA, 0, 1); knob ("lext", x, rowA, 1, 1);
    x += 2 * cw + 12 + 6;

    sec (x, rowA, 4 * cw + 12, rowH, "FILTER");
    knob ("cutoff", x, rowA, 0, 0); knob ("res", x, rowA, 1, 0); knob ("fmode", x, rowA, 2, 0); knob ("drive", x, rowA, 3, 0);
    knob ("envamt", x, rowA, 0, 1); knob ("lfoamt", x, rowA, 1, 1); knob ("keytrk", x, rowA, 2, 1);
    x += 4 * cw + 12 + 6;

    sec (x, rowA, 2 * cw + 12, rowH, "LFO");
    knob ("lrate", x, rowA, 0, 0); knob ("lpitch", x, rowA, 1, 0);
    panel.items.push_back ({ K::Param, "lwave", x + 6, rowA + 16 + 58 + 14, 2 * cw });

    // Reihe B
    x = 8;
    sec (x, rowB, 4 * cw + 12, rowH, "ENVELOPES  FILTER / AMP");
    knob ("a1", x, rowB, 0, 0); knob ("d1", x, rowB, 1, 0); knob ("s1", x, rowB, 2, 0); knob ("r1", x, rowB, 3, 0);
    knob ("a2", x, rowB, 0, 1); knob ("d2", x, rowB, 1, 1); knob ("s2", x, rowB, 2, 1); knob ("r2", x, rowB, 3, 1);
    x += 4 * cw + 12 + 6;

    sec (x, rowB, 3 * cw + 12, rowH, "DELAY / OUT");
    knob ("dtime", x, rowB, 0, 0); knob ("dfb", x, rowB, 1, 0); knob ("dmix", x, rowB, 2, 0);
    knob ("level", x, rowB, 0, 1);
    panel.items.push_back ({ K::Param, "drone", x + 6 + cw + 4, rowB + 16 + 58 + 8, 2 * cw - 8 });
    x += 3 * cw + 12 + 6;

    const int bayW = 840 - 8 - x;
    sec (x, rowB, bayW, rowH, "PATCH BAY  INPUTS");
    static const char* ins[] = { "pitch", "gate", "fm1", "fm2", "pwm", "cutoff", "vca", "ext", "lforate" };
    for (int i = 0; i < 9; ++i)
        panel.items.push_back ({ K::Input, ins[i], x + 6 + cw / 2 + (i % 6) * cw + (bayW - 12 - 6 * cw) / 2,
                                 rowB + 16 + 38 + (i / 6) * 58, 0 });

    // Ausgangsleiste unten
    const int rowC = rowB + rowH + 6;
    sec (8, rowC, 840 - 16, 62, "PATCH BAY  OUTPUTS");
    panel.plateX = 14; panel.plateY = rowC + 18; panel.plateW = 840 - 28; panel.plateH = 40;
    static const char* outs[] = { "vco1", "vco2", "noise", "lfo", "env1", "env2", "mix", "filter", "pitch", "gate", "out" };
    const int span = (840 - 28) / 11;
    for (int i = 0; i < 11; ++i)
        panel.items.push_back ({ K::Output, outs[i], 14 + span / 2 + i * span, rowC + 18 + 27, 0 });
}
} // namespace

void registerNeutronModule (std::vector<ModuleType>& list)
{
    list.push_back ({ "neutron", "Semi-Modular Synth", "Sources",
                      [] { return std::unique_ptr<Module> (new NeutronModule()); } });
}
} // namespace mod
