/* Mischpult mit Insert-Wegen und Kassetten im 500er-Format (eigene Entwuerfe). */
#include "DeviceMore.h"
#include "ModuleFactory.h"

#include <atomic>

namespace mod
{
namespace
{
using namespace more;

inline float db2lin (float db) { return std::pow (10.0f, db / 20.0f); }
inline float lin2db (float x) { return 20.0f * std::log10 (std::abs (x) + 1.0e-6f); }
inline float onePole (float ms, double sr) { return 1.0f - std::exp (-1.0f / (std::max (0.01f, ms) * 0.001f * (float) sr)); }
inline juce::String num (const char* stem, int i) { return juce::String (stem) + juce::String (i); }

/** Hochpass 2. Ordnung als Ergaenzung zu Bq. */
inline void highpass (Bq& q, float f, double sr)
{
    const float w = kTwoPi * clampv (f, 10.0f, 0.45f * (float) sr) / (float) sr, c = std::cos (w), al = std::sin (w) / 1.4142f;
    q.set ((1 + c) * 0.5f, -(1 + c), (1 + c) * 0.5f, 1 + al, -2 * c, 1 - al);
}

// ================================================================ 8 Kanaele, 2 Aux, Summen-Insert
class Desk8 : public Panel
{
    static constexpr int kCh = 8;

public:
    Desk8() : Panel ("x_desk8", 1180, 760, 3)
    {
        face (0xff2a2d33, 0xff17191d, true);
        static const uint32_t cap[kCh] = { kRd, kRd, kOr, kOr, kGn, kGn, kBl, kBl };
        for (int c = 0; c < kCh; ++c)
        {
            auto& s = ch[c];
            const float x = 60.0f + 116.0f * (float) c;
            const juce::String n = "Ch " + juce::String (c + 1) + " ";
            auto id = [c] (const char* stem) { return num (stem, c + 1); };
            line (x + 58, 16, x + 58, 744);
            tint (x, 16, num ("CH ", c + 1).toRawUTF8(), 6, cap[c]);
            s.in = ji (id ("in").toRawUTF8(), (n + "In").toRawUTF8(), x, 56, "IN", -27);
            s.send = jo (id ("send").toRawUTF8(), (n + "Insert Send").toRawUTF8(), x - 28, 112, "SND", -27);
            s.ret = ji (id ("ret").toRawUTF8(), (n + "Insert Return").toRawUTF8(), x + 28, 112, "RTN", -27);
            s.gain = k (id ("gain").toRawUTF8(), (n + "Gain").toRawUTF8(), 0.5f, x, 172, 46, nullptr, kRd); text (x, 205, "GAIN", 3);
            s.hi = k (id ("hi").toRawUTF8(), (n + "EQ High").toRawUTF8(), 0.5f, x, 240, 40, nullptr, kBlk); text (x, 270, "HI", 3);
            s.mid = k (id ("mid").toRawUTF8(), (n + "EQ Mid").toRawUTF8(), 0.5f, x, 303, 40, nullptr, kBlk); text (x, 333, "MID", 3);
            s.lo = k (id ("lo").toRawUTF8(), (n + "EQ Low").toRawUTF8(), 0.5f, x, 366, 40, nullptr, kBlk); text (x, 396, "LO", 3);
            s.a1 = k (id ("auxa").toRawUTF8(), (n + "Aux 1").toRawUTF8(), 0.0f, x - 28, 430, 36, nullptr, kBl); text (x - 28, 458, "AUX 1", 3);
            s.a2 = k (id ("auxb").toRawUTF8(), (n + "Aux 2").toRawUTF8(), 0.0f, x + 28, 430, 36, nullptr, kYl); text (x + 28, 458, "AUX 2", 3);
            s.pan = k (id ("pan").toRawUTF8(), (n + "Pan").toRawUTF8(), 0.5f, x, 492, 40, nullptr, kWht, kBlk); text (x, 522, "PAN", 3);
            s.mute = btn (id ("mute").toRawUTF8(), (n + "Mute").toRawUTF8(), x - 28, 548, 34, kRd, false); text (x - 28, 571, "MUTE", 3);
            s.solo = btn (id ("solo").toRawUTF8(), (n + "Solo").toRawUTF8(), x + 28, 548, 34, kYl, false); text (x + 28, 571, "SOLO", 3);
            s.fader = fader (id ("fader").toRawUTF8(), (n + "Fader").toRawUTF8(), 0.75f, x - 14, 590, 688, cap[c]);
            meter (id ("@m").toRawUTF8(), x + 28, 596);
            s.direct = jo (id ("direct").toRawUTF8(), (n + "Direct Out").toRawUTF8(), x, 732, nullptr);
            text (x + 34, 732, "DIR", 3);
        }
        const float m1 = 984, m2 = 1050, m3 = 1116;
        tint (1050, 16, "SUMME", 7, kWht);
        oAux[0] = jo ("aux1send", "Aux 1 Send", m1, 56, "AUX 1", -27); oAux[1] = jo ("aux2send", "Aux 2 Send", m3, 56, "AUX 2", -27);
        iRet[0] = ji ("ret1l", "Aux 1 Return L", m1 - 8, 112, "RET1 L", -27); iRet[1] = ji ("ret1r", "Aux 1 Return R", m1 + 40, 112, "R", -27);
        iRet[2] = ji ("ret2l", "Aux 2 Return L", m3 - 40, 112, "RET2 L", -27); iRet[3] = ji ("ret2r", "Aux 2 Return R", m3 + 8, 112, "R", -27);
        pRet[0] = k ("ret1lvl", "Aux 1 Return Level", 0.7f, m1 + 14, 176, 44, nullptr, kBl); text (m1 + 14, 208, "RETURN 1", 3);
        pRet[1] = k ("ret2lvl", "Aux 2 Return Level", 0.7f, m3 - 14, 176, 44, nullptr, kYl); text (m3 - 14, 208, "RETURN 2", 3);
        oIns[0] = jo ("mixsendl", "Mix Insert Send L", m1, 262, "SND L", -27); oIns[1] = jo ("mixsendr", "Mix Insert Send R", m1 + 56, 262, "SND R", -27);
        iIns[0] = ji ("mixretl", "Mix Insert Return L", m1, 320, "RTN L", -27); iIns[1] = ji ("mixretr", "Mix Insert Return R", m1 + 56, 320, "RTN R", -27);
        tint (m3 + 8, 290, "BUS", 5, kWht);
        pMono = btn ("mono", "Mono", m1 + 10, 385, 36, kWht, false); text (m1 + 10, 410, "MONO", 3);
        pDim = btn ("dim", "Dim", m1 + 66, 385, 36, kOr, false); text (m1 + 66, 410, "DIM", 3);
        pMon = k ("monitor", "Monitor Level", 0.7f, m3 + 6, 388, 50, nullptr, kBlk); text (m3 + 6, 424, "MONITOR", 3);
        pMain = fader ("main", "Main Fader", 0.75f, m1 + 6, 450, 640, kWht); text (m1 + 6, 664, "MAIN", 4);
        meter ("@mL", m2 + 6, 500); meter ("@mR", m2 + 34, 500); text (m2 + 6, 618, "L", 3); text (m2 + 34, 618, "R", 3);
        oMon[0] = jo ("monl", "Monitor L", m3 + 6, 490, "MON L", -27); oMon[1] = jo ("monr", "Monitor R", m3 + 6, 550, "MON R", -27);
        oMain[0] = jo ("outl", "Main Out L", m1 + 20, 724, "OUT L", -27); oMain[1] = jo ("outr", "Main Out R", m1 + 86, 724, "OUT R", -27);
    }

