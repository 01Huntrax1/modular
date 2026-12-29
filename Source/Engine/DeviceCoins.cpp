/* Drum-Voice mit Effekten, semi-modularer Synth mit drei VCOs und Entladungs-Synth als Rack-Module (eigene Naeherungen). */
#include "DeviceMore.h"
#include "ModuleFactory.h"

#include <atomic>

namespace mod
{
namespace
{
using namespace more;
using blocks::Ladder;
using blocks::MonoMidi;
using blocks::Svf;
using blocks::Vco;

inline juce::String nm (const char* stem, int i) { return juce::String (stem) + juce::String (i); }

// ================================================================ Drum-Voice mit sieben Klaengen und Effektteil
class Pentacle : public Panel
{
    enum { kBd, kSd, kCp, kS1, kS2, kS3, kS4, kVoices };

public:
    Pentacle() : Panel ("x_coins_drum", 978, 826, 3)
    {
        face (0xff141519, 0xff0b0c0f, true);
        const uint32_t gold = 0xffd9c48a;
        tint (470, 28, "PENTAKEL", 15, gold); tint (489, 790, "QUEEN OF COINS", 10, gold);
        static const char* const bus[5] = { "bd", "sd", "cp", "s12", "s34" };
        static const char* const busName[5] = { "BD", "SD", "CP", "S1/2", "S3/4" };
        const float ox[5] = { 62, 166, 267, 371, 473 }, lx[5] = { 57, 178, 296, 416, 536 }, sx[5] = { 111, 230, 350, 464, 586 };
        for (int b = 0; b < 5; ++b)
        {
            oBus[b] = jo ((juce::String (bus[b]) + "out").toRawUTF8(), (juce::String (busName[b]) + " Out").toRawUTF8(), ox[b], 100);
            text (ox[b], 62, busName[b], 5);
            pLvl[b] = k ((juce::String (bus[b]) + "lvl").toRawUTF8(), (juce::String (busName[b]) + " Level").toRawUTF8(), 0.75f, lx[b], 178, 60, nullptr);
            text (lx[b] + 58.0f, 232, busName[b], 5);
            pSw[b] = sw ((juce::String (bus[b]) + "fx").toRawUTF8(), (juce::String (busName[b]) + " Off/FX/On").toRawUTF8(), { "Mute", "FX", "Dry" }, 2, sx[b], 274, 22);
        }
        text (522, 268, "FX", 4); text (522, 290, "MUTE", 4);
        pMode = push ("smode", "S1-S4 Decay/Pitch", { "Decay", "Pitch" }, 0, 550, 100, 44, kBlk, 10);
        led (615, 100, 18, kBl, "smode", 0); led (615, 100, 18, kRd, "smode", 1); text (615, 62, "MODE", 4);
        a.display (X (520), X (118), X (664), X (142));
        oOut2 = jo ("out2", "Audio Out 2", 713, 100, "OUT 2", -38); oOut1 = jo ("out1", "Audio Out 1", 790, 100, "OUT 1", -38);
        pPress = k ("pressure", "Cabin Pressure (Dry/Wet)", 0.25f, 907, 95, 60, nullptr); text (897, 45, "CABIN PRESSURE", 4);
        iPress = ji ("presscv", "Pressure CV", 901, 195, "CV", -30);
        const float kx[4] = { 658, 695, 773, 810 }, ky[4] = { 178, 293, 178, 293 };
        for (int s = 0; s < 4; ++s)
            pS[s] = k (nm ("s", s + 1).toRawUTF8(), nm ("S", s + 1).toRawUTF8(), 0.5f, kx[s], ky[s], 60, nullptr);
        text (655, 230, "S1", 5); text (686, 248, "S2", 5); text (770, 230, "S3", 5); text (802, 248, "S4", 5);
        pDrive = k ("drive", "BD Drive", 0.2f, 50, 322, 30, nullptr); pBdTune = k ("bdtune", "BD Tune", 0.4f, 173, 322, 30, nullptr);
        pSdTune = k ("sdtune", "SD Tune", 0.45f, 290, 322, 30, nullptr); pCpTone = k ("cptone", "CP Tone", 0.5f, 408, 322, 30, nullptr);
        text (50, 290, "DRIVE", 4); text (173, 290, "TUNE", 4); text (290, 290, "TUNE", 4); text (408, 290, "TONE", 4);
        pAuxLvl = k ("auxlevel", "Aux In Level", 0.7f, 840, 232, 30, nullptr); text (840, 200, "AUX LEVEL", 3);
        pType = push ("fxtype", "FX Type", { "Hall", "Shimmer", "Room", "Plate", "Spring", "PingPong", "Tape Echo", "Chorus",
                                             "Gated", "Dark Spring", "Reverse", "Flanger", "Ring Mod", "Overdrive", "Compressor", "Freezer" },
                      0, 903, 290, 56, kBlk, 10);
        text (950, 290, "TYPE", 4);

        pBdTail = k ("bdtail", "BD Tail", 0.45f, 57, 408, 62, nullptr); text (60, 354, "BD TAIL", 5);
        iBdTail = ji ("bdtailcv", "BD Tail CV", 62, 518, "CV", 30);
        iSdTail = ji ("sdtailcv", "SD/CP Tail CV", 172, 392, "CV", 30);
        pSdTail = k ("sdtail", "SD/CP Tail", 0.4f, 160, 506, 62, nullptr); text (175, 354, "SD/CP TAIL", 5);
        pSpoil = k ("spoiler", "Spoiler", 0.1f, 296, 408, 62, nullptr); text (298, 354, "SPOILER", 5);
        iSpoil = ji ("spoilercv", "Spoiler CV", 268, 518, "CV", 30);
        text (408, 354, "THROTTLE", 5); text (382, 445, "LP", 5); text (597, 445, "HP", 5);
        pThr = k ("throttle", "Throttle (Filter)", 0.5f, 489, 443, 160, nullptr);
        iVcf = ji ("vcfcv", "VCF CV", 357, 516, "VCF CV", -30);
        text (628, 354, "FLAPS", 5); iReso = ji ("resocv", "Reso CV", 667, 392, "RESO CV", -30);
        pFlaps = k ("flaps", "Flaps (Resonance)", 0.15f, 663, 492, 60, nullptr);
        pVol = k ("volume", "Volume / Boost", 0.6f, 790, 408, 62, nullptr); text (795, 354, "VOLUME / BOOST", 4);
        iVca = ji ("vcacv", "VCA CV", 778, 516, "VCA CV", 30);
        iAux = ji ("auxin", "Aux In", 903, 420, "AUX IN", 34);
        pTap = btn ("tap", "Tap / Freeze", 903, 517, 56, kBlk); text (950, 517, "TAP", 4);
        pFever = k ("fever", "Cabin Fever", 0.5f, 908, 638, 60, nullptr); text (905, 570, "CABIN FEVER", 4);
        iFever = ji ("fevercv", "Fever CV", 902, 740, "CV", 30);

        const float ax[3] = { 80, 199, 319 };
        for (int v = 0; v < 3; ++v) iAcc[v] = ji (nm ("accent", v + 1).toRawUTF8(), nm ("Accent ", v + 1).toRawUTF8(), ax[v], 592, "ACC", -28);
        iVelA = ji ("velocity12", "Velocity S1/2", 440, 592, "VEL", -28); iVelB = ji ("velocity34", "Velocity S3/4", 798, 592, "VEL", -28);
        iClock = ji ("clock", "Clock In", 556, 592, "CLOCK", -28); iType = ji ("typecv", "FX Type CV", 681, 592, "FX CV", -28);
        static const char* const tid[kVoices] = { "bdtrig", "sdtrig", "cptrig", "s1trig", "s2trig", "s3trig", "s4trig" };
        static const char* const bid[kVoices] = { "bdbtn", "sdbtn", "cpbtn", "s1btn", "s2btn", "s3btn", "s4btn" };
        static const char* const vn[kVoices] = { "BD", "SD", "CP", "S1 CH", "S2 OH", "S3 RD", "S4 CY" };
        const float tx[kVoices] = { 47, 171, 290, 410, 529, 649, 770 }, bx[kVoices] = { 80, 200, 320, 438, 557, 678, 798 };
        for (int v = 0; v < kVoices; ++v)
        {
            iTrig[v] = ji (tid[v], (juce::String (vn[v]) + " Trigger").toRawUTF8(), tx[v], 665);
            pBtn[v] = btn (bid[v], (juce::String (vn[v]) + " Play").toRawUTF8(), bx[v], 731, 58, kCrm);
            text (bx[v] - 46.0f, 738, vn[v], 4);
        }
        reset();
    }

