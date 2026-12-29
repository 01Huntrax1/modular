/* Drum-Maschine mit Schrittsequencer, Performance-Sequencer und Funktionsgenerator 248t (eigene Naeherungen). */
#include "DeviceMore.h"
#include "ModuleFactory.h"

#include <atomic>

namespace mod
{
namespace
{
using namespace more;
using blocks::Svf;

inline juce::String idn (const char* stem, int i) { return juce::String (stem) + juce::String (i); }

/** Tastendruck-Erkennung einmal je Block. */
struct Press
{
    bool down = false;
    bool hit (bool now) { const bool r = now && ! down; down = now; return r; }
};

// ================================================================ Sechs Spuren, 64 Schritte, fuenf Stimmen
class Chick : public Panel
{
    static constexpr int kTracks = 6, kSteps = 64, kPats = 4;

public:
    Chick() : Panel ("x_kueken_drum", 1500, 948, 3)
    {
        face (0xff161417, 0xff0b0a0c, true);
        constexpr uint32_t kP = 0xffe3245a;
        for (float x : { 128.0f, 260.0f, 535.0f, 810.0f, 945.0f }) line (x, 70, x, 565);
        const char* head[5] = { "KICK", "SNARE", "DRUM 1", "DRUM 2", "HATS" };
        const float hx[5] = { 62, 195, 398, 672, 875 };
        for (int i = 0; i < 5; ++i) tint (hx[i], 35, head[i], 6, kWht);
        tint (1265, 62, "BUMM-KUEKEN", 9, kP);

        auto kp = [this] (const char* id, const char* name, float def, float x, float y, const char* label, uint32_t cap)
        {
            const int i = k (id, name, def, x, y, 76, nullptr, cap, kBlk);
            text (x, y + 72, label, 3);
            return i;
        };
        kPitch = kp ("kpitch", "Kick Pitch", 0.35f, 58, 103, "PITCH", kP); kDrive = kp ("kdrive", "Kick Drive", 0.2f, 58, 243, "DRIVE", kP);
        kDec = kp ("kdecay", "Kick Decay", 0.45f, 58, 380, "DECAY", kP); kLvl = kp ("klevel", "Kick Level", 0.8f, 65, 518, "LEVEL", kP);
        sTone = kp ("stone", "Snare Tone", 0.5f, 190, 103, "TONE", kP); sNoise = kp ("snoise", "Snare Noise", 0.6f, 190, 243, "NOISE", kP);
        sDec = kp ("sdecay", "Snare Noise Decay", 0.35f, 190, 380, "N.DECAY", kP); sLvl = kp ("slevel", "Snare Level", 0.7f, 197, 518, "LEVEL", kP);
        for (int d = 0; d < 2; ++d)
        {
            const float o = d == 0 ? 0.0f : 273.0f;
            const juce::String s = d == 0 ? "d1" : "d2", nm = d == 0 ? "Drum 1 " : "Drum 2 ";
            auto kd = [&] (const char* id, const char* name, float def, float x, float y, const char* label, uint32_t cap)
            { return kp ((s + id).toRawUTF8(), (nm + name).toRawUTF8(), def, x + o, y, label, cap); };
            dFmP[d] = kd ("fmpitch", "FM Pitch", 0.4f, 328, 103, "FM PITCH", kWht); dFm[d] = kd ("fmdepth", "FM Depth", d == 0 ? 0.0f : 0.3f, 328, 380, "FM DEPTH", kWht);
            dDec[d] = kd ("decay", "Decay", 0.35f, 328, 518, "DECAY", kP); dPitch[d] = kd ("pitch", "Pitch", d == 0 ? 0.3f : 0.55f, 465, 103, "PITCH", kP);
            dSweep[d] = kd ("sweep", "Sweep", 0.65f, 465, 243, "SWEEP", kP); dShape[d] = kd ("shape", "Shape", 0.0f, 465, 380, "SHAPE", kP);
            dLvl[d] = kd ("level", "Level", 0.6f, 470, 518, "LEVEL", kP);
        }
        hPitch = kp ("hpitch", "Hats Pitch", 0.55f, 878, 103, "PITCH", kP); hFilt = kp ("hfilter", "Hats Filter", 0.6f, 878, 243, "FILTER", kP);
        hDec = kp ("hdecay", "Hats Decay", 0.3f, 875, 380, "DECAY", kP); hLvl = kp ("hlevel", "Hats Level", 0.55f, 875, 518, "LEVEL", kP);
        pVol = kp ("volume", "Volume", 0.7f, 1015, 103, "VOLUME", kWht); pTempo = kp ("tempo", "Tempo", 0.4f, 1015, 243, "TEMPO / SWING", kWht);
        pValue = k ("swing", "Value (Swing)", 0.0f, 1015, 445, 130, nullptr, kWht, kBlk); text (1015, 540, "VALUE", 3);

        const float x[4] = { 1153, 1243, 1333, 1422 }, y[5] = { 145, 243, 338, 435, 530 };
        const char* v[5] = { "KICK", "SNARE", "DRUM 1", "DRUM 2", "HATS" };
        for (int i = 0; i < 5; ++i)
        {
            iTrig[i] = ji (idn ("trig", i).toRawUTF8(), (juce::String (v[i]) + " Trig In").toRawUTF8(), x[0], y[i], "TRIG", 45);
            oVoice[i] = jo (idn ("voice", i).toRawUTF8(), (juce::String (v[i]) + " Out").toRawUTF8(), x[1], y[i], v[i], 45);
        }
        iCv = ji ("cvin", "Pitch CV In", x[2], y[0], "CV", 45); oMix = jo ("output", "Output", x[3], y[0], "OUTPUT", 45);
        oAcc = jo ("trigout", "Any Trigger Out", x[2], y[1], "TRIG", 45); oPh = jo ("phones", "Phones", x[3], y[1], "PHONES", 45);
        iClk = ji ("clockin", "Clock In", x[2], y[2], "CLK IN", 45); oClk = jo ("clockout", "Clock Out", x[3], y[2], "CLK OUT", 45);
        iRst = ji ("resetin", "Reset In", x[2], y[3], "RST IN", 45); oRst = jo ("resetout", "Reset Out", x[3], y[3], "RST OUT", 45);
        for (int i = 0; i < 4; ++i) { led (1320.0f + 37.0f * (float) i, 540, 14, kYl, "@prog", i); text (1320.0f + 37.0f * (float) i, 575, juce::String (i + 1).toRawUTF8(), 3); }

        const char* bn[16] = { "SHIFT", "K", "S", "D1", "D2", "CH", "OH", "STEP", "LIVE", "ROLL", "SEQ", "CLEAR", "PROG", "STOP", "PLAY", "REC" };
        const char* bid[16] = { "shift", "selk", "sels", "seld1", "seld2", "selch", "seloh", "stepmode", "livemode", "roll", "page", "clear", "prog", "stop", "play", "rec" };
        static const float bx[16] = { 80, 167, 255, 343, 432, 520, 608, 697, 787, 878, 968, 1055, 1145, 1237, 1325, 1417 };
        for (int i = 0; i < 16; ++i)
        {
            fn[i] = btn (bid[i], bn[i], bx[i], 685, 74, i == 0 || i >= 13 || i == 7 || i == 8 ? 0xff55565c : 0xffd8d8dc, i != 0);
            text (bx[i], 738, bn[i], 3);
        }
        for (int i = 0; i < 6; ++i) led (167.0f + 88.2f * (float) i, 640, 12, kRd, "@sel", i);
        for (int i = 0; i < 16; ++i)
        {
            const float sx = 80.0f + 89.1f * (float) i;
            step[i] = btn (idn ("step", i + 1).toRawUTF8(), idn ("Step ", i + 1).toRawUTF8(), sx, 828, 80, 0xffd8d8dc);
            led (sx, 772, 14, kRd, idn ("@s", i).toRawUTF8(), 1);
            text (sx, 885, juce::String (i + 1).toRawUTF8(), 3);
        }
        for (auto& p_ : data) for (auto& t : p_) for (auto& s : t) s.store (0);
        for (auto& l : length) l.store (16);
    }