    int panelState (const juce::String& key) const override
    {
        if (! key.startsWith ("@m")) return -1;
        const auto what = key.substring (2).upToFirstOccurrenceOf ("_", false, false);
        const int step = key.fromFirstOccurrenceOf ("_", false, false).getIntValue();
        const int idx = what == "L" ? kCh : (what == "R" ? kCh + 1 : what.getIntValue() - 1);
        static const float limit[5] = { -36.0f, -24.0f, -12.0f, -6.0f, -1.0f };
        return juce::isPositiveAndBelow (idx, kCh + 2) && lin2db (level[(size_t) idx].load()) > limit[step] ? 1 : 0;
    }

    void prepare (double s) override { sampleRate = s; reset(); }
    void reset() override
    {
        for (auto& s : ch) { s.eqHi.reset(); s.eqMid.reset(); s.eqLo.reset(); s.g = 0.0f; }
        peak = {};
        for (auto& l : level) l.store (0.0f);
    }

    void process (int n) override
    {
        bool anySolo = false;
        for (auto& s : ch) anySolo = anySolo || on (s.solo);
        for (auto& s : ch)
        {
            s.eqHi.shelf (9000.0f, (p (s.hi) - 0.5f) * 30.0f, true, sampleRate);
            s.eqMid.peak (1100.0f, 0.8f, (p (s.mid) - 0.5f) * 30.0f, sampleRate);
            s.eqLo.shelf (110.0f, (p (s.lo) - 0.5f) * 30.0f, false, sampleRate);
        }
        const float smooth = onePole (5.0f, sampleRate);
        const float fall = std::exp (-1.0f / (0.3f * (float) sampleRate));
        for (int i = 0; i < n; ++i)
        {
            float l = 0.0f, r = 0.0f, a1 = 0.0f, a2 = 0.0f;
            for (int c = 0; c < kCh; ++c)
            {
                auto& s = ch[c];
                const float pre = sig (s.in, i) * db2lin ((p (s.gain) - 0.5f) * 48.0f);
                out (s.send)[i] = head_ (pre);
                float x = sig (s.ret, i, pre);                    // ohne Stecker ueberbrueckt
                x = s.eqLo.process (s.eqMid.process (s.eqHi.process (x)));
                const bool audible = ! on (s.mute) && (! anySolo || on (s.solo));
                s.g += (faderGain (p (s.fader)) * (audible ? 1.0f : 0.0f) - s.g) * smooth;
                const float y = x * s.g;
                out (s.direct)[i] = head_ (y);
                const float a = p (s.pan) * kPi * 0.5f;
                l += y * std::cos (a);
                r += y * std::sin (a);
                a1 += y * p (s.a1);
                a2 += y * p (s.a2);
                peak[(size_t) c] = std::max (std::abs (y), peak[(size_t) c] * fall);
            }
            out (oAux[0])[i] = head_ (a1);
            out (oAux[1])[i] = head_ (a2);
            for (int b = 0; b < 2; ++b)
            {
                const float left = sig (iRet[b * 2], i), right = sig (iRet[b * 2 + 1], i, left);
                l += left * p (pRet[b]) * 1.4f;
                r += right * p (pRet[b]) * 1.4f;
            }
            out (oIns[0])[i] = head_ (l);
            out (oIns[1])[i] = head_ (r);
            const float mg = faderGain (p (pMain));
            float ml = sig (iIns[0], i, l) * mg, mr = sig (iIns[1], i, r) * mg;
            if (on (pMono)) ml = mr = 0.5f * (ml + mr);
            out (oMain[0])[i] = sat (ml);
            out (oMain[1])[i] = sat (mr);
            const float mon = p (pMon) * p (pMon) * 2.0f * (on (pDim) ? 0.2f : 1.0f);
            out (oMon[0])[i] = sat (ml * mon);
            out (oMon[1])[i] = sat (mr * mon);
            peak[kCh] = std::max (std::abs (ml), peak[kCh] * fall);
            peak[kCh + 1] = std::max (std::abs (mr), peak[kCh + 1] * fall);
        }
        for (size_t c = 0; c < peak.size(); ++c) level[c].store (peak[c]);
    }

private:
    struct Strip { int in, send, ret, gain, hi, mid, lo, a1, a2, pan, mute, solo, fader, direct; Bq eqHi, eqMid, eqLo; float g = 0.0f; };
    /** Aussteuerungsreserve der Sends und Busse: weich bei rund +10 dB begrenzt. */
    static float head_ (float x) { return 3.0f * sat (x / 3.0f); }
    /** 0,75 = 0 dB, ganz unten stumm, ganz oben +7,5 dB. */
    static float faderGain (float x) { const float v = x / 0.75f; return v * v * v; }
    void meter (const char* key, float x, float yTop)
    {
        static const uint32_t col[5] = { kRd, kYl, kGn, kGn, kGn };
        for (int k_ = 0; k_ < 5; ++k_)
            led (x, yTop + 22.0f * (float) k_, 13, col[k_], (juce::String (key) + "_" + juce::String (4 - k_)).toRawUTF8(), 1);
    }

