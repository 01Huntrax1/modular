/* Weitere Kassetten im 500er-Format. Anordnung nach den Vorlagen (Bildpunkte je 900 px Hoehe),
   Grafik, Namen und DSP sind eigene Naeherungen nach veroeffentlichten technischen Daten. */
#include "DeviceMore.h"
#include "ModuleFactory.h"

#include <atomic>

namespace mod
{
namespace
{
using namespace more;
using juce::StringArray;

inline float dbl (float db) { return std::pow (10.0f, db / 20.0f); }
inline float ldb (float x) { return 20.0f * std::log10 (std::abs (x) + 1.0e-6f); }
inline float coef (float ms, double sr) { return 1.0f - std::exp (-1.0f / (std::max (0.01f, ms) * 0.001f * (float) sr)); }
inline float expo (float lo, float hi, float t) { return lo * std::pow (hi / lo, t); }
/** Signal +-1 entspricht etwa +14 dBu am Geraet. */
constexpr float kDbu = 14.0f;

/** Saettigung mit Kleinsignal-Verstaerkung 1; asym erzeugt gerade Obertoene. */
inline float shape (float x, float drive, float asym)
{
    const float d = std::max (0.05f, drive), t = std::tanh (asym);
    return (std::tanh (d * x + asym) - t) / (d * (1.0f - t * t));
}

inline void hipass (Bq& q, float f, float Q, double sr)
{
    const float w = kTwoPi * clampv (f, 5.0f, 0.45f * (float) sr) / (float) sr, c = std::cos (w), al = std::sin (w) / (2.0f * Q);
    q.set ((1 + c) * 0.5f, -(1 + c), (1 + c) * 0.5f, 1 + al, -2 * c, 1 - al);
}
inline void lopass (Bq& q, float f, float Q, double sr)
{
    const float w = kTwoPi * clampv (f, 10.0f, 0.45f * (float) sr) / (float) sr, c = std::cos (w), al = std::sin (w) / (2.0f * Q);
    q.set ((1 - c) * 0.5f, 1 - c, (1 - c) * 0.5f, 1 + al, -2 * c, 1 - al);
}
struct OnePole
{
    float z = 0.0f;
    float low (float x, float k) { z += k * (x - z); return z; }
    float high (float x, float k) { return x - low (x, k); }
};

/** Uebertrager-Klang "Silk": Anhebung, Saettigung, Gegenentzerrung. */
struct Silk
{
    Bq pre, post;
    OnePole dc;
    void reset() { pre.reset(); post.reset(); dc.z = 0.0f; }
    void set (bool low, double sr)
    {
        pre.shelf (low ? 180.0f : 2500.0f, 7.0f, ! low, sr);
        post.shelf (low ? 180.0f : 2500.0f, -5.5f, ! low, sr);
    }
    float process (float x, float amount)
    {
        const float y = post.process (shape (pre.process (x), 0.6f + 2.4f * amount, 0.15f + 0.3f * amount));
        return dc.high (y, 0.001f);
    }
};

// ================================================================ Gemeinsames
class Slot : public Panel
{
public:
    Slot (const char* id, int slots, uint32_t top, uint32_t bottom, bool lightInk, const char* title, const char* sub, bool stereo = false)
        : Panel (id, 240.0f * (float) slots, 760, 3), width (240.0f * (float) slots), twin (stereo)
    {
        face (top, bottom, lightInk);
        text (width * 0.5f, 24, title, 8);
        if (sub != nullptr) text (width * 0.5f, 46, sub, 4);
        if (stereo)
        {
            iIn = ji ("inl", "In L", 62, 718, "IN L", -30); iInR = ji ("inr", "In R", 150, 718, "IN R", -30);
            oOut = jo ("outl", "Out L", width - 150, 718, "OUT L", -30); oOutR = jo ("outr", "Out R", width - 62, 718, "OUT R", -30);
        }
        else
        {
            iIn = ji ("in", "In", width * 0.5f - 58, 718, "IN", -30);
            oOut = jo ("out", "Out", width * 0.5f + 58, 718, "OUT", -30);
        }
    }

    int panelState (const juce::String& key) const override
    {
        if (key.startsWith ("@lv")) return ldb (shownPeak.load()) > (float) key.substring (3).getIntValue() ? 1 : 0;
        if (key.startsWith ("@gr")) return shownGr.load() > (float) key.substring (3).getIntValue() ? 1 : 0;
        return -1;
    }

protected:
    float width;
    bool twin;
    int iIn = 0, iInR = 0, oOut = 0, oOutR = 0;
    std::atomic<float> shownPeak { 0.0f }, shownGr { 0.0f };
    float peak = 0.0f, red = 0.0f;

    // Vorlagen-Koordinaten
    float vx (float px) const { return px * 0.844f + (width > 300 ? 24.0f : 12.0f); }
    static float vy (float py) { return py * 0.775f; }