    juce::String getExtraState() const override
    {
        juce::String s;
        for (int p_ = 0; p_ < kPats; ++p_)
        {
            s << length[(size_t) p_].load() << ':';
            for (int t = 0; t < kTracks; ++t)
                for (int i = 0; i < kSteps; ++i) s << (data[(size_t) p_][(size_t) t][(size_t) i].load() ? '1' : '0');
            s << ';';
        }
        return s;
    }
    void setExtraState (const juce::String& s) override
    {
        const auto pats = juce::StringArray::fromTokens (s, ";", "");
        for (int p_ = 0; p_ < std::min (kPats, pats.size()); ++p_)
        {
            length[(size_t) p_].store (juce::jlimit (1, kSteps, pats[p_].upToFirstOccurrenceOf (":", false, false).getIntValue()));
            const auto bits = pats[p_].fromFirstOccurrenceOf (":", false, false);
            for (int i = 0; i < std::min (bits.length(), kTracks * kSteps); ++i)
                data[(size_t) p_][(size_t) (i / kSteps)][(size_t) (i % kSteps)].store (bits[i] == '1' ? 1 : 0);
        }
        ++version;
    }
    int getStateVersion() const override { return version.load(); }

    int panelState (const juce::String& key) const override
    {
        if (key == "@prog") return shownProg.load();
        if (key == "@sel") return shownSel.load();
        if (key.startsWith ("@s")) return (shownSteps.load() >> key.substring (2).getIntValue()) & 1;
        return -1;
    }

    void prepare (double s) override { sampleRate = s; reset(); }
    void reset() override
    {
        kEnv = sEnv = sNEnv = 0.0f; dEnv = {}; hEnv = 0.0f; hOpen = false; kPh = sPh = 0.0; dPh = {}; dMod = {}; hPh = {};
        hp.reset(); snf.reset(); pos = -1; acc = 1.0; playing = false; recording = false; live = false; sel_ = 0; page = 0; pat = 0; pulse = 0; rstPulse = 0;
    }

    void process (int n) override
    {
        std::array<MidiEv, 64> events;
        const int numEv = collectMidi (ctx, n, events);
        int ev = 0;
        panelScan();
        const float sr = (float) sampleRate;
        const float bpm = 40.0f + p (pTempo) * 200.0f;
        for (int i = 0; i < n; ++i)
        {
            while (ev < numEv && events[(size_t) ev].pos <= i)
            {
                const auto& e = events[(size_t) ev++];
                if ((e.status & 0xF0) != 0x90 || e.d2 == 0) continue;
                const int t = e.d1 == 36 ? 0 : e.d1 == 38 ? 1 : e.d1 == 41 || e.d1 == 45 ? 2 : e.d1 == 47 || e.d1 == 50 ? 3 : e.d1 == 42 ? 4 : e.d1 == 46 ? 5 : -1;
                if (t >= 0) { hit (t); record (t); }
            }
            if (rstE.rising (sig (iRst, i))) { pos = -1; acc = 1.0; rstPulse = (int) (sr * 0.002f); }

            bool tick = false;
            if (isConnected (iClk))
                tick = clkE.rising (sig (iClk, i)) && playing;
            else if (playing)
            {
                const float swing = p (pValue) * 0.33f;
                const double len = (pos & 1) == 0 ? 1.0 + swing : 1.0 - swing;
                acc += (double) bpm / 60.0 * 4.0 / sampleRate;
                if (acc >= len) { acc = std::max (0.0, acc - len); tick = true; }
            }
            if (tick)
            {
                pos = (pos + 1) % std::max (1, length[(size_t) pat].load());
                if (pos == 0) rstPulse = (int) (sr * 0.002f);
                for (int t = 0; t < kTracks; ++t)
                    if (data[(size_t) pat][(size_t) t][(size_t) pos].load()) hit (t);
                clkOn = (int) (sr * 0.005f);
            }
            if (on (fn[9]) && playing && --rollIn <= 0) { hit (sel_); record (sel_); rollIn = (int) (sr * 60.0f / bpm / 8.0f); }
            for (int v = 0; v < 5; ++v)
                if (trigE[v].rising (sig (iTrig[v], i))) hit (v);

            out (oClk)[i] = clkOn > 0 ? 1.0f : 0.0f;
            out (oRst)[i] = rstPulse > 0 ? 1.0f : 0.0f;
            out (oAcc)[i] = pulse > 0 ? 1.0f : 0.0f;
            clkOn = std::max (0, clkOn - 1); rstPulse = std::max (0, rstPulse - 1); pulse = std::max (0, pulse - 1);

            const float cv = std::exp2 (sig (iCv, i));
            const float white = noise.next();

            // Kick: Sinus mit Tonhoehenfall und Saettigung
            kPh += (double) ((35.0f + p (kPitch) * 80.0f) * cv * (1.0f + 3.0f * kEnv * kEnv * kEnv * kEnv)) / sampleRate;
            kPh -= std::floor (kPh);
            const float drive = 1.0f + p (kDrive) * 8.0f;
            const float kick = std::tanh (sine ((float) kPh) * drive) / std::tanh (drive) * kEnv;
            kEnv *= decayCoef (0.08f + p (kDec) * p (kDec) * 2.0f, sampleRate);

            // Snare: Ton plus gefiltertes Rauschen
            sPh += (double) ((110.0f + p (sTone) * 260.0f) * cv * (1.0f + 0.5f * sEnv * sEnv)) / sampleRate;
            sPh -= std::floor (sPh);
            float lp, bp, h;
            snf.process (white, 1800.0f + p (sTone) * 4000.0f, 0.8f, sampleRate, lp, bp, h);
            const float snare = sine ((float) sPh) * sEnv * (1.0f - 0.6f * p (sNoise)) + bp * sNEnv * p (sNoise) * 1.4f;
            sEnv *= decayCoef (0.14f, sampleRate);
            sNEnv *= decayCoef (0.04f + p (sDec) * p (sDec) * 1.2f, sampleRate);

            float drum[2];
            for (int d = 0; d < 2; ++d)
            {
                dMod[(size_t) d] += (double) std::min (20.0f * std::pow (200.0f, p (dFmP[d])), 0.45f * sr) / sampleRate;
                dMod[(size_t) d] -= std::floor (dMod[(size_t) d]);
                const float e = dEnv[(size_t) d];
                const float sweep = std::exp2 ((p (dSweep[d]) - 0.5f) * 6.0f * e * e * e);
                const float fm = 1.0f + sine ((float) dMod[(size_t) d]) * p (dFm[d]) * p (dFm[d]) * 3.0f;
                dPh[(size_t) d] += (double) clampv (30.0f * std::pow (40.0f, p (dPitch[d])) * cv * sweep * fm, -0.45f * sr, 0.45f * sr) / sampleRate;
                dPh[(size_t) d] -= std::floor (dPh[(size_t) d]);
                const float ph = (float) dPh[(size_t) d];
                const float tri = 1.0f - 4.0f * std::abs (ph - 0.5f), sq = ph < 0.5f ? 1.0f : -1.0f;
                drum[d] = (tri + (sq - tri) * p (dShape[d])) * e;
                dEnv[(size_t) d] *= decayCoef (0.03f + p (dDec[d]) * p (dDec[d]) * 2.5f, sampleRate);
            }

            // Hats: sechs verstimmte Rechtecke durch einen Hochpass
            static const float ratio[6] = { 1.0f, 1.483f, 1.8f, 2.546f, 2.63f, 3.9f };
            float metal = 0.0f;
            for (int o = 0; o < 6; ++o)
            {
                hPh[(size_t) o] += (double) std::min ((180.0f + p (hPitch) * 400.0f) * ratio[o] * cv, 0.45f * sr) / sampleRate;
                hPh[(size_t) o] -= std::floor (hPh[(size_t) o]);
                metal += hPh[(size_t) o] < 0.5 ? 0.17f : -0.17f;
            }
            float hl, hb, hh;
            hp.process (metal + white * 0.25f, 2000.0f + p (hFilt) * 9000.0f, 1.2f, sampleRate, hl, hb, hh);
            const float hats = hh * hEnv;
            hEnv *= decayCoef (hOpen ? 0.15f + p (hDec) * 1.5f : 0.02f + p (hDec) * 0.15f, sampleRate);

            const float voice[5] = { kick * p (kLvl), snare * p (sLvl), drum[0] * p (dLvl[0]), drum[1] * p (dLvl[1]), hats * p (hLvl) };
            float mix = 0.0f;
            for (int v = 0; v < 5; ++v) { out (oVoice[v])[i] = sat (voice[v]); mix += voice[v]; }
            out (oMix)[i] = sat (mix * p (pVol) * 0.8f);
            out (oPh)[i] = out (oMix)[i];
        }
        uint32_t bits = 0;
        for (int i = 0; i < 16; ++i)
        {
            const int s = page * 16 + i;
            bool lit = data[(size_t) pat][(size_t) sel_][(size_t) s].load() != 0;
            if (playing && pos == s) lit = ! lit;
            if (lit) bits |= 1u << i;
        }
        shownSteps.store ((int) bits); shownSel.store (sel_); shownProg.store (pat);
    }

private:
    void hit (int t)
    {
        if (t == 0) { kEnv = 1.0f; kPh = 0.0; }
        else if (t == 1) { sEnv = sNEnv = 1.0f; sPh = 0.0; }
        else if (t == 2 || t == 3) { dEnv[(size_t) (t - 2)] = 1.0f; dPh[(size_t) (t - 2)] = 0.25; }
        else { hEnv = 1.0f; hOpen = t == 5; }
        pulse = (int) (sampleRate * 0.005);
    }
    void record (int t)
    {
        if (! (recording && playing)) return;
        data[(size_t) pat][(size_t) t][(size_t) std::max (0, pos)].store (1);
        ++version;
    }
    void panelScan()
    {
        const bool shift = on (fn[0]);
        std::array<bool, 16> f {};
        for (int i = 1; i < 16; ++i) f[(size_t) i] = fnP[(size_t) i].hit (on (fn[i]));
        for (int t = 0; t < kTracks; ++t)
            if (f[(size_t) (t + 1)]) { sel_ = t; if (live) { hit (t); record (t); } }
        if (f[7]) live = false;
        if (f[8]) live = true;
        if (f[9]) rollIn = 0;
        if (f[10]) page = (page + 1) % 4;
        if (f[11])
        {
            for (int t = 0; t < kTracks; ++t)
                if (shift || t == sel_)
                    for (auto& s : data[(size_t) pat][(size_t) t]) s.store (0);
            ++version;
        }
        if (f[12]) pat = (pat + 1) % kPats;
        if (f[13]) { playing = false; recording = false; pos = -1; acc = 1.0; }
        if (f[14]) { playing = ! playing; if (playing) acc = 1.0; }
        if (f[15]) recording = ! recording;
        for (int i = 0; i < 16; ++i)
        {
            if (! stepP[(size_t) i].hit (on (step[i]))) continue;
            if (shift) { length[(size_t) pat].store (page * 16 + i + 1); ++version; }
            else if (live) { if (i < kTracks) { sel_ = i; hit (i); record (i); } }
            else
            {
                auto& s = data[(size_t) pat][(size_t) sel_][(size_t) (page * 16 + i)];
                s.store (s.load() ? 0 : 1);
                ++version;
            }
        }
    }