    Strip ch[kCh];
    int oAux[2], iRet[4], pRet[2], oIns[2], iIns[2], pMono, pDim, pMon, pMain, oMon[2], oMain[2];
    std::array<float, kCh + 2> peak {};
    std::array<std::atomic<float>, kCh + 2> level {};
};

// ================================================================ Gemeinsames fuer die Kassetten (1 Steckplatz = 8 HP)
class Cassette : public Panel
{
public:
    Cassette (const char* id, const char* head, const char* sub, uint32_t colour) : Panel (id, 240, 760, 3)
    {
        face (0xff33363d, 0xff1a1c20, true);
        a.frame (8, 26, 232, 96);
        tint (120, 48, head, 9, colour);
        tint (120, 80, sub, 4, kWht);
        iIn = ji ("in", "In", 62, 700, "IN", 40);
        oOut = jo ("out", "Out", 178, 700, "OUT", 40);
        bIn = sw ("bypass", "Bypass", { "Bypass", "Active" }, 1, 120, 630, 22); text (120, 670, "IN", 4);
    }
    int panelState (const juce::String& key) const override
    {
        if (key.startsWith ("@gr")) return shownGr.load() > (float) key.substring (3).getIntValue() ? 1 : 0;
        if (key == "@sig") return shownPeak.load() > 0.05f;
        if (key == "@clip") return shownPeak.load() > 0.95f;
        return -1;
    }

protected:
    int iIn = 0, oOut = 0, bIn = 0;
    std::atomic<float> shownPeak { 0.0f }, shownGr { 0.0f };