    void prepare (double s) override
    {
        Module::prepare (s);
        verb.prepare (s);
        for (auto& d : dl) d.prepare ((size_t) (1.6 * s) + 8);
        shift.prepare (s);
        reset();
    }
    void reset() override
    {
        for (auto& v : voice) v = {};
        verb.clear();
        for (auto& d : dl) d.clear();
        shift.clear();
        filt[0] = {}; filt[1] = {}; fxPh = 0.0; tapSince = 1 << 30; tapTime = 0.35; gateEnv = 0.0f; comp = 0.0f; lpEcho = 0.0f; shimmer = 0.0f; revPos = 0;
        clk = {}; tapEdge = {}; lastMode = -1; hold[0] = hold[1] = 0.0f; holdPh = 0.0;
        for (auto& e : trigEdge) e = {};
        for (auto& e : btnEdge) e = {};
    }
    juce::String displayText() const override
    {
        static const char* const names[16] = { "HALL", "SHIMMER", "ROOM", "PLATE", "SPRING", "PINGPONG", "TAPE", "CHORUS",
                                               "GATED", "SPRING 2", "REVERSE", "FLANGER", "RING", "DRIVE", "COMP", "FREEZE" };
        return names[shownFx.load() & 15];
    }
    juce::String getExtraState() const override
    {
        juce::String s;
        for (int i = 0; i < 4; ++i) s << decayS[i] << " " << pitchS[i] << " ";
        return s.trim();
    }
    void setExtraState (const juce::String& state) override
    {
        const auto t = juce::StringArray::fromTokens (state, " ", "");
        if (t.size() < 8) return;
        for (int i = 0; i < 4; ++i) { decayS[i] = t[2 * i].getFloatValue(); pitchS[i] = t[2 * i + 1].getFloatValue(); }
        lastMode = -1;
    }

    void process (int n) override
    {
        if (dl[0].d.empty()) prepare (sampleRate);
        const float sr = (float) sampleRate;
        const int mode = sel (pMode);
        if (mode != lastMode)
        {
            if (lastMode >= 0)
                for (int s = 0; s < 4; ++s) setParamNow (pS[s], mode == 0 ? decayS[s] : pitchS[s]);
            lastMode = mode;
        }
        else
            for (int s = 0; s < 4; ++s) (mode == 0 ? decayS[s] : pitchS[s]) = p (pS[s]);

        for (int i = 0; i < n; ++i)
        {
            const bool clock = clk.rising (sig (iClock, i));
            for (int v = 0; v < kVoices; ++v)
            {
                const bool fromJack = trigEdge[v].rising (sig (iTrig[v], i));
                const bool held = p (pBtn[v]) > 0.5f;
                const bool fromButton = btnEdge[v].rising (held ? 1.0f : 0.0f);
                if (fromJack || fromButton || (held && clock)) strike (v, i);
            }

            float drum[kVoices];
            synth (drum, i, sr);
            float b[5] = { drum[kBd], drum[kSd], drum[kCp], drum[kS1] + drum[kS2], drum[kS3] + drum[kS4] };

            float dryMix = 0.0f, send = 0.0f;
            for (int c = 0; c < 5; ++c)
            {
                const float y = b[c] * p (pLvl[c]) * 1.2f;
                const bool single = isConnected (oBus[c]);      // Einzelausgang nimmt den Kanal aus der Summe
                out (oBus[c])[i] = sat (y);
                const int s = sel (pSw[c]);
                if (single || s == 0) continue;
                if (s == 1) send += y; else dryMix += y;
            }
            dryMix += sig (iAux, i) * p (pAuxLvl);

            float wl = 0.0f, wr = 0.0f;
            effect (send, i, sr, wl, wr);
            const float wet = clampv (p (pPress) + sig (iPress, i), 0.0f, 1.0f);
            float y[2] = { dryMix + send * (1.0f - wet) + wl * wet, dryMix + send * (1.0f - wet) + wr * wet };

            const float t = clampv (p (pThr) + sig (iVcf, i) * 0.5f, 0.0f, 1.0f);
            const float res = clampv (p (pFlaps) + sig (iReso, i), 0.0f, 1.0f);
            const float vol = p (pVol), vca = isConnected (iVca) ? clampv (sig (iVca, i), 0.0f, 1.0f) : 1.0f;
            const float boost = 1.0f + std::max (0.0f, vol - 0.65f) * 8.0f;
            for (int c = 0; c < 2; ++c)
            {
                float lp, bp, hp;
                const bool low = t < 0.5f;
                const float fc = low ? 30.0f * std::exp2 (t * 2.0f * 9.4f) : 20.0f * std::exp2 ((t - 0.5f) * 2.0f * 8.6f);
                filt[c].process (y[c], std::min (fc, 0.45f * sr), 0.7f + res * res * 9.0f, sampleRate, lp, bp, hp);
                const bool open = std::abs (t - 0.5f) < 0.02f;
                float v = open ? y[c] : (low ? lp : hp);
                v = std::tanh (v * boost) / std::min (boost, 1.6f);
                y[c] = sat (v * vol * 1.4f * vca);
            }
            out (oOut1)[i] = y[0];
            out (oOut2)[i] = y[1];
        }
        shownFx.store (fxNow);
    }

private:
    struct Voice { float env = 0.0f, env2 = 0.0f, amp = 1.0f, ph = 0.0f, ph2 = 0.0f, lp = 0.0f, hp = 0.0f, t = 10.0f; float m[6] = {}; };


    void strike (int v, int i)
    {
        float amp = 0.85f;
        const int accIn = v < 3 ? iAcc[v] : (v < 5 ? iVelA : iVelB);
        if (isConnected (accIn)) amp = 0.25f + 0.9f * clampv (sig (accIn, i), 0.0f, 1.0f);
        Voice& x = voice[v];
        x.env = 1.0f; x.env2 = 1.0f; x.amp = amp; x.t = 0.0f;
        if (v == kBd) x.ph = 0.0f;
        if (v == kS1) voice[kS2].env *= 0.02f;      // Hi-Hat-Choke
        if (v == kS2) voice[kS1].env *= 0.02f;
    }