    int kPitch, kDrive, kDec, kLvl, sTone, sNoise, sDec, sLvl, dFmP[2], dFm[2], dDec[2], dPitch[2], dSweep[2], dShape[2], dLvl[2], hPitch, hFilt,
        hDec, hLvl, pVol, pTempo, pValue, iTrig[5], oVoice[5], iCv, oMix, oAcc, oPh, iClk, oClk, iRst, oRst, fn[16], step[16];
    std::array<std::array<std::array<std::atomic<int>, kSteps>, kTracks>, kPats> data {};
    std::array<std::atomic<int>, kPats> length {};
    std::atomic<int> version { 0 }, shownSteps { 0 }, shownSel { 0 }, shownProg { 0 };
    std::array<Press, 16> fnP {}, stepP {};
    Noise noise;
    Svf hp, snf;
    EdgeDetector clkE, rstE, trigE[5];
    float kEnv = 0, sEnv = 0, sNEnv = 0, hEnv = 0;
    std::array<float, 2> dEnv {};
    std::array<double, 2> dPh {}, dMod {};
    std::array<double, 6> hPh {};
    double kPh = 0.0, sPh = 0.0, acc = 1.0;
    int pos = -1, sel_ = 0, page = 0, pat = 0, pulse = 0, clkOn = 0, rstPulse = 0, rollIn = 0;
    bool hOpen = false, playing = false, recording = false, live = false;
};

// ================================================================ Eine Trommelspur (8 Ausgaenge) und drei Melodiespuren
class Tower : public Panel
{
    static constexpr int kSteps = 64, kPats = 8;
    enum { Rest = -1, Tie = -2 };

public:
    Tower() : Panel ("x_tower_seq", 1500, 903, 3)
    {
        face (0xff1c1d22, 0xff121317, true);
        constexpr uint32_t kC = 0xffd8d8dc, kE = 0xffe6dfc4;
        box (30, 82, 745, 145); box (758, 82, 900, 145); box (915, 82, 1060, 145); box (1075, 82, 1222, 145); box (1235, 82, 1382, 145);
        tint (750, 40, "TOWER CONTROL", 9, kE); tint (750, 862, "PERFORMANCE SEQUENCER", 5, kE);

        oAll = jo ("modout", "All Drums Out", 65, 112, "ALL", 46);
        for (int i = 0; i < 8; ++i)
            oDrum[i] = jo (idn ("drum", i + 1).toRawUTF8(), idn ("Drum Out ", i + 1).toRawUTF8(), 150.0f + 80.0f * (float) i, 112, juce::String (i + 1).toRawUTF8(), 46);
        static const float px[3] = { 790, 950, 1108 };
        for (int t = 0; t < 3; ++t)
        {
            oPit[t] = jo (idn ("pitch", t + 1).toRawUTF8(), idn ("Pitch CV Out ", t + 1).toRawUTF8(), px[t], 112, "CV", 46);
            oGat[t] = jo (idn ("gate", t + 1).toRawUTF8(), idn ("Gate Out ", t + 1).toRawUTF8(), px[t] + 78.0f, 112, "GATE", 46);
        }
        oRst = jo ("resetout", "Reset Out", 1270, 112, "RESET", 46); oClk = jo ("clockout", "Clock Out", 1350, 112, "CLOCK", 46);
        pTempo = k ("tempo", "Tempo", 0.4f, 1425, 112, 58, nullptr, kBlk, kWht); text (1425, 160, "TEMPO", 3);
        iRstAll = ji ("resetin", "Reset In", 1270, 196, "RESET IN", 44); iClk = ji ("clockin", "Clock In", 1350, 196, "CLOCK IN", 44);
        for (int t = 0; t < 4; ++t)
        {
            const float x = 1108.0f + 80.7f * (float) t;
            iRst[t] = ji (idn ("treset", t).toRawUTF8(), idn ("Reset Track ", t).toRawUTF8(), x, 305, idn ("R", t).toRawUTF8(), 44);
            iCv[t] = ji (idn ("extcv", t).toRawUTF8(), idn ("Ext CV Track ", t).toRawUTF8(), x, 418, idn ("CV", t).toRawUTF8(), 44);
        }
        static const float mx[12] = { 62, 140, 220, 300, 380, 462, 540, 620, 698, 848, 928, 1007 };
        static const char* mn[12] = { "Mute All Drums", "Mute 1", "Mute 2", "Mute 3", "Mute 4", "Mute 5", "Mute 6", "Mute 7", "Mute 8",
                                      "Mute Track 1", "Mute Track 2", "Mute Track 3" };
        for (int i = 0; i < 12; ++i) mute[i] = btn (idn ("mute", i).toRawUTF8(), mn[i], mx[i], 198, 62, kC, false);
        text (770, 198, "MUTE", 3);

        bPatDn = btn ("patdown", "Pattern -", 62, 307, 78, kE); bPatUp = btn ("patup", "Pattern +", 155, 307, 78, kE); text (108, 255, "PATTERN", 3);
        bValDn = btn ("valdown", "Value - (Transpose)", 60, 420, 74, kC); bValUp = btn ("valup", "Value + (Transpose)", 156, 420, 74, kC); text (108, 368, "- VALUE +", 3);
        a.display (X (262), X (268), X (510), X (350));
        for (int t = 0; t < 4; ++t)
        {
            const float x = 258.0f + 82.6f * (float) t;
            bTrack[t] = btn (idn ("track", t).toRawUTF8(), idn ("Track ", t).toRawUTF8(), x, 420, 66, kC);
            led (x, 372, 12, kRd, "@track", t); text (x, 470, idn ("TRK ", t).toRawUTF8(), 3);
        }
        static const float tx[4] = { 607, 705, 805, 905 };
        bProg = btn ("shift2", "Prog (Last Step = Cursor)", tx[0], 305, 72, kC); bStop = btn ("stop", "Stop", tx[1], 305, 72, kC);
        bRec = btn ("record", "Record", tx[2], 305, 72, kC); bLast = btn ("laststep", "Last Step", tx[3], 305, 72, kC);
        bShift = btn ("shift", "Shift", 1005, 305, 74, kE, false); bRun = btn ("run", "Run", 1005, 420, 74, kE);
        const char* tl[4] = { "PROG", "STOP", "REC", "LAST" };
        for (int i = 0; i < 4; ++i) text (tx[i], 255, tl[i], 3);
        text (1005, 255, "SHIFT", 3); text (1005, 470, "RUN", 3); led (840, 255, 12, kRd, "@rec", 1); led (1045, 372, 12, kGn, "@run", 1);
        static const char* dn[4] = { "1/32", "1/16", "1/8", "1/4" };
        for (int i = 0; i < 4; ++i)
        {
            bDiv[i] = btn (idn ("div", i).toRawUTF8(), (juce::String ("Division ") + dn[i]).toRawUTF8(), tx[i], 420, 72, kC);
            text (tx[i], 470, dn[i], 3);
        }
        static const float wx0 = 60, step_ = 106.2f;
        static const int black[10] = { 1, 3, 6, 8, 10, 13, 15, 18, 20, 22 }, white[14] = { 0, 2, 4, 5, 7, 9, 11, 12, 14, 16, 17, 19, 21, 23 };
        static const float bx[10] = { 115, 218, 323, 536, 640, 855, 960, 1065, 1278, 1385 };
        for (int i = 0; i < 14; ++i) key[white[i]] = btn (idn ("key", white[i]).toRawUTF8(), idn ("Key ", white[i] + 1).toRawUTF8(), wx0 + step_ * (float) i, 745, 96, kC);
        for (int i = 0; i < 10; ++i) key[black[i]] = btn (idn ("key", black[i]).toRawUTF8(), idn ("Key ", black[i] + 1).toRawUTF8(), bx[i], 572, 96, kC);
        text (60, 830, "REST (SHIFT)", 3); text (166, 640, "TIE (SHIFT)", 3);
        clearData();
    }