    int kn (const char* id, const char* name, float def, float x, float y, const char* label, uint32_t cap = kBlk, float d = 76)
    {
        const int i = k (id, name, def, x, y, d, nullptr, cap, cap == kWht || cap == kSil ? kBlk : kWht);
        text (x, y + d * 0.5f + 20.0f, label, 4);
        return i;
    }
    /** Anzeige der Pegelabsenkung: fuenf Lampen. */
    void grMeter (float y)
    {
        static const int db[5] = { 1, 3, 6, 10, 16 };
        for (int i = 0; i < 5; ++i)
        {
            led (48.0f + 36.0f * (float) i, y, 16, i < 3 ? kYl : kRd, num ("@gr", db[i]).toRawUTF8(), 1);
            text (48.0f + 36.0f * (float) i, y + 26, juce::String (db[i]).toRawUTF8(), 3);
        }
    }
    void sigLeds (float y)
    {
        led (80, y, 16, kGn, "@sig", 1); text (80, y + 26, "SIG", 3);
        led (160, y, 16, kRd, "@clip", 1); text (160, y + 26, "CLIP", 3);
    }
    /** Ein-/Ausschalten und Ausgabe; wet ist das bearbeitete Signal. */
    void emit (int i, float dry, float wet, float& peak)
    {
        const float y = on (bIn) ? sat (wet) : dry;
        out (oOut)[i] = y;
        peak = std::max (std::abs (y), peak * 0.9995f);
    }
};

class Preamp : public Cassette
{
public:
    Preamp() : Cassette ("x500_pre", "PRE 501", "PREAMP", kRd)
    {
        pGain = kn ("gain", "Gain", 0.2f, 120, 185, "GAIN", kRd, 120);
        pColor = kn ("color", "Color", 0.2f, 68, 322, "COLOR"); pHp = kn ("hpf", "High Pass", 0.0f, 172, 322, "HPF");
        pTrim = kn ("trim", "Output Trim", 0.5f, 120, 425, "OUTPUT", kSil);
        bPad = btn ("pad", "Pad -20 dB", 68, 520, 40, kWht, false); text (68, 550, "PAD", 4);
        bPhase = btn ("phase", "Phase Invert", 172, 520, 40, kWht, false); text (172, 550, "PHASE", 4);
        sigLeds (578);
    }
    void prepare (double s) override { sampleRate = s; reset(); }
    void reset() override { hp.reset(); dc = 0.0f; pk = 0.0f; }
    void process (int n) override
    {
        highpass (hp, 20.0f * std::pow (15.0f, p (pHp)), sampleRate);
        const float g = db2lin (p (pGain) * 40.0f - (on (bPad) ? 20.0f : 0.0f)) * (on (bPhase) ? -1.0f : 1.0f);
        const float trim = db2lin ((p (pTrim) - 0.5f) * 36.0f), col = p (pColor);
        const float a = 1.0f - std::exp (-kTwoPi * 8.0f / (float) sampleRate);
        for (int i = 0; i < n; ++i)
        {
            const float dry = sig (iIn, i);
            float x = dry * g;
            if (p (pHp) > 0.01f) x = hp.process (x);
            const float shaped = std::tanh (x * (1.0f + col * 3.0f) + col * 0.25f * x * x) / (1.0f + col);
            x += (shaped - x) * col;
            dc += a * (x - dc);
            emit (i, dry, (x - dc) * trim, pk);
        }
        shownPeak.store (pk);
    }
private:
    int pGain, pColor, pHp, pTrim, bPad, bPhase;
    Bq hp;
    float dc = 0.0f, pk = 0.0f;
};

class Equaliser : public Cassette
{
public:
    Equaliser() : Cassette ("x500_eq", "EQ 502", "3 BAND + HPF", kBl)
    {
        hiG = kn ("higain", "High Gain", 0.5f, 68, 150, "HIGH dB", kBl); hiF = kn ("hifreq", "High Frequency", 0.5f, 172, 150, "FREQ", kSil);
        miG = kn ("midgain", "Mid Gain", 0.5f, 68, 260, "MID dB", kGn); miF = kn ("midfreq", "Mid Frequency", 0.5f, 172, 260, "FREQ", kSil);
        miQ = kn ("midq", "Mid Q", 0.35f, 120, 355, "Q", kGn, 62);
        loG = kn ("logain", "Low Gain", 0.5f, 68, 450, "LOW dB", kRd); loF = kn ("lofreq", "Low Frequency", 0.4f, 172, 450, "FREQ", kSil);
        pHp = kn ("hpf", "High Pass", 0.0f, 120, 545, "HPF", kBlk, 62);
    }
    void prepare (double s) override { sampleRate = s; reset(); }
    void reset() override { hi.reset(); mid.reset(); lo.reset(); hp.reset(); pk = 0.0f; }
    void process (int n) override
    {
        hi.shelf (2000.0f * std::pow (8.0f, p (hiF)), (p (hiG) - 0.5f) * 30.0f, true, sampleRate);
        mid.peak (150.0f * std::pow (50.0f, p (miF)), 0.3f * std::pow (20.0f, p (miQ)), (p (miG) - 0.5f) * 30.0f, sampleRate);
        lo.shelf (35.0f * std::pow (12.0f, p (loF)), (p (loG) - 0.5f) * 30.0f, false, sampleRate);
        highpass (hp, 20.0f * std::pow (20.0f, p (pHp)), sampleRate);
        for (int i = 0; i < n; ++i)
        {
            const float dry = sig (iIn, i);
            float x = p (pHp) > 0.01f ? hp.process (dry) : dry;
            emit (i, dry, lo.process (mid.process (hi.process (x))), pk);
        }
        shownPeak.store (pk);
    }
private:
    int hiG, hiF, miG, miF, miQ, loG, loF, pHp;
    Bq hi, mid, lo, hp;
    float pk = 0.0f;
};

class BusComp : public Cassette
{
public:
    BusComp() : Cassette ("x500_comp", "COMP 503", "VCA KOMPRESSOR", kGn)
    {
        pThr = kn ("threshold", "Threshold", 0.6f, 68, 150, "THRESH", kGn); pRatio = kn ("ratio", "Ratio", 0.35f, 172, 150, "RATIO", kGn);
        pAtt = kn ("attack", "Attack", 0.4f, 68, 260, "ATTACK"); pRel = kn ("release", "Release", 0.4f, 172, 260, "RELEASE");
        pMake = kn ("makeup", "Makeup Gain", 0.0f, 68, 370, "MAKEUP", kSil); pMix = kn ("mix", "Mix", 1.0f, 172, 370, "MIX", kSil);
        pSc = kn ("schpf", "Sidechain High Pass", 0.0f, 120, 455, "SC HPF", kBlk, 62);
        grMeter (525);
        iSc = ji ("sidechain", "Sidechain In", 120, 560 + 22, nullptr); text (178, 582, "SC", 4);
    }
    void prepare (double s) override { sampleRate = s; reset(); }
    void reset() override { sc.reset(); env = 0.0f; pk = 0.0f; }
    void process (int n) override
    {
        const float thr = -40.0f + 40.0f * p (pThr), slope = 1.0f - 1.0f / (1.0f + p (pRatio) * p (pRatio) * 19.0f);
        const float att = onePole (0.1f * std::pow (300.0f, p (pAtt)), sampleRate), rel = onePole (20.0f * std::pow (60.0f, p (pRel)), sampleRate);
        highpass (sc, 20.0f * std::pow (20.0f, p (pSc)), sampleRate);
        float gr = 0.0f;
        for (int i = 0; i < n; ++i)
        {
            const float dry = sig (iIn, i);
            float key = sig (iSc, i, dry);
            if (p (pSc) > 0.01f) key = sc.process (key);
            const float over = std::max (0.0f, lin2db (key) - thr) * slope;
            env += (over - env) * (over > env ? att : rel);
            gr = env;
            const float wet = dry * db2lin (p (pMake) * 24.0f - env);
            emit (i, dry, dry + (wet - dry) * p (pMix), pk);
        }
        shownPeak.store (pk);
        shownGr.store (on (bIn) ? gr : 0.0f);
    }
private:
    int pThr, pRatio, pAtt, pRel, pMake, pMix, pSc, iSc;
    Bq sc;
    float env = 0.0f, pk = 0.0f;
};

class FetComp : public Cassette
{
public:
    FetComp() : Cassette ("x500_fet", "FET 504", "PEAK LIMITER", kSil)
    {
        pIn = kn ("input", "Input", 0.4f, 120, 172, "INPUT", kSil, 104);
        pOut = kn ("output", "Output", 0.5f, 120, 304, "OUTPUT", kSil, 84);
        pAtt = kn ("attack", "Attack", 0.5f, 68, 428, "ATTACK"); pRel = kn ("release", "Release", 0.5f, 172, 428, "RELEASE");
        pRatio = push ("ratio", "Ratio", { "4:1", "8:1", "12:1", "20:1", "All" }, 0, 120, 526, 40, kWht, 10); text (182, 526, "RATIO", 3);
        const char* rn[5] = { "4", "8", "12", "20", "ALL" };
        for (int i = 0; i < 5; ++i) text (48.0f + 36.0f * (float) i, 496, rn[i], 3);
        grMeter (560);
    }
    void prepare (double s) override { sampleRate = s; reset(); }
    void reset() override { env = 0.0f; pk = 0.0f; }
    void process (int n) override
    {
        static const float ratios[5] = { 4.0f, 8.0f, 12.0f, 20.0f, 40.0f };
        const int r = juce::jlimit (0, 4, sel (pRatio));
        const float slope = 1.0f - 1.0f / ratios[r], drive = db2lin (p (pIn) * 36.0f), make = db2lin ((p (pOut) - 0.5f) * 36.0f);
        const float att = onePole (0.8f * std::pow (0.025f, p (pAtt)), sampleRate);   // rechts = schneller
        const float rel = onePole (1100.0f * std::pow (0.045f, p (pRel)), sampleRate);
        float gr = 0.0f;
        for (int i = 0; i < n; ++i)
        {
            const float dry = sig (iIn, i);
            const float x = dry * drive;
            const float over = std::max (0.0f, lin2db (x) + 14.0f) * slope;
            env += (over - env) * (over > env ? att : rel);
            gr = env;
            float y = x * db2lin (-env);
            if (r == 4) y = std::tanh (y * 2.5f) * 0.5f;
            emit (i, dry, std::tanh (y * make), pk);
        }
        shownPeak.store (pk);
        shownGr.store (on (bIn) ? gr : 0.0f);
    }
private:
    int pIn, pOut, pAtt, pRel, pRatio;
    float env = 0.0f, pk = 0.0f;
};

class Gate : public Cassette
{
public:
    Gate() : Cassette ("x500_gate", "GATE 505", "GATE / EXPANDER", kYl)
    {
        pThr = kn ("threshold", "Threshold", 0.3f, 120, 180, "THRESHOLD", kYl, 110);
        pRange = kn ("range", "Range", 0.8f, 120, 310, "RANGE", kYl);
        pAtt = kn ("attack", "Attack", 0.2f, 68, 415, "ATTACK"); pRel = kn ("release", "Release", 0.35f, 172, 415, "RELEASE");
        pHold = kn ("hold", "Hold", 0.2f, 120, 500, "HOLD", kBlk, 62);
        led (188, 310, 20, kGn, "@open", 1); text (188, 338, "OPEN", 3);
        iKey = ji ("key", "Key In", 120, 578, nullptr); text (178, 578, "KEY", 4);
    }
    int panelState (const juce::String& key) const override { return key == "@open" ? shownOpen.load() : Cassette::panelState (key); }
    void prepare (double s) override { sampleRate = s; reset(); }
    void reset() override { env = 0.0f; gain = 0.0f; hold = 0; pk = 0.0f; }
    void process (int n) override
    {
        const float thr = -60.0f + 56.0f * p (pThr), floor_ = db2lin (-80.0f * p (pRange));
        const float att = onePole (0.05f * std::pow (400.0f, p (pAtt)), sampleRate), rel = onePole (10.0f * std::pow (150.0f, p (pRel)), sampleRate);
        const float fast = onePole (0.05f, sampleRate), slow = onePole (12.0f, sampleRate);
        for (int i = 0; i < n; ++i)
        {
            const float dry = sig (iIn, i);
            const float key = std::abs (sig (iKey, i, dry));
            env += (key - env) * (key > env ? fast : slow);
            if (lin2db (env) > thr) hold = (int) ((0.005f + p (pHold) * p (pHold) * 1.5f) * (float) sampleRate);
            const bool open = hold > 0;
            if (open) --hold;
            const float target = open ? 1.0f : floor_;
            gain += (target - gain) * (target > gain ? att : rel);
            emit (i, dry, dry * gain, pk);
        }
        shownPeak.store (pk);
        shownOpen.store (hold > 0);
    }
private:
    int pThr, pRange, pAtt, pRel, pHold, iKey;
    float env = 0.0f, gain = 0.0f, pk = 0.0f;
    int hold = 0;
    std::atomic<int> shownOpen { 0 };
};

class Saturator : public Cassette
{
public:
    Saturator() : Cassette ("x500_sat", "SAT 506", "SAETTIGUNG", kOr)
    {
        pDrive = kn ("drive", "Drive", 0.35f, 120, 190, "DRIVE", kOr, 130);
        pTone = kn ("tone", "Tone", 0.7f, 68, 345, "TONE"); pBias = kn ("bias", "Bias", 0.2f, 172, 345, "BIAS");
        pOut = kn ("output", "Output", 0.5f, 68, 450, "OUTPUT", kSil); pMix = kn ("mix", "Mix", 1.0f, 172, 450, "MIX", kSil);
        pMode = push ("mode", "Mode", { "Tape", "Tube", "Diode" }, 0, 120, 522, 44, kWht, 10);
        led (68, 578, 14, kOr, "@mode", 0); led (120, 578, 14, kOr, "@mode", 1); led (172, 578, 14, kOr, "@mode", 2);
        text (68, 560, "TAPE", 3); text (120, 560, "TUBE", 3); text (172, 560, "DIODE", 3);
    }
    int panelState (const juce::String& key) const override { return key == "@mode" ? sel (pMode) : Cassette::panelState (key); }
    void prepare (double s) override { sampleRate = s; reset(); }
    void reset() override { lp = dc = last = 0.0f; pk = 0.0f; }
    void process (int n) override
    {
        const int mode = sel (pMode);
        const float g = db2lin (p (pDrive) * 36.0f), bias = p (pBias) * 0.5f, make = db2lin ((p (pOut) - 0.5f) * 24.0f) / std::sqrt (g);
        const float a = 1.0f - std::exp (-kTwoPi * std::min (500.0f * std::pow (40.0f, p (pTone)), 0.45f * (float) sampleRate) / (float) sampleRate);
        const float h = 1.0f - std::exp (-kTwoPi * 8.0f / (float) sampleRate);
        auto curve = [mode] (float x)
        {
            if (mode == 0) return std::tanh (x);
            if (mode == 1) return x >= 0.0f ? 1.0f - std::exp (-x) : -0.8f * (1.0f - std::exp (x * 1.25f));
            return clampv (x, -0.7f, 0.9f);
        };
        for (int i = 0; i < n; ++i)
        {
            const float dry = sig (iIn, i);
            const float x = dry * g + bias;
            const float y = 0.5f * (curve (x) + curve (0.5f * (x + last)));   // Zwischenwert mindert Spiegelfrequenzen
            last = x;
            lp += a * (y - lp);
            dc += h * (lp - dc);
            emit (i, dry, dry + ((lp - dc) * make * 1.4f - dry) * p (pMix), pk);
        }
        shownPeak.store (pk);
    }
private:
    int pDrive, pTone, pBias, pOut, pMix, pMode;
    float lp = 0.0f, dc = 0.0f, last = 0.0f, pk = 0.0f;
};

class DeEsser : public Cassette
{
public:
    DeEsser() : Cassette ("x500_dess", "DESS 507", "DE-ESSER", 0xffd28cff)
    {
        pFreq = kn ("freq", "Frequency", 0.5f, 120, 185, "FREQUENZ", kWht, 110);
        pThr = kn ("threshold", "Threshold", 0.5f, 120, 320, "THRESHOLD", kBlk, 90);
        pRange = kn ("range", "Range", 0.5f, 120, 440, "RANGE", kBlk, 76);
        bListen = btn ("listen", "Listen", 120, 525, 40, kWht, false); text (120, 555, "LISTEN", 4);
        grMeter (578);
    }
    void prepare (double s) override { sampleRate = s; reset(); }
    void reset() override { split.reset(); env = 0.0f; pk = 0.0f; }
    void process (int n) override
    {
        highpass (split, 2000.0f * std::pow (6.0f, p (pFreq)), sampleRate);
        const float thr = -48.0f + 42.0f * p (pThr), most = p (pRange) * 20.0f;
        const float att = onePole (0.5f, sampleRate), rel = onePole (60.0f, sampleRate);
        float gr = 0.0f;
        for (int i = 0; i < n; ++i)
        {
            const float dry = sig (iIn, i);
            const float high = split.process (dry);
            const float over = std::min (most, std::max (0.0f, lin2db (high) - thr));
            env += (over - env) * (over > env ? att : rel);
            gr = env;
            const float cut = db2lin (-env);
            emit (i, dry, on (bListen) ? high : dry - high * (1.0f - cut), pk);
        }
        shownPeak.store (pk);
        shownGr.store (on (bIn) ? gr : 0.0f);
    }
private:
    int pFreq, pThr, pRange, bListen;
    Bq split;
    float env = 0.0f, pk = 0.0f;
};
/** Vierbandiger Konsolen-EQ mit zwei Kennlinien ("Braun" weicher, +-15 dB; "Schwarz" enger, +-18 dB). */
class ConsoleEq : public Cassette
{
public:
    ConsoleEq() : Cassette ("x500_eeq", "K-EQ 611", "4 BAND CONSOLE", kSil)
    {
        static const char* id[4] = { "hf", "hmf", "lmf", "lf" };
        static const char* nm[4] = { "HF", "HMF", "LMF", "LF" };
        static const uint32_t col[4] = { kRd, kGn, kBl, kOr };
        for (int b = 0; b < 4; ++b)
        {
            const float y = 122.0f + 118.0f * (float) b;
            const juce::String i (id[b]), n (nm[b]);
            pG[b] = kn ((i + "_gain").toRawUTF8(), (n + " Gain").toRawUTF8(), 0.5f, 62, y + 24, nm[b], col[b], 44);
            pF[b] = kn ((i + "_freq").toRawUTF8(), (n + " Frequency").toRawUTF8(), 0.5f, 178, y + 24, "FREQ", kSil, 44);
            if (b == 1 || b == 2)
                pQ[b] = kn ((i + "_q").toRawUTF8(), (n + " Q").toRawUTF8(), 0.4f, 120, y + 66, "Q", col[b], 40);
            else
            {
                pQ[b] = btn ((i + "_bell").toRawUTF8(), (n + " Bell").toRawUTF8(), 120, y + 66, 32, kWht, false);
                text (120, y + 92, "BELL", 3);
            }
        }
        pBlk = btn ("black", "Black (Schwarz/Braun)", 200, 580, 32, kBlk, false); text (200, 605, "BLK", 3);
    }
    void prepare (double s) override { sampleRate = s; reset(); }
    void reset() override { for (auto& f : bq) f.reset(); pk = 0.0f; }
    void process (int n) override
    {
        const bool black = on (pBlk);
        const float range = black ? 36.0f : 30.0f;
        static const float lo[4] = { 1500.0f, 600.0f, 200.0f, 30.0f }, span[4] = { 16000.0f / 1500.0f, 7000.0f / 600.0f, 2500.0f / 200.0f, 450.0f / 30.0f };
        for (int b = 0; b < 4; ++b)
        {
            const float g = (p (pG[b]) - 0.5f) * range;
            const float f = lo[b] * std::pow (span[b], p (pF[b]));
            if (b == 1 || b == 2)
            {
                float q = 0.4f * std::pow (10.0f, p (pQ[b]));
                if (black) q *= 1.0f + std::abs (g) / 18.0f;       // bei grossem Hub schmaler
                bq[b].peak (f, q, g, sampleRate);
            }
            else if (on (pQ[b]))
                bq[b].peak (f, black ? 1.3f : 0.9f, g, sampleRate);
            else
                bq[b].shelf (f, g, b == 0, sampleRate);
        }
        for (int i = 0; i < n; ++i)
        {
            const float dry = sig (iIn, i);
            float x = dry;
            for (auto& f : bq) x = f.process (x);
            emit (i, dry, x, pk);
        }
        shownPeak.store (pk);
    }
private:
    int pG[4], pF[4], pQ[4], pBlk;
    Bq bq[4];
    float pk = 0.0f;
};

/** Vorverstaerker mit mischbarer zweiter/dritter Harmonischer und 18-dB-Hochpass. */
class DrivePre : public Cassette
{
public:
    DrivePre() : Cassette ("x500_vhd", "D-PRE 512", "VARIABLE DRIVE", kRd)
    {
        pGain = kn ("gain", "Input Gain", 0.15f, 170, 160, "GAIN", kRd, 70);
        pDrv = kn ("drive", "Drive (2. - 3. Harmonische)", 0.5f, 66, 250, "2nd  3rd", kBlk, 62);
        pTrim = kn ("trim", "Trim", 0.5f, 66, 350, "TRIM", kSil, 62);
        pHp = kn ("hpf", "High Pass Frequenz", 0.25f, 170, 345, "HPF Hz", kBlk, 70);
        const char* id[6] = { "vhd", "hpf_in", "hiz", "phantom", "phase", "pad" };
        const char* nm[6] = { "VHD IN", "HPF IN", "Hi-Z", "+48V", "PHASE", "PAD" };
        static const float x[6] = { 170, 66, 66, 170, 66, 170 }, y[6] = { 250, 440, 505, 505, 570, 570 };
        for (int k_ = 0; k_ < 6; ++k_)
        {
            pSw[k_] = btn (id[k_], nm[k_], x[k_], y[k_], 36, k_ == 3 ? kRd : kWht, false);
            text (x[k_], y[k_] + 27, nm[k_], 3);
        }
        led (150, 440, 16, kGn, "@sig", 1); led (185, 440, 16, kRd, "@clip", 1); text (168, 464, "SIGNAL", 3);
    }
    void prepare (double s) override { sampleRate = s; reset(); }
    void reset() override { hp.reset(); z = 0.0f; dcIn = dcOut = lpz = 0.0f; pk = 0.0f; }
    void process (int n) override
    {
        const float f = 15.0f * std::pow (500.0f / 15.0f, p (pHp));
        highpass (hp, f, sampleRate);
        const float k1 = onePole (1000.0f / (kTwoPi * f), sampleRate), kDc = onePole (16.0f, sampleRate), kLoad = onePole (0.012f, sampleRate);
        // 20 dB Mikrofonverstaerkung entsprechen hier Pegel 1 : 1
        const float g = db2lin (p (pGain) * 55.0f - (on (pSw[5]) ? 20.0f : 0.0f));
        const float trim = db2lin ((p (pTrim) - 0.5f) * 40.0f);
        const float mix = p (pDrv), amt = 0.1f + 0.6f * p (pGain);
        for (int i = 0; i < n; ++i)
        {
            const float dry = sig (iIn, i);
            float x = dry * g * (on (pSw[4]) ? -1.0f : 1.0f);
            if (on (pSw[2])) x *= 1.12f;                                  // Hi-Z: etwas mehr Pegel, volle Hoehen
            else { lpz += (x - lpz) * kLoad; x = lpz; }
            if (on (pSw[1]))
            {
                x = hp.process (x);
                z += (x - z) * k1; x -= z;                                // dritte Flanke
            }
            if (on (pSw[0]))
            {
                const float c = clampv (x, -1.5f, 1.5f);
                const float second = c * c * 0.5f, third = -(c * c * c) * 0.33f;
                x += amt * ((1.0f - mix) * second + mix * third);
                const float y = x - dcIn + (1.0f - kDc) * dcOut;
                dcIn = x; dcOut = y; x = y;
            }
            x = std::tanh (x * 0.8f) * 1.25f;                             // Aussteuerungsgrenze
            emit (i, dry, x * trim, pk);
        }
        shownPeak.store (pk);
    }
private:
    int pGain, pDrv, pTrim, pHp, pSw[6];
    Bq hp;
    float z = 0.0f, dcIn = 0.0f, dcOut = 0.0f, lpz = 0.0f, pk = 0.0f;
};

/** Kompakter Kanalzug: Vorverstaerker, Hochpass 75 Hz, Zweiband-EQ, Ein-Knopf-Kompressor. */
class MiniStrip : public Cassette
{
public:
    MiniStrip() : Cassette ("x500_six", "KANAL 6", "PRE - EQ - COMP", kGn)
    {
        pGain = kn ("gain", "Input Gain", 0.05f, 176, 138, "GAIN", kRd, 52);
        const char* id[3] = { "phantom", "phase", "hpf" };
        const char* nm[3] = { "48V", "PHASE", "HPF 75" };
        for (int k_ = 0; k_ < 3; ++k_)
        {
            pIn[k_] = btn (id[k_], nm[k_], 42.0f + 52.0f * (float) k_, 204, 28, k_ == 0 ? kRd : kWht, false);
            text (42.0f + 52.0f * (float) k_, 228, nm[k_], 3);
        }
        static const uint32_t mc[5] = { kRd, kYl, kGn, kGn, kGn };
        for (int k_ = 0; k_ < 5; ++k_) led (40, 118.0f + 14.0f * (float) k_, 10, mc[k_], ("@m" + juce::String (4 - k_)).toRawUTF8(), 1);
        pHf = kn ("hf", "HF Gain", 0.5f, 66, 275, "HF", kBl, 52); pHfB = btn ("hf_bell", "HF Bell", 170, 275, 28, kWht, false); text (170, 298, "BELL", 3);
        pLf = kn ("lf", "LF Gain", 0.5f, 66, 350, "LF", kBl, 52); pLfB = btn ("lf_bell", "LF Bell", 170, 350, 28, kWht, false); text (170, 373, "BELL", 3);
        pEq = btn ("eq_in", "EQ IN", 120, 395, 28, kOr, false); text (162, 397, "EQ IN", 3);
        pThr = kn ("threshold", "Threshold", 0.6f, 66, 460, "THRESH", kGn, 60);
        pComp = btn ("comp_in", "COMP IN", 170, 440, 28, kGn, false); text (170, 463, "CMP IN", 3);
        for (int k_ = 0; k_ < 3; ++k_) led (146.0f + 24.0f * (float) k_, 490, 11, kYl, ("@gr" + juce::String (2 + 4 * k_)).toRawUTF8(), 1);
        text (170, 508, "GR", 3);
        iLine = ji ("line", "Line In (Front)", 70, 560, "LINE", -30);
        pHiz = btn ("hiz", "Hi-Z", 170, 560, 28, kWht, false); text (170, 583, "Hi-Z", 3);
    }
    int panelState (const juce::String& key) const override
    {
        if (key.startsWith ("@m"))
        {
            static const float limit[5] = { -36.0f, -24.0f, -12.0f, -6.0f, -1.0f };
            return lin2db (shownPeak.load()) > limit[juce::jlimit (0, 4, key.substring (2).getIntValue())] ? 1 : 0;
        }
        return Cassette::panelState (key);
    }
    void prepare (double s) override { sampleRate = s; reset(); }
    void reset() override { hp.reset(); hf.reset(); lf.reset(); env = 0.0f; pk = 0.0f; }
    void process (int n) override
    {
        highpass (hp, 75.0f, sampleRate);
        const float gh = (p (pHf) - 0.5f) * 30.0f, gl = (p (pLf) - 0.5f) * 30.0f;
        if (on (pHfB)) hf.peak (5000.0f, 0.8f, gh, sampleRate); else hf.shelf (3500.0f, gh, true, sampleRate);
        if (on (pLfB)) lf.peak (200.0f, 0.8f, gl, sampleRate); else lf.shelf (90.0f, gl, false, sampleRate);
        const float g = db2lin (-3.0f + p (pGain) * 66.0f);
        const float thr = -30.0f + 30.0f * p (pThr);            // entspricht -20 ... +10 dBu am Geraet
        const float att = onePole (8.0f, sampleRate), rel = onePole (150.0f, sampleRate);          // Zeiten in ms
        float most = 0.0f;
        for (int i = 0; i < n; ++i)
        {
            const float dry = sig (iIn, i);
            float x = isConnected (iLine) ? sig (iLine, i) * (on (pHiz) ? 1.12f : 1.0f) : dry;
            x = std::tanh (x * g * (on (pIn[1]) ? -1.0f : 1.0f) * 0.8f) * 1.25f;
            if (on (pIn[2])) x = hp.process (x);
            if (on (pEq)) x = lf.process (hf.process (x));
            if (on (pComp))
            {
                const float lvl = std::abs (x);
                env += (lvl - env) * (lvl > env ? att : rel);
                const float over = std::max (0.0f, lin2db (env) - thr);
                const float gr = over * 0.66f;                               // etwa 3 : 1
                most = std::max (most, gr);
                x *= db2lin (-gr + std::max (0.0f, -thr) * 0.33f);           // Aufholverstaerkung
            }
            emit (i, dry, x, pk);
        }
        shownPeak.store (pk);
        shownGr.store (most);
    }
private:
    int pGain, pIn[3], pHf, pHfB, pLf, pLfB, pEq, pThr, pComp, iLine, pHiz;
    Bq hp, hf, lf;
    float env = 0.0f, pk = 0.0f;
};

/** Pegelunabhaengiger Transientenformer: Differenz je zweier Huellkurven. */
class Transient : public Cassette
{
public:
    Transient() : Cassette ("x500_tdx", "TRANSIENT 1502", "SHAPER", kWht)
    {
        pAtt = kn ("attack", "Attack", 0.5f, 120, 172, "ATTACK", kBlk, 90);
        pSus = kn ("sustain", "Sustain", 0.5f, 120, 290, "SUSTAIN", kBlk, 90);
        pMix = kn ("mix", "Mix", 1.0f, 120, 408, "MIX", kBlk, 90);
        pOut = kn ("output", "Output", 1.0f, 120, 526, "OUTPUT", kBlk, 90);
        led (206, 610, 15, kGn, "@sig", 1); text (206, 634, "SIG", 3);
    }
    void prepare (double s) override { sampleRate = s; reset(); }
    void reset() override { af = as = sf = ss = 0.0f; gain = 1.0f; pk = 0.0f; }
    void process (int n) override
    {
        // Zeiten in ms
        const float up = onePole (0.2f, sampleRate), slowUp = onePole (15.0f, sampleRate), down = onePole (80.0f, sampleRate);
        const float fastDown = onePole (15.0f, sampleRate), slowDown = onePole (250.0f, sampleRate), smooth = onePole (0.5f, sampleRate);
        const float att = (p (pAtt) - 0.5f) * 30.0f, sus = (p (pSus) - 0.5f) * 48.0f;
        const float outG = db2lin (-24.0f * (1.0f - p (pOut))), mix = p (pMix);
        for (int i = 0; i < n; ++i)
        {
            const float dry = sig (iIn, i);
            const float x = std::abs (dry);
            // Attack: schneller gegen traegen Anstieg bei gleichem Abfall
            af += (x - af) * (x > af ? up : down);
            as += (x - as) * (x > as ? slowUp : down);
            // Sustain: langsamer gegen schnellen Abfall bei gleichem Anstieg
            sf += (x - sf) * (x > sf ? up : fastDown);
            ss += (x - ss) * (x > ss ? up : slowDown);
            const float dAtt = x > 1e-4f ? clampv (lin2db (af) - lin2db (as), 0.0f, 12.0f) / 12.0f : 0.0f;
            const float dSus = ss > 1e-3f ? clampv (lin2db (ss) - lin2db (sf), 0.0f, 12.0f) / 12.0f : 0.0f;
            gain += (db2lin (att * dAtt + sus * dSus) - gain) * smooth;
            const float wet = sat (dry * gain);
            emit (i, dry, (dry + (wet - dry) * mix) * outG, pk);
        }
        shownPeak.store (pk);
    }
private:
    int pAtt, pSus, pMix, pOut;
    float af = 0.0f, as = 0.0f, sf = 0.0f, ss = 0.0f, gain = 1.0f, pk = 0.0f;
};
} // namespace

void registerDeviceStudio500 (std::vector<ModuleType>& list)
{
    more::addType<Desk8> (list, "x_desk8", "Mischpult 8-Kanal", "Mischpult");
    more::addType<Preamp> (list, "x500_pre", "500 Preamp PRE 501", "500er");
    more::addType<Equaliser> (list, "x500_eq", "500 Equalizer EQ 502", "500er");
    more::addType<BusComp> (list, "x500_comp", "500 VCA-Kompressor COMP 503", "500er");
    more::addType<FetComp> (list, "x500_fet", "500 FET-Limiter FET 504", "500er");
    more::addType<Gate> (list, "x500_gate", "500 Gate GATE 505", "500er");
    more::addType<Saturator> (list, "x500_sat", "500 Saettigung SAT 506", "500er");
    more::addType<DeEsser> (list, "x500_dess", "500 De-Esser DESS 507", "500er");
    more::addType<ConsoleEq> (list, "x500_eeq", "K-EQ 611 Konsolen-EQ", "500er");
    more::addType<DrivePre> (list, "x500_vhd", "D-PRE 512 Drive-Preamp", "500er");
    more::addType<MiniStrip> (list, "x500_six", "Kanal 6 Kanalzug", "500er");
    more::addType<Transient> (list, "x500_tdx", "Transient 1502 Shaper", "500er");
}
} // namespace mod