    void synth (float (&d)[kVoices], int i, float sr)
    {
        const float spoil = clampv (p (pSpoil) + sig (iSpoil, i), 0.0f, 1.0f);
        holdPh += std::exp2 (-spoil * 4.0f) * 0.999f;
        const float white = noise.next();
        if (holdPh >= 1.0) { holdPh -= 1.0; hold[0] = white; }
        const float ns = hold[0];
        const float bdTail = clampv (p (pBdTail) + sig (iBdTail, i), 0.0f, 1.0f), sdTail = clampv (p (pSdTail) + sig (iSdTail, i), 0.0f, 1.0f);
        const float dt = 1.0f / sr;

        {   // Bassdrum
            Voice& v = voice[kBd];
            const float base = 35.0f + 65.0f * p (pBdTune);
            const float f = base * (1.0f + 5.0f * v.env2 * v.env2);
            v.ph += f * dt; v.ph -= std::floor (v.ph);
            const float drive = 1.0f + p (pDrive) * 8.0f;
            d[kBd] = std::tanh ((sine (v.ph) + ns * 0.05f * v.env2) * drive) / std::tanh (std::min (drive, 2.0f)) * v.env * v.amp * 0.9f;
            v.env *= decayCoef (0.08f + bdTail * bdTail * 2.2f, sampleRate);
            v.env2 *= decayCoef (0.06f, sampleRate);
        }
        {   // Snare
            Voice& v = voice[kSd];
            const float f = 140.0f + 160.0f * p (pSdTune);
            v.ph += f * (1.0f + v.env2) * dt; v.ph -= std::floor (v.ph);
            v.ph2 += f * 1.78f * dt; v.ph2 -= std::floor (v.ph2);
            v.lp += 0.25f * (ns - v.lp);
            d[kSd] = ((sine (v.ph) + 0.6f * sine (v.ph2)) * 0.5f * v.env2 + (ns - v.lp) * 0.7f * v.env) * v.amp;
            v.env *= decayCoef (0.05f + sdTail * sdTail * 0.9f, sampleRate);
            v.env2 *= decayCoef (0.09f, sampleRate);
        }
        {   // Handclap: drei kurze Stoesse und Ausklang
            Voice& v = voice[kCp];
            const float burst = v.t < 0.03f ? std::exp (-std::fmod (v.t, 0.01f) * 400.0f) : v.env;
            float lp, bp, hp;
            clapF.process (ns, 600.0f + 1800.0f * p (pCpTone), 2.0f, sampleRate, lp, bp, hp);
            d[kCp] = v.t < 2.0f ? bp * burst * v.amp * 1.4f : 0.0f;
            if (v.t >= 0.03f) v.env *= decayCoef (0.06f + sdTail * sdTail * 0.8f, sampleRate);
            v.t += dt;
        }
        static const float metal[6] = { 205.3f, 304.4f, 369.6f, 522.7f, 800.0f, 540.0f };
        static const float base[4] = { 1.6f, 1.6f, 1.15f, 0.85f };
        static const float len[4] = { 0.08f, 0.6f, 1.6f, 2.4f };
        static const float hpf[4] = { 0.55f, 0.5f, 0.3f, 0.2f };
        static const float noiseMix[4] = { 0.3f, 0.3f, 0.12f, 0.8f };
        for (int s = 0; s < 4; ++s)
        {
            Voice& v = voice[kS1 + s];
            d[kS1 + s] = 0.0f;
            if (v.env < 1.0e-4f) continue;
            const float tune = base[s] * std::exp2 ((pitchS[s] - 0.5f) * 2.0f);
            float m = 0.0f;
            for (int o = 0; o < 6; ++o)
            {
                v.m[o] += metal[o] * tune * dt; v.m[o] -= std::floor (v.m[o]);
                m += v.m[o] < 0.5f ? 1.0f : -1.0f;
            }
            m = m / 6.0f * (1.0f - noiseMix[s]) + white * noiseMix[s] * 0.7f;
            v.lp += hpf[s] * (m - v.lp);
            d[kS1 + s] = (m - v.lp) * v.env * v.amp * 1.3f;
            v.env *= decayCoef (len[s] * std::exp2 ((decayS[s] - 0.5f) * 3.0f), sampleRate);
        }
    }

    void effect (float x, int i, float sr, float& l, float& r)
    {
        const int type = clampv (sel (pType) + (int) std::lround (sig (iType, i) * 8.0f), 0, 15);
        fxNow = type;
        const float fever = clampv (p (pFever) + sig (iFever, i), 0.0f, 1.0f);
        const bool tapHeld = p (pTap) > 0.5f;
        if (tapEdge.rising (tapHeld ? 1.0f : 0.0f))
        {
            if (tapSince > (int) (0.1f * sr) && tapSince < (int) (1.5f * sr)) tapTime = (double) tapSince / sr;
            tapSince = 0;
        }
        if (tapSince < (1 << 30)) ++tapSince;
        fxPh += 1.0 / sr;
        if (fxPh >= 1000.0) fxPh = 0.0;
        const float t = (float) fxPh;
        l = r = 0.0f;
        switch (type)
        {
            case 0: verb.process (x, x, 0.8f, 0.5f + fever * 8.0f, 0.2f, 0.3f, 0.2f, false, l, r); break;
            case 1:
            {
                verb.process (x + shimmer, x + shimmer, 0.8f, 1.0f + fever * 7.0f, 0.3f, 0.25f, 0.2f, false, l, r);
                shimmer = 0.3f * fever * sat (shift.process (0.5f * (l + r), 2.0f, sampleRate));
                break;
            }
            case 2: verb.process (x, x, 0.3f, 0.15f + fever * 1.2f, 0.2f, 0.4f, 0.1f, false, l, r); break;
            case 3: verb.process (x, x, 0.55f, 0.3f + fever * 4.0f, 0.3f, 0.1f, 0.3f, false, l, r); break;
            case 4: case 9:
            {
                const float d0 = dl[0].read (0.033f * sr), d1 = dl[1].read (0.041f * sr);
                const float fb = 0.5f + fever * 0.45f;
                lpEcho += (type == 4 ? 0.4f : 0.12f) * (d0 - lpEcho);
                dl[0].write (sat (x + d1 * fb));
                dl[1].write (sat (lpEcho * fb));
                l = d0 + 0.5f * d1; r = d1 + 0.5f * d0;
                break;
            }
            case 5:
            {
                const float time = (float) clampv (tapTime, 0.02, 1.5) * sr;
                const float a = dl[0].read (time), b = dl[1].read (time);
                dl[0].write (sat (x + b * fever * 0.92f));
                dl[1].write (a);
                l = a; r = b;
                break;
            }
            case 6:
            {
                const float time = (float) clampv (tapTime, 0.02, 1.5) * sr * (1.0f + 0.004f * std::sin (kTwoPi * 0.8f * t));
                const float a = dl[0].read (time);
                lpEcho += 0.3f * (a - lpEcho);
                dl[0].write (std::tanh (x + lpEcho * fever * 1.05f));
                l = r = lpEcho;
                break;
            }
            case 7: case 11:
            {
                dl[0].write (x + (type == 11 ? dl[1].read (1.0f) * fever * 0.85f : 0.0f));
                const float base = type == 7 ? 0.018f : 0.003f, depth = type == 7 ? 0.006f * (0.3f + fever) : 0.0025f;
                const float a = dl[0].read ((base + depth * std::sin (kTwoPi * 0.6f * t)) * sr);
                const float b = dl[0].read ((base + depth * std::cos (kTwoPi * 0.6f * t)) * sr);
                if (type == 11) dl[1].write (a);
                l = 0.7f * (x + a); r = 0.7f * (x + b);
                break;
            }
            case 8:
            {
                gateEnv = std::abs (x) > 0.08f ? 1.0f : std::max (0.0f, gateEnv - 1.0f / ((0.08f + fever * 0.5f) * sr));
                verb.process (x, x, 0.6f, 6.0f, 0.3f, 0.2f, 0.1f, false, l, r);
                const float g = gateEnv > 0.01f ? 1.0f : 0.0f;
                l *= g; r *= g;
                break;
            }
            case 10:
            {
                const float win = (float) clampv (tapTime, 0.1, 0.7) * sr;
                dl[0].write (x);
                revPos = revPos + 1 >= (int) win ? 0 : revPos + 1;
                const float fade = std::sin (kPi * (float) revPos / win);
                const float back = dl[0].read (2.0f * (float) revPos + 2.0f) * fade;
                verb.process (back, back, 0.5f, 0.4f + fever * 3.0f, 0.2f, 0.3f, 0.1f, false, l, r);
                l = 0.6f * (l + back); r = 0.6f * (r + back);
                break;
            }
            case 12: l = r = x * std::sin (kTwoPi * (float) std::fmod (fxPh * (40.0 + 900.0 * fever), 1.0)) * 1.4f; break;
            case 13: l = r = std::tanh (x * (2.0f + fever * 20.0f)) * 0.7f; break;
            case 14:
            {
                comp += (std::abs (x) > comp ? 0.05f : 0.0006f) * (std::abs (x) - comp);
                l = r = sat (x * (1.0f + fever * 5.0f) / (1.0f + comp * fever * 12.0f));
                break;
            }
            default:
            {
                // Looper: laeuft die Schleife weiter, solange TAP gehalten wird
                const float len = (float) clampv (tapTime * (0.25 + fever), 0.02, 1.5) * sr;
                const float a = dl[0].read (len);
                dl[0].write (tapHeld ? a : x);
                l = r = tapHeld ? a : x;
                break;
            }
        }
    }