    juce::String getExtraState() const override
    {
        juce::String s;
        for (int t = 0; t < 4; ++t)
            for (int p_ = 0; p_ < kPats; ++p_)
            {
                s << length[(size_t) t][(size_t) p_].load();
                for (int i = 0; i < kSteps; ++i) s << ',' << data[(size_t) t][(size_t) p_][(size_t) i].load();
                s << ';';
            }
        return s;
    }
    void setExtraState (const juce::String& s) override
    {
        const auto blocks_ = juce::StringArray::fromTokens (s, ";", "");
        for (int b = 0; b < std::min (4 * kPats, blocks_.size()); ++b)
        {
            const auto v = juce::StringArray::fromTokens (blocks_[b], ",", "");
            if (v.size() < kSteps + 1) continue;
            length[(size_t) (b / kPats)][(size_t) (b % kPats)].store (juce::jlimit (1, kSteps, v[0].getIntValue()));
            for (int i = 0; i < kSteps; ++i) data[(size_t) (b / kPats)][(size_t) (b % kPats)][(size_t) i].store (juce::jlimit (-2, 255, v[i + 1].getIntValue()));
        }
        ++version;
    }
    int getStateVersion() const override { return version.load(); }
    juce::String displayText() const override
    {
        const int c = shown.load();
        return juce::String (c / 1000) + juce::String (c / 100 % 10) + "." + juce::String (c % 100).paddedLeft ('0', 2);
    }
    int panelState (const juce::String& key_) const override
    {
        if (key_ == "@track") return shown.load() / 1000;
        if (key_ == "@rec") return shownRec.load();
        if (key_ == "@run") return shownRun.load();
        return -1;
    }

    void prepare (double s) override { sampleRate = s; reset(); }
    void reset() override
    {
        pos = { -1, -1, -1, -1 }; acc = { 1.0, 1.0, 1.0, 1.0 }; pat = {}; divi = { 1, 1, 1, 1 }; trans = {}; gateOn = {}; note = { 48, 48, 48 };
        drumP = {}; track = 1; cursor = 0; running = false; recording = false; lane = 0; playedNote = -1; extTicks = {};
    }