    int kn (const char* id, const char* name, float def, float px, float py, float pd, const char* label, uint32_t cap = kBlk)
    {
        const float x = vx (px), y = vy (py), d = pd * 0.8f;
        const int i = k (id, name, def, x, y, d, nullptr, cap, cap == kWht || cap == kSil || cap == kCrm ? kBlk : kWht);
        if (label != nullptr) text (x, y + d * 0.5f + 13.0f, label, 4);
        return i;
    }
    /** Stufenschalter mit Skala rund um den Knopf. */
    int stp (const char* id, const char* name, const StringArray& items, int def, float px, float py, float pd, const char* label, uint32_t cap = kBlk)
    {
        const float x = vx (px), y = vy (py), d = pd * 0.8f;
        const int i = rot (id, name, items, def, x, y, d, cap);
        const int n = items.size();
        const float r = d * 0.5f + 11.0f;
        for (int s = 0; s < n; ++s)
        {
            if (n > 9 && (s % 2) != 0) continue;
            const float an = kPi * (-0.75f + 1.5f * (n > 1 ? (float) s / (float) (n - 1) : 0.5f));
            text (x + r * std::sin (an), y - r * std::cos (an), items[s].toRawUTF8(), 3);
        }
        if (label != nullptr) text (x, y + d * 0.5f + 16.0f, label, 4);
        return i;
    }
    int key (const char* id, const char* name, int def, float px, float py, const char* label, uint32_t cap = kWht)
    {
        const float x = vx (px), y = vy (py);
        const int i = push (id, name, { "Off", "On" }, def, x, y, 26, cap, 6);
        if (label != nullptr) text (x, y + 24, label, 3);
        return i;
    }
    int tog (const char* id, const char* name, const StringArray& items, int def, float px, float py, const char* label)
    {
        const float x = vx (px), y = vy (py);
        const int i = sw (id, name, items, def, x, y, 18);
        if (label != nullptr) text (x, y + 32, label, 3);
        return i;
    }
    void lamp (float px, float py, uint32_t colour) { led (vx (px), vy (py), 12, colour); }
    /** LED-Kette von unten nach oben; kind "@lv" (dB) oder "@gr" (dB Absenkung). */
    void chain (const char* kind, float px, float py0, float py1, std::initializer_list<int> steps)
    {
        const int n = (int) steps.size();
        const bool gr = kind[1] == 'g';
        int s = 0;
        for (int v : steps)
        {
            const float t = n > 1 ? (float) s / (float) (n - 1) : 0.0f;
            const float y = vy (gr ? py0 + (py1 - py0) * t : py1 - (py1 - py0) * t);
            const uint32_t c = gr ? kYl : (v >= -1 ? kRd : (v >= -9 ? kYl : kGn));
            led (vx (px), y, 9, c, (juce::String (kind) + juce::String (v)).toRawUTF8(), 1);
            ++s;
        }
    }
    void clearMeters() { peak = red = 0.0f; shownPeak.store (0.0f); shownGr.store (0.0f); }
    void publish() { shownPeak.store (peak); shownGr.store (red); red *= 0.85f; }
    void send (int out_, int i, float y)
    {
        const float v = sat (y);
        out (out_)[i] = v;
        peak = std::max (std::abs (v), peak * 0.9996f);
    }
};

// ================================================================ Passive EQs
class MidEq : public Slot
{
public:
    MidEq() : Slot ("y5_meq", 1, 0xff5f97c0, 0xff47799f, true, "MEQ-500", "MITTEN-EQ")
    {
        lamp (55, 105, kRd);
        hiB = kn ("hi_peak", "High Peak", 0.0f, 58, 190, 76, "PEAK");
        hiF = stp ("hi_freq", "High Peak kHz", { "1.2", "1.5", "2", "3", "4", "5", "8" }, 3, 182, 269, 92, "KCS");
        dip = kn ("dip", "Dip", 0.0f, 56, 392, 76, "DIP");
        dipF = stp ("dip_freq", "Dip Frequency", { "200", "300", "500", "700", "1k", "1k5", "2k", "3k", "4k", "5k", "7k" }, 4, 184, 476, 92, "FREQ");
        loB = kn ("lo_peak", "Low Peak", 0.0f, 54, 605, 76, "PEAK");
        loF = stp ("lo_freq", "Low Peak CPS", { "200", "300", "500", "700", "1k", "1k2", "1k5" }, 2, 182, 678, 92, "CPS");
        bIn = tog ("eq_in", "EQ In", { "Out", "In" }, 1, 183, 800, "IN");
    }
    void prepare (double s) override { sampleRate = s; reset(); }
    void reset() override { a1.reset(); a2.reset(); a3.reset(); clearMeters(); }
    void process (int n) override
    {
        static const float h[7] = { 1200, 1500, 2000, 3000, 4000, 5000, 8000 }, l[7] = { 200, 300, 500, 700, 1000, 1200, 1500 };
        static const float d[11] = { 200, 300, 500, 700, 1000, 1500, 2000, 3000, 4000, 5000, 7000 };
        a1.peak (h[juce::jlimit (0, 6, sel (hiF))], 1.3f, p (hiB) * 8.0f, sampleRate);
        a2.peak (d[juce::jlimit (0, 10, sel (dipF))], 0.8f, -10.0f * p (dip), sampleRate);
        a3.peak (l[juce::jlimit (0, 6, sel (loF))], 1.0f, p (loB) * 10.0f, sampleRate);
        for (int i = 0; i < n; ++i)
        {
            const float x = sig (iIn, i);
            const float y = a3.process (a2.process (a1.process (x)));
            send (oOut, i, on (bIn) ? y : x);
        }
        publish();
    }
private:
    int hiB, hiF, dip, dipF, loB, loF, bIn;
    Bq a1, a2, a3;
};

/** Programm-EQ: getrennte Tiefen-Anhebung und -Absenkung (mit versetzten Ecken), Hoehen-Glocke und Hoehen-Absenkung. */
struct Program
{
    Bq lb, lc, hb, hc;
    void reset() { lb.reset(); lc.reset(); hb.reset(); hc.reset(); }
    void set (float lowHz, float boostDb, float cutDb, float highHz, float highDb, float q, bool shelfBoost, float attHz, float attDb, double sr)
    {
        lb.shelf (lowHz * 1.3f, boostDb, false, sr);
        lc.shelf (lowHz * 3.5f, -cutDb, false, sr);
        if (shelfBoost) hb.shelf (highHz, highDb, true, sr); else hb.peak (highHz, q, highDb, sr);
        hc.shelf (attHz, -attDb, true, sr);
    }
    float process (float x) { return hc.process (hb.process (lc.process (lb.process (x)))); }
};

class ProgramS : public Slot
{
public:
    ProgramS() : Slot ("y5_eqps", 1, 0xff6e95b0, 0xff55778f, true, "EQP-500S", "PROGRAMM-EQ")
    {
        lamp (55, 105, kRd);
        aSel = stp ("atten_sel", "Atten Select", { "5", "10", "20" }, 1, 184, 150, 92, "ATTEN SEL");
        hAtt = kn ("hi_atten", "High Atten", 0.0f, 55, 232, 76, "ATTEN");
        hF = stp ("hi_freq", "High Frequency KCS", { "1", "2", "3", "4", "5", "6", "8", "10", "12", "5S", "10S" }, 6, 184, 325, 92, "KCS");
        hB = kn ("hi_boost", "High Boost", 0.0f, 55, 392, 76, "BOOST");
        bw = kn ("bandwidth", "Bandwidth", 0.5f, 184, 504, 76, "BANDWIDTH");
        lAtt = kn ("lo_atten", "Low Atten", 0.0f, 55, 605, 76, "ATTEN");
        lF = stp ("lo_freq", "Low Frequency CPS", { "30", "40", "70", "100" }, 2, 184, 682, 92, "CPS");
        lB = kn ("lo_boost", "Low Boost", 0.0f, 55, 770, 76, "BOOST");
        bIn = tog ("eq_in", "EQ In", { "Out", "In" }, 1, 189, 815, "IN");
    }
    void prepare (double s) override { sampleRate = s; reset(); }
    void reset() override { eq.reset(); clearMeters(); }
    void process (int n) override
    {
        static const float h[11] = { 1000, 2000, 3000, 4000, 5000, 6000, 8000, 10000, 12000, 5000, 10000 };
        static const float l[4] = { 30, 40, 70, 100 }, att[3] = { 5000, 10000, 20000 };
        const int f = juce::jlimit (0, 10, sel (hF));
        const bool shelf = f >= 9;
        eq.set (l[juce::jlimit (0, 3, sel (lF))], p (lB) * 13.5f, p (lAtt) * 17.5f, h[f], p (hB) * (shelf ? 14.0f : 18.0f),
                expo (3.0f, 0.5f, p (bw)), shelf, att[juce::jlimit (0, 2, sel (aSel))], p (hAtt) * 16.0f, sampleRate);
        for (int i = 0; i < n; ++i)
        {
            const float x = sig (iIn, i);
            const float y = eq.process (x);
            send (oOut, i, on (bIn) ? y : x);
        }
        publish();
    }
private:
    int aSel, hAtt, hF, hB, bw, lAtt, lF, lB, bIn;
    Program eq;
};

class ProgramWide : public Slot
{
public:
    ProgramWide() : Slot ("y5_peq", 2, 0xff5d676c, 0xff464e53, true, "PeQ-501a", "PROGRAM EQUALIZER")
    {
        lF = stp ("lo_freq", "Low Frequency CPS", { "20", "30", "60", "100", "150" }, 2, 102, 165, 104, "LOW FREQ");
        hF = stp ("hi_freq", "High Frequency KCS", { "1", "1.5", "2", "3", "4", "5", "8", "10", "12", "14", "16" }, 6, 282, 165, 104, "HIGH FREQ");
        lamp (424, 137, kRd);
        aSel = stp ("atten_sel", "Atten Select", { "5", "8", "10", "20" }, 2, 402, 308, 100, "ATTEN SEL");
        lAtt = kn ("lo_atten", "Low Atten", 0.0f, 102, 450, 104, "ATTEN");
        bw = kn ("bandwidth", "Bandwidth", 0.5f, 280, 450, 104, "BANDWIDTH");
        hAtt = kn ("hi_atten", "High Atten", 0.0f, 402, 585, 100, "ATTEN");
        lB = kn ("lo_boost", "Low Boost", 0.0f, 102, 733, 104, "BOOST");
        hB = kn ("hi_boost", "High Boost", 0.0f, 282, 733, 104, "BOOST");
        bIn = tog ("eq_in", "EQ On", { "Off", "On" }, 1, 427, 752, "EQ");
    }
    void prepare (double s) override { sampleRate = s; reset(); }
    void reset() override { eq.reset(); clearMeters(); }
    void process (int n) override
    {
        static const float h[11] = { 1000, 1500, 2000, 3000, 4000, 5000, 8000, 10000, 12000, 14000, 16000 };
        static const float l[5] = { 20, 30, 60, 100, 150 }, att[4] = { 5000, 8000, 10000, 20000 };
        eq.set (l[juce::jlimit (0, 4, sel (lF))], p (lB) * 13.5f, p (lAtt) * 17.5f, h[juce::jlimit (0, 10, sel (hF))], p (hB) * 16.0f,
                expo (3.0f, 0.5f, p (bw)), false, att[juce::jlimit (0, 3, sel (aSel))], p (hAtt) * 16.0f, sampleRate);
        for (int i = 0; i < n; ++i)
        {
            const float x = sig (iIn, i);
            const float y = shape (eq.process (x), 0.25f, 0.05f);
            send (oOut, i, on (bIn) ? y : x);
        }
        publish();
    }
private:
    int lF, hF, aSel, lAtt, bw, hAtt, lB, hB, bIn;
    Program eq;
};

class PexEq : public Slot
{
public:
    PexEq() : Slot ("y5_pex", 1, 0xff17181b, 0xff0d0e10, true, "PEX-500", "PASSIVE EQ")
    {
        hAtt = kn ("hi_atten", "High Atten", 0.0f, 170, 180, 118, "ATTEN");
        aSel = stp ("atten_freq", "Atten Frequency", { "10k", "15k", "20k" }, 1, 56, 195, 56, "HIGH");
        hB = kn ("hi_boost", "High Boost", 0.0f, 80, 338, 118, "BOOST");
        hF = stp ("hi_freq", "Boost Frequency", { "6k", "10k", "16k" }, 1, 196, 335, 56, nullptr);
        bw = kn ("bandwidth", "High Bandwidth", 0.5f, 172, 484, 118, "B/W");
        lamp (52, 520, kGn);
        lB = kn ("lo_boost", "Low Boost", 0.0f, 76, 628, 118, "BOOST");
        lF = stp ("lo_freq", "Low Frequency", { "30", "60", "100" }, 1, 196, 620, 56, "LOW");
        lAtt = kn ("lo_atten", "Low Atten", 0.0f, 170, 775, 110, "ATTEN");
        bIn = key ("eq_in", "EQ In", 1, 50, 800, "EQ IN");
    }
    void prepare (double s) override { sampleRate = s; reset(); }
    void reset() override { eq.reset(); clearMeters(); }
    void process (int n) override
    {
        static const float h[3] = { 6000, 10000, 16000 }, l[3] = { 30, 60, 100 }, att[3] = { 10000, 15000, 20000 };
        eq.set (l[juce::jlimit (0, 2, sel (lF))], p (lB) * 13.5f, p (lAtt) * 17.5f, h[juce::jlimit (0, 2, sel (hF))], p (hB) * 15.0f,
                expo (2.5f, 0.6f, p (bw)), false, att[juce::jlimit (0, 2, sel (aSel))], p (hAtt) * 16.0f, sampleRate);
        for (int i = 0; i < n; ++i)
        {
            const float x = sig (iIn, i);
            const float y = eq.process (x);
            send (oOut, i, on (bIn) ? shape (y, 0.3f, 0.08f) : x);
        }
        publish();
    }
private:
    int hAtt, aSel, hB, hF, bw, lB, lF, lAtt, bIn;
    Program eq;
};

// ================================================================ Filterbank
class FilterBank : public Slot
{
public:
    FilterBank() : Slot ("y5_565", 1, 0xff1a1b1f, 0xff101114, true, "565", "FILTER BANK")
    {
        lpSl = tog ("lp_slope", "Low Pass Slope", { "-6 dB", "-12 dB" }, 1, 30, 146, "SLOPE");
        lpF = kn ("lp_freq", "Low Pass Frequency", 1.0f, 162, 175, 112, "LOW PASS", 0xff1e9bd7);
        lpIn = tog ("lp_in", "Low Pass In", { "Out", "In" }, 0, 30, 248, "IN");
        nIn = tog ("notch_in", "Notch In", { "Out", "In" }, 0, 30, 360, "IN");
        nQ = kn ("notch_q", "Notch Q", 0.3f, 162, 347, 112, "NOTCH Q", 0xff1e9bd7);
        rng = tog ("range", "Notch Range", { "x1", "x10", "x100" }, 1, 30, 530, "RANGE");
        nF = kn ("notch_freq", "Notch Frequency", 0.5f, 162, 525, 112, "NOTCH FREQ", 0xff1e9bd7);
        hpSl = tog ("hp_slope", "High Pass Slope", { "-12 dB", "-18 dB" }, 1, 30, 644, "SLOPE");
        hpF = kn ("hp_freq", "High Pass Frequency", 0.0f, 162, 705, 112, "HIGH PASS", 0xff1e9bd7);
        hpIn = tog ("hp_in", "High Pass In", { "Out", "In" }, 0, 30, 748, "IN");
    }
    void prepare (double s) override { sampleRate = s; reset(); }
    void reset() override { lp.reset(); lp1.z = 0.0f; hp.reset(); hp1.z = 0.0f; notch.reset(); clearMeters(); }
    void process (int n) override
    {
        const bool steepLp = on (lpSl), steepHp = on (hpSl);
        const float fl = expo (500.0f, 20000.0f, p (lpF)), fh = expo (20.0f, 400.0f, p (hpF));
        static const float mult[3] = { 1.0f, 10.0f, 100.0f };
        const float fn = expo (20.0f, 200.0f, p (nF)) * mult[juce::jlimit (0, 2, sel (rng))];
        lopass (lp, fl, 0.707f, sampleRate);
        hipass (hp, fh, steepHp ? 1.0f : 0.707f, sampleRate);
        const float w = kTwoPi * clampv (fn, 10.0f, 0.45f * (float) sampleRate) / (float) sampleRate, c = std::cos (w);
        const float al = std::sin (w) / (2.0f * expo (0.95f, 15.3f, p (nQ)));
        notch.set (1, -2 * c, 1, 1 + al, -2 * c, 1 - al);
        const float kl = 1.0f - std::exp (-kTwoPi * std::min (fl, 0.45f * (float) sampleRate) / (float) sampleRate);
        const float kh = 1.0f - std::exp (-kTwoPi * fh / (float) sampleRate);
        for (int i = 0; i < n; ++i)
        {
            float x = sig (iIn, i);
            if (sel (hpIn) == 1) { x = hp.process (x); if (steepHp) x = hp1.high (x, kh); }
            if (sel (nIn) == 1) x = notch.process (x);
            if (sel (lpIn) == 1) x = steepLp ? lp.process (x) : lp1.low (x, kl);
            send (oOut, i, x);
        }
        publish();
    }
private:
    int lpSl, lpF, lpIn, nIn, nQ, rng, nF, hpSl, hpF, hpIn;
    Bq lp, hp, notch;
    OnePole lp1, hp1;
};

// ================================================================ Preamp mit Passiv-EQ
class PreEq : public Slot
{
public:
    PreEq() : Slot ("y5_6x", 1, 0xffb4aea2, 0xff918b80, false, "6X-500", "PREAMP + EQ")
    {
        gain = kn ("gain", "Gain", 0.2f, 76, 185, 118, "GAIN");
        chain ("@lv", 201, 110, 230, { -30, -18, -9, -4, -1 });
        lamp (52, 340, kGn);
        level = kn ("output", "Output", 0.6f, 162, 340, 118, "OUTPUT");
        hB = kn ("hi_boost", "High Boost", 0.0f, 80, 495, 118, "HIGH BOOST");
        hF = stp ("hi_freq", "High Frequency", { "6k", "10k", "16k" }, 1, 198, 495, 56, nullptr);
        lF = stp ("lo_freq", "Low Frequency", { "30", "60", "100" }, 1, 52, 662, 56, nullptr);
        lB = kn ("lo_boost", "Low Boost", 0.0f, 165, 662, 118, "LOW BOOST");
        bIn = key ("eq_in", "EQ In", 1, 40, 795, "EQ", kGn);
        phase = key ("phase", "Phase Invert", 0, 123, 795, "PHASE", kYl);
        pad = key ("pad", "Pad -20 dB", 0, 206, 795, "PAD", kRd);
    }
    void prepare (double s) override { sampleRate = s; reset(); }
    void reset() override { eq.reset(); dc.z = 0.0f; clearMeters(); }
    void process (int n) override
    {
        static const float h[3] = { 6000, 10000, 16000 }, l[3] = { 30, 60, 100 };
        eq.set (l[juce::jlimit (0, 2, sel (lF))], p (lB) * 13.5f, 0.0f, h[juce::jlimit (0, 2, sel (hF))], p (hB) * 15.0f, 1.0f, false, 20000.0f, 0.0f, sampleRate);
        // Gesamtbereich 65 dB; die ersten 20 dB entsprechen Pegel 1
        const float g = dbl (p (gain) * 65.0f - 13.0f - (on (pad) ? 20.0f : 0.0f)) * (on (phase) ? -1.0f : 1.0f);
        const float trim = dbl ((p (level) - 0.6f) * 40.0f);
        for (int i = 0; i < n; ++i)
        {
            float x = dc.high (shape (sig (iIn, i) * g, 0.9f, 0.18f), 0.0008f);
            if (on (bIn)) x = eq.process (x);
            send (oOut, i, x * trim);
        }
        publish();
    }
private:
    int gain, level, hB, hF, lF, lB, bIn, phase, pad;
    Program eq;
    OnePole dc;
};

// ================================================================ Konsolen-Preamp mit 3-Band-EQ
class Console1084 : public Slot
{
public:
    Console1084() : Slot ("y5_1084", 2, 0xff555a62, 0xff41454c, true, "1084-500", "MIC/LINE PREAMP + EQ")
    {
        gain = stp ("gain", "Mic Gain", { "0", "5", "10", "15", "20", "25", "30", "35", "40", "45", "50", "55", "60", "65", "70" }, 2, 112, 152, 150, "GAIN", 0xff7a2436);
        level = kn ("output", "Output Level", 0.75f, 374, 118, 80, "O/P LEVEL", 0xff7a2436);
        phase = tog ("phase", "Phase", { "0", "180" }, 0, 254, 108, "PHASE");
        lineSel = tog ("line_mode", "Mic / Line", { "Mic", "Line" }, 0, 254, 292, "MIC / LINE");
        lineG = kn ("line_gain", "Line Gain", 0.5f, 116, 355, 90, "LINE GAIN", kSil);
        hG = kn ("hi_gain", "High Gain", 0.5f, 452, 308, 90, nullptr, kSil);
        hF = stp ("hi_freq", "High Frequency", { "Off", "10k", "12k", "16k" }, 2, 292, 404, 78, nullptr, 0xff7a2436);
        bIn = tog ("eq_in", "EQ In", { "Out", "In" }, 1, 90, 460, "EQ IN");
        mG = kn ("mid_gain", "Mid Gain", 0.5f, 436, 495, 90, nullptr, kSil);
        lpF = stp ("lpf", "Low Pass", { "Off", "18k", "14k", "10k", "8k", "6k" }, 0, 122, 565, 78, "LPF", 0xff2d4a66);
        hiQ = tog ("hi_q", "High Q", { "Off", "Hi Q" }, 0, 430, 575, "HI Q");
        mF = stp ("mid_freq", "Mid Frequency", { "Off", "360", "700", "1k6", "3k2", "4k8", "7k2" }, 3, 292, 590, 78, nullptr, 0xff7a2436);
        lG = kn ("lo_gain", "Low Gain", 0.5f, 436, 672, 90, nullptr, kSil);
        hpF = stp ("hpf", "High Pass", { "Off", "45", "70", "160", "360" }, 0, 122, 736, 78, "HPF", 0xff2d4a66);
        lF = stp ("lo_freq", "Low Frequency", { "Off", "35", "60", "110", "220" }, 2, 292, 775, 78, nullptr, 0xff7a2436);
        iInst = ji ("inst", "Instrument In", vx (468), vy (780), "INST", -24);
    }
    void prepare (double s) override { sampleRate = s; reset(); }
    void reset() override { hi.reset(); mid.reset(); lo.reset(); hp.reset(); hp1.z = 0.0f; lp.reset(); dc.z = 0.0f; clearMeters(); }
    void process (int n) override
    {
        static const float hf[4] = { 0, 10000, 12000, 16000 }, mf[7] = { 0, 360, 700, 1600, 3200, 4800, 7200 };
        static const float lf[5] = { 0, 35, 60, 110, 220 }, hpv[5] = { 0, 45, 70, 160, 360 }, lpv[6] = { 0, 18000, 14000, 10000, 8000, 6000 };
        const int h = juce::jlimit (0, 3, sel (hF)), m = juce::jlimit (0, 6, sel (mF)), l = juce::jlimit (0, 4, sel (lF));
        const int hpi = juce::jlimit (0, 4, sel (hpF)), lpi = juce::jlimit (0, 5, sel (lpF));
        const bool sharp = sel (hiQ) == 1;
        hi.shelf (h ? hf[h] : 12000.0f, h ? (p (hG) - 0.5f) * 32.0f : 0.0f, true, sampleRate);
        mid.peak (m ? mf[m] : 1600.0f, sharp ? 2.2f : 0.9f, m ? (p (mG) - 0.5f) * (sharp ? 36.0f : 24.0f) : 0.0f, sampleRate);
        lo.shelf (l ? lf[l] : 60.0f, l ? (p (lG) - 0.5f) * 32.0f : 0.0f, false, sampleRate);
        hipass (hp, hpi ? hpv[hpi] : 45.0f, 1.0f, sampleRate);
        lopass (lp, lpi ? lpv[lpi] : 18000.0f, 0.707f, sampleRate);
        const float kh = 1.0f - std::exp (-kTwoPi * (hpi ? hpv[hpi] : 45.0f) / (float) sampleRate);
        const bool line = sel (lineSel) == 1;
        const float gdb = line ? (p (lineG) - 0.5f) * 40.0f : (float) sel (gain) * 5.0f - 10.0f;
        const float g = dbl (gdb) * (sel (phase) == 1 ? -1.0f : 1.0f);
        const float trim = p (level) * p (level) / (0.75f * 0.75f);
        for (int i = 0; i < n; ++i)
        {
            const float src = isConnected (iInst) ? sig (iInst, i) : sig (iIn, i);
            float x = dc.high (shape (src * g, 0.8f, 0.2f), 0.0006f);
            if (hpi) x = hp1.high (hp.process (x), kh);
            if (lpi) x = lp.process (x);
            if (sel (bIn) == 1) x = lo.process (mid.process (hi.process (x)));
            send (oOut, i, x * trim);
        }
        publish();
    }
private:
    int gain, level, phase, lineSel, lineG, hG, hF, bIn, mG, lpF, hiQ, mF, lG, hpF, lF, iInst;
    Bq hi, mid, lo, hp, lp;
    OnePole dc, hp1;
};

// ================================================================ Stereo-Transientenformer
class Envelope : public Slot
{
public:
    Envelope() : Slot ("y5_nvelope", 2, 0xff1c1d20, 0xff0f1012, true, "NV-500 ENVELOPE", nullptr, true)
    {
        static const float x[2] = { 134, 464 };
        for (int c = 0; c < 2; ++c)
        {
            const juce::String n = c == 0 ? "A " : "B ", s (c == 0 ? "1" : "2");
            att[c] = kn (("attack" + s).toRawUTF8(), (n + "Attack").toRawUTF8(), 0.5f, x[c], 148, 110, "ATTACK");
            fa[c] = kn (("freq_a" + s).toRawUTF8(), (n + "Freq A").toRawUTF8(), 0.3f, x[c], 358, 110, "FREQ A");
            sus[c] = kn (("sustain" + s).toRawUTF8(), (n + "Sustain").toRawUTF8(), 0.5f, x[c], 568, 110, "SUSTAIN");
            fs[c] = kn (("freq_s" + s).toRawUTF8(), (n + "Freq S").toRawUTF8(), 0.6f, x[c], 776, 110, "FREQ S");
        }
        autoG = key ("auto_gain", "Auto Gain", 1, 270, 120, "AUTO GAIN", kRd);
        mode[0] = tog ("mode1", "A Mode", { "Full", "Dual", "EQ" }, 0, 240, 262, "MODE A");
        mode[1] = tog ("mode2", "B Mode", { "Full", "Dual", "EQ" }, 0, 300, 262, "MODE B");
        link = key ("link", "Stereo Link", 1, 270, 600, "LINK");
        bIn = key ("on", "On", 1, 270, 700, "ON", kGn);
        led (vx (270), vy (445), 74, kSil);
        tint (vx (270), vy (445), "NV", 6, 0xff1c1d20);
    }
    void prepare (double s) override { sampleRate = s; reset(); }
    void reset() override { for (auto& c : ch) c = {}; clearMeters(); }
    void process (int n) override
    {
        const float up = coef (0.2f, sampleRate), slowUp = coef (15.0f, sampleRate), down = coef (80.0f, sampleRate);
        const float fastDown = coef (15.0f, sampleRate), slowDown = coef (250.0f, sampleRate), smooth = coef (0.5f, sampleRate);
        const bool linked = on (link);
        float ad[2], sd[2], k1[2], k2[2];
        int md[2];
        for (int c = 0; c < 2; ++c)
        {
            const int s = linked ? 0 : c;
            md[c] = sel (mode[s]);
            ad[c] = (p (att[s]) - 0.5f) * 30.0f;
            sd[c] = (p (sus[s]) - 0.5f) * 30.0f;
            const float f1 = expo (20.0f, 8000.0f, p (fa[s])), f2 = expo (30.0f, 7000.0f, p (fs[s]));
            k1[c] = 1.0f - std::exp (-kTwoPi * f1 / (float) sampleRate);
            k2[c] = 1.0f - std::exp (-kTwoPi * f2 / (float) sampleRate);
            ch[c].hi.shelf (f1, ad[c], true, sampleRate);
            ch[c].lo.shelf (f2, sd[c], false, sampleRate);
        }
        for (int i = 0; i < n; ++i)
        {
            float dry[2], lvlA[2], lvlS[2];
            dry[0] = sig (iIn, i);
            dry[1] = sig (iInR, i, dry[0]);
            for (int c = 0; c < 2; ++c)
            {
                auto& s = ch[c];
                // Full: Hochpass im Seitenweg fuer den Anschlag; Dual: oberes bzw. unteres Band
                lvlA[c] = std::abs (s.sa.high (dry[c], md[c] == 0 ? std::min (k1[c], 0.04f) : k1[c]));
                lvlS[c] = std::abs (md[c] == 1 ? s.ss_.low (dry[c], k2[c]) : dry[c]);
            }
            if (linked) { lvlA[0] = lvlA[1] = std::max (lvlA[0], lvlA[1]); lvlS[0] = lvlS[1] = std::max (lvlS[0], lvlS[1]); }
            for (int c = 0; c < 2; ++c)
            {
                auto& s = ch[c];
                const float x = lvlA[c], z = lvlS[c];
                s.af += (x - s.af) * (x > s.af ? up : down);
                s.as += (x - s.as) * (x > s.as ? slowUp : down);
                s.sf += (z - s.sf) * (z > s.sf ? up : fastDown);
                s.sl += (z - s.sl) * (z > s.sl ? up : slowDown);
                const float dA = x > 1e-4f ? clampv (ldb (s.af) - ldb (s.as), 0.0f, 12.0f) / 12.0f : 0.0f;
                const float dS = s.sl > 1e-3f ? clampv (ldb (s.sl) - ldb (s.sf), 0.0f, 12.0f) / 12.0f : 0.0f;
                const float target = dbl (ad[c] * dA + sd[c] * dS);
                s.g += (target - s.g) * smooth;
                float wet = md[c] == 2 ? s.lo.process (s.hi.process (dry[c])) : dry[c] * s.g;
                if (on (autoG)) wet *= dbl (-0.2f * std::max (0.0f, sd[c]));
                send (c == 0 ? oOut : oOutR, i, on (bIn) ? wet : dry[c]);
            }
        }
        publish();
    }
private:
    struct Ch { OnePole sa, ss_; Bq hi, lo; float af = 0, as = 0, sf = 0, sl = 0, g = 1; };
    int att[2], fa[2], sus[2], fs[2], mode[2], autoG, link, bIn;
    Ch ch[2];
};

// ================================================================ Preamp mit Klangformung und Kompressor
class Sculpt : public Slot
{
public:
    Sculpt() : Slot ("y5_skulpter", 1, 0xff202c5c, 0xff161f43, true, "SK-500", nullptr)
    {
        gain = kn ("gain", "Gain", 0.2f, 96, 108, 96, "GAIN", kWht);
        shp = kn ("shape", "Shape", 0.0f, 98, 242, 100, "SHAPE", kWht);
        lc = kn ("locut", "Low Cut", 0.0f, 100, 378, 100, "LOCUT", kWht);
        comp = kn ("comp", "Compressor", 0.0f, 100, 520, 100, "COMP", kWht);
        chain ("@lv", 197, 190, 350, { -36, -24, -18, -12, -6, -3, -1 });
        chain ("@gr", 197, 75, 160, { 2, 5, 9 });
        two = key ("shape_two", "Shape Two", 0, 197, 500, "SHAPE 2", kYl);
        pad = key ("pad", "Pad -20 dB", 0, 197, 590, "PAD", kRd);
        phase = key ("phase", "Phase Reverse", 0, 197, 680, "PHASE", kYl);
        mute = key ("mute", "Mute", 0, 197, 775, "MUTE", kRd);
        iDi = ji ("di", "Instrument In", vx (90), vy (710), "DIRECT", -28);
    }
    void prepare (double s) override { sampleRate = s; reset(); }
    void reset() override { hp.reset(); band.reset(); top.reset(); dc.z = 0.0f; env = 0.0f; clearMeters(); }
    void process (int n) override
    {
        const float f = expo (10.0f, 375.0f, p (lc)), sh = p (shp);
        hipass (hp, f, 0.707f, sampleRate);
        const bool voice = on (two);
        // Shape 1 (Instrumente): Saettigung, sanft gekappte Hoehen; Shape 2 (Stimme): Praesenz
        band.peak (voice ? 3200.0f : 110.0f, 0.7f, sh * 6.0f, sampleRate);
        top.shelf (voice ? 11000.0f : 5000.0f, sh * (voice ? 3.0f : -7.0f), true, sampleRate);
        const float g = dbl (p (gain) * 65.0f - 13.0f - (on (pad) ? 20.0f : 0.0f)) * (on (phase) ? -1.0f : 1.0f);
        const float amount = p (comp), thr = -6.0f - 30.0f * amount, rel = coef (120.0f, sampleRate);
        const float attSlow = coef (20.0f, sampleRate), attFast = coef (1.0f, sampleRate);
        for (int i = 0; i < n; ++i)
        {
            const float src = isConnected (iDi) ? sig (iDi, i) : sig (iIn, i);
            float x = hp.process (shape (src * g, 0.35f, 0.04f));
            if (sh > 0.005f)
                x = top.process (band.process (dc.high (shape (x, 1.0f + sh * (voice ? 1.5f : 3.5f), voice ? 0.1f * sh : 0.35f * sh), 0.0008f)));
            const float lvl = ldb (x);
            const float over = amount > 0.005f ? std::max (0.0f, lvl - thr) * 0.66f : 0.0f;   // 3 : 1
            // starke Transienten verkuerzen die Ansprechzeit
            env += (over - env) * (over > env ? (over - env > 8.0f ? attFast : attSlow) : rel);
            red = std::max (red, env);
            x *= dbl (-env + amount * 9.0f);
            send (oOut, i, on (mute) ? 0.0f : x);
        }
        publish();
    }
private:
    int gain, shp, lc, comp, two, pad, phase, mute, iDi;
    Bq hp, band, top;
    OnePole dc;
    float env = 0.0f;
};

// ================================================================ Stereo-Saettiger
class Karacter : public Slot
{
public:
    Karacter() : Slot ("y5_karacter", 2, 0xff232427, 0xff141518, true, "KR-500 KARACTER", "STEREO SATURATOR", true)
    {
        static const float x[2] = { 135, 400 };
        for (int c = 0; c < 2; ++c)
        {
            const juce::String n = c == 0 ? "L " : "R ", s (c == 0 ? "1" : "2");
            drv[c] = kn (("drive" + s).toRawUTF8(), (n + "Drive").toRawUTF8(), 0.3f, x[c], 130, 130, "DRIVE", kWht);
            col[c] = kn (("color" + s).toRawUTF8(), (n + "Color").toRawUTF8(), 0.5f, x[c], 345, 130, "COLOR", kWht);
            gn[c] = kn (("gain" + s).toRawUTF8(), (n + "Gain").toRawUTF8(), 0.5f, x[c], 555, 130, "GAIN", kWht);
            mix[c] = kn (("mix" + s).toRawUTF8(), (n + "Mix").toRawUTF8(), 1.0f, x[c], 765, 130, "MIX", kWht);
        }
        ms = key ("ms", "M/S Mode", 0, 268, 105, "M/S", kRd);
        turbo[1] = key ("turbo2", "R Turbo Boost", 0, 268, 190, "TURBO R", kRd);
        fet[1] = key ("fet2", "R FET Shred", 0, 268, 265, "FET R", kRd);
        act[1] = key ("on2", "R On", 1, 268, 340, "ON R", kGn);
        link = key ("link", "Stereo Link", 1, 268, 570, "LINK", kRd);
        turbo[0] = key ("turbo1", "L Turbo Boost", 0, 268, 660, "TURBO L", kRd);
        fet[0] = key ("fet1", "L FET Shred", 0, 268, 740, "FET L", kRd);
        act[0] = key ("on1", "L On", 1, 268, 818, "ON L", kGn);
    }
    void prepare (double s) override { sampleRate = s; reset(); }
    void reset() override { for (auto& c : ch) c = {}; clearMeters(); }
    void process (int n) override
    {
        const bool linked = on (link), midSide = on (ms);
        float drive[2], asym[2], level[2], wet[2];
        bool active[2];
        for (int c = 0; c < 2; ++c)
        {
            const int s = linked ? 0 : c;
            const bool shred = on (fet[s]), boost = shred && on (turbo[s]);
            drive[c] = 0.4f + p (drv[s]) * p (drv[s]) * (shred ? 24.0f : 7.0f) + (boost ? 6.0f : 0.0f);
            asym[c] = shred ? (boost ? 1.1f : 0.6f) : 0.02f;
            level[c] = dbl ((p (gn[s]) - 0.5f) * 22.0f);
            wet[c] = p (mix[s]);
            active[c] = on (act[s]);
            const float tilt = (p (col[s]) - 0.5f) * 16.0f;
            ch[c].lo.shelf (200.0f, -tilt * 0.5f, false, sampleRate);
            ch[c].hi.shelf (3000.0f, tilt * 0.5f, true, sampleRate);
        }
        for (int i = 0; i < n; ++i)
        {
            float v[2];
            v[0] = sig (iIn, i);
            v[1] = sig (iInR, i, v[0]);
            if (midSide) { const float m = 0.5f * (v[0] + v[1]), s = 0.5f * (v[0] - v[1]); v[0] = m; v[1] = s; }
            for (int c = 0; c < 2; ++c)
            {
                auto& s = ch[c];
                float x = s.hi.process (s.lo.process (v[c]));
                x = s.dc.high (shape (x, drive[c], asym[c]), 0.0008f) * std::sqrt (std::max (1.0f, drive[c]));
                if (active[c]) v[c] += (x * level[c] - v[c]) * wet[c];
            }
            if (midSide) { const float l = v[0] + v[1], r = v[0] - v[1]; v[0] = l; v[1] = r; }
            send (oOut, i, v[0]);
            send (oOutR, i, v[1]);
        }
        publish();
    }
private:
    struct Ch { Bq lo, hi; OnePole dc; };
    int drv[2], col[2], gn[2], mix[2], turbo[2], fet[2], act[2], ms, link;
    Ch ch[2];
};

// ================================================================ Induktor-EQ
class Inductor : public Slot
{
public:
    Inductor() : Slot ("y5_551", 1, 0xff292a2e, 0xff1b1c1f, true, "551", "INDUCTOR EQ")
    {
        hG = kn ("hi_gain", "High Gain", 0.5f, 74, 168, 100, "HF", kRd);
        bIn = key ("eq_in", "EQ In", 1, 182, 205, "EQ IN", kGn);
        h16 = key ("hi_16k", "8k / 16k", 0, 72, 275, "8K/16K");
        hPk = key ("hi_peak", "High Peak", 0, 72, 345, "HF PEAK");
        mF = stp ("mid_freq", "Mid Frequency", { "200", "350", "700", "1k5", "3k", "6k" }, 2, 170, 320, 80, "MID FREQ", 0xff2c3058);
        mG = kn ("mid_gain", "Mid Gain", 0.5f, 76, 455, 100, "MID", kRd);
        mQ = key ("mid_hiq", "Mid Hi-Q", 0, 182, 455, "HI Q");
        lPk = key ("lo_peak", "Low Peak", 0, 72, 590, "LF PEAK");
        lF = stp ("lo_freq", "Low Frequency", { "35", "60", "100", "220" }, 1, 170, 595, 80, "LOW FREQ", 0xff2c3058);
        lG = kn ("lo_gain", "Low Gain", 0.5f, 76, 740, 100, "LF", kRd);
        hpIn = tog ("hpf", "HPF 80 Hz", { "Out", "In" }, 0, 184, 745, "HPF");
    }
    void prepare (double s) override { sampleRate = s; reset(); }
    void reset() override { hi.reset(); mid.reset(); lo.reset(); hp.reset(); clearMeters(); }
    void process (int n) override
    {
        static const float mf[6] = { 200, 350, 700, 1500, 3000, 6000 }, lf[4] = { 35, 60, 100, 220 };
        const float hf = on (h16) ? 16000.0f : 8000.0f, gh = (p (hG) - 0.5f) * 30.0f, gm = (p (mG) - 0.5f) * 30.0f, gl = (p (lG) - 0.5f) * 30.0f;
        if (on (hPk)) hi.peak (hf, 0.9f, gh, sampleRate); else hi.shelf (hf, gh, true, sampleRate);
        // Guete waechst mit der Auslenkung, wie bei Spulen-EQs
        mid.peak (mf[juce::jlimit (0, 5, sel (mF))], (on (mQ) ? 1.6f : 0.6f) + std::abs (gm) * 0.07f, gm, sampleRate);
        const float low = lf[juce::jlimit (0, 3, sel (lF))];
        if (on (lPk)) lo.peak (low, 0.9f, gl, sampleRate); else lo.shelf (low, gl, false, sampleRate);
        hipass (hp, 80.0f, 0.707f, sampleRate);
        for (int i = 0; i < n; ++i)
        {
            float x = sig (iIn, i);
            if (sel (hpIn) == 1) x = hp.process (x);
            if (on (bIn)) x = lo.process (mid.process (hi.process (x)));
            send (oOut, i, shape (x, 0.3f, 0.06f));
        }
        publish();
    }
private:
    int hG, bIn, h16, hPk, mF, mG, mQ, lPk, lF, lG, hpIn;
    Bq hi, mid, lo, hp;
};

// ================================================================ Diodenbruecken-Kompressor
class DiodeComp : public Slot
{
public:
    DiodeComp() : Slot ("y5_535", 1, 0xff2a2b30, 0xff1b1c20, true, "535", "DIODE BRIDGE COMP")
    {
        thr = kn ("threshold", "Threshold", 0.7f, 75, 160, 100, "THRESHOLD", 0xff2c3058);
        scHp = key ("sc_hpf", "Sidechain HPF", 0, 172, 215, "S/C HPF");
        ratio = stp ("ratio", "Ratio", { "1.5", "2", "3", "4", "6", "8" }, 2, 92, 305, 80, "RATIO", 0xff2c3058);
        fast = tog ("fast", "Fast", { "Slow", "Fast" }, 0, 172, 385, "FAST");
        timing = stp ("timing", "Timing", { "Fast", "MF", "Med", "MS", "Slow", "Auto" }, 2, 94, 462, 80, "TIMING", kWht);
        blend = kn ("blend", "Blend", 1.0f, 78, 602, 100, "BLEND", kWht);
        iSc = ji ("sidechain", "Sidechain In", vx (170), vy (545), "SC", -22);
        bIn = key ("comp_in", "Comp In", 1, 170, 668, "COMP IN", kGn);
        make = kn ("gain", "Gain", 0.23f, 75, 752, 100, "GAIN", 0xff7a1f26);
        chain ("@lv", 222, 195, 390, { -30, -24, -18, -12, -9, -6, -3, -1 });
        chain ("@gr", 222, 480, 690, { 1, 2, 4, 6, 8, 12, 16, 20 });
    }
    void prepare (double s) override { sampleRate = s; reset(); }
    void reset() override { sc.reset(); env = slow = 0.0f; last = 0.0f; clearMeters(); }
    void process (int n) override
    {
        static const float ratios[6] = { 1.5f, 2, 3, 4, 6, 8 }, at[6] = { 0.75f, 2.25f, 2.25f, 4, 10, 5 }, rl[6] = { 130, 130, 400, 725, 900, 500 };
        const int t = juce::jlimit (0, 5, sel (timing));
        const float speed = sel (fast) == 1 ? 0.7f : 1.0f;
        const float att = coef (at[t] * speed, sampleRate), rel = coef (rl[t] * speed, sampleRate);
        const float slowUp = coef (200.0f, sampleRate), slowDown = coef (1000.0f * speed, sampleRate);
        const float threshold = -25.0f + 45.0f * p (thr) - kDbu, slope = 1.0f - 1.0f / ratios[juce::jlimit (0, 5, sel (ratio))];
        const float gain = dbl (-6.0f + 26.0f * p (make));
        hipass (sc, 150.0f, 0.707f, sampleRate);
        for (int i = 0; i < n; ++i)
        {
            const float dry = sig (iIn, i);
            float key = sig (iSc, i, last);                      // Regelung vom Ausgang (rueckwaerts)
            if (on (scHp)) key = sc.process (key);
            const float over = std::max (0.0f, ldb (key) - threshold);
            const float want = std::min (30.0f, over * slope * ratios[juce::jlimit (0, 5, sel (ratio))] * 0.7f);
            env += (want - env) * (want > env ? att : rel);
            slow += (env - slow) * (env > slow ? slowUp : slowDown);
            const float gr = t == 5 ? std::max (env, slow) : env;
            // die Bruecke faerbt staerker, je mehr sie regelt
            float x = dry * dbl (-gr);
            last = x;
            x = shape (x, 0.3f + gr * 0.03f, 0.06f + gr * 0.006f);
            red = std::max (red, on (bIn) ? gr : 0.0f);
            const float wet = x * gain;
            send (oOut, i, on (bIn) ? dry + (wet - dry) * p (blend) : dry);
        }
        publish();
    }
private:
    int thr, scHp, ratio, fast, timing, blend, iSc, bIn, make;
    Bq sc;
    float env = 0.0f, slow = 0.0f, last = 0.0f;
};

// ================================================================ Preamp / DI / Kompressor
class PreDi : public Slot
{
public:
    PreDi() : Slot ("y5_517", 1, 0xffdcdee2, 0xffc3c6cc, false, "517", "MIC PRE + DI + COMP")
    {
        gain = stp ("gain", "Mic Gain", { "0", "6", "12", "18", "24", "30", "36", "42", "48", "54", "60", "66" }, 2, 96, 150, 88, "MIC GAIN", 0xffa81e22);
        phase = key ("phase", "Phase Invert", 0, 182, 190, "PHASE");
        comp = kn ("comp", "Compressor", 0.0f, 172, 295, 96, "COMPRESSOR", kWht);
        led (vx (66), vy (300), 14, kGn, "@gr1", 1); text (vx (66), vy (300) + 18, "ACTIVE", 2);
        blend = kn ("blend", "Blend Inst / Mic", 1.0f, 82, 412, 96, "INST - MIC", 0xff2c3058);
        silk = key ("silk", "Silk", 0, 182, 450, "SILK");
        vpIn = key ("variphase_in", "Vari-Phase In", 0, 62, 540, "V-PH IN");
        vp = kn ("variphase", "Vari-Phase", 0.5f, 172, 545, 96, "VARI-PHASE", kWht);
        inst = kn ("inst_gain", "Inst Gain", 0.3f, 76, 668, 96, "INST GAIN", 0xffa81e22);
        thru = jo ("thru", "Inst Thru", vx (72), vy (790), "THRU", -24);
        iDi = ji ("inst", "Instrument In", vx (188), vy (790), "INST", -24);
    }
    void prepare (double s) override { sampleRate = s; reset(); }
    void reset() override { sk.reset(); z1 = z2 = 0.0f; env = 0.0f; clearMeters(); }
    void process (int n) override
    {
        sk.set (false, sampleRate);
        const float gm = dbl ((float) sel (gain) * 6.0f - 12.0f) * (on (phase) ? -1.0f : 1.0f), gi = dbl (p (inst) * 30.0f);
        // Allpass: Eckfrequenz bestimmt die Phasendrehung
        const float t = std::tan (kPi * std::min (expo (20.0f, 8000.0f, p (vp)), 0.45f * (float) sampleRate) / (float) sampleRate);
        const float c = (t - 1.0f) / (t + 1.0f);
        const float amount = p (comp), thr = -4.0f - 32.0f * amount, att = coef (10.0f, sampleRate), rel = coef (250.0f, sampleRate);
        const float mixMic = isConnected (iDi) ? p (blend) : 1.0f;
        for (int i = 0; i < n; ++i)
        {
            const float di = sig (iDi, i);
            out (thru)[i] = di;
            const float mic = sig (iIn, i) * gm;
            float d = di * gi;
            if (on (vpIn))
            {
                const float y = c * d + z1; z1 = d - c * y;
                const float y2 = c * y + z2; z2 = y - c * y2;
                d = y2;
            }
            float x = shape (mic * mixMic + d * (1.0f - mixMic), 0.4f, 0.05f);
            const float over = amount > 0.005f ? std::max (0.0f, ldb (x) - thr) * (0.3f + 0.45f * amount) : 0.0f;
            env += (over - env) * (over > env ? att : rel);
            red = std::max (red, env);
            x *= dbl (-env + amount * 10.0f);                     // automatischer Ausgleich
            if (on (silk)) x = sk.process (x, 0.6f);
            send (oOut, i, x);
        }
        publish();
    }
private:
    int gain, phase, comp, blend, silk, vpIn, vp, inst, thru, iDi;
    Silk sk;
    float z1 = 0.0f, z2 = 0.0f, env = 0.0f;
};

// ================================================================ Bandmaschinen-Klang
class Tape : public Slot
{
public:
    Tape() : Slot ("y5_542", 1, 0xffe2e4e8, 0xffc9ccd2, false, "542", "TAPE EMULATOR")
    {
        trim = kn ("trim", "Trim", 0.5f, 81, 180, 96, "TRIM", 0xffa81e22);
        tape = key ("tape_in", "Tape Effect In", 1, 176, 275, "TAPE IN");
        sat_ = kn ("saturation", "Saturation", 0.3f, 81, 365, 96, "SATURATION", 0xff2c3058);
        ips = tog ("ips", "Tape Speed", { "30 ips", "15 ips" }, 0, 176, 452, "IPS");
        blend = kn ("blend", "Blend", 1.0f, 81, 548, 96, "BLEND", 0xff2c3058);
        silk = tog ("silk", "Silk", { "Off", "Red", "Blue" }, 0, 178, 625, "SILK");
        texture = kn ("texture", "Texture", 0.5f, 81, 738, 96, "TEXTURE", kCrm);
        chain ("@lv", 216, 235, 395, { -30, -24, -18, -12, -9, -6, -3, -1 });
        chain ("@lv", 216, 510, 675, { -36, -18, -12, -6, -1 });
    }
    void prepare (double s) override { sampleRate = s; reset(); }
    void reset() override { bump.reset(); roll.reset(); pre.reset(); de.reset(); sk.reset(); dc.z = 0.0f; clearMeters(); }
    void process (int n) override
    {
        const bool slow = sel (ips) == 1;
        bump.peak (slow ? 65.0f : 120.0f, 0.9f, slow ? 3.5f : 1.5f, sampleRate);
        lopass (roll, slow ? 15000.0f : 22000.0f, 0.6f, sampleRate);
        pre.shelf (4000.0f, slow ? 6.0f : 4.0f, true, sampleRate);
        de.shelf (4000.0f, slow ? -6.0f : -4.0f, true, sampleRate);
        const int s = sel (silk);
        sk.set (s == 2, sampleRate);
        const float t = dbl ((p (trim) - 0.5f) * 24.0f), drive = 0.3f + p (sat_) * p (sat_) * 6.0f;
        for (int i = 0; i < n; ++i)
        {
            const float dry = sig (iIn, i) * t;
            float x = dry;
            if (on (tape))
            {
                x = de.process (dc.high (shape (pre.process (x), drive, 0.12f), 0.0008f));
                x = roll.process (bump.process (x));
                x = dry + (x - dry) * p (blend);
            }
            if (s != 0) x = sk.process (x, p (texture));
            send (oOut, i, x);
        }
        publish();
    }
private:
    int trim, tape, sat_, ips, blend, silk, texture;
    Bq bump, roll, pre, de;
    Silk sk;
    OnePole dc;
};

// ================================================================ Preamp mit Silk
class PreSilk : public Slot
{
public:
    PreSilk() : Slot ("y5_511", 1, 0xffe6e8ec, 0xffcdd0d6, false, "511", "MIC PRE + SILK")
    {
        trim = kn ("trim", "Trim", 0.5f, 79, 158, 96, "TRIM", kWht);
        lamp (174, 120, kGn);
        phase = key ("phase", "Phase Invert", 0, 174, 245, "PHASE", kBlk);
        gain = stp ("gain", "Gain", { "0", "6", "12", "18", "24", "30", "36", "42", "48", "54", "60", "66" }, 2, 94, 332, 88, "GAIN", 0xffa81e22);
        hpf = kn ("hpf", "HPF Frequency", 0.2f, 79, 500, 96, "HPF", 0xff2c3058);
        hpIn = key ("hpf_in", "HPF In", 0, 174, 590, "HPF", kBlk);
        texture = kn ("texture", "Texture", 0.3f, 79, 678, 96, "TEXTURE", kCrm);
        silk = key ("silk", "Silk", 0, 174, 765, "SILK", kRd);
        chain ("@lv", 212, 260, 470, { -36, -24, -18, -12, -9, -6, -3, -1 });
    }
    void prepare (double s) override { sampleRate = s; reset(); }
    void reset() override { hp.reset(); sk.reset(); clearMeters(); }
    void process (int n) override
    {
        hipass (hp, expo (20.0f, 250.0f, p (hpf)), 0.707f, sampleRate);
        sk.set (false, sampleRate);
        const float g = dbl ((float) sel (gain) * 6.0f - 12.0f) * (on (phase) ? -1.0f : 1.0f), t = dbl ((p (trim) - 0.5f) * 12.0f);
        for (int i = 0; i < n; ++i)
        {
            float x = shape (sig (iIn, i) * g, 0.35f, 0.04f);
            if (on (hpIn)) x = hp.process (x);
            if (on (silk)) x = sk.process (x, p (texture));
            send (oOut, i, x * t);
        }
        publish();
    }
private:
    int trim, phase, gain, hpf, hpIn, texture, silk;
    Bq hp;
    Silk sk;
};

// ================================================================ VCA-Kompressor / Limiter
class VcaComp : public Slot
{
public:
    VcaComp() : Slot ("y5_543", 1, 0xffd6d9de, 0xffbcc0c8, false, "543", "COMP / LIMITER")
    {
        thr = kn ("threshold", "Threshold", 0.7f, 98, 162, 100, "THRESHOLD", 0xff2c3058);
        scHp = key ("sc_hpf", "Sidechain HPF", 0, 172, 232, "SC HPF");
        ratio = kn ("ratio", "Ratio", 0.4f, 98, 307, 100, "RATIO", kWht);
        fb = key ("feedback", "Feed Back", 0, 172, 375, "FF/FB");
        attack = kn ("attack", "Attack", 0.3f, 98, 448, 100, "ATTACK", kWht);
        rms = key ("rms", "RMS / Peak", 0, 172, 515, "RMS");
        release = kn ("release", "Release", 0.35f, 98, 592, 100, "RELEASE", kWht);
        bIn = key ("comp_in", "Comp In", 1, 172, 662, "IN", kGn);
        make = kn ("makeup", "Makeup Gain", 0.23f, 98, 742, 100, "MAKE UP", 0xffa81e22);
        iSc = ji ("sidechain", "Sidechain In", vx (195), vy (760), "SC", -22);
        chain ("@lv", 222, 195, 390, { -30, -24, -18, -12, -9, -6, -3, -1 });
        chain ("@gr", 222, 480, 690, { 1, 2, 4, 6, 8, 12, 16, 20 });
    }
    void prepare (double s) override { sampleRate = s; reset(); }
    void reset() override { sc.reset(); env = power = 0.0f; last = 0.0f; clearMeters(); }
    void process (int n) override
    {
        const float threshold = -30.0f + 50.0f * p (thr) - kDbu;
        const float r = expo (1.1f, 40.0f, p (ratio)), slope = 1.0f - 1.0f / r;
        const float att = coef (20.0f + 55.0f * p (attack), sampleRate), rel = coef (expo (100.0f, 2500.0f, p (release)), sampleRate);
        const float window = coef (10.0f, sampleRate), gain = dbl (-6.0f + 26.0f * p (make));
        hipass (sc, 250.0f, 0.707f, sampleRate);
        for (int i = 0; i < n; ++i)
        {
            const float dry = sig (iIn, i);
            float key = isConnected (iSc) ? sig (iSc, i) : (on (fb) ? last : dry);
            if (on (scHp)) key = sc.process (key);
            power += (key * key - power) * window;
            const float level = on (rms) ? ldb (std::sqrt (std::max (0.0f, power))) + 3.0f : ldb (key);
            // Rueckwaerts-Regelung braucht mehr Schleifenverstaerkung fuer dieselbe Kennlinie
            const float k = on (fb) && ! isConnected (iSc) ? std::min (8.0f, r - 1.0f) : slope;
            const float over = std::max (0.0f, level - threshold) * k;
            env += (over - env) * (over > env ? att : rel);
            last = dry * dbl (-env);
            red = std::max (red, on (bIn) ? env : 0.0f);
            send (oOut, i, on (bIn) ? last * gain : dry);
        }
        publish();
    }
private:
    int thr, scHp, ratio, fb, attack, rms, release, bIn, make, iSc;
    Bq sc;
    float env = 0.0f, power = 0.0f, last = 0.0f;
};
// ================================================================ Roehre, Preamps, Air-Band
/** 12AX7-Stufe mit waehlbarer Anodenspannung, Filtern vor oder nach der Roehre. */
class TubeDrive : public Slot
{
public:
    TubeDrive() : Slot ("y5_sheat", 1, 0xffd2352c, 0xff9c1f1a, true, "SPACE WARMER", "ROEHREN-DRIVE")
    {
        drive = kn ("drive", "Drive", 0.35f, 120, 125, 80, "DRIVE", kBlk);
        heat = tog ("heat", "Heat", { "35V", "70V", "140V" }, 1, 60, 235, "HEAT 35/70/140");
        level = kn ("level", "Level", 0.6f, 150, 330, 80, "LEVEL", kRd);
        hicut = kn ("hicut", "Hi Cut", 1.0f, 120, 465, 66, "HI-CUT", kBlk);
        eq = tog ("eq", "EQ", { "Post", "Off", "Pre" }, 1, 60, 575, "POST/OFF/PRE");
        locut = kn ("locut", "Lo Cut", 0.0f, 120, 690, 66, "LO-CUT", kBlk);
        bIn = key ("in", "In", 1, 120, 805, "IN", kWht);
        lamp (190, 805, kGn);
    }
    void prepare (double s) override { sampleRate = s; reset(); }
    void reset() override { lp.reset(); hp.reset(); dc.z = 0.0f; clearMeters(); }
    void process (int n) override
    {
        lopass (lp, expo (1000.0f, 20000.0f, p (hicut)), 0.707f, sampleRate);
        hipass (hp, expo (20.0f, 500.0f, p (locut)), 0.707f, sampleRate);
        // weniger Spannung: fruehere und schiefere Verzerrung, weniger Verstaerkung
        static const float head[3] = { 0.25f, 0.6f, 1.3f }, asym[3] = { 0.6f, 0.35f, 0.15f }, gain[3] = { 4.5f, 22.0f, 40.0f };
        const int h = juce::jlimit (0, 2, sel (heat)), mode = sel (eq);
        const float in_ = expo (0.06f, 1.0f, p (drive)) * gain[h], out_ = p (level) * p (level) * 2.0f;
        for (int i = 0; i < n; ++i)
        {
            const float x = sig (iIn, i);
            float y = x;
            if (mode == 2) y = hp.process (lp.process (y));
            y = dc.high (shape (y * in_ / head[h], 1.0f, asym[h]) * head[h], 0.001f);
            if (mode == 0) y = hp.process (lp.process (y));
            send (oOut, i, on (bIn) ? y * out_ : x);
        }
        publish();
    }
private:
    int drive, heat, level, hicut, eq, locut, bIn;
    Bq lp, hp;
    OnePole dc;
};

/** Konsolen-Vorverstaerker im 73er-Stil; die Schalter unterscheiden sich je nach Kassette. */
class Pre73 : public Slot
{
protected:
    using Slot::Slot;
    Bq hp, bass, air;
    OnePole dc;
    int gain = -1, outK = -1, loZ = -1, pad = -1, phase = -1, hpf = -1, lineSel = -1;