    int oBus[5], pLvl[5], pSw[5], pMode, oOut1, oOut2, pPress, iPress, pS[4], pDrive, pBdTune, pSdTune, pCpTone, pAuxLvl, pType,
        pBdTail, iBdTail, iSdTail, pSdTail, pSpoil, iSpoil, pThr, iVcf, iReso, pFlaps, pVol, iVca, iAux, pTap, pFever, iFever,
        iAcc[3], iVelA, iVelB, iClock, iType, iTrig[kVoices], pBtn[kVoices];
    Voice voice[kVoices];
    float decayS[4] = { 0.5f, 0.5f, 0.5f, 0.5f }, pitchS[4] = { 0.5f, 0.5f, 0.5f, 0.5f };
    Fdn verb;
    Line dl[2];
    Shifter shift;
    Svf filt[2], clapF;
    Noise noise;
    EdgeDetector clk, tapEdge, trigEdge[kVoices], btnEdge[kVoices];
    double fxPh = 0.0, tapTime = 0.35, holdPh = 0.0;
    float gateEnv = 0.0f, comp = 0.0f, lpEcho = 0.0f, shimmer = 0.0f, hold[2] = {};
    int tapSince = 1 << 30, revPos = 0, lastMode = -1, fxNow = 0;
    std::atomic<int> shownFx { 0 };
};

// ================================================================ Semi-modularer Synth mit drei VCOs
class Knirps : public Panel
{
public:
    Knirps() : Panel ("x_knirps_synth", 1090, 464, 3)
    {
        face (0xff1b2130, 0xff0f131d, true);
        text (90, 12, "DUAL LFO", 5); text (250, 12, "TRIPLE VCO", 5); text (620, 12, "24dB VCF", 5); text (752, 12, "VCA", 5); text (925, 12, "DUAL ADSR", 5);
        for (float x : { 200.0f, 573.0f, 732.0f, 878.0f }) line (x, 4, x, 460);
         tint (975, 446, "KRAFTKNIRPS", 11, kWht);

        // Multiples
        static const float my[7] = { 58, 112, 166, 221, 277, 331, 389 };
        iMa = ji ("mult1in", "Multiple 1 In", 27, my[0]);
        oMa[0] = jo ("mult1a", "Multiple 1 A", 27, my[1]); oMa[1] = jo ("mult1b", "Multiple 1 B", 27, my[2]);
        iMb = ji ("mult2in", "Multiple 2 In", 27, my[3]);
        oMb[0] = jo ("mult2a", "Multiple 2 A", 27, my[4]); oMb[1] = jo ("mult2b", "Multiple 2 B", 27, my[5]); oMb[2] = jo ("mult2c", "Multiple 2 C", 27, my[6]);
        line (27, 70, 27, 154); line (27, 233, 27, 377);

        auto kb = [this] (const char* id, const char* name, float def, float x, float y, const char* l, float d = 40.0f)
        { const int i = k (id, name, def, x, y, d, nullptr); text (x, y + d * 0.5f + 12.0f, l, 4); return i; };
        auto in_ = [this] (const char* id, const char* name, float x, float y, const char* l) { return ji (id, name, x, y, l, 24); };
        auto out_ = [this] (const char* id, const char* name, float x, float y, const char* l) { return jo (id, name, x, y, l, 24); };

        pW1 = sw ("lfo1wave", "LFO 1 Wave", { "Saw Down", "Triangle", "Square" }, 1, 70, 52, 16); text (70, 80, "WAVE 1", 4);
        pR1 = kb ("lfo1rate", "LFO 1 Rate", 0.45f, 135, 43, "RATE 1");
        iL1 = in_ ("lfo1cv", "LFO 1 CV", 70, 110, "CV1"); pL1 = kb ("lfo1amt", "LFO 1 CV Amount", 0.0f, 135, 130, "CV1");
        oL1 = out_ ("lfo1", "LFO 1 Out", 70, 166, "OUT1");
        iRst1 = in_ ("reset1", "LFO 1 Reset", 70, 221, "RESET1"); iRst2 = in_ ("reset2", "LFO 2 Reset", 148, 221, "RESET2");
        led (110, 195, 9, kRd, "@l1", 1); led (110, 251, 9, kRd, "@l2", 1);
        pW2 = sw ("lfo2wave", "LFO 2 Wave", { "Saw Up", "Triangle", "S&H" }, 1, 68, 268, 16); text (68, 296, "WAVE 2", 4);
        pR2 = kb ("lfo2rate", "LFO 2 Rate", 0.55f, 135, 300, "RATE 2");
        iL2 = in_ ("lfo2cv", "LFO 2 CV", 70, 331, "CV2"); pL2 = kb ("lfo2amt", "LFO 2 CV Amount", 0.0f, 135, 390, "CV2");
        oL2 = out_ ("lfo2", "LFO 2 Out", 70, 389, "OUT2");

        iKey = in_ ("cv1", "Key CV (CV1)", 222, 54, "CV1"); iCv2 = in_ ("cv2", "CV2 (VCO 2)", 222, 108, "CV2"); iCv3 = in_ ("cv3", "CV3 (VCO 3)", 222, 164, "CV3");
        iSync = in_ ("syncin", "Sync In", 222, 221, "SYNC IN"); iCv4 = in_ ("cv4", "CV4", 222, 279, "CV4"); iCv5 = in_ ("cv5", "CV5", 222, 336, "CV5");
        iCv6 = in_ ("cv6", "CV6", 222, 394, "CV6");
        static const char* const oid[3] = { "oct1", "oct2", "oct3" };
        static const float wy[3] = { 55, 108, 164 };
        for (int o = 0; o < 3; ++o)
        {
            pOct[o] = sw (oid[o], nm ("Octave ", o + 1).toRawUTF8(), o == 2 ? juce::StringArray { "32'", "16'", "8'" } : juce::StringArray { "16'", "8'", "4'" }, 1, 278, wy[o], 16);
            text (278, wy[o] + 27.0f, nm ("OCTAVE", o + 1).toRawUTF8(), 3);
            pWave[o] = sw (nm ("wave", o + 1).toRawUTF8(), nm ("Wave ", o + 1).toRawUTF8(), { "Triangle", "Pulse", "Saw" }, 2, 437, wy[o], 16);
            text (437, wy[o] + 27.0f, nm ("WAVE", o + 1).toRawUTF8(), 3);
        }
        pSyncSw = sw ("syncsw", "Sync Slaves", { "1+2", "Off", "1" }, 1, 278, 222, 16); text (278, 249, "SYNC", 3);
        pS4 = sw ("cv4dest", "CV4 Destination", { "PW1", "OSC1" }, 0, 278, 281, 12); text (278, 302, "CV4", 3);
        pS5 = sw ("cv5dest", "CV5 Destination", { "PW2", "OSC2" }, 0, 278, 337, 12); text (278, 358, "CV5", 3);
        pS6 = sw ("cv6dest", "CV6 Destination", { "ALL", "OSC3" }, 0, 278, 394, 12); text (278, 415, "CV6", 3);
        pTune = kb ("tune", "Tune", 0.5f, 352, 43, "TUNE");
        pInt2 = kb ("interval2", "Interval 2", 0.52f, 352, 130, "INTERVAL2");
        pInt3 = kb ("interval3", "Interval 3", 0.5f, 352, 215, "INTERVAL3");
        pA45 = kb ("cv45", "CV4+5 Amount", 0.0f, 352, 305, "CV4+5");
        pA6 = kb ("cv6amt", "CV6 Amount", 0.0f, 352, 390, "CV6");
        pLv[0] = kb ("level1", "Level 1", 0.7f, 520, 43, "LEVEL1"); pLv[1] = kb ("level2", "Level 2", 0.6f, 520, 130, "LEVEL2");
        pLv[2] = kb ("level3", "Level 3", 0.4f, 520, 215, "LEVEL3"); pNoise = kb ("noise", "Noise", 0.0f, 520, 305, "NOISE");
        oRing = out_ ("ring", "Ring Out", 437, 224, "RING OUT");
        oO[0] = out_ ("vco1", "VCO 1 Out", 437, 279, "OUT1"); oO[1] = out_ ("vco2", "VCO 2 Out", 437, 337, "OUT2"); oO[2] = out_ ("vco3", "VCO 3 Out", 437, 394, "OUT3");
        oMix = out_ ("mixout", "Mixer Out", 517, 394, "MIX OUT");

        iF1 = in_ ("vcfin1", "VCF In 1", 601, 54, "IN1"); iF2 = in_ ("vcfin2", "VCF In 2", 601, 112, "IN2");
        iFc = in_ ("cvcut", "CV Cutoff", 601, 168, "CV CUT"); iKt = in_ ("cvkey", "CV Key", 601, 225, "CV2");
        pKey = k ("keyamt", "Key Tracking", 0.3f, 601, 279, 22, nullptr); text (601, 299, "KEY", 3);
        iEmp = in_ ("cvemp", "CV Emphasis", 601, 337, "CV EMP"); oF = out_ ("vcfout", "VCF Out", 601, 394, "OUT");
        pIn1 = kb ("vcfin1lvl", "VCF In 1 (Feedback)", 0.0f, 684, 45, "IN1"); pCutCv = kb ("cvcutamt", "Envelope Amount", 0.55f, 684, 130, "CV CUT");
        pCut = kb ("cutoff", "Cutoff", 0.35f, 684, 215, "CUTOFF"); pEmpCv = kb ("cvempamt", "CV Emphasis Amount", 0.0f, 684, 300, "CV EMP");
        pEmp = kb ("emphasis", "Emphasis", 0.35f, 684, 390, "EMPHASIS");

        iA[0] = in_ ("vcain1", "VCA In 1", 755, 54, "IN1"); iA[1] = in_ ("vcain2", "VCA In 2", 755, 112, "IN2"); iA[2] = in_ ("vcain3", "VCA In 3", 755, 168, "IN3");
        iAc1 = in_ ("vcacv1", "VCA CV1", 755, 225, "CV1"); iAc2 = in_ ("vcacv2", "VCA CV2", 755, 281, "CV2");
        oA1 = out_ ("out1", "Audio Out 1", 755, 337, "OUT1"); oA2 = out_ ("out2", "Audio Out 2", 755, 394, "OUT2");
        pAin = kb ("vcainlvl", "VCA In 1 Level", 0.7f, 832, 45, "IN"); pGain = kb ("gain", "Gain", 0.0f, 832, 130, "GAIN");
        pC1 = kb ("vcacv1amt", "VCA CV1 Amount", 0.8f, 832, 215, "CV1"); pC2 = kb ("vcacv2amt", "VCA CV2 Amount", 0.0f, 832, 300, "CV2");
        pO2 = kb ("out2lvl", "Out 2 Level", 0.7f, 832, 390, "OUT2");

        pLin = sw ("linear", "Linear Envelope", { "2", "Exp", "1" }, 1, 903, 57, 16); text (903, 34, "1   2", 3); text (903, 85, "LINEAR", 3);
        iG1 = in_ ("gate1", "Gate 1", 903, 116, "GATE1"); iG2 = in_ ("gate2", "Gate 2", 903, 168, "GATE2");
        oE1[0] = out_ ("env1", "Env 1 Out A", 903, 225, "OUT1"); oE1[1] = out_ ("env1b", "Env 1 Out B", 903, 279, "OUT1");
        oE2[0] = out_ ("env2", "Env 2 Out A", 903, 337, "OUT2"); oE2[1] = out_ ("env2b", "Env 2 Out B", 903, 394, "OUT2");
        static const char* const en[5] = { "ATTACK", "HOLD", "DECAY", "SUSTAIN", "RELEASE" };
        static const char* const eid[2][5] = { { "a1", "h1", "d1", "s1", "r1" }, { "a2", "h2", "d2", "s2", "r2" } };
        static const float ey[5] = { 46, 130, 217, 302, 388 }, def[2][5] = { { 0.05f, 0.1f, 0.4f, 0.35f, 0.3f }, { 0.02f, 0.0f, 0.4f, 0.8f, 0.25f } };
        for (int e = 0; e < 2; ++e)
            for (int j = 0; j < 5; ++j)
                pE[e][j] = kb (eid[e][j], (juce::String (en[j]) + " " + juce::String (e + 1)).toRawUTF8(), def[e][j], e == 0 ? 972.0f : 1048.0f, ey[j],
                               (juce::String (en[j]) + juce::String (e + 1)).toRawUTF8(), 36);
        reset();
    }
    void reset() override
    {
        for (auto& v : vco) v.reset();
        env[0] = {}; env[1] = {}; midi.reset(); ladder.reset();
        lfoPh[0] = lfoPh[1] = 0.0; lfoV[0] = lfoV[1] = 0.0f; sh = 0.0f; fbk = 0.0f; rst[0] = {}; rst[1] = {}; syncE = {};
    }
    int panelState (const juce::String& key) const override
    {
        if (key == "@l1") return shownL[0].load();
        if (key == "@l2") return shownL[1].load();
        return -1;
    }
    void process (int n) override
    {
        const float sr = (float) sampleRate;
        std::array<MidiEv, 64> events;
        const int numEv = collectMidi (ctx, n, events);
        int ev = 0;
        for (int i = 0; i < n; ++i)
        {
            while (ev < numEv && events[(size_t) ev].pos <= i) midi.handle (events[(size_t) ev++]);
            out (oMa[0])[i] = out (oMa[1])[i] = sig (iMa, i);
            out (oMb[0])[i] = out (oMb[1])[i] = out (oMb[2])[i] = sig (iMb, i);

            // LFOs: ohne Kabel moduliert einer die Geschwindigkeit des anderen
            const float prev[2] = { lfoV[0], lfoV[1] };
            const float cvL[2] = { sig (iL1, i, prev[1]) * p (pL1), sig (iL2, i, prev[0]) * p (pL2) };
            for (int l = 0; l < 2; ++l)
            {
                const float hz = 0.05f * std::exp2 (p (l == 0 ? pR1 : pR2) * 10.0f + cvL[l] * 3.0f);
                if (rst[l].rising (sig (l == 0 ? iRst1 : iRst2, i))) lfoPh[l] = 0.0;
                lfoPh[l] += std::min (hz, 2000.0f) / sr;
                if (lfoPh[l] >= 1.0) { lfoPh[l] -= std::floor (lfoPh[l]); if (l == 1) sh = noise.next(); }
                const float ph = (float) lfoPh[l];
                const int w = sel (l == 0 ? pW1 : pW2);
                const float tri = 1.0f - 4.0f * std::abs (ph - 0.5f);
                lfoV[l] = w == 1 ? tri : (l == 0 ? (w == 0 ? 1.0f - 2.0f * ph : (ph < 0.5f ? 1.0f : -1.0f)) : (w == 0 ? 2.0f * ph - 1.0f : sh));
            }
            out (oL1)[i] = lfoV[0];
            out (oL2)[i] = lfoV[1];

            // Huellkurven (mit Haltephase nach dem Anstieg)
            const float midiGate = midi.gate ? 1.0f : 0.0f;
            const float g1 = sig (iG1, i, midiGate), g2 = sig (iG2, i, g1);
            const float e1 = envelope (0, g1, sr), e2 = envelope (1, g2, sr);
            out (oE1[0])[i] = out (oE1[1])[i] = e1;
            out (oE2[0])[i] = out (oE2[1])[i] = e2;

            // VCOs
            const float key = sig (iKey, i, (float) (midi.note - 60) / 12.0f + midi.bend / 6.0f);
            const float m4 = sig (iCv4, i, lfoV[1]) * p (pA45), m5 = sig (iCv5, i, lfoV[1]) * p (pA45);
            const float m6 = sig (iCv6, i, lfoV[0]) * p (pA6) * 0.5f;
            const bool all = sel (pS6) == 0, d4 = sel (pS4) == 1, d5 = sel (pS5) == 1;
            float pitch[3];
            const float tune = (p (pTune) - 0.5f) * 2.0f;
            pitch[0] = key + tune + (float) (sel (pOct[0]) - 1) + (d4 ? m4 : 0.0f) + (all ? m6 : 0.0f);
            pitch[1] = key + tune + (float) (sel (pOct[1]) - 1) + (p (pInt2) - 0.5f) * 2.0f + sig (iCv2, i) + (d5 ? m5 : 0.0f) + (all ? m6 : 0.0f);
            pitch[2] = key + tune + (float) (sel (pOct[2]) - 2) + (p (pInt3) - 0.5f) * 2.0f + sig (iCv3, i) + m6;
            const float pw[3] = { 0.5f + (d4 ? 0.0f : m4 * 0.45f), 0.5f + (d5 ? 0.0f : m5 * 0.45f), 0.5f };

            const bool extSync = isConnected (iSync);
            const bool extFire = extSync && syncE.rising (sig (iSync, i));
            const int slaves = sel (pSyncSw);   // 0 beide, 1 aus, 2 nur VCO 1
            float osc[3];
            auto run = [&] (int o, bool reset_)
            {
                float s, t, saw, pulse;
                vco[o].tick ((double) kC4Hz * std::exp2 (clampv (pitch[o], -8.0f, 7.0f)), sampleRate, pw[o], reset_, s, t, saw, pulse);
                const int w = sel (pWave[o]);
                osc[o] = w == 0 ? t : (w == 1 ? pulse : saw);
                out (oO[o])[i] = osc[o];
            };
            run (2, false);
            const bool master = extSync ? extFire : vco[2].wrapped;
            run (0, slaves != 1 && master);
            run (1, slaves == 0 && master);
            const float ring = osc[0] * osc[1];
            out (oRing)[i] = ring;
            const float mix = 0.5f * (osc[0] * p (pLv[0]) + osc[1] * p (pLv[1]) + osc[2] * p (pLv[2]) + noise.next() * p (pNoise));
            out (oMix)[i] = mix;

            // Filter: In 1 ist ohne Kabel mit dem eigenen Ausgang verbunden
            const float in1 = sig (iF1, i, fbk) * p (pIn1) * (isConnected (iF1) ? 1.0f : 0.8f);
            const float x = sig (iF2, i, mix) + in1;
            const float oct = p (pCut) * 10.0f + sig (iFc, i, e1) * p (pCutCv) * 6.0f + sig (iKt, i, key) * p (pKey);
            const float fc = clampv (20.0f * std::exp2 (oct), 15.0f, 18000.0f);
            const float res = clampv (p (pEmp) * 1.15f + sig (iEmp, i) * p (pEmpCv), 0.0f, 1.15f);
            const float f = ladder.process (x, fc, res, 1.1f, sampleRate);
            fbk = f;
            out (oF)[i] = sat (f * 1.6f);

            // VCA
            const float sum = sig (iA[0], i, sat (f * 1.6f)) * p (pAin) + sig (iA[1], i) + sig (iA[2], i);
            const float c1 = sig (iAc1, i, e2);
            float amp = c1 * p (pC1) + std::max (0.0f, p (pGain) - 0.5f) * 2.0f;
            if (c1 > 0.001f) amp += sig (iAc2, i, lfoV[1]) * p (pC2) * 0.5f;
            amp = clampv (amp, 0.0f, 1.3f);
            const float y = sat (sum * amp);
            out (oA1)[i] = y;
            out (oA2)[i] = y * p (pO2);
        }
        shownL[0].store (lfoV[0] > 0.0f); shownL[1].store (lfoV[1] > 0.0f);
    }

private:
    struct Env { float v = 0.0f; int stage = 0; int hold = 0; bool gate = false; };
    float envelope (int e, float gateIn, float sr)
    {
        Env& s = env[e];
        const bool g = gateIn > 0.5f;
        if (g && ! s.gate) s.stage = 1;
        else if (! g && s.gate) s.stage = 5;
        s.gate = g;
        const bool lin = sel (pLin) == (e == 0 ? 2 : 0);
        auto time = [this, e] (int j) { const float x = p (pE[e][j]); return 0.001f + x * x * x * 8.0f; };
        const float sus = p (pE[e][3]);
        switch (s.stage)
        {
            case 1:
                if (lin) s.v += 1.0f / (time (0) * sr);
                else s.v += (1.25f - s.v) * (1.0f - std::exp (-1.6f / (time (0) * sr)));
                if (s.v >= 1.0f) { s.v = 1.0f; s.stage = 2; s.hold = (int) (p (pE[e][1]) * p (pE[e][1]) * 3.0f * sr); }
                break;
            case 2: if (--s.hold <= 0) s.stage = 3; break;
            case 3:
                if (lin) s.v = std::max (sus, s.v - 1.0f / (time (2) * sr));
                else s.v += (sus - s.v) * (1.0f - decayCoef (time (2), sampleRate));
                if (std::abs (s.v - sus) < 1.0e-4f) s.stage = 4;
                break;
            case 4: s.v = sus; break;
            case 5:
                if (lin) s.v = std::max (0.0f, s.v - 1.0f / (time (4) * sr));
                else s.v *= decayCoef (time (4), sampleRate);
                if (s.v < 1.0e-4f) { s.v = 0.0f; s.stage = 0; }
                break;
            default: break;
        }
        return s.v;
    }