    void process (int n) override
    {
        std::array<MidiEv, 64> events;
        const int numEv = collectMidi (ctx, n, events);
        int ev = 0;
        scan();
        const float sr = (float) sampleRate;
        const float bpm = 40.0f + p (pTempo) * 200.0f;
        static const double perBeat[4] = { 8.0, 4.0, 2.0, 1.0 };
        for (int i = 0; i < n; ++i)
        {
            while (ev < numEv && events[(size_t) ev].pos <= i)
            {
                const auto& e = events[(size_t) ev++];
                const int type = e.status & 0xF0;
                if (type == 0x90 && e.d2 > 0) { if (track == 0) drumKey (e.d1 % 8); else noteIn (e.d1); }
                else if ((type == 0x80 || type == 0x90) && e.d1 == playedNote) playedNote = -1;
            }
            if (rstE.rising (sig (iRstAll, i))) restart();
            const bool ext = isConnected (iClk);
            const bool extTick = ext && clkE.rising (sig (iClk, i));
            out (oRst)[i] = 0.0f;
            out (oClk)[i] = 0.0f;
            if (running && ! ext)
            {
                clkPh += (double) bpm / 60.0 * 4.0 / sampleRate;
                clkPh -= std::floor (clkPh);
                out (oClk)[i] = clkPh < 0.5 ? 1.0f : 0.0f;
            }
            else if (running) out (oClk)[i] = sig (iClk, i) > 0.5f ? 1.0f : 0.0f;

            for (int t = 0; t < 4; ++t)
            {
                if (trkRst[(size_t) t].rising (sig (iRst[t], i))) { pos[(size_t) t] = -1; acc[(size_t) t] = 1.0; }
                if (! running) continue;
                bool tick = false;
                if (ext)
                {
                    // externer Takt zaehlt als Sechzehntel; 1/32 bleibt dabei auf 1/16
                    static const int need[4] = { 1, 1, 2, 4 };
                    if (extTick && --extTicks[(size_t) t] <= 0) { tick = true; extTicks[(size_t) t] = need[divi[(size_t) t]]; }
                }
                else
                {
                    acc[(size_t) t] += (double) bpm / 60.0 * perBeat[divi[(size_t) t]] / sampleRate;
                    if (acc[(size_t) t] >= 1.0) { acc[(size_t) t] -= std::floor (acc[(size_t) t]); tick = true; }
                }
                if (tick) advance (t);
                stepAge[(size_t) t] += 1;
                if (tick) { stepLen[(size_t) t] = std::max (100, stepAge[(size_t) t]); stepAge[(size_t) t] = 0; }
            }
            if (rstPulse > 0) { out (oRst)[i] = 1.0f; --rstPulse; }

            float any = 0.0f;
            const bool muteAll = on (mute[0]);
            for (int d = 0; d < 8; ++d)
            {
                const float v = drumP[(size_t) d] > 0 && ! muteAll && ! on (mute[d + 1]) ? 1.0f : 0.0f;
                if (drumP[(size_t) d] > 0) --drumP[(size_t) d];
                out (oDrum[d])[i] = v;
                any = std::max (any, v);
            }
            out (oAll)[i] = any + sig (iCv[0], i);
            for (int t = 0; t < 3; ++t)
            {
                const bool live = playedNote >= 0 && track == t + 1;
                bool g = live;
                if (running && gateOn[(size_t) t])
                {
                    const int next = pos[(size_t) (t + 1)] + 1;
                    const bool tied = data[(size_t) (t + 1)][(size_t) pat[(size_t) (t + 1)]][(size_t) (next % std::max (1, length[(size_t) (t + 1)][(size_t) pat[(size_t) (t + 1)]].load()))].load() == Tie;
                    g = g || tied || stepAge[(size_t) (t + 1)] < stepLen[(size_t) (t + 1)] * 6 / 10;
                }
                const int nt = live ? playedNote : note[(size_t) t];
                out (oPit[t])[i] = (float) (nt - 60 + trans[(size_t) (t + 1)]) / 12.0f + sig (iCv[t + 1], i);
                out (oGat[t])[i] = g && ! on (mute[9 + t]) ? 1.0f : 0.0f;
            }
        }
        const int shownStep = running ? std::max (0, pos[(size_t) track]) + 1 : cursor + 1;
        shown.store (track * 1000 + (pat[(size_t) track] + 1) * 100 + shownStep);
        shownRec.store (recording); shownRun.store (running);
        juce::ignoreUnused (sr);
    }

private:
    void clearData()
    {
        for (int t = 0; t < 4; ++t)
            for (int p_ = 0; p_ < kPats; ++p_)
            {
                length[(size_t) t][(size_t) p_].store (16);
                for (auto& s : data[(size_t) t][(size_t) p_]) s.store (t == 0 ? 0 : Rest);
            }
    }
    std::atomic<int>& cell (int t, int i) { return data[(size_t) t][(size_t) pat[(size_t) t]][(size_t) (i & (kSteps - 1))]; }
    int lenOf (int t) const { return std::max (1, length[(size_t) t][(size_t) pat[(size_t) t]].load()); }
    void restart() { pos = { -1, -1, -1, -1 }; acc = { 1.0, 1.0, 1.0, 1.0 }; extTicks = {}; clkPh = 0.0; rstPulse = (int) (sampleRate * 0.002); }
    void advance (int t)
    {
        pos[(size_t) t] = (pos[(size_t) t] + 1) % lenOf (t);
        const int v = cell (t, pos[(size_t) t]).load();
        if (t == 0)
        {
            for (int d = 0; d < 8; ++d)
                if ((v >> d) & 1) drumP[(size_t) d] = (int) (sampleRate * 0.005);
            return;
        }
        gateOn[(size_t) (t - 1)] = v >= 0 || (v == Tie && gateOn[(size_t) (t - 1)]);
        if (v >= 0) note[(size_t) (t - 1)] = v;
    }
    void write (int t, int i, int v) { cell (t, i).store (v); ++version; }
    void noteIn (int n)
    {
        playedNote = n;
        if (! recording) return;
        if (running) write (track, std::max (0, pos[(size_t) track]), n);
        else { write (track, cursor, n); cursor = (cursor + 1) % kSteps; }
    }
    void drumKey (int d)
    {
        drumP[(size_t) d] = (int) (sampleRate * 0.005);
        lane = d;
        if (recording && running) { const int i = std::max (0, pos[0]); write (0, i, cell (0, i).load() | (1 << d)); }
    }
    void scan()
    {
        const bool shift = on (bShift);
        for (int t = 0; t < 4; ++t)
            if (trackP[(size_t) t].hit (on (bTrack[t]))) { track = t; cursor = 0; playedNote = -1; }
        if (patDnP.hit (on (bPatDn))) pat[(size_t) track] = (pat[(size_t) track] + kPats - 1) % kPats;
        if (patUpP.hit (on (bPatUp))) pat[(size_t) track] = (pat[(size_t) track] + 1) % kPats;
        const int by = shift ? 12 : 1;
        if (valDnP.hit (on (bValDn))) { if (track == 0 || (recording && ! running)) cursor = std::max (0, cursor - (track == 0 ? 16 : 1)); else trans[(size_t) track] -= by; }
        if (valUpP.hit (on (bValUp))) { if (track == 0 || (recording && ! running)) cursor = std::min (kSteps - 1, cursor + (track == 0 ? 16 : 1)); else trans[(size_t) track] += by; }
        for (int i = 0; i < 4; ++i)
            if (divP[(size_t) i].hit (on (bDiv[i]))) divi[(size_t) track] = i;
        if (runP.hit (on (bRun))) { running = ! running; if (running) restart(); else gateOn = {}; }
        if (stopP.hit (on (bStop))) { if (! running && shift) { for (int i = 0; i < kSteps; ++i) write (track, i, track == 0 ? 0 : Rest); } running = false; gateOn = {}; restart(); cursor = 0; }
        if (recP.hit (on (bRec))) { recording = ! recording; cursor = 0; }
        const bool progHit = progP.hit (on (bProg));
        if (lastP.hit (on (bLast)) || progHit)
        {
            length[(size_t) track][(size_t) pat[(size_t) track]].store (juce::jlimit (1, kSteps, cursor > 0 ? cursor : lenOf (track) % kSteps + 4));
            ++version;
        }
        for (int i = 0; i < 24; ++i)
        {
            const bool was = keyP[(size_t) i].down;
            const bool now = on (key[i]);
            if (! keyP[(size_t) i].hit (now))
            {
                if (was && ! now && playedNote == 48 + i) playedNote = -1;
                continue;
            }
            if (track == 0)
            {
                // Schritteingabe: Taste = Schritt der gewaehlten Spur; sonst spielen die ersten acht Tasten die Ausgaenge
                if (recording && ! running) { const int s = (cursor / 16) * 16 + i; write (0, s, cell (0, s).load() ^ (1 << lane)); }
                else drumKey (i % 8);
            }
            else if (shift && recording && ! running)
            {
                write (track, cursor, i == 1 ? Tie : Rest);
                cursor = (cursor + 1) % kSteps;
            }
            else
                noteIn (48 + i);
        }
        if (shift)
            for (int d = 0; d < 8; ++d)
                if (on (mute[d + 1])) lane = d;
    }