    void prepare (double s) override { sampleRate = s; reset(); }
    void reset() override { hp.reset(); bass.reset(); air.reset(); dc.z = 0.0f; clearMeters(); }
    void process (int n) override
    {
        const bool low = loZ >= 0 && on (loZ);
        bass.shelf (90.0f, low ? 0.6f : 1.8f, false, sampleRate);
        air.shelf (14000.0f, low ? -0.5f : 1.0f, true, sampleRate);
        const float f = hpf >= 0 ? p (hpf) : 0.0f;
        if (hpf >= 0) hipass (hp, expo (20.0f, 300.0f, f), 0.9f, sampleRate);
        const float g = dbl (p (gain) * 45.0f - 15.0f - (pad >= 0 && on (pad) ? 20.0f : 0.0f) - (lineSel >= 0 && on (lineSel) ? 20.0f : 0.0f));
        const float o = outK >= 0 ? p (outK) * p (outK) * 1.6f : 1.0f;
        const float sign = phase >= 0 && on (phase) ? -1.0f : 1.0f;
        for (int i = 0; i < n; ++i)
        {
            float y = air.process (bass.process (sig (iIn, i) * g));
            y = dc.high (shape (y, 0.9f, 0.22f), 0.001f);
            if (f > 0.01f) y = hp.process (y);
            send (oOut, i, y * o * sign);
        }
        publish();
    }
};

class Pre73Mp : public Pre73
{
public:
    Pre73Mp() : Pre73 ("y5_73mp", 1, 0xff52708c, 0xff3b546b, true, "73 MP", "MIC/LINE-PREAMP")
    {
        gain = kn ("gain", "Gain", 0.4f, 120, 170, 130, "GAIN", kRd);
        key ("ln", "Line/Mic (Kennzeichnung)", 0, 105, 310, "LN", kWht);
        loZ = key ("z", "Impedanz 300 Ohm", 0, 105, 385, "Z", kWht);
        phase = key ("phase", "Phase", 0, 105, 460, "PHASE", kWht);
        key ("p48", "48V", 0, 105, 535, "48V", kWht);
        outK = kn ("output", "Output", 0.75f, 120, 670, 76, "OUTPUT", kSil);
        lamp (190, 535, kRd);
    }
};

class Pre73Ez : public Pre73
{
public:
    Pre73Ez() : Pre73 ("y5_ez73", 1, 0xff24406a, 0xff162a4a, true, "EZ-73", "PREAMP")
    {
        gain = kn ("gain", "Gain", 0.4f, 120, 240, 130, "GAIN 20...65", kRd);
        outK = kn ("trim", "Trim", 0.75f, 165, 405, 36, "TRIM", kOr);
        key ("p48", "48V", 0, 120, 540, "48V", kSil);
        loZ = key ("z", "Impedanz 300 Ohm", 0, 120, 665, "300/1200", kSil);
        phase = key ("phase", "Phase", 0, 120, 790, "-/+ PHASE", kSil);
        lamp (60, 540, kRd);
    }
};

class Pre73Jr : public Pre73
{
public:
    Pre73Jr() : Pre73 ("y5_73jr", 1, 0xff30353c, 0xff1d2126, true, "73 JUNIOR", "MIC/LINE/DI")
    {
        gain = kn ("gain", "Gain", 0.4f, 120, 165, 130, "GAIN", kRd);
        loZ = key ("loz", "Lo Z", 0, 70, 325, "LO-Z", kWht);
        pad = key ("pad", "Pad -20 dB", 0, 170, 325, "PAD", kRd);
        lineSel = key ("line", "Line", 0, 70, 405, "LINE", kBl);
        key ("p48", "48V", 0, 170, 405, "48V", kWht);
        phase = key ("phase", "Phase", 0, 70, 485, "PHASE", kWht);
        hpf = kn ("hpf", "High Pass", 0.0f, 120, 600, 80, "HPF", kSil);
        outK = kn ("output", "Output Trim", 0.75f, 70, 750, 60, "OUT", kBlk);
        lamp (175, 750, kGn);
    }
};

/** Sauberer Vorverstaerker mit sanftem Air-Band (2,5 bis 40 kHz). */
class AirPre : public Slot
{
public:
    AirPre() : Slot ("y5_preq4", 1, 0xff1f9be0, 0xff1273b4, true, "PREQ-4", "PREAMP + AIR BAND")
    {
        freq = stp ("air_freq", "Air Band kHz", { "2.5", "5", "10", "20", "40" }, 2, 120, 115, 76, "VARI AIR", kBl);
        airG = kn ("air_gain", "Air Gain", 0.0f, 120, 275, 76, "AIR GAIN", kYl);
        gain = kn ("gain", "Gain", 0.25f, 120, 415, 90, "GAIN", kRd);
        g28 = key ("plus28", "Gain +28", 0, 70, 545, "+28", kWht);
        airIn = key ("air_in", "Air Band In", 1, 170, 545, "AIR BAND", kBl);
        pad = key ("pad", "Pad -20 dB", 0, 70, 660, "PAD -20", kWht);
        hpf = key ("hpf", "70 Hz High Pass", 0, 170, 660, "70 HZ", kWht);
        key ("p48", "48V", 0, 70, 775, "48V", kRd);
        phase = key ("phase", "Phase", 0, 170, 775, "PHASE", kWht);
        chain ("@lv", 205, 370, 470, { -18, -1 });
    }
    void prepare (double s) override { sampleRate = s; reset(); }
    void reset() override { air.reset(); hp.reset(); clearMeters(); }
    void process (int n) override
    {
        static const float hz[5] = { 2500, 5000, 10000, 20000, 40000 };
        // sehr flache Kurve: Eckfrequenz bei halber Hoehe des Regals
        const int f = juce::jlimit (0, 4, sel (freq));
        air.shelf (std::min (hz[f], 0.4f * (float) sampleRate), p (airG) * 12.0f, true, sampleRate);
        hipass (hp, 70.0f, 0.707f, sampleRate);
        const float g = dbl (p (gain) * 37.0f - 10.0f + (on (g28) ? 28.0f : 0.0f) - (on (pad) ? 20.0f : 0.0f));
        const float sign = on (phase) ? -1.0f : 1.0f;
        for (int i = 0; i < n; ++i)
        {
            float y = sig (iIn, i) * g;
            if (on (hpf)) y = hp.process (y);
            if (on (airIn)) y = air.process (y);
            send (oOut, i, y * sign);
        }
        publish();
    }
private:
    int freq, airG, gain, g28, airIn, pad, hpf, phase;
    Bq air, hp;
};

/** Roehren-Vorverstaerker mit Aussteuerungsanzeige und gerastetem Ausgang. */
class RedStripe : public Slot
{
public:
    RedStripe() : Slot ("y5_572", 1, 0xffe4e4e6, 0xffc3c4c8, false, "572 RED LINE", "ROEHREN-PREAMP/DI")
    {
        chain ("@lv", 45, 80, 190, { -30, -20, -14, -9, -5, -1 });
        lamp (170, 130, kRd);
        outK = stp ("output", "Output", { "-12", "-10", "-8", "-6", "-4", "-2", "0", "+2", "+4", "+6", "+8" }, 6, 120, 360, 90, "OUTPUT", kBlk);
        hpf = key ("hpf", "High Pass", 0, 60, 525, "HPF", kWht);
        key ("p48", "48V", 0, 140, 525, "+48V", kWht);
        pad = key ("pad", "Pad -20 dB", 0, 60, 615, "-20DB", kWht);
        phase = key ("phase", "Phase", 0, 140, 615, "PHASE", kWht);
        di = key ("di", "DI (hochohmig)", 0, 200, 570, "DI", kRd);
        gain = kn ("gain", "Gain", 0.4f, 120, 745, 90, "GAIN", kBlk);
    }
    void prepare (double s) override { sampleRate = s; reset(); }
    void reset() override { hp.reset(); top.reset(); dc.z = 0.0f; sag = 0.0f; clearMeters(); }
    void process (int n) override
    {
        hipass (hp, 80.0f, 0.707f, sampleRate);
        top.shelf (9000.0f, on (di) ? -1.5f : 0.8f, true, sampleRate);
        const float g = dbl (p (gain) * 48.0f - 14.0f - (on (pad) ? 20.0f : 0.0f));
        const float o = dbl (-12.0f + 2.0f * (float) sel (outK)) * (on (phase) ? -1.0f : 1.0f);
        const float k = coef (60.0f, sampleRate);
        for (int i = 0; i < n; ++i)
        {
            float y = top.process (sig (iIn, i) * g);
            if (on (hpf)) y = hp.process (y);
            sag += k * (std::abs (y) - sag);                      // Netzteil gibt bei Pegel leicht nach
            y = dc.high (shape (y, 0.8f + 0.3f * sag, 0.3f), 0.001f) / (1.0f + 0.15f * sag);
            send (oOut, i, y * o);
        }
        publish();
    }
private:
    int outK, hpf, pad, phase, di, gain;
    Bq hp, top;
    OnePole dc;
    float sag = 0.0f;
};
} // namespace

void registerDeviceRack500 (std::vector<ModuleType>& list)
{
    more::addType<MidEq> (list, "y5_meq", "500 Mitten-EQ MEQ-500", "500er");
    more::addType<ProgramS> (list, "y5_eqps", "500 Programm-EQ EQP-500S", "500er");
    more::addType<ProgramWide> (list, "y5_peq", "500 Programm-EQ PeQ-501a", "500er");
    more::addType<PexEq> (list, "y5_pex", "500 Passiv-EQ PEX-500", "500er");
    more::addType<FilterBank> (list, "y5_565", "500 Filterbank 565", "500er");
    more::addType<PreEq> (list, "y5_6x", "500 Preamp/EQ 6X-500", "500er");
    more::addType<Console1084> (list, "y5_1084", "500 Konsolen-Preamp/EQ 1084-500", "500er");
    more::addType<Envelope> (list, "y5_nvelope", "500 Stereo-Transienten NV-500", "500er");
    more::addType<Sculpt> (list, "y5_skulpter", "500 Klangform-Preamp SK-500", "500er");
    more::addType<Karacter> (list, "y5_karacter", "500 Stereo-Saettiger KR-500", "500er");
    more::addType<Inductor> (list, "y5_551", "500 Induktor-EQ 551", "500er");
    more::addType<DiodeComp> (list, "y5_535", "500 Dioden-Kompressor 535", "500er");
    more::addType<PreDi> (list, "y5_517", "500 Preamp/DI/Comp 517", "500er");
    more::addType<Tape> (list, "y5_542", "500 Band-Emulator 542", "500er");
    more::addType<PreSilk> (list, "y5_511", "500 Mic-Preamp 511", "500er");
    more::addType<VcaComp> (list, "y5_543", "500 Kompressor 543", "500er");
    more::addType<TubeDrive> (list, "y5_sheat", "500 Roehren-Drive Space Warmer", "500er");
    more::addType<Pre73Mp> (list, "y5_73mp", "500 Mic-Preamp 73 MP", "500er");
    more::addType<Pre73Ez> (list, "y5_ez73", "500 Mic-Preamp EZ-73", "500er");
    more::addType<Pre73Jr> (list, "y5_73jr", "500 Mic-Preamp 73 Junior", "500er");
    more::addType<AirPre> (list, "y5_preq4", "500 Preamp mit Air-Band PreQ-4", "500er");
    more::addType<RedStripe> (list, "y5_572", "500 Roehren-Preamp 572 Red Line", "500er");
}
} // namespace mod