    int iMa, iMb, oMa[2], oMb[3], pW1, pR1, iL1, pL1, oL1, iRst1, iRst2, pW2, pR2, iL2, pL2, oL2,
        iKey, iCv2, iCv3, iSync, iCv4, iCv5, iCv6, pOct[3], pWave[3], pSyncSw, pS4, pS5, pS6, pTune, pInt2, pInt3, pA45, pA6, pLv[3], pNoise,
        oRing, oO[3], oMix, iF1, iF2, iFc, iKt, pKey, iEmp, oF, pIn1, pCutCv, pCut, pEmpCv, pEmp,
        iA[3], iAc1, iAc2, oA1, oA2, pAin, pGain, pC1, pC2, pO2, pLin, iG1, iG2, oE1[2], oE2[2], pE[2][5];
    Vco vco[3];
    Env env[2];
    MonoMidi midi;
    Ladder ladder;
    Noise noise;
    EdgeDetector rst[2], syncE;
    double lfoPh[2] = {};
    float lfoV[2] = {}, sh = 0.0f, fbk = 0.0f;
    std::atomic<int> shownL[2] { { 0 }, { 0 } };
};

// ================================================================ Entladungs-Synth
class Spark : public Panel
{
public:
    Spark() : Panel ("x_spark_voice", 435, 696, 3)
    {
        face (0xff1d1e22, 0xff101115, true);
        tint (218, 18, "SPARK VOICE", 14, kWht); text (218, 44, "DISCHARGE SYNTHESIZER", 4);
        a.display (X (112), X (70), X (330), X (134));
        pTrigMode = rot ("trigmode", "Trigger Mode", { "Trigger", "Gate", "Loop", "Oscillate", "On/Off" }, 0, 56, 105, 34, kBlk); text (56, 72, "TRIG MODE", 3);
        pAccMode = rot ("accmode", "Accent Mode", { "Accent", "Duck", "Starve", "CV Freeze", "Jump", "Reverse", "Burst" }, 0, 384, 105, 34, kBlk); text (384, 72, "ACC MODE", 3);
        static const char* const bank[7] = { "BASS", "LEAD", "PLUCK", "DRUM", "METAL", "STATIC", "SPARK" };
        for (int b = 0; b < 7; ++b) text (90.0f + 44.0f * (float) b, 150, bank[b], 3);
        pBank = rot ("bank", "Bank", { "Bass", "Lead", "Pluck", "Drum", "Metal", "Static", "Spark" }, 0, 40, 180, 44, kBlk); text (40, 212, "BANK", 3);
        pSound = knob ("sound", "Sound", 1.0f, 7.0f, 1.0f, 40, 234, 32, nullptr, 0.0f, kBlk, kWht); text (86, 236, "SOUND", 3);
        for (int i = 0; i < 7; ++i)
        {
            led (108.0f + 15.0f * (float) i, 183, 10, kRd, "bank", i);
            led (108.0f + 15.0f * (float) i, 213, 10, kRd, "@sound", i);
        }
        pDrive = k ("drive", "Drive", 0.0f, 250, 193, 36, nullptr); pBass = k ("bass", "Bass", 0.5f, 320, 193, 36, nullptr); pTreb = k ("treb", "Treble", 0.5f, 392, 193, 36, nullptr);
        text (250, 224, "DRIVE", 4); text (320, 224, "BASS", 4); text (392, 224, "TREB", 4);
        pBtnTrig = btn ("trigbtn", "Trigger", 26, 612, 34, kSil);
        pClutch = btn ("clutch", "Clutch (hold)", 409, 612, 34, kSil);
        pHp = push ("filtertype", "Filter LP/HP", { "LP", "HP" }, 0, 42, 280, 34, kRd, 6); text (42, 305, "LP / HP", 3);
        static const char* const sid[6] = { "pitch", "time", "mod", "harm", "flux", "filter" };
        static const char* const sn[6] = { "PITCH", "TIME", "MOD", "HARM", "FLUX", "FILTER" };
        static const char* const aid[5] = { "timeatt", "modatt", "harmatt", "fluxatt", "filteratt" };
        static const char* const cid[6] = { "voct", "timecv", "modcv", "harmcv", "fluxcv", "filtercv" };
        for (int c = 0; c < 6; ++c)
        {
            const float x = 42.0f + 70.0f * (float) c;
            pSl[c] = fader (sid[c], sn[c], 0.5f, x, 345, 505, kRd);
            text (x, 325, sn[c], 4);
            iCv[c] = ji (cid[c], (juce::String (sn[c]) + " CV").toRawUTF8(), x, 548);
            if (c > 0) pAtt[c - 1] = k (aid[c - 1], (juce::String (sn[c]) + " CV Amount").toRawUTF8(), 0.75f, x, 278, 32, nullptr);
        }
        iTrig = ji ("trig", "Trig", 75, 608, "TRIG", 30); iAcc = ji ("acc", "Accent", 145, 608, "ACC", 30); iMulti = ji ("multicv", "Multi CV", 215, 608, "MULTI CV", 30);
        text (285, 608, "MIDI: HOST", 3);
        oOut = jo ("out", "Audio Out", 360, 608, "OUT", 30);
        static const char* const eid[6] = { "fine", "acctime", "acclevel", "accshape", "multiatt", "resonance" };
        static const char* const en[6] = { "Fine Tune", "Accent Time", "Accent Level", "Accent Shape", "MultiCV Amount", "Resonance" };
        static const char* const el[6] = { "FINE", "ACC TIME", "ACC LVL", "ACC SHAPE", "MULTI", "RESO" };
        static const float edef[6] = { 0.5f, 0.4f, 0.5f, 0.3f, 0.75f, 0.2f };
        for (int e = 0; e < 6; ++e)
        {
            const float x = 42.0f + 70.0f * (float) e;
            pX[e] = k (eid[e], en[e], edef[e], x, 662, 24, nullptr);
            text (x, 685, el[e], 3);
        }
        reset();
    }
    void reset() override
    {
        env = 0.0f; stage = 0; accEnv = 0.0f; ph = ph2 = 0.0; lfo = 0.0; midi.reset(); trigE = {}; accE = {}; btnE = {}; latched = false;
        svf = {}; lowZ = hiZ = 0.0f; arc = 0.0f; arcHold = 0; burstLeft = 0; burstWait = 0; frozen = {}; live = {}; sweep = 0.0f; dc = 0.0f;
    }
    juce::String displayText() const override
    {
        static const char* const bank[7] = { "BASS", "LEAD", "PLUCK", "DRUM", "METAL", "STATIC", "SPARK" };
        return juce::String (bank[shownBank.load() % 7]) + " " + juce::String (shownSound.load() + 1) + (shownArc.load() ? " ~~~" : " ---");
    }
    int panelState (const juce::String& key) const override { return key == "@sound" ? shownSound.load() : -1; }