    int oAll, oDrum[8], oPit[3], oGat[3], oRst, oClk, pTempo, iRstAll, iClk, iRst[4], iCv[4], mute[12], bPatDn, bPatUp, bValDn, bValUp,
        bTrack[4], bProg, bStop, bRec, bLast, bShift, bRun, bDiv[4], key[24];
    std::array<std::array<std::array<std::atomic<int>, kSteps>, kPats>, 4> data {};
    std::array<std::array<std::atomic<int>, kPats>, 4> length {};
    std::atomic<int> version { 0 }, shown { 1101 }, shownRec { 0 }, shownRun { 0 };
    std::array<Press, 24> keyP {};
    std::array<Press, 4> trackP {}, divP {};
    Press patDnP, patUpP, valDnP, valUpP, runP, stopP, recP, lastP, progP;
    std::array<int, 4> pos { -1, -1, -1, -1 }, pat {}, divi { 1, 1, 1, 1 }, trans {}, extTicks {}, stepAge {}, stepLen { 6000, 6000, 6000, 6000 };
    std::array<double, 4> acc { 1.0, 1.0, 1.0, 1.0 };
    std::array<int, 3> note { 48, 48, 48 };
    std::array<bool, 3> gateOn {};
    std::array<int, 8> drumP {};
    EdgeDetector rstE, clkE, trkRst[4];
    double clkPh = 0.0;
    int track = 1, cursor = 0, lane = 0, playedNote = -1, rstPulse = 0;
    bool running = false, recording = false;
};

// ================================================================ 248t: sechzehn Stufen, zwei unabhaengige Ablaeufe
class Marf : public Panel
{
    static constexpr int kN = 16;
    // Bits je Stufe
    enum : int { P1 = 1, P2 = 2, Quant = 4, Sloped = 8, Full = 16, VExt = 32, OfsShift = 6, Stop = 1 << 9, Sust = 1 << 10,
                 Enab = 1 << 11, First = 1 << 12, Last = 1 << 13, RngShift = 14, TExt = 1 << 16 };
    static constexpr int kDefault = 2 << RngShift;

public:
    Marf() : Panel ("x_248t_marf", 1500, 528, 0)
    {
        face (0xffc9cbcd, 0xffbdc0c3, false);
        constexpr uint32_t kBu = 0xff1f4fa8, kRe = 0xffc8262c;
        for (float x : { 233.0f, 448.0f, 678.0f, 735.0f }) line (x, 32, x, 497);
        line (0, 142, 448, 142); line (0, 265, 448, 265); line (116, 265, 116, 497); line (331, 265, 331, 497);
        line (448, 108, 678, 108); line (448, 290, 678, 290); line (448, 400, 678, 400); line (736, 432, 1500, 432);
        tint (748, 16, "MULTIPLE ARBITRARY FUNCTION GENERATOR  248t", 5, kBu);

        for (int f = 0; f < 2; ++f)
        {
            const float o = f == 0 ? 0.0f : 213.0f;
            const juce::String s = f == 0 ? "a" : "b", nm = f == 0 ? "A " : "B ";
            auto id = [&s] (const char* x) { return s + x; };
            auto nn = [&nm] (const char* x) { return nm + x; };
            auto& g = gen[f];
            tint (116 + o, 38, "PROGRAMMED OUTPUTS", 3, kBu);
            g.oRef = jo (id ("ref").toRawUTF8(), nn ("Reference Out").toRawUTF8(), 82 + o, 68, "REF", 26);
            g.oTime = jo (id ("time").toRawUTF8(), nn ("Time Out").toRawUTF8(), 137 + o, 68, "TIME", 26);
            g.oVolt = jo (id ("volt").toRawUTF8(), nn ("Voltage Out").toRawUTF8(), 189 + o, 68, "VOLT", 26);
            g.oEnd = jo (id ("end").toRawUTF8(), nn ("End Of Cycle Out").toRawUTF8(), 45 + o, 118, "END", 17);
            g.oAll = jo (id ("all").toRawUTF8(), nn ("All Pulses Out").toRawUTF8(), 100 + o, 118, "ALL", 17);
            g.oP1 = jo (id ("p1").toRawUTF8(), nn ("Pulse 1 Out").toRawUTF8(), 153 + o, 118, "1", 17);
            g.oP2 = jo (id ("p2").toRawUTF8(), nn ("Pulse 2 Out").toRawUTF8(), 205 + o, 118, "2", 17);
            g.iMult = ji (id ("multcv").toRawUTF8(), nn ("Time Multiplier CV In").toRawUTF8(), 72 + o, 165, nullptr);
            g.pAtt = k (id ("multatt").toRawUTF8(), nn ("Time Multiplier Attenuverter").toRawUTF8(), 0.5f, 72 + o, 232, 48, nullptr, kBu, kWht);
            g.pMult = k (id ("mult").toRawUTF8(), nn ("Time Multiplier").toRawUTF8(), 1.0f / 3.0f, 172 + o, 212, 90, nullptr, kBu, kWht);
            text (172 + o, 153, "TIME MULTIPLIER", 3);
            g.bAdv = btn (id ("advance").toRawUTF8(), nn ("Advance").toRawUTF8(), 48 + o, 300, 34, kRe); text (48 + o, 327, "ADVANCE", 3);
            led (101 + o, 290, 10, kRd, id ("@stop").toRawUTF8(), 1); led (101 + o, 330, 10, kGn, id ("@run").toRawUTF8(), 1);
            g.iStop = ji (id ("stopin").toRawUTF8(), nn ("Stop In").toRawUTF8(), 72 + o, 358, "STOP", 24);
            g.bStart = btn (id ("startbtn").toRawUTF8(), nn ("Start").toRawUTF8(), 72 + o, 415, 30, kRe);
            g.iStart = ji (id ("startin").toRawUTF8(), nn ("Start In").toRawUTF8(), 72 + o, 467, "START", -25);
            g.bReset = btn (id ("reset").toRawUTF8(), nn ("Reset").toRawUTF8(), 143 + o, 288, 30, kRe); text (143 + o, 311, "RESET", 3);
            g.bShow = btn (id ("show").toRawUTF8(), nn ("Display Stage").toRawUTF8(), 204 + o, 288, 30, 0xfff0f0f0); text (204 + o, 311, "DISPLAY", 3);
            g.pAddr = k (id ("address").toRawUTF8(), nn ("Stage Address").toRawUTF8(), 0.0f, 172 + o, 350, 48, nullptr, kBu, kWht);
            g.sAddr = sw (id ("addrmode").toRawUTF8(), nn ("Address Mode").toRawUTF8(), { "Internal", "Strobe", "Continuous" }, 0, 204 + o, 415, 16);
            g.bStrobe = btn (id ("strobebtn").toRawUTF8(), nn ("Strobe").toRawUTF8(), 143 + o, 415, 30, kRe);
            g.iStrobe = ji (id ("strobein").toRawUTF8(), nn ("Strobe In").toRawUTF8(), 143 + o, 467, "STROBE", -25);
            g.iAddr = ji (id ("addrcv").toRawUTF8(), nn ("Address CV In").toRawUTF8(), 205 + o, 467, "ADDR", -25);
        }

        tint (497, 40, "OUTPUT PULSES", 3, kBu); tint (587, 40, "CLEAR", 3, kBu); tint (648, 40, "STAGE", 3, kBu);
        auto prog = [this] (const char* id, const char* name, float x, float y, int bit, const char* label, uint32_t cap)
        {
            const int i = btn (id, name, x, y, 28, cap);
            text (x, y + 22, label, 3);
            led (x, y - 25, 9, kRd, idn ("@e", bit).toRawUTF8(), 1);
            return i;
        };
        bit[0] = prog ("pulse1", "Pulse 1", 467, 78, 0, "1", kRe); bit[1] = prog ("pulse2", "Pulse 2", 529, 78, 1, "2", kRe);
        bClear = btn ("clear", "Clear Stage", 587, 75, 30, 0xfff0f0f0);
        pStage = k ("stage", "Edit Stage", 0.0f, 648, 75, 40, nullptr, kBlk, kWht);
        tint (510, 115, "OUTPUT VOLTAGE", 3, kBu);
        bit[2] = prog ("quantize", "Quantize", 467, 165, 2, "QUANT", kBu); bit[3] = prog ("sloped", "Sloped", 527, 165, 3, "SLOPED", kBu);
        bit[4] = prog ("fullrange", "Full Range", 588, 165, 4, "FULL", kBu); bit[5] = prog ("vsource", "External Voltage", 647, 165, 5, "EXT", kBu);
        for (int i = 0; i < 5; ++i)
        {
            bOfs[i] = btn (idn ("offset", i).toRawUTF8(), idn ("Range +", i * 2).toRawUTF8(), 467.0f + 45.0f * (float) i, 258, 28, kBu);
            text (467.0f + 45.0f * (float) i, 280, (juce::String ("+") + juce::String (i * 2)).toRawUTF8(), 3);
            led (467.0f + 45.0f * (float) i, 225, 9, kRd, idn ("@ofs", i).toRawUTF8(), 1);
        }
        tint (510, 300, "OPERATING MODE", 3, kBu);
        static const char* mn[5] = { "STOP", "SUST", "ENABLE", "FIRST", "LAST" };
        static const char* mi[5] = { "opstop", "opsust", "openable", "opfirst", "oplast" };
        static const int mb[5] = { 9, 10, 11, 12, 13 };
        for (int i = 0; i < 5; ++i) bMode[i] = prog (mi[i], mn[i], 467.0f + 45.0f * (float) i, 355, mb[i], mn[i], kBu);
        tint (525, 408, "TIME RANGE", 3, kBu);
        static const char* rn[4] = { ".03", ".3", "3", "30" };
        for (int i = 0; i < 4; ++i)
        {
            bRng[i] = btn (idn ("range", i).toRawUTF8(), (juce::String ("Time Range ") + rn[i]).toRawUTF8(), 467.0f + 45.0f * (float) i, 462, 28, kBu);
            text (467.0f + 45.0f * (float) i, 484, rn[i], 3);
            led (467.0f + 45.0f * (float) i, 432, 9, kRd, idn ("@rng", i).toRawUTF8(), 1);
        }
        bit[6] = prog ("tsource", "External Time", 647, 462, 16, "EXT", kBu);

        tint (707, 45, "EXT IN", 3, kBu);
        static const char* en[4] = { "A", "B", "C", "D" };
        for (int i = 0; i < 4; ++i) iExt[i] = ji (idn ("ext", i).toRawUTF8(), (juce::String ("External ") + en[i]).toRawUTF8(), 707, 362.0f - 81.0f * (float) i, en[i], -27);
        bLoad = btn ("load", "Load Program", 716, 420, 30, 0xfff0f0f0); bSave = btn ("save", "Save Program", 716, 462, 30, 0xfff0f0f0);
        text (690, 420, "LOAD", 3); text (690, 462, "SAVE", 3);

        static const float fx[kN] = { 766, 811, 856, 901, 946, 992, 1037, 1082, 1127, 1172, 1217, 1263, 1308, 1353, 1398, 1443 };
        tint (1090, 42, "OUTPUT VOLTAGE LEVEL", 3, kBu); tint (1090, 255, "INTERVAL TIME", 3, kBu);
        for (int i = 0; i < kN; ++i)
        {
            pV[i] = fader (idn ("v", i + 1).toRawUTF8(), idn ("Voltage ", i + 1).toRawUTF8(), 0.5f, fx[i], 62, 202, kBu);
            pT[i] = fader (idn ("t", i + 1).toRawUTF8(), idn ("Time ", i + 1).toRawUTF8(), 0.3f, fx[i], 272, 415, kBu);
            led (fx[i], 232, 11, kRd, idn ("@st", i).toRawUTF8(), 1);
            text (fx[i], 217, juce::String (i + 1).toRawUTF8(), 3);
        }
        static const char* nn_[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        for (int i = 0; i < 12; ++i)
        {
            const float x = 766.0f + 45.0f * (float) i;
            note_[i] = push (idn ("note", i).toRawUTF8(), (juce::String ("Scale ") + nn_[i]).toRawUTF8(), { "Off", "On" }, 1, x, 462, 30, 0xfff0f0f0, 6);
            text (x, 488, nn_[i], 3);
        }
        tint (1400, 465, "200t", 4, kBu);
        for (auto& s : st) s.store (kDefault);
        for (auto& s : saved) s = kDefault;
    }

    juce::String getExtraState() const override
    {
        juce::StringArray s;
        for (auto& v : st) s.add (juce::String (v.load()));
        return s.joinIntoString (",");
    }
    void setExtraState (const juce::String& text_) override
    {
        const auto s = juce::StringArray::fromTokens (text_, ",", "");
        for (int i = 0; i < std::min (kN, s.size()); ++i) st[(size_t) i].store (s[i].getIntValue() & 0x1ffff);
        ++version;
    }
    int getStateVersion() const override { return version.load(); }

    int panelState (const juce::String& key) const override
    {
        const int e = shownEdit.load();
        if (key.startsWith ("@e")) return (e >> key.substring (2).getIntValue()) & 1;
        if (key.startsWith ("@ofs")) return ((e >> OfsShift) & 7) == key.substring (4).getIntValue() && (e & Full) == 0;
        if (key.startsWith ("@rng")) return ((e >> RngShift) & 3) == key.substring (4).getIntValue();
        if (key.startsWith ("@st")) return key.substring (3).getIntValue() == shownStage.load();
        if (key == "a@run") return run0.load();
        if (key == "b@run") return run1.load();
        if (key == "a@stop") return 1 - run0.load();
        if (key == "b@stop") return 1 - run1.load();
        return -1;
    }

    void prepare (double s) override { sampleRate = s; reset(); }
    void reset() override
    {
        for (auto& g : gen)
        {
            g.stage = 0; g.t = 0.0; g.running = false; g.from = 0.0f; g.out = 0.0f; g.pulse = 0; g.endPulse = 0;
            g.startE = {}; g.stopE = {}; g.strobeE = {};
        }
        showB = false;
    }

    void process (int n) override
    {
        const int edit = juce::jlimit (0, kN - 1, (int) std::lround (p (pStage) * (float) (kN - 1)));
        editScan (edit);
        for (int f = 0; f < 2; ++f)
        {
            auto& g = gen[f];
            if (g.advP.hit (on (g.bAdv))) enter (g, next (g.stage));
            if (g.startP.hit (on (g.bStart))) g.running = true;
            if (g.resetP.hit (on (g.bReset))) enter (g, 0);
            if (g.showP.hit (on (g.bShow))) showB = f == 1;
            const bool strobeBtn = g.strobeP.hit (on (g.bStrobe));
            const int mode = sel (g.sAddr);
            for (int i = 0; i < n; ++i)
            {
                const bool startHigh = sig (g.iStart, i) > 0.5f || on (g.bStart);
                if (g.startE.rising (sig (g.iStart, i))) g.running = true;
                if (g.stopE.rising (sig (g.iStop, i))) g.running = false;
                const bool strobe = g.strobeE.rising (sig (g.iStrobe, i)) || (strobeBtn && i == 0);
                const int addr = juce::jlimit (0, kN - 1, (int) std::lround (clampv (p (g.pAddr) + sig (g.iAddr, i) / 10.0f, 0.0f, 1.0f) * (float) (kN - 1)));
                if (mode == 2 && addr != g.stage) enter (g, addr);
                else if (mode == 1 && strobe) { enter (g, addr); g.running = true; }

                const int bits = st[(size_t) g.stage].load();
                static const float top[4] = { 0.03f, 0.3f, 3.0f, 30.0f };
                float tf = p (pT[g.stage]);
                if (bits & TExt) tf = clampv (sig (iExt[std::min (3, (int) (tf * 4.0f))], i) / 10.0f, 0.0f, 1.0f);
                const float mult = 0.5f * std::pow (8.0f, p (g.pMult)) * std::exp2 (sig (g.iMult, i) * (p (g.pAtt) - 0.5f) * 2.0f);
                const float seconds = std::max (0.0005f, top[(bits >> RngShift) & 3] * (1.0f + tf * 14.0f) / 15.0f * mult);

                // Zielspannung der Stufe
                float fv = p (pV[g.stage]);
                float target;
                if (bits & VExt) target = sig (iExt[std::min (3, (int) (fv * 4.0f))], i);
                else target = (bits & Full) ? fv * 10.0f : (float) (((bits >> OfsShift) & 7) * 2) + fv * 2.0f;
                if (bits & Quant) target = quantize (target);

                if (g.running && mode != 2)
                {
                    g.t += 1.0 / ((double) seconds * sampleRate);
                    if (g.t >= 1.0)
                    {
                        if ((bits & Enab) && startHigh) g.t -= std::floor (g.t);
                        else if ((bits & Sust) && startHigh) g.t = 1.0;
                        else if (bits & Stop) { g.t = 1.0; g.running = false; }
                        else
                        {
                            if ((bits & Last) || g.stage == kN - 1) g.endPulse = (int) (sampleRate * 0.005);
                            g.from = target;
                            const double rest = g.t - std::floor (g.t);
                            enter (g, next (g.stage));
                            g.t = rest;
                        }
                    }
                }
                const bool fresh = (st[(size_t) g.stage].load() & Sloped) != 0;
                if (! g.running || ! fresh) g.out = target;
                else g.out = g.from + (target - g.from) * (float) std::min (1.0, g.t);

                const int now = st[(size_t) g.stage].load();
                const float pulseOn = g.pulse > 0 ? 1.0f : 0.0f;
                out (g.oVolt)[i] = g.out;
                out (g.oTime)[i] = clampv (tf * 10.0f, 0.0f, 10.0f);
                out (g.oRef)[i] = (float) std::min (1.0, g.t);
                out (g.oAll)[i] = pulseOn;
                out (g.oP1)[i] = (now & P1) ? pulseOn : 0.0f;
                out (g.oP2)[i] = (now & P2) ? pulseOn : 0.0f;
                out (g.oEnd)[i] = g.endPulse > 0 ? 1.0f : 0.0f;
                g.pulse = std::max (0, g.pulse - 1);
                g.endPulse = std::max (0, g.endPulse - 1);
            }
        }
        shownEdit.store (st[(size_t) edit].load());
        shownStage.store (gen[showB ? 1 : 0].stage);
        run0.store (gen[0].running); run1.store (gen[1].running);
    }

private:
    struct Gen
    {
        int oRef, oTime, oVolt, oEnd, oAll, oP1, oP2, iMult, pAtt, pMult, bAdv, iStop, bStart, iStart, bReset, bShow, pAddr, sAddr, bStrobe, iStrobe, iAddr;
        int stage = 0, pulse = 0, endPulse = 0;
        double t = 0.0;
        float from = 0.0f, out = 0.0f;
        bool running = false;
        EdgeDetector startE, stopE, strobeE;
        Press advP, startP, resetP, showP, strobeP;
    };
    void enter (Gen& g, int stage) { g.stage = stage; g.t = 0.0; g.pulse = (int) (sampleRate * 0.005); }
    /** Nach einer LAST-Stufe zurueck zur naechsten FIRST-Stufe davor, sonst zur ersten. */
    int next (int stage) const
    {
        if ((st[(size_t) stage].load() & Last) || stage == kN - 1)
        {
            for (int i = stage; i >= 0; --i)
                if (st[(size_t) i].load() & First) return i;
            return 0;
        }
        return stage + 1;
    }
    float quantize (float v) const
    {
        const int base = (int) std::lround (v * 12.0f);
        for (int d = 0; d < 12; ++d)
            for (int sign : { -1, 1 })
            {
                const int c = base + sign * d;
                if (on (note_[((c % 12) + 12) % 12])) return (float) c / 12.0f;
            }
        return v;
    }
    void editScan (int edit)
    {
        int v = st[(size_t) edit].load();
        const int before = v;
        static const int masks[7] = { P1, P2, Quant, Sloped, Full, VExt, TExt };
        for (int i = 0; i < 7; ++i)
            if (bitP[(size_t) i].hit (on (bit[i]))) v ^= masks[i];
        static const int modes[5] = { Stop, Sust, Enab, First, Last };
        for (int i = 0; i < 5; ++i)
            if (modeP[(size_t) i].hit (on (bMode[i]))) v ^= modes[i];
        for (int i = 0; i < 5; ++i)
            if (ofsP[(size_t) i].hit (on (bOfs[i]))) v = (v & ~((7 << OfsShift) | Full)) | (i << OfsShift);
        for (int i = 0; i < 4; ++i)
            if (rngP[(size_t) i].hit (on (bRng[i]))) v = (v & ~(3 << RngShift)) | (i << RngShift);
        if (clearP.hit (on (bClear))) v = kDefault;
        if (v != before) { st[(size_t) edit].store (v); ++version; }
        if (saveP.hit (on (bSave)))
            for (int i = 0; i < kN; ++i) saved[(size_t) i] = st[(size_t) i].load();
        if (loadP.hit (on (bLoad)))
        {
            for (int i = 0; i < kN; ++i) st[(size_t) i].store (saved[(size_t) i]);
            ++version;
        }
    }

    Gen gen[2];
    int bit[7], bClear, pStage, bOfs[5], bMode[5], bRng[4], iExt[4], bLoad, bSave, pV[kN], pT[kN], note_[12];
    std::array<std::atomic<int>, kN> st {};
    std::array<int, kN> saved {};
    std::atomic<int> version { 0 }, shownEdit { kDefault }, shownStage { 0 }, run0 { 0 }, run1 { 0 };
    std::array<Press, 7> bitP {};
    std::array<Press, 5> modeP {}, ofsP {};
    std::array<Press, 4> rngP {};
    Press clearP, saveP, loadP;
    bool showB = false;
};
} // namespace

void registerDeviceFlight (std::vector<ModuleType>& list)
{
    more::addType<Chick> (list, "x_kueken_drum", "Bumm-Kueken Drum-Maschine", "Drums");
    more::addType<Tower> (list, "x_tower_seq", "Tower Control Sequencer", "Sequencers");
    more::addType<Marf> (list, "x_248t_marf", "248t Multi-Funktionsgenerator", "Sequencers");
}
} // namespace mod