    void process (int n) override
    {
        const float sr = (float) sampleRate;
        std::array<MidiEv, 64> events;
        const int numEv = collectMidi (ctx, n, events);
        int ev = 0;
        const int bank = sel (pBank), trigMode = sel (pTrigMode), accMode = sel (pAccMode);
        // Bank-Charakter: Oktave, Abklingzeit, Sustain, Rauschen, FM-Verhaeltnis, Tonhoehensprung, Suboktave
        static const float tab[7][7] = { { -2.0f, 0.5f, 0.6f, 0.02f, 1.0f, 0.1f, 0.6f }, { 0.0f, 0.8f, 0.8f, 0.02f, 2.0f, 0.0f, 0.2f },
                                         { -1.0f, 0.25f, 0.0f, 0.03f, 3.0f, 0.2f, 0.1f }, { -1.0f, 0.18f, 0.0f, 0.15f, 1.5f, 2.5f, 0.0f },
                                         { 0.0f, 0.7f, 0.1f, 0.05f, 3.53f, 0.1f, 0.0f }, { 0.0f, 0.4f, 0.3f, 0.7f, 5.19f, 0.5f, 0.0f },
                                         { 1.0f, 0.15f, 0.0f, 0.35f, 7.01f, 1.2f, 0.0f } };
        const float* c = tab[bank];
        bool arcSeen = false;
        for (int i = 0; i < n; ++i)
        {
            bool noteOn = false;
            while (ev < numEv && events[(size_t) ev].pos <= i)
            {
                const auto& e = events[(size_t) ev++];
                if ((e.status & 0xF0) == 0x90 && e.d2 > 0) noteOn = true;
                midi.handle (e);
            }
            // Regler und CVs (Clutch und CV Freeze halten den letzten Stand)
            const bool acc = sig (iAcc, i) > 0.5f;
            const bool accStart = accE.rising (sig (iAcc, i));
            if (! (p (pClutch) > 0.5f))
                for (int s = 1; s < 6; ++s) live[(size_t) s] = p (pSl[s]);
            std::array<float, 6> v = live;
            for (int s = 1; s < 6; ++s) v[(size_t) s] += sig (iCv[s], i) * (p (pAtt[s - 1]) - 0.5f) * 2.0f * 0.5f;
            if (accMode == 3 && acc) v = frozen; else frozen = v;

            // Ausloesung
            const bool jackRise = trigE.rising (sig (iTrig, i)), btnRise = btnE.rising (p (pBtnTrig));
            const bool gate = sig (iTrig, i) > 0.5f || p (pBtnTrig) > 0.5f || midi.gate;
            const bool hit = jackRise || btnRise || noteOn;
            if (trigMode == 4) { if (hit) latched = ! latched; }
            if (hit) { stage = 1; sweep = 1.0f; }
            if (accStart) accEnv = 1.0f;
            if (accStart && accMode == 6) { burstLeft = 2 + (int) (p (pX[3]) * 8.0f); burstWait = 0; }
            if (burstLeft > 0 && --burstWait <= 0) { stage = 1; env = 0.0f; sweep = 1.0f; --burstLeft; burstWait = (int) ((0.02f + p (pX[1]) * 0.12f) * sr); }
            accEnv *= decayCoef (0.03f + p (pX[1]) * p (pX[1]) * 2.0f, sampleRate);
            const float accAmt = accEnv * p (pX[2]) * 2.0f;

            const float length = c[1] * std::exp2 ((clampv (v[1], 0.0f, 1.0f) - 0.5f) * 5.0f);
            const bool holding = trigMode == 1 ? gate : (trigMode == 3 ? true : (trigMode == 4 ? latched : false));
            const float floor_ = trigMode == 0 ? (midi.gate ? c[2] : 0.0f) : (holding ? std::max (c[2], 0.7f) : 0.0f);
            if ((trigMode == 3 || trigMode == 4 || trigMode == 1) && holding && stage == 0) stage = 1;
            if (trigMode == 2 && gate && env < 0.02f && stage != 1) { stage = 1; sweep = 1.0f; }
            if (stage == 1) { env += 1.0f / (0.003f * sr); if (env >= 1.0f) { env = 1.0f; stage = 2; } }
            else if (stage == 2)
            {
                env = floor_ + (env - floor_) * decayCoef (std::max (0.02f, length), sampleRate);
                if (env < 1.0e-4f) { env = 0.0f; stage = 0; }
            }
            sweep *= decayCoef (0.04f + length * 0.15f, sampleRate);

            // Tonhoehe
            const float multi = sig (iMulti, i) * (p (pX[4]) - 0.5f) * 2.0f;
            const int sound = clampv ((int) std::lround (p (pSound)) - 1 + (int) std::lround (multi * 7.0f), 0, 6);
            soundNow = sound;
            float pitch = (p (pSl[0]) - 0.5f) * 2.0f + (p (pX[0]) - 0.5f) / 6.0f + c[0] + sig (iCv[0], i);
            if (numEv > 0 || midi.gate || midi.note != 60) pitch += (float) (midi.note - 60) / 12.0f + midi.bend / 6.0f;
            if (accMode == 4 && acc) pitch += 1.0f;
            const float modAmt = clampv (v[2], 0.0f, 1.0f), harm = clampv (v[3], 0.0f, 1.0f);
            float flux = clampv (v[4], 0.0f, 1.0f);
            if (accMode == 2 && acc) flux = clampv (flux + p (pX[2]), 0.0f, 1.0f);
            lfo += (3.0 + sound) / sr;
            lfo -= std::floor (lfo);
            pitch += sweep * c[5] * modAmt * 2.0f + sine ((float) lfo) * std::max (0.0f, modAmt - 0.5f) * 0.15f;
            const float hz = clampv (kC4Hz * std::exp2 (pitch), 8.0f, 0.2f * sr);

            // Treiber: Pulsoszillator mit FM, Faltung und Suboktave
            const float ratio = c[4] * (1.0f + 0.13f * (float) (sound % 4));
            ph2 += (double) hz * ratio / sr; ph2 -= std::floor (ph2);
            ph += (double) hz / sr;
            if (ph >= 1.0) { ph -= std::floor (ph); flipSub = ! flipSub; }
            const float fm = sine ((float) ph2) * harm * (0.15f + 0.1f * (float) sound);
            float q = (float) ph + fm; q -= std::floor (q);
            const float width = 0.12f + 0.06f * (float) ((sound * 3) % 7);
            float x = (sound % 3 == 0) ? (q < width ? 1.0f : -width / (1.0f - width)) : (sound % 3 == 1 ? 2.0f * q - 1.0f : sine (q));
            x = sine (0.25f * x * (1.0f + harm * 3.0f));
            x += (flipSub ? 0.4f : -0.4f) * c[6];
            if (sound >= 5) x *= sine ((float) ph2);

            // Entladung: zuendet nur bei genug Spannung, mit Aussetzern und Knistern
            const float white = noise.next();
            if (--arcHold <= 0)
            {
                arcHold = 8 + (int) ((noise.next() + 1.0f) * 60.0f);
                arc = 0.5f * (noise.next() + 1.0f) < flux * 0.45f ? 0.0f : 1.0f;
            }
            const float thresh = 0.04f + flux * 0.2f;
            float y = std::abs (x) > thresh ? std::tanh ((std::abs (x) - thresh) * 6.0f) * (x > 0.0f ? 1.0f : -1.0f) : 0.0f;
            y = (y + white * (c[3] + flux * 0.25f) * std::abs (y)) * (arc > 0.5f ? 1.0f : 0.15f);
            arcSeen = arcSeen || (env > 0.02f && std::abs (y) > 0.1f);

            float level = env;
            if (accMode == 5 && acc) level = stage == 0 ? 0.0f : 1.0f - env;
            if (accMode == 0) level *= 1.0f + accAmt * 0.6f;
            if (accMode == 1) level *= clampv (1.0f - accAmt * 0.8f, 0.0f, 1.0f);
            y *= level * 0.7f;

            // Filter: Mitte offen, nach unten geschlossen, nach oben geschlossen mit Huellkurve
            const float f = clampv (v[5], 0.0f, 1.0f);
            const float closed = std::abs (f - 0.5f) * 2.0f;
            const float oct = (1.0f - closed) * 8.0f + (f > 0.5f ? env * closed * 7.0f : 0.0f);
            const bool hp_ = sel (pHp) == 1;
            const float fc = hp_ ? 20.0f * std::exp2 (8.0f - std::min (oct, 8.0f)) : 70.0f * std::exp2 (std::min (oct, 8.0f));
            float lp, bp, hp;
            svf.process (y, std::min (fc, 0.45f * sr), 0.7f + p (pX[5]) * p (pX[5]) * 10.0f, sampleRate, lp, bp, hp);
            y = hp_ ? hp : lp;

            const float drive = p (pDrive);
            if (drive > 0.001f) y = std::tanh (y * (1.0f + drive * 8.0f)) / (1.0f + drive * 0.6f);
            lowZ += (1.0f - std::exp (-kTwoPi * 250.0f / sr)) * (y - lowZ);
            hiZ += (1.0f - std::exp (-kTwoPi * 3000.0f / sr)) * (y - hiZ);
            y += lowZ * (std::exp2 ((p (pBass) - 0.5f) * 4.0f) - 1.0f) + (y - hiZ) * (std::exp2 ((p (pTreb) - 0.5f) * 4.0f) - 1.0f);
            dc += 0.0015f * (y - dc);
            out (oOut)[i] = sat (y - dc);
        }
        shownBank.store (bank); shownSound.store (soundNow); shownArc.store (arcSeen);
    }

private:
    int pTrigMode, pAccMode, pBank, pSound, pDrive, pBass, pTreb, pBtnTrig, pClutch, pHp, pSl[6], pAtt[5], iCv[6], iTrig, iAcc, iMulti, oOut, pX[6];
    float env = 0.0f, accEnv = 0.0f, lowZ = 0.0f, hiZ = 0.0f, arc = 0.0f, sweep = 0.0f, dc = 0.0f;
    int stage = 0, arcHold = 0, burstLeft = 0, burstWait = 0, soundNow = 0;
    double ph = 0.0, ph2 = 0.0, lfo = 0.0;
    bool latched = false, flipSub = false;
    std::array<float, 6> live {}, frozen {};
    MonoMidi midi;
    EdgeDetector trigE, accE, btnE;
    Svf svf;
    Noise noise;
    std::atomic<int> shownBank { 0 }, shownSound { 0 };
    std::atomic<bool> shownArc { false };
};
} // namespace

void registerDeviceCoins (std::vector<ModuleType>& list)
{
    more::addType<Pentacle> (list, "x_coins_drum", "Queen of Coins Drum-Voice", "Sources");
    more::addType<Knirps> (list, "x_knirps_synth", "Kraftknirps Semi-Modular", "Sources");
    more::addType<Spark> (list, "x_spark_voice", "Spark Voice Entladungs-Synth", "Sources");
}
} // namespace mod
