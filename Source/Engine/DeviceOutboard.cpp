/*
    Outboard nach Vorbildern: passiver Mastering-EQ (PASS-Q 1650), Roehren-EQ HG-Q, Saettiger HG-2 und die
    Teile eines kompakten 12-Kanal-Pults (MG-12) als 500er-Kassetten. Eckwerte nach Handbuechern und
    Produktangaben; Klang ist eine eigene Naeherung, Frontplatten selbst gezeichnet.
*/
#include "DeviceMore.h"

#include <atomic>

namespace mod
{
namespace
{
using namespace more;
using juce::String;
using juce::StringArray;

constexpr uint32_t kAmber = 0xffffc98a;

inline float dbGain (float db) { return std::pow (10.0f, db / 20.0f); }
/** 0,75 = 0 dB, ganz oben +10 dB, unten stumm. */
inline float faderGain (float x) { return x >= 0.75f ? std::pow (10.0f, (x - 0.75f) * 2.0f) : std::pow (x / 0.75f, 3.0f); }

/** 6-dB-Kuhschwanz wie in passiven Netzwerken. */
struct Shelf1
{
    float a = 0.1f, g = 1.0f, z = 0.0f;
    void set (float f, float db, double sr) { a = 1.0f - std::exp (-kTwoPi * std::min (f, 0.45f * (float) sr) / (float) sr); g = dbGain (db); }
    float low (float x)  { z += a * (x - z); return x + (g - 1.0f) * z; }
    float high (float x) { z += a * (x - z); return x + (g - 1.0f) * (x - z); }
};

class Desk : public Panel
{
public:
    Desk (const char* id, float w, const char* title, uint32_t top, uint32_t bottom) : Panel (id, w, 760, 3)
    {
        face (top, bottom, true);
        text (w * 0.5f, 20, title, 9);
    }
    void prepare (double s) override { Module::prepare (s); reset(); }
    int panelState (const String& key) const override
    {
        if (! key.startsWith ("@m")) return -1;
        return level.load() > key.substring (2).getIntValue() ? 1 : 0;
    }

protected:
    int kn (const String& id, const String& name, float def, float x, float y, float d, const char* label, uint32_t cap = kBlk)
    {
        if (label != nullptr) text (x, y - d * 0.5f - 15.0f, label, 5);
        return Panel::k (id.toRawUTF8(), name.toRawUTF8(), def, x, y, d, nullptr, cap);
    }
    int stp (const String& id, const String& name, const StringArray& items, int def, float x, float y, float w, const char* label)
    {
        const int i = addParam (ParamInfo::choice (id, name, items, def));
        a.add (Abs::K::Param, id, X (x - w * 0.5f) / 2, X (y - 13) / 2, X (w) / 2, X (26) / 2, 12, kAmber);
        if (label != nullptr) text (x, y - 20, label, 5);
        return i;
    }
    int key (const String& id, const String& name, int def, float x, float y, uint32_t cap, const char* label)
    {
        const int i = addParam (ParamInfo::choice (id, name, { "Off", "On" }, def));
        a.add (Abs::K::Param, id, X (x) / 2 - 11, X (y) / 2 - 7, 22, 14, 11, cap);
        if (label != nullptr) text (x, y - 22, label, 5);
        return i;
    }
    /** Pegelanzeige: n Leuchtdioden von unten nach oben, Schwellen in Schritten von 6 dB. */
    void meter (float x, float yBottom, int n, float dy)
    {
        for (int s = 0; s < n; ++s)
            led (x, yBottom - dy * (float) s, 9, s >= n - 1 ? kRd : (s >= n - 3 ? kYl : kGn), ("@m" + String (s * 12 / n)).toRawUTF8(), 1);
    }
    /** Stufe 0..12 aus dem Spitzenwert (6 dB je Stufe, 12 = Uebersteuerung). */
    void report (float peak) { level.store (juce::jlimit (0, 12, (int) std::floor (20.0f * std::log10 (peak + 1.0e-6f) / 6.0f) + 12)); }

    std::atomic<int> level { 0 };
};

// ================================================================ passiver Mastering-EQ
const StringArray kPassF[6] {
    { "30", "42", "60", "75", "95", "110", "140", "180", "270", "320", "400", "600" },          // LF-
    { "10", "15", "18", "26", "40", "54", "80", "120", "180", "240", "380", "550" },            // LF+
    { "200", "250", "360", "500", "800", "1k", "1k5", "2k", "2k5", "3k5", "4k3", "6k" },        // MF-
    { "220", "320", "460", "720", "1k3", "1k8", "2k3", "2k8", "3k3", "4k", "4k5", "4k8" },      // MF+
    { "580", "780", "1k2", "1k8", "2k5", "3k9", "5k2", "7k8", "11k", "14k", "18k", "22k" },     // HF-
    { "5k", "6k", "7k", "8k6", "10k", "12k", "14k", "16k", "18k", "20k", "25k", "35k" } };      // HF+

float hz (const String& s)
{
    const int k = s.indexOfChar ('k');
    if (k < 0) return s.getFloatValue();
    return 1000.0f * s.substring (0, k).getFloatValue() + 100.0f * s.substring (k + 1).getFloatValue();
}

class PassQ : public Desk
{
public:
    PassQ() : Desk ("x_passq", 1200, "PASS-Q 1650  PASSIVE MASTERING EQUALIZER", 0xff1d1d20, 0xff0d0d0f)
    {
        static const char* const band[6] = { "LF -", "LF +", "MF -", "MF +", "HF -", "HF +" };
        static const char* const id[6] = { "lfc", "lfb", "mfc", "mfb", "hfc", "hfb" };
        static const int def[6] = { 2, 6, 4, 3, 7, 4 };
        for (int c = 0; c < 2; ++c)
        {
            const float o = c == 0 ? 0.0f : 640.0f;
            const String pre = c == 0 ? "l" : "r", nm = c == 0 ? "1 " : "2 ";
            // Cut links, Boost rechts: LF unten, MF Mitte, HF oben
            static const float px[6] = { 60, 500, 60, 500, 60, 500 }, py[6] = { 560, 560, 350, 350, 140, 140 };
            for (int b = 0; b < 6; ++b)
            {
                const float x = o + px[b], y = py[b], in_ = b % 2 == 0 ? 100.0f : -100.0f;
                auto& k_ = ch[c];
                k_.f[b] = stp (pre + id[b] + "f", nm + band[b] + " Frequenz", kPassF[b], def[b], x + in_ * 0.9f, y + 62, 96, nullptr);
                k_.g[b] = kn (pre + id[b], nm + band[b] + " Gain", 0.0f, x, y, 66, band[b]);
            }
            ch[c].q = kn (pre + "q", nm + "HF Q", 1.0f, o + 280, 140, 60, "Q");
            ch[c].out = kn (pre + "out", nm + "Output", 0.5f, o + 280, 390, 120, "OUTPUT");
            text (o + 280, 520, c == 0 ? "1" : "2", 16);
        }
        pByp = key ("bypass", "Bypass", 0, 600, 300, kRd, "BYPASS");
        pLink = key ("link", "Link 1 > 2", 1, 600, 370, kWht, "LINK");
        meter (600, 640, 8, 22);
        iL = ji ("inl", "In L", 206, 714, "IN 1", -28); iR = ji ("inr", "In R", 270, 714, "IN 2", -28);
        oL = jo ("outl", "Out L", 930, 714, "OUT 1", -28); oR = jo ("outr", "Out R", 994, 714, "OUT 2", -28);
    }
    void reset() override { for (auto& c : ch) { for (auto& s : c.sh) s.z = 0.0f; c.cut.reset(); c.boost.reset(); c.air.reset(); } peak = 0.0f; }
    void process (int n) override
    {
        const double sr = sampleRate;
        const bool link = on (pLink);
        for (int c = 0; c < 2; ++c)
        {
            auto& d = ch[c];
            const auto& s = ch[link ? 0 : c];
            const auto f = [this, &s] (int b) { return hz (kPassF[b][juce::jlimit (0, 11, sel (s.f[b]))]); };
            d.sh[0].set (f (0), -22.0f * p (s.g[0]), sr);
            d.sh[1].set (f (1), 17.0f * p (s.g[1]), sr);
            d.sh[2].set (f (4), -14.5f * p (s.g[4]), sr);
            d.cut.peak (f (2), 0.7f, -11.5f * p (s.g[2]), sr);
            d.boost.peak (f (3), 0.7f, 10.0f * p (s.g[3]), sr);
            // proportionale Guete: volle Anhebung nur bei Q = 1
            const float q = 0.1f + 0.9f * p (s.q);
            d.air.peak (f (5), 0.25f + 1.25f * q, 12.5f * p (s.g[5]) * (0.28f + 0.72f * q), sr);
            d.gain = dbGain ((p (s.out) - 0.5f) * 20.0f);
        }
        const bool byp = on (pByp);
        const float fall = std::exp (-1.0f / (0.3f * (float) sr));
        for (int i = 0; i < n; ++i)
        {
            const float l = sig (iL, i), in_[2] = { l, sig (iR, i, l) };
            for (int c = 0; c < 2; ++c)
            {
                auto& d = ch[c];
                float x = in_[c];
                float y = d.sh[2].high (d.sh[1].low (d.sh[0].low (x)));
                y = d.air.process (d.boost.process (d.cut.process (y)));
                y = sat (y * d.gain * 0.5f) * 2.0f;     // viel Aussteuerungsreserve (120 V)
                const float res = byp ? x : y;
                out (c == 0 ? oL : oR)[i] = res;
                peak = std::max (std::abs (res), peak * fall);
            }
        }
        report (peak);
    }
private:
    struct Chan { int f[6] {}, g[6] {}, q = 0, out = 0; Shelf1 sh[3]; Bq cut, boost, air; float gain = 1.0f; };
    Chan ch[2];
    int pByp = 0, pLink = 0, iL = 0, iR = 0, oL = 0, oR = 0;
    float peak = 0.0f;
};

// ================================================================ Roehren-EQ HG-Q
const StringArray kHgF[3] {
    { "30", "50", "70", "100", "140", "200", "280", "400" },
    { "220", "330", "460", "650", "900", "1k2", "1k8", "2k5" },
    { "2k", "3k5", "5k", "6k5", "7k", "10k", "12k", "15k" } };
const StringArray kHgHpf { "Off", "20", "30", "45", "70", "100" };

class HgQ : public Desk
{
public:
    HgQ() : Desk ("x_hgq", 1500, "HG-Q  STEREO TUBE EQUALIZER", 0xff191b1f, 0xff0b0c0e)
    {
        static const char* const band[3] = { "LOW", "MID", "HIGH" };
        static const int def[3] = { 3, 3, 3 };
        for (int c = 0; c < 2; ++c)
            for (int b = 0; b < 3; ++b)
            {
                const float x = (c == 0 ? 100.0f : 990.0f) + 205.0f * (float) b;
                const String pre = (c == 0 ? "l" : "r") + String (b), nm = String (c == 0 ? "L/M " : "R/S ") + band[b] + " ";
                auto& k_ = ch[c].band[b];
                text (x, 55, band[b], 8);
                k_.boost = kn (pre + "boost", nm + "Boost", 0.0f, x - 48, 110, 58, "BOOST", kBl);
                k_.sat = kn (pre + "sat", nm + "Saturation", 0.0f, x + 48, 110, 44, "SAT", kOr);
                k_.cut = kn (pre + "cut", nm + "Cut", 0.0f, x - 48, 225, 58, "CUT", kRd);
                k_.par = key (pre + "par", nm + "Parallel", 0, x + 48, 228, kBl, "PAR");
                k_.qb = kn (pre + "qb", nm + "Q Boost", 0.4f, x - 48, 330, 38, "Q BOOST");
                k_.qc = kn (pre + "qc", nm + "Q Cut", 0.4f, x + 48, 330, 38, "Q CUT");
                k_.fb = stp (pre + "fb", nm + "Boost Frequenz", kHgF[b], def[b], x, 410, 130, "BOOST FREQ");
                k_.fc = stp (pre + "fc", nm + "Cut Frequenz", kHgF[b], def[b], x, 472, 130, "CUT FREQ");
            }
        for (int c = 0; c < 2; ++c)
        {
            const float x = c == 0 ? 305.0f : 1195.0f;
            ch[c].hpf = stp (c == 0 ? "lhpf" : "rhpf", c == 0 ? "L/M High Pass" : "R/S High Pass", kHgHpf, 0, x, 560, 130, "HPF");
            ch[c].solo = key (c == 0 ? "msolo" : "ssolo", c == 0 ? "Mid Solo" : "Side Solo", 0, c == 0 ? 690.0f : 810.0f, 190, kWht, c == 0 ? "M SOLO" : "S SOLO");
        }
        pOn = key ("on", "EQ In", 1, 750, 110, kBl, "IN");
        pMs = key ("ms", "Mid/Side", 0, 690, 280, kBl, "M/S");
        pX2 = key ("x2", "2X", 0, 750, 280, kOr, "2X");
        pLink = key ("link", "Link", 1, 810, 280, kWht, "LINK");
        pAtt = stp ("att", "Output Attenuation", { "0 dB", "-1 dB", "-2 dB", "-3 dB", "-4 dB" }, 0, 750, 370, 120, "ATT");
        meter (750, 600, 8, 22);
        iL = ji ("inl", "In L", 60, 714, "IN L", -28); iR = ji ("inr", "In R", 124, 714, "IN R", -28);
        oL = jo ("outl", "Out L", 1376, 714, "OUT L", -28); oR = jo ("outr", "Out R", 1440, 714, "OUT R", -28);
    }
    void reset() override
    {
        for (auto& c : ch) { c.hp.reset(); for (auto& b : c.band) { b.up.reset(); b.down.reset(); } }
        peak = 0.0f;
    }
    void process (int n) override
    {
        const double sr = sampleRate;
        const bool link = on (pLink), ms = on (pMs), active = on (pOn);
        const float range = on (pX2) ? 16.0f : 8.0f;
        const int hpSel[2] = { sel (ch[0].hpf), sel (ch[link ? 0 : 1].hpf) };
        for (int c = 0; c < 2; ++c)
        {
            auto& d = ch[c];
            const auto& s = ch[link ? 0 : c];
            for (int b = 0; b < 3; ++b)
            {
                auto& t = d.band[b];
                const auto& k_ = s.band[b];
                const float fb = hz (kHgF[b][sel (k_.fb)]), fc = hz (kHgF[b][sel (k_.fc)]);
                const float qb = p (k_.qb), qc = p (k_.qc);
                // Tiefen und Hoehen: Q ganz links = Kuhschwanz
                if (b != 1 && qb < 0.02f) t.up.shelf (std::min (fb, 0.45f * (float) sr), p (k_.boost) * range, b == 2, sr);
                else                      t.up.peak (fb, 0.3f + 3.7f * qb * qb, p (k_.boost) * range, sr);
                if (b != 1 && qc < 0.02f) t.down.shelf (std::min (fc, 0.45f * (float) sr), -p (k_.cut) * range, b == 2, sr);
                else                      t.down.peak (fc, 0.3f + 3.7f * qc * qc, -p (k_.cut) * range, sr);
                t.drive = p (k_.sat);
                t.parallel = on (k_.par);
            }
            if (hpSel[c] > 0)
            {
                const float w = kTwoPi * hz (kHgHpf[hpSel[c]]) / (float) sr, cs = std::cos (w), al = std::sin (w) * 0.707f;
                d.hp.set ((1 + cs) * 0.5f, -(1 + cs), (1 + cs) * 0.5f, 1 + al, -2 * cs, 1 - al);
            }
        }
        const float att = dbGain (-(float) sel (pAtt)), fall = std::exp (-1.0f / (0.3f * (float) sr));
        const bool soloM = on (ch[0].solo), soloS = on (ch[1].solo);
        for (int i = 0; i < n; ++i)
        {
            const float l = sig (iL, i), r = sig (iR, i, l);
            float v[2] = { l, r };
            if (ms) { v[0] = 0.5f * (l + r); v[1] = 0.5f * (l - r); }
            for (int c = 0; c < 2; ++c)
            {
                auto& d = ch[c];
                float x = v[c];
                if (! active) continue;
                if (hpSel[c] > 0) x = d.hp.process (x);
                for (auto& t : d.band)
                {
                    const float src = x;
                    const float cut = t.down.process (src);
                    const float feed = t.parallel ? src : cut;
                    float add = t.up.process (feed) - feed;
                    // die Roehre saettigt nur den angehobenen Anteil
                    if (t.drive > 0.0f) add += t.drive * ((std::tanh (add * 4.0f + 0.3f) - std::tanh (0.3f)) * 0.35f - add);
                    x = cut + add;
                }
                v[c] = x;
            }
            if (ms)
            {
                const float m = soloS && ! soloM ? 0.0f : v[0], s = soloM && ! soloS ? 0.0f : v[1];
                v[0] = m + s; v[1] = m - s;
            }
            for (int c = 0; c < 2; ++c)
            {
                const float y = clampv (v[c] * att, -6.0f, 6.0f);
                out (c == 0 ? oL : oR)[i] = y;
                peak = std::max (std::abs (y), peak * fall);
            }
        }
        report (peak);
    }
private:
    struct Band { int boost = 0, sat = 0, cut = 0, par = 0, qb = 0, qc = 0, fb = 0, fc = 0; Bq up, down; float drive = 0.0f; bool parallel = false; };
    struct Chan { Band band[3]; int hpf = 0, solo = 0; Bq hp; };
    Chan ch[2];
    int pOn = 0, pMs = 0, pX2 = 0, pLink = 0, pAtt = 0, iL = 0, iR = 0, oL = 0, oR = 0;
    float peak = 0.0f;
};

// ================================================================ Roehrensaettiger HG-2
class Hg2 : public Desk
{
public:
    Hg2() : Desk ("x_hg2", 960, "HG-2  TUBE SATURATION", 0xff1b1c20, 0xff0c0d0f)
    {
        pOn = key ("on", "Bypass / In", 1, 70, 330, kBl, "IN / BYP");
        pFreq = stp ("satfreq", "Saturation Frequency", { "Low", "Flat", "High" }, 1, 200, 130, 130, "SAT. FREQ");
        pSat = kn ("saturation", "Saturation", 0.0f, 200, 330, 80, "SATURATION");
        pSatIn = key ("satin", "Saturation In/Out", 0, 150, 450, kBl, "IN / OUT");
        pAlt = key ("alt", "Alt Tube", 0, 250, 450, kBl, "ALT TUBE");
        pPent = kn ("pentode", "Pentode", 0.4f, 340, 270, 100, "PENTODE");
        pTri = kn ("triode", "Triode", 0.3f, 640, 270, 100, "TRIODE");
        pAir = key ("air", "Air", 0, 590, 450, kBl, "AIR");
        pTrim = kn ("trim", "Trim", 0.5f, 690, 430, 46, "TRIM");
        pOut = kn ("output", "Output", 0.5f, 830, 270, 100, "OUTPUT");
        meter (470, 520, 12, 30); meter (510, 520, 12, 30);
        iL = ji ("inl", "In L", 60, 714, "IN L", -28); iR = ji ("inr", "In R", 124, 714, "IN R", -28);
        iCv = ji ("cv", "Saturation CV", 220, 714, "CV SAT", -28);
        oL = jo ("outl", "Out L", 836, 714, "OUT L", -28); oR = jo ("outr", "Out R", 900, 714, "OUT R", -28);
    }
    void reset() override { for (auto& c : ch) c = {}; peak = 0.0f; }
    void process (int n) override
    {
        const float sr = (float) sampleRate;
        const bool active = on (pOn), satIn = on (pSatIn), alt = on (pAlt), air = on (pAir);
        const int freq = sel (pFreq);
        const float pent = dbGain (p (pPent) * 30.0f - 8.0f), tri = dbGain (p (pTri) * 30.0f - 12.0f);
        const float trim = dbGain ((p (pTrim) - 0.5f) * 12.0f), level = dbGain ((p (pOut) - 0.5f) * 24.0f);
        const float lp = 1.0f - std::exp (-kTwoPi * 300.0f / sr), hp = 1.0f - std::exp (-kTwoPi * 3000.0f / sr);
        const float dcA = 1.0f - kTwoPi * 8.0f / sr, fall = std::exp (-1.0f / (0.3f * sr));
        for (auto& c : ch) c.air.set (10000.0f, air ? 4.0f : 0.0f, sampleRate);
        for (int i = 0; i < n; ++i)
        {
            const float amount = clampv (p (pSat) + sig (iCv, i), 0.0f, 1.0f);
            const float l = sig (iL, i), in_[2] = { l, sig (iR, i, l) };
            for (int k_ = 0; k_ < 2; ++k_)
            {
                auto& c = ch[k_];
                const float dry = in_[k_] * trim;
                c.lo += lp * (dry - c.lo);
                c.hi += hp * (dry - c.hi);
                const float band = freq == 0 ? c.lo : (freq == 2 ? dry - c.hi : dry);
                float sum = 0.0f;
                for (int os = 1; os <= 2; ++os)     // zweifache Ueberabtastung
                {
                    const float t = (float) os * 0.5f;
                    float x = c.prev + (dry - c.prev) * t;
                    if (satIn)
                    {
                        const float b = c.prevBand + (band - c.prevBand) * t;
                        const float d = alt ? 9.0f : 5.0f;
                        x += amount * (std::tanh (b * d + 0.2f) - std::tanh (0.2f)) * (alt ? 0.55f : 0.45f);
                    }
                    // Pentode: unsymmetrisch (gerade Obertoene), Triode: symmetrisch (ungerade)
                    const float u = x * pent;
                    float y = (std::tanh (u + 0.35f) - std::tanh (0.35f)) / std::sqrt (pent);
                    y = std::tanh (y * tri) / std::sqrt (tri);
                    sum += y;
                }
                c.prev = dry; c.prevBand = band;
                const float y = sum * 0.5f;
                c.dc = y - c.dcIn + dcA * c.dc;
                c.dcIn = y;
                const float res = active ? clampv (c.air.high (c.dc) * level, -4.0f, 4.0f) : in_[k_];
                out (k_ == 0 ? oL : oR)[i] = res;
                peak = std::max (std::abs (res), peak * fall);
            }
        }
        report (peak);
    }
private:
    struct Chan { float lo = 0, hi = 0, prev = 0, prevBand = 0, dc = 0, dcIn = 0; Shelf1 air; };
    Chan ch[2];
    int pOn = 0, pFreq = 0, pSat = 0, pSatIn = 0, pAlt = 0, pPent = 0, pTri = 0, pAir = 0, pTrim = 0, pOut = 0;
    int iL = 0, iR = 0, iCv = 0, oL = 0, oR = 0;
    float peak = 0.0f;
};

// ================================================================ MG-12: Kanaele, Effekt, Summe
/** Kanalzug: mono (mit PAD und Ein-Knopf-Kompressor) oder stereo. Die Busse werden an der Summe addiert. */
class MgChannel : public Desk
{
public:
    explicit MgChannel (bool st) : Desk (st ? "x500_mgst" : "x500_mgmono", 240, st ? "MG-12 STEREO" : "MG-12 MONO", 0xff24262b, 0xff131417), stereo (st)
    {
        pGain = kn ("gain", "Gain", 0.0f, 66, 84, 46, "GAIN", kWht);
        if (! st) pPad = key ("pad", "PAD -26 dB", 0, 174, 70, kWht, "PAD");
        pHpf = key ("hpf", "HPF 80 Hz", 0, 174, st ? 88.0f : 126.0f, kOr, "HPF 80");
        if (! st) { pComp = kn ("comp", "Compressor", 0.0f, 66, 174, 40, "COMP", kYl); led (174, 174, 12, kYl, "@c", 1); }
        pHi = kn ("high", "EQ High 10 kHz", 0.5f, 66, 252, 34, "HIGH", kGn);
        pMid = kn ("mid", "EQ Mid 2.5 kHz", 0.5f, 174, 252, 34, "MID", kGn);
        pLo = kn ("low", "EQ Low 100 Hz", 0.5f, 66, 322, 34, "LOW", kGn);
        pAux = kn ("aux", "AUX Send", 0.0f, 174, 322, 34, "AUX", kBl);
        pFx = kn ("fx", "FX Send", 0.0f, 66, 392, 34, "FX", kBl);
        pPan = kn ("pan", st ? "Balance" : "Pan", 0.5f, 174, 392, 34, st ? "BAL" : "PAN", kRd);
        pOn = key ("on", "Channel On", 1, 60, 466, kOr, "ON");
        pGrp = key ("group", "Bus Group 1-2", 0, 60, 528, kWht, "GROUP");
        pFader = fader ("level", "Level", 0.75f, 156, 450, 590, kSil);
        led (210, 466, 11, kRd, "@m11", 1);
        meter (210, 590, 5, 24);
        iL = ji ("inl", st ? "In L" : "Mic/Line", 36, 640, st ? "IN L" : "IN", -26);
        if (st) iR = ji ("inr", "In R", 92, 640, "IN R", -26);
        oL = jo ("outl", "Stereo L", 148, 640, "ST L", -26); oR = jo ("outr", "Stereo R", 204, 640, "ST R", -26);
        oGl = jo ("grpl", "Group 1", 36, 712, "GRP 1", -26); oGr = jo ("grpr", "Group 2", 92, 712, "GRP 2", -26);
        oAux = jo ("auxo", "AUX Send", 148, 712, "AUX", -26); oFx = jo ("fxo", "FX Send", 204, 712, "FX", -26);
    }
    int panelState (const String& key_) const override { return key_ == "@c" ? (reducing.load() ? 1 : 0) : Desk::panelState (key_); }
    void reset() override { for (auto& c : ch) { c.hp.reset(); c.hi.reset(); c.mid.reset(); c.lo.reset(); } env = 0.0f; g = 0.0f; peak = 0.0f; }
    void process (int n) override
    {
        const double sr = sampleRate;
        const float w = kTwoPi * 80.0f / (float) sr, cs = std::cos (w), al = std::sin (w) * 0.707f;
        for (auto& c : ch)
        {
            c.hp.set ((1 + cs) * 0.5f, -(1 + cs), (1 + cs) * 0.5f, 1 + al, -2 * cs, 1 - al);
            c.hi.shelf (10000.0f, (p (pHi) - 0.5f) * 30.0f, true, sr);
            c.mid.peak (2500.0f, 0.8f, (p (pMid) - 0.5f) * 30.0f, sr);
            c.lo.shelf (100.0f, (p (pLo) - 0.5f) * 30.0f, false, sr);
        }
        const float gain = dbGain (p (pGain) * 44.0f - (! stereo && on (pPad) ? 26.0f : 0.0f));
        const float amt = stereo ? 0.0f : p (pComp);
        // Ein-Knopf-Kompressor: Schwelle +22..-8 dBu (0 dBFS = +18 dBu), Ratio 1..4, Aufholverstaerkung 0..7 dB
        const float thresh = 4.0f - 30.0f * amt, slope = 1.0f - 1.0f / (1.0f + 3.0f * amt), makeup = 7.0f * amt;
        const float att = 1.0f - std::exp (-1.0f / (0.025f * (float) sr)), rel = 1.0f - std::exp (-1.0f / (0.3f * (float) sr));
        const float smooth = 1.0f - std::exp (-1.0f / (0.005f * (float) sr)), fall = std::exp (-1.0f / (0.3f * (float) sr));
        const bool hpf = on (pHpf), active = on (pOn), group = on (pGrp);
        const float pan = p (pPan);
        const float pl = std::cos (pan * 0.5f * kPi) * (stereo ? 1.4142f : 1.0f), pr = std::sin (pan * 0.5f * kPi) * (stereo ? 1.4142f : 1.0f);
        const float gl = stereo ? std::min (1.0f, pl) : pl, gr = stereo ? std::min (1.0f, pr) : pr;
        float gr_ = 0.0f;
        for (int i = 0; i < n; ++i)
        {
            const float l = sig (iL, i);
            float x[2] = { l, stereo ? sig (iR, i, l) : l };
            for (int c = 0; c < (stereo ? 2 : 1); ++c)
            {
                x[c] *= gain;
                if (hpf) x[c] = ch[c].hp.process (x[c]);
                x[c] = ch[c].lo.process (ch[c].mid.process (ch[c].hi.process (x[c])));
                x[c] = sat (x[c] * 0.5f) * 2.0f;
            }
            if (! stereo)
            {
                const float a_ = std::abs (x[0]);
                env += (a_ > env ? att : rel) * (a_ - env);
                gr_ = std::max (0.0f, 20.0f * std::log10 (env + 1.0e-6f) - thresh) * slope;
                if (amt > 0.0f) x[0] *= dbGain (makeup - gr_);
                x[1] = x[0];
            }
            const float pre = active ? 1.0f : 0.0f;
            g += ((active ? faderGain (p (pFader)) : 0.0f) - g) * smooth;
            const float a0 = x[0] * gl * g, a1 = x[1] * gr * g;
            out (oL)[i] = group ? 0.0f : a0; out (oR)[i] = group ? 0.0f : a1;
            out (oGl)[i] = group ? a0 : 0.0f; out (oGr)[i] = group ? a1 : 0.0f;
            const float post = 0.5f * (x[0] + x[1]) * g * pre;
            out (oAux)[i] = post * p (pAux) * 2.0f;
            out (oFx)[i] = post * p (pFx) * 2.0f;
            peak = std::max (std::max (std::abs (x[0]), std::abs (x[1])), peak * fall);
        }
        reducing.store (gr_ > 1.0f);
        report (peak);
    }
private:
    struct Chan { Bq hp, hi, mid, lo; };
    const bool stereo;
    Chan ch[2];
    int pGain = 0, pPad = 0, pHpf = 0, pComp = 0, pHi = 0, pMid = 0, pLo = 0, pAux = 0, pFx = 0, pPan = 0, pOn = 0, pGrp = 0, pFader = 0;
    int iL = 0, iR = 0, oL = 0, oR = 0, oGl = 0, oGr = 0, oAux = 0, oFx = 0;
    float env = 0.0f, g = 0.0f, peak = 0.0f;
    std::atomic<bool> reducing { false };
};

const StringArray kPrograms { "Hall 1", "Hall 2", "Room 1", "Room 2", "Stage 1", "Stage 2", "Plate 1", "Plate 2", "Drum Ambience", "Drum Snare",
                              "Single Delay", "Delay", "Vocal Echo", "Karaoke Echo", "Phaser", "Flanger", "Chorus 1", "Chorus 2", "Symphonic",
                              "Tremolo", "Auto Wah", "Radio Voice", "Distortion", "Pitch Change" };

/** Digitales Effektwerk mit 24 Programmen (Hall, Echo, Modulation, Filter, Tonhoehe). */
struct FxEngine
{
    void prepare (double s) { sampleRate = s; rev.prepare (s); for (auto& l : dl) l.prepare ((size_t) (1.1 * s) + 16); shift.prepare (s); }
    void reset() { rev.clear(); for (auto& l : dl) l.clear(); shift.clear(); band.reset(); low.reset(); ph = 0.0; z = {}; env = damp = 0.0f; prog = -1; }
    /** Einmal je Block vor tick(). */
    void select (int program)
    {
        if (program != prog) { prog = program; for (auto& l : dl) l.clear(); rev.clear(); z = {}; }
        if (prog == 21) { band.peak (1500.0f, 1.2f, 6.0f, sampleRate); low.shelf (500.0f, -24.0f, false, sampleRate); }
    }
    void tick (float x, float v, float& l, float& r)
    {
        const float sr = (float) sampleRate;
        l = r = 0.0f;
        if (prog < 10)
        {
            static const float size[10] = { 0.7f, 0.85f, 0.25f, 0.35f, 0.45f, 0.55f, 0.4f, 0.5f, 0.2f, 0.3f };
            static const float rt[10] = { 2.4f, 3.4f, 0.7f, 1.1f, 1.5f, 1.9f, 1.8f, 2.6f, 0.5f, 0.9f };
            static const float hf[10] = { 0.45f, 0.5f, 0.4f, 0.35f, 0.35f, 0.3f, 0.1f, 0.15f, 0.25f, 0.2f };
            rev.process (x, x, size[prog], rt[prog] * (0.4f + 1.2f * v), 0.3f, hf[prog], 0.5f, false, l, r);
        }
        else if (prog < 14)
        {
            static const float base[4] = { 0.5f, 0.35f, 0.22f, 0.16f }, fb[4] = { 0.0f, 0.45f, 0.4f, 0.55f };
            const float t = (0.03f + 1.9f * v * base[prog - 10]) * sr;
            const float d = dl[0].read (t), d2 = dl[1].read (t * 0.75f);
            damp += (prog >= 12 ? 0.35f : 0.8f) * (d - damp);
            dl[0].write (x + damp * fb[prog - 10]);
            dl[1].write (x + d2 * fb[prog - 10]);
            l = d; r = prog == 10 ? d : d2;
        }
        else if (prog < 20)
        {
            ph += (0.05 + 5.0 * (double) (v * v)) * (prog == 19 ? 2.0 : 1.0) / sampleRate;
            ph -= std::floor (ph);
            const float a = std::sin (kTwoPi * (float) ph), b = std::cos (kTwoPi * (float) ph);
            if (prog == 14)
            {
                const float c = 0.5f + 0.42f * a;
                float s = x + z[0] * 0.5f;
                for (int k_ = 1; k_ < 7; ++k_) { const float y = -c * s + z[(size_t) k_]; z[(size_t) k_] = s + c * y; s = y; }
                z[0] = s;
                l = r = 0.6f * (x + s);
            }
            else if (prog == 19)
                { l = x * (1.0f - 0.45f * (1.0f + a)); r = x * (1.0f - 0.45f * (1.0f - a)); }
            else
            {
                const float fl = prog == 15 ? 1.0f : 0.0f;
                const float base = (fl > 0 ? 0.0025f : 0.012f) * sr, depth = (fl > 0 ? 0.0022f : (prog == 17 ? 0.006f : 0.003f)) * sr;
                const float d1 = dl[0].read (base + depth * a), d2 = dl[0].read (base + depth * b);
                dl[0].write (x + (fl > 0 ? d1 * 0.7f : 0.0f));
                if (prog == 18) { const float d3 = dl[0].read (base * 1.6f - depth * a); l = 0.5f * (x + d1 + d3 * 0.7f); r = 0.5f * (x + d2 + d3 * 0.7f); }
                else { l = 0.7f * (x + d1); r = 0.7f * (x + d2); }
            }
        }
        else if (prog == 20)
        {
            env += (std::abs (x) > env ? 0.01f : 0.0008f) * (std::abs (x) - env);
            const float f = 2.0f * std::sin (kPi * std::min (0.2f, (250.0f + 3000.0f * clampv (env * (1.0f + 5.0f * v), 0.0f, 1.0f)) / sr));
            z[0] += f * z[1];
            const float hp = x - z[0] - 0.25f * z[1];
            z[1] += f * hp;
            l = r = z[1];
        }
        else if (prog == 21)
            l = r = std::tanh (low.process (band.process (x)) * (1.0f + 6.0f * v)) * 0.6f;
        else if (prog == 22)
        {
            z[0] += 0.4f * (std::tanh (x * (3.0f + 40.0f * v)) - z[0]);
            l = r = z[0] * 0.5f;
        }
        else
        {
            const float semis = std::round (v * 24.0f) - 12.0f;
            l = r = shift.process (x, std::exp2 (semis / 12.0f), sampleRate);
        }
    }
    double sampleRate = 44100.0;
    Fdn rev;
    Line dl[2];
    Shifter shift;
    Bq band, low;
    std::array<float, 8> z {};
    double ph = 0.0;
    float env = 0.0f, damp = 0.0f;
    int prog = -1;
};

class MgFx : public Desk
{
public:
    MgFx() : Desk ("x500_mgfx", 240, "MG-12 EFFEKT", 0xff1d2a4a, 0xff10182c)
    {
        pProg = stp ("program", "Program", kPrograms, 0, 120, 120, 210, "PROGRAM 1-24");
        pParam = kn ("parameter", "Parameter", 0.5f, 120, 260, 90, "PARAMETER", kWht);
        pLevel = kn ("rtn", "FX Level", 0.75f, 120, 400, 60, "RTN LEVEL", kBl);
        pOn = key ("on", "FX On", 1, 120, 506, kOr, "FX ON");
        meter (210, 420, 6, 26);
        iIn = ji ("in", "FX Send In", 66, 640, "SEND", -26);
        iCv = ji ("cv", "Parameter CV", 174, 640, "CV", -26);
        oL = jo ("outl", "Return L", 66, 712, "RTN L", -26); oR = jo ("outr", "Return R", 174, 712, "RTN R", -26);
    }
    void prepare (double s) override { Module::prepare (s); fx.prepare (s); reset(); }
    void reset() override { fx.reset(); peak = 0.0f; }
    void process (int n) override
    {
        fx.select (sel (pProg));
        const float fall = std::exp (-1.0f / (0.3f * (float) sampleRate)), ret = faderGain (p (pLevel));
        const bool active = on (pOn);
        for (int i = 0; i < n; ++i)
        {
            const float v = clampv (p (pParam) + sig (iCv, i), 0.0f, 1.0f);
            float l, r;
            fx.tick (active ? clampv (sig (iIn, i), -4.0f, 4.0f) : 0.0f, v, l, r);
            out (oL)[i] = clampv (l * ret, -4.0f, 4.0f);
            out (oR)[i] = clampv (r * ret, -4.0f, 4.0f);
            peak = std::max (std::abs (l * ret), peak * fall);
        }
        report (peak);
    }
private:
    FxEngine fx;
    float peak = 0.0f;
    int pProg = 0, pParam = 0, pLevel = 0, pOn = 0, iIn = 0, iCv = 0, oL = 0, oR = 0;
};

class MgMaster : public Desk
{
public:
    MgMaster() : Desk ("x500_mgmst", 240, "MG-12 SUMME", 0xff24262b, 0xff131417)
    {
        pAux = kn ("aux", "AUX Send Master", 0.75f, 54, 90, 40, "AUX", kBl);
        pRtn = kn ("rtn", "FX Return", 0.75f, 120, 90, 40, "FX RTN", kYl);
        pMon = kn ("monitor", "Monitor / Phones", 0.5f, 186, 90, 40, "MONITOR", kWht);
        pToSt = key ("tost", "Group to Stereo", 0, 54, 170, kWht, "GRP > ST");
        pGrp = fader ("group", "Group 1-2", 0.75f, 54, 230, 440, kSil);
        pSt = fader ("stereo", "Stereo Master", 0.75f, 120, 230, 440, kRd);
        text (54, 212, "GRP 1-2", 5); text (120, 212, "STEREO", 5);
        meter (174, 440, 12, 22); meter (206, 440, 12, 22);
        iL = ji ("inl", "Stereo Bus L", 36, 500, "ST L", -26); iR = ji ("inr", "Stereo Bus R", 92, 500, "ST R", -26);
        iGl = ji ("grpl", "Group Bus 1", 148, 500, "GRP 1", -26); iGr = ji ("grpr", "Group Bus 2", 204, 500, "GRP 2", -26);
        iAux = ji ("auxin", "AUX Bus", 36, 570, "AUX", -26);
        iRl = ji ("rtnl", "FX Return L", 92, 570, "RTN L", -26); iRr = ji ("rtnr", "FX Return R", 148, 570, "RTN R", -26);
        oAux = jo ("auxo", "AUX Out", 204, 570, "AUX OUT", -26);
        oL = jo ("outl", "Stereo Out L", 36, 712, "OUT L", -26); oR = jo ("outr", "Stereo Out R", 92, 712, "OUT R", -26);
        oMl = jo ("monl", "Monitor L", 148, 712, "MON L", -26); oMr = jo ("monr", "Monitor R", 204, 712, "MON R", -26);
        oGl = jo ("gol", "Group Out 1", 36, 640, "G-OUT 1", -26); oGr = jo ("gor", "Group Out 2", 92, 640, "G-OUT 2", -26);
    }
    void reset() override { for (auto& v : g) v = 0.0f; peak = 0.0f; }
    void process (int n) override
    {
        const float sr = (float) sampleRate;
        const float smooth = 1.0f - std::exp (-1.0f / (0.005f * sr)), fall = std::exp (-1.0f / (0.3f * sr));
        const bool toSt = on (pToSt);
        const float mon = p (pMon) * p (pMon) * 2.0f;
        for (int i = 0; i < n; ++i)
        {
            g[0] += (faderGain (p (pSt)) - g[0]) * smooth;
            g[1] += (faderGain (p (pGrp)) - g[1]) * smooth;
            const float gl = sig (iGl, i) * g[1], gr = sig (iGr, i) * g[1];
            const float rl = sig (iRl, i), rr = sig (iRr, i, rl), rtn = faderGain (p (pRtn));
            const float l = (sig (iL, i) + rl * rtn + (toSt ? gl : 0.0f)) * g[0];
            const float r = (sig (iR, i) + rr * rtn + (toSt ? gr : 0.0f)) * g[0];
            const float a0 = sat (l * 0.5f) * 2.0f, a1 = sat (r * 0.5f) * 2.0f;
            out (oL)[i] = a0; out (oR)[i] = a1;
            out (oMl)[i] = a0 * mon; out (oMr)[i] = a1 * mon;
            out (oGl)[i] = gl; out (oGr)[i] = gr;
            out (oAux)[i] = sig (iAux, i) * faderGain (p (pAux));
            peak = std::max (std::max (std::abs (a0), std::abs (a1)), peak * fall);
        }
        report (peak);
    }
private:
    int pAux = 0, pRtn = 0, pMon = 0, pToSt = 0, pGrp = 0, pSt = 0;
    int iL = 0, iR = 0, iGl = 0, iGr = 0, iAux = 0, iRl = 0, iRr = 0, oAux = 0, oL = 0, oR = 0, oMl = 0, oMr = 0, oGl = 0, oGr = 0;
    float g[2] {}, peak = 0.0f;
};
// ================================================================ weitere Kompaktpulte als Kassetten
inline void shelfC (Bq& q, float f, float db, bool high, double sr) { q.shelf (std::min (f, 0.45f * (float) sr), db, high, sr); }
inline float softClip (float x) { return sat (x * 0.5f) * 2.0f; }
inline float column (int c) { return 28.0f + 46.0f * (float) c; }

/** BX-800: zwei Kanalzuege je Kassette (Gain, Treble, Bass, Effect, Pan, Fader, Overload). */
class BxPair : public Desk
{
public:
    BxPair() : Desk ("x500_bxch", 240, "BX-800 KANAL", 0xff26272b, 0xff141518)
    {
        for (int c = 0; c < 2; ++c)
        {
            auto& s = ch[c];
            const float x = c == 0 ? 62.0f : 178.0f;
            const String id (c == 0 ? "a" : "b"), n = "Ch " + id.toUpperCase() + " ";
            text (x, 46, c == 0 ? "A" : "B", 6);
            led (x, 66, 11, kRd, c == 0 ? "@o0" : "@o1", 1);
            s.gain = kn ("gain" + id, n + "Gain", 14.0f / 54.0f, x, 116, 40, "GAIN", kRd);
            s.hi = kn ("treble" + id, n + "Treble", 0.5f, x, 184, 36, "TREBLE", kYl);
            s.lo = kn ("bass" + id, n + "Bass", 0.5f, x, 248, 36, "BASS", kYl);
            s.fx = kn ("effect" + id, n + "Effect", 0.0f, x, 312, 36, "EFFECT", kGn);
            s.pan = kn ("pan" + id, n + "Pan", 0.5f, x, 376, 36, "PANPOT", kBl);
            s.fader = fader (("volume" + id).toRawUTF8(), (n + "Volume").toRawUTF8(), 0.75f, x, 414, 590, kSil);
            s.in = ji (("in" + id).toRawUTF8(), (n + "In").toRawUTF8(), x, 640, c == 0 ? "IN A" : "IN B", -26);
        }
        oL = jo ("outl", "Bus L", 50, 712, "L", -26); oR = jo ("outr", "Bus R", 120, 712, "R", -26);
        oFx = jo ("fxo", "Effect Bus", 190, 712, "EFFECT", -26);
    }
    int panelState (const String& k_) const override
    {
        if (k_ == "@o0") return over[0].load() ? 1 : 0;
        if (k_ == "@o1") return over[1].load() ? 1 : 0;
        return -1;
    }
    void reset() override { for (auto& c : ch) { c.bhi.reset(); c.blo.reset(); c.g = 0.0f; c.peak = 0.0f; } }
    void process (int n) override
    {
        const float smooth = 1.0f - std::exp (-1.0f / (0.005f * (float) sampleRate)), fall = std::exp (-1.0f / (0.2f * (float) sampleRate));
        float gain[2], target[2], pl[2], pr[2], send[2];
        for (int c = 0; c < 2; ++c)
        {
            auto& s = ch[c];
            shelfC (s.bhi, 10000.0f, (p (s.hi) - 0.5f) * 20.0f, true, sampleRate);
            shelfC (s.blo, 100.0f, (p (s.lo) - 0.5f) * 20.0f, false, sampleRate);
            gain[c] = dbGain (p (s.gain) * 54.0f - 14.0f);
            target[c] = faderGain (p (s.fader));
            pl[c] = std::cos (p (s.pan) * kPi * 0.5f); pr[c] = std::sin (p (s.pan) * kPi * 0.5f);
            send[c] = p (s.fx) * p (s.fx) * 2.0f;
        }
        for (int i = 0; i < n; ++i)
        {
            float l = 0.0f, r = 0.0f, fx = 0.0f;
            for (int c = 0; c < 2; ++c)
            {
                auto& s = ch[c];
                const float x = s.blo.process (s.bhi.process (softClip (sig (s.in, i) * gain[c])));
                s.peak = std::max (std::abs (x), s.peak * fall);
                s.g += (target[c] - s.g) * smooth;
                const float y = x * s.g;
                l += y * pl[c]; r += y * pr[c]; fx += y * send[c];   // Effect Send hinter dem Fader
            }
            out (oL)[i] = l; out (oR)[i] = r; out (oFx)[i] = fx;
        }
        for (int c = 0; c < 2; ++c) over[c].store (ch[c].peak > 1.4f);
    }
private:
    struct Chan { Bq bhi, blo; float g = 0.0f, peak = 0.0f; int gain, hi, lo, fx, pan, fader, in; } ch[2];
    int oL = 0, oR = 0, oFx = 0;
    std::atomic<bool> over[2] {};
};

class BxMaster : public Desk
{
public:
    BxMaster() : Desk ("x500_bxmst", 240, "BX-800 SUMME", 0xff26272b, 0xff131417)
    {
        pRtn = kn ("effect", "Effect Return", 0.6f, 70, 100, 50, "EFFECT RTN", kGn);
        pPh = kn ("phones", "Phones", 0.5f, 170, 100, 50, "PHONES", kYl);
        meter (100, 340, 8, 24); meter (140, 340, 8, 24);
        pL = fader ("left", "Master Left", 0.75f, 44, 170, 420, kRd);
        pR = fader ("right", "Master Right", 0.75f, 196, 170, 420, kRd);
        text (44, 438, "LEFT", 5); text (196, 438, "RIGHT", 5);
        iL = ji ("inl", "Bus L", 50, 500, "BUS L", -26); iR = ji ("inr", "Bus R", 120, 500, "BUS R", -26);
        iFx = ji ("fxin", "Effect Bus", 190, 500, "FX BUS", -26);
        iRl = ji ("rtnl", "Effect Return L", 50, 570, "RTN L", -26); iRr = ji ("rtnr", "Effect Return R", 120, 570, "RTN R", -26);
        oSend = jo ("send", "Effect Send", 190, 570, "SEND", -26);
        oL = jo ("outl", "Out L", 50, 650, "OUT L", -26); oR = jo ("outr", "Out R", 120, 650, "OUT R", -26);
        oPl = jo ("phl", "Phones L", 50, 716, "PH L", -26); oPr = jo ("phr", "Phones R", 120, 716, "PH R", -26);
    }
    void reset() override { peak = 0.0f; }
    void process (int n) override
    {
        const float fall = std::exp (-1.0f / (0.3f * (float) sampleRate));
        const float gl = faderGain (p (pL)), gr = faderGain (p (pR)), rtn = faderGain (p (pRtn)), ph = p (pPh) * p (pPh) * 2.0f;
        for (int i = 0; i < n; ++i)
        {
            const float rl = sig (iRl, i), rr = sig (iRr, i, rl);
            const float l = softClip ((sig (iL, i) + rl * rtn) * gl), r = softClip ((sig (iR, i) + rr * rtn) * gr);
            out (oSend)[i] = sig (iFx, i);
            out (oL)[i] = l; out (oR)[i] = r;
            out (oPl)[i] = l * ph; out (oPr)[i] = r * ph;
            peak = std::max (std::max (std::abs (l), std::abs (r)), peak * fall);
        }
        report (peak);
    }
private:
    int pRtn, pPh, pL, pR, iL, iR, iFx, iRl, iRr, oSend, oL, oR, oPl, oPr;
    float peak = 0.0f;
};

/** 1642-VLZ: Mono-Kanal (3-Band mit durchstimmbaren Mitten) oder Stereo-Kanal (4 feste Baender). */
class VlzChannel : public Desk
{
public:
    explicit VlzChannel (bool st)
        : Desk (st ? "x500_vlzst" : "x500_vlzm", 240, st ? "1642-VLZ STEREO" : "1642-VLZ MONO", 0xff2b2e33, 0xff17191c), stereo (st)
    {
        pGain = kn ("gain", "Gain", st ? 0.5f : 1.0f / 3.0f, 44, 76, 38, st ? "LEVEL SET" : "GAIN", kWht);
        pAux[0] = kn ("aux1", "Aux 1", 0.0f, 120, 76, 32, "AUX 1", kOr);
        pAux[1] = kn ("aux2", "Aux 2", 0.0f, 196, 76, 32, "AUX 2", kOr);
        pAux[2] = kn ("aux3", "Aux 3", 0.0f, 120, 140, 32, "AUX 3", kOr);
        pAux[3] = kn ("aux4", "Aux 4", 0.0f, 196, 140, 32, "AUX 4", kOr);
        pCut = key ("lowcut", "Low Cut 75 Hz", 0, 44, 140, kWht, "LOW CUT");
        pHi = kn ("hi", "EQ Hi 12k", 0.5f, 44, 208, 32, "HI 12K", kGn);
        if (st)
        {
            pMid = kn ("himid", "EQ Hi Mid 2.5k", 0.5f, 120, 208, 32, "2.5K", kGn);
            pMidF = kn ("lomid", "EQ Lo Mid 400", 0.5f, 196, 208, 32, "400", kGn);
        }
        else
        {
            pMid = kn ("mid", "EQ Mid Gain", 0.5f, 120, 208, 32, "MID", kGn);
            pMidF = kn ("freq", "EQ Mid Freq 100-8k", 0.5f, 196, 208, 32, "FREQ", kBl);
        }
        pLo = kn ("low", "EQ Low 80 Hz", 0.5f, 44, 274, 32, "LOW 80", kGn);
        pPan = kn ("pan", st ? "Balance" : "Pan", 0.5f, 120, 274, 32, st ? "BAL" : "PAN", kWht);
        pPre = key ("pre", "Aux 1-2 Pre-Fader", 0, 196, 274, kYl, "PRE 1-2");
        pFader = fader ("level", "Level", 0.75f, 44, 328, 500, kSil);
        pMute = key ("mute", "Mute", 0, 120, 340, kRd, "MUTE");
        pSolo = key ("solo", "Solo", 0, 196, 340, kYl, "SOLO");
        p12 = key ("to12", "Assign 1-2", 0, 120, 400, kWht, "1-2");
        p34 = key ("to34", "Assign 3-4", 0, 120, 452, kWht, "3-4");
        pLr = key ("tolr", "Assign L-R", 1, 120, 504, kRd, "L-R");
        meter (196, 500, 6, 22);
        iL = ji ("inl", st ? "In L" : "Mic/Line", column (0), 552, st ? "IN L" : "IN", -26);
        iR = ji ("inr", st ? "In R" : "Insert Return", column (1), 552, st ? "IN R" : "RTN", -26);
        if (! st)
        {
            oSend = jo ("send", "Insert Send", column (2), 552, "SEND", -26);
            oDir = jo ("direct", "Direct Out", column (3), 552, "DIR", -26);
        }
        oSg = jo ("sg", "Solo On", column (4), 552, "S ON", -26);
        oL = jo ("outl", "Main L", column (0), 608, "L", -26); oR = jo ("outr", "Main R", column (1), 608, "R", -26);
        oSl = jo ("sl", "Solo L", column (2), 608, "SL", -26); oSr = jo ("sr", "Solo R", column (3), 608, "SR", -26);
        for (int g_ = 0; g_ < 4; ++g_)
        {
            oGrp[g_] = jo (("g" + String (g_ + 1)).toRawUTF8(), ("Group " + String (g_ + 1)).toRawUTF8(), column (g_), 662, ("G " + String (g_ + 1)).toRawUTF8(), -26);
            oAux[g_] = jo (("a" + String (g_ + 1)).toRawUTF8(), ("Aux Bus " + String (g_ + 1)).toRawUTF8(), column (g_), 716, ("A " + String (g_ + 1)).toRawUTF8(), -26);
        }
    }
    void reset() override { for (auto& c : ch) { c.hp.reset(); c.hi.reset(); c.mid.reset(); c.mid2.reset(); c.lo.reset(); c.z = c.x1 = 0.0f; } g = 0.0f; peak = 0.0f; }
    void process (int n) override
    {
        const double sr = sampleRate;
        const float w = kTwoPi * 75.0f / (float) sr, cs = std::cos (w), al = std::sin (w) * 0.5f, hpA = std::exp (-w);
        const auto db = [] (float v) { return (v - 0.5f) * 30.0f; };
        for (auto& c : ch)
        {
            c.hp.set ((1 + cs) * 0.5f, -(1 + cs), (1 + cs) * 0.5f, 1 + al, -2 * cs, 1 - al);
            shelfC (c.hi, 12000.0f, db (p (pHi)), true, sr);
            shelfC (c.lo, 80.0f, db (p (pLo)), false, sr);
            c.mid.peak (stereo ? 2500.0f : 100.0f * std::pow (80.0f, p (pMidF)), 0.8f, db (p (pMid)), sr);
            c.mid2.peak (400.0f, 0.8f, stereo ? db (p (pMidF)) : 0.0f, sr);
        }
        // Mono: -0..+60 dB Mikrofonverstaerkung, Stereo: +-20 dB
        const float gain = dbGain (stereo ? (p (pGain) - 0.5f) * 40.0f : p (pGain) * 60.0f - 20.0f);
        const float smooth = 1.0f - std::exp (-1.0f / (0.005f * (float) sr)), fall = std::exp (-1.0f / (0.3f * (float) sr));
        const bool cut = on (pCut), mute = on (pMute), solo = on (pSolo), pre = on (pPre), a12 = on (p12), a34 = on (p34), lr = on (pLr);
        const float target = mute ? 0.0f : faderGain (p (pFader));
        const float pan = p (pPan) * kPi * 0.5f, norm = stereo ? 1.4142f : 1.0f;
        const float pl = std::min (norm == 1.0f ? 2.0f : 1.0f, std::cos (pan) * norm), pr = std::min (norm == 1.0f ? 2.0f : 1.0f, std::sin (pan) * norm);
        const float send[4] = { sendAmt (pAux[0]), sendAmt (pAux[1]), sendAmt (pAux[2]), sendAmt (pAux[3]) };
        for (int i = 0; i < n; ++i)
        {
            float x[2];
            x[0] = sig (iL, i) * gain;
            if (stereo) x[1] = sig (iR, i, sig (iL, i)) * gain;
            else
            {
                out (oSend)[i] = softClip (x[0]);
                x[0] = sig (iR, i, x[0]);
                x[1] = 0.0f;
            }
            for (int c = 0; c < (stereo ? 2 : 1); ++c)
            {
                float v = softClip (x[c]);
                if (cut)    // 18 dB je Oktave
                {
                    v = ch[c].hp.process (v);
                    const float y = hpA * (ch[c].z + v - ch[c].x1);
                    ch[c].x1 = v; v = ch[c].z = y;
                }
                x[c] = ch[c].lo.process (ch[c].mid2.process (ch[c].mid.process (ch[c].hi.process (v))));
            }
            if (! stereo) x[1] = x[0];
            g += (target - g) * smooth;
            const float a = x[0] * g * pl, b = x[1] * g * pr, mono = 0.5f * (x[0] + x[1]);
            if (! stereo) out (oDir)[i] = mono * g;
            out (oL)[i] = lr ? a : 0.0f; out (oR)[i] = lr ? b : 0.0f;
            out (oGrp[0])[i] = a12 ? a : 0.0f; out (oGrp[1])[i] = a12 ? b : 0.0f;
            out (oGrp[2])[i] = a34 ? a : 0.0f; out (oGrp[3])[i] = a34 ? b : 0.0f;
            for (int k_ = 0; k_ < 4; ++k_)
                out (oAux[k_])[i] = (k_ < 2 && pre ? (mute ? 0.0f : mono) : mono * g) * send[k_];
            out (oSl)[i] = solo ? x[0] * pl : 0.0f; out (oSr)[i] = solo ? x[1] * pr : 0.0f;   // PFL
            out (oSg)[i] = solo ? 1.0f : 0.0f;
            peak = std::max (std::max (std::abs (x[0]), std::abs (x[1])), peak * fall);
        }
        report (peak);
    }
private:
    /** Mitte = 0 dB, rechts +15 dB, links zu. */
    float sendAmt (int i) const { const float v = p (i); return v >= 0.5f ? dbGain ((v - 0.5f) * 30.0f) : 8.0f * v * v * v; }
    struct Chan { Bq hp, hi, mid, mid2, lo; float z = 0.0f, x1 = 0.0f; };
    const bool stereo;
    Chan ch[2];
    float g = 0.0f, peak = 0.0f;
    int pGain, pAux[4], pCut, pHi, pMid, pMidF, pLo, pPan, pPre, pFader, pMute, pSolo, p12, p34, pLr;
    int iL, iR, oSend = 0, oDir = 0, oSg, oL, oR, oSl, oSr, oGrp[4], oAux[4];
};

/** 1642-VLZ: vier Subgruppen und die Aux-Master. */
class VlzBus : public Desk
{
public:
    VlzBus() : Desk ("x500_vlzbus", 240, "1642-VLZ GRUPPEN", 0xff2b2e33, 0xff17191c)
    {
        for (int i = 0; i < 4; ++i)
        {
            const String num (i + 1);
            pAux[i] = kn ("auxm" + num, "Aux " + num + " Master", 0.75f, 36.0f + 56.0f * (float) i, 90, 34, ("AUX " + num).toRawUTF8(), kOr);
            const float x = 36.0f + 56.0f * (float) i;
            pGrp[i] = fader (("sub" + num).toRawUTF8(), ("Sub " + num).toRawUTF8(), 0.75f, x, 150, 390, kSil);
            text (x, 408, ("SUB " + num).toRawUTF8(), 5);
            pMain[i] = key ("lr" + num, "Sub " + num + " to L-R", 1, x, 456, kRd, "L-R");
        }
        for (int i = 0; i < 4; ++i)
        {
            const String num (i + 1);
            iGrp[i] = ji (("g" + num).toRawUTF8(), ("Group Bus " + num).toRawUTF8(), column (i), 524, ("G " + num).toRawUTF8(), -26);
            iAux[i] = ji (("a" + num).toRawUTF8(), ("Aux Bus " + num).toRawUTF8(), column (i), 584, ("A " + num).toRawUTF8(), -26);
            oGrp[i] = jo (("go" + num).toRawUTF8(), ("Sub Out " + num).toRawUTF8(), column (i), 648, ("SUB " + num).toRawUTF8(), -26);
            oAux[i] = jo (("send" + num).toRawUTF8(), ("Aux Send " + num).toRawUTF8(), column (i), 712, ("SND " + num).toRawUTF8(), -26);
        }
        oL = jo ("outl", "Subs to L", column (4), 648, "L", -26); oR = jo ("outr", "Subs to R", column (4), 712, "R", -26);
    }
    void process (int n) override
    {
        float gg[4], ag[4];
        bool main[4];
        for (int k_ = 0; k_ < 4; ++k_) { gg[k_] = faderGain (p (pGrp[k_])); ag[k_] = faderGain (p (pAux[k_])); main[k_] = on (pMain[k_]); }
        for (int i = 0; i < n; ++i)
        {
            float bus[2] = { 0.0f, 0.0f };
            for (int k_ = 0; k_ < 4; ++k_)
            {
                const float v = softClip (sig (iGrp[k_], i) * gg[k_]);
                out (oGrp[k_])[i] = v;
                out (oAux[k_])[i] = softClip (sig (iAux[k_], i) * ag[k_]);
                if (main[k_]) bus[k_ % 2] += v;   // ungerade links, gerade rechts
            }
            out (oL)[i] = bus[0]; out (oR)[i] = bus[1];
        }
    }
private:
    int pAux[4], pGrp[4], pMain[4], iGrp[4], iAux[4], oGrp[4], oAux[4], oL, oR;
};

class VlzMaster : public Desk
{
public:
    VlzMaster() : Desk ("x500_vlzmst", 240, "1642-VLZ SUMME", 0xff2b2e33, 0xff131417)
    {
        for (int r_ = 0; r_ < 4; ++r_)
            pRet[r_] = kn ("ret" + String (r_ + 1), "Return " + String (r_ + 1), 0.75f, 36.0f + 56.0f * (float) r_, 90, 34, ("RTN " + String (r_ + 1)).toRawUTF8(), kBl);
        pRoom = kn ("room", "Control Room", 0.5f, 70, 176, 44, "CTRL ROOM", kWht);
        pPh = kn ("phones", "Phones", 0.5f, 170, 176, 44, "PHONES", kWht);
        pMain = fader ("main", "Main Mix", 0.75f, 80, 232, 484, kRd);
        meter (150, 480, 10, 24); meter (180, 480, 10, 24);
        static const char* retName[8] = { "R1 L", "R1 R", "R2 L", "R2 R", "R3 L", "R3 R", "R4 L", "R4 R" };
        static const char* retId[8] = { "r1l", "r1r", "r2l", "r2r", "r3l", "r3r", "r4l", "r4r" };
        for (int i = 0; i < 8; ++i)
            iRet[i] = ji (retId[i], retName[i], column (i % 4), i < 4 ? 532.0f : 592.0f, retName[i], -26);
        iL = ji ("inl", "Main Bus L", column (4), 532, "L", -26); iR = ji ("inr", "Main Bus R", column (4), 592, "R", -26);
        iSl = ji ("sl", "Solo L", column (0), 652, "SL", -26); iSr = ji ("sr", "Solo R", column (1), 652, "SR", -26);
        iSg = ji ("sg", "Solo On", column (2), 652, "S ON", -26);
        oL = jo ("outl", "Main Out L", column (3), 652, "OUT L", -26); oR = jo ("outr", "Main Out R", column (4), 652, "OUT R", -26);
        oCl = jo ("crl", "Control Room L", column (0), 714, "CR L", -26); oCr = jo ("crr", "Control Room R", column (1), 714, "CR R", -26);
        oPl = jo ("phl", "Phones L", column (3), 714, "PH L", -26); oPr = jo ("phr", "Phones R", column (4), 714, "PH R", -26);
    }
    void reset() override { peak = 0.0f; }
    void process (int n) override
    {
        const float fall = std::exp (-1.0f / (0.3f * (float) sampleRate));
        const float mg = faderGain (p (pMain)), room = p (pRoom) * p (pRoom) * 4.0f, ph = p (pPh) * p (pPh) * 4.0f;
        float rg[4];
        for (int r_ = 0; r_ < 4; ++r_) rg[r_] = faderGain (p (pRet[r_]));
        for (int i = 0; i < n; ++i)
        {
            float l = sig (iL, i), r = sig (iR, i);
            for (int r_ = 0; r_ < 4; ++r_)
            {
                const float a = sig (iRet[2 * r_], i);
                l += a * rg[r_];
                r += sig (iRet[2 * r_ + 1], i, a) * rg[r_];
            }
            l = softClip (l * mg); r = softClip (r * mg);
            out (oL)[i] = l; out (oR)[i] = r;
            const bool solo = sig (iSg, i) > 0.5f;
            const float ml = solo ? sig (iSl, i) : l, mr = solo ? sig (iSr, i) : r;
            out (oCl)[i] = softClip (ml * room); out (oCr)[i] = softClip (mr * room);
            out (oPl)[i] = softClip (ml * ph); out (oPr)[i] = softClip (mr * ph);
            peak = std::max (std::max (std::abs (l), std::abs (r)), peak * fall);
        }
        report (peak);
    }
private:
    int pRet[4], pRoom, pPh, pMain, iRet[8], iL, iR, iSl, iSr, iSg, oL, oR, oCl, oCr, oPl, oPr;
    float peak = 0.0f;
};

/** CMS 600: Mic/Line-Kanal oder Stereo-Kanal. */
class CmsChannel : public Desk
{
public:
    explicit CmsChannel (bool st)
        : Desk (st ? "x500_cmsst" : "x500_cmsm", 240, st ? "CMS 600 STEREO" : "CMS 600 MIC", 0xff1f2748, 0xff10132a), stereo (st)
    {
        pGain = kn ("gain", st ? "Trim" : "Gain", st ? 1.0f / 3.0f : 0.2f, 66, 84, 46, st ? "TRIM" : "GAIN", kWht);
        if (! st) pCut = key ("lowcut", "Lo-Cut 80 Hz", 0, 174, 90, kOr, "LO-CUT");
        pHi = kn ("hi", "EQ Hi 12k", 0.5f, 44, 170, 34, "HI", kGn);
        pMid = kn ("mid", "EQ Mid 2.4k", 0.5f, 120, 170, 34, "MID", kGn);
        pLo = kn ("low", "EQ Lo 60 Hz", 0.5f, 196, 170, 34, "LO", kGn);
        pAux = kn ("aux", "AUX Send", 0.0f, 66, 246, 34, "AUX", kYl);
        pMon = kn ("mon", "MON Send", 0.0f, 174, 246, 34, "MON", kYl);
        pAuxPre = key ("auxpre", "AUX Pre-Fader", 1, 66, 304, kWht, "PRE");
        pMonPre = key ("monpre", "MON Pre-Fader", 1, 174, 304, kWht, "PRE");
        pFx1 = kn ("fx1", "FX 1 Send", 0.0f, 66, 366, 34, "FX 1", kBl);
        pFx2 = kn ("fx2", "FX 2 Send", 0.0f, 174, 366, 34, "FX 2", kBl);
        pPan = kn ("pan", st ? "Balance" : "Pan", 0.5f, 66, 440, 34, st ? "BAL" : "PAN", kRd);
        pMute = key ("mute", "Mute", 0, 66, 510, kRd, "MUTE");
        pFader = fader ("level", "Level", 0.75f, 156, 420, 594, kSil);
        meter (210, 590, 6, 30);
        iL = ji ("inl", st ? "In L" : "Mic/Line", 36, 642, st ? "IN L" : "IN", -26);
        if (st) iR = ji ("inr", "In R", 92, 642, "IN R", -26);
        oL = jo ("outl", "Master L", 148, 642, "L", -26); oR = jo ("outr", "Master R", 204, 642, "R", -26);
        oAux = jo ("auxo", "AUX Bus", 36, 712, "AUX", -26); oMon = jo ("mono", "MON Bus", 92, 712, "MON", -26);
        oFx1 = jo ("fx1o", "FX 1 Bus", 148, 712, "FX 1", -26); oFx2 = jo ("fx2o", "FX 2 Bus", 204, 712, "FX 2", -26);
    }
    void reset() override { for (auto& c : ch) { c.hp.reset(); c.hi.reset(); c.mid.reset(); c.lo.reset(); c.z = c.x1 = 0.0f; } g = 0.0f; peak = 0.0f; }
    void process (int n) override
    {
        const double sr = sampleRate;
        const float w = kTwoPi * 80.0f / (float) sr, cs = std::cos (w), al = std::sin (w) * 0.5f, hpA = std::exp (-w);
        for (auto& c : ch)
        {
            c.hp.set ((1 + cs) * 0.5f, -(1 + cs), (1 + cs) * 0.5f, 1 + al, -2 * cs, 1 - al);
            shelfC (c.hi, 12000.0f, (p (pHi) - 0.5f) * 30.0f, true, sr);
            c.mid.peak (2400.0f, 0.8f, (p (pMid) - 0.5f) * 24.0f, sr);
            shelfC (c.lo, 60.0f, (p (pLo) - 0.5f) * 30.0f, false, sr);
        }
        const float gain = dbGain (stereo ? p (pGain) * 30.0f - 10.0f : p (pGain) * 50.0f - 10.0f);
        const float smooth = 1.0f - std::exp (-1.0f / (0.005f * (float) sr)), fall = std::exp (-1.0f / (0.3f * (float) sr));
        const bool cut = ! stereo && on (pCut), mute = on (pMute), auxPre = on (pAuxPre), monPre = on (pMonPre);
        const float target = mute ? 0.0f : faderGain (p (pFader));
        const float pan = p (pPan) * kPi * 0.5f, norm = stereo ? 1.4142f : 1.0f;
        const float pl = std::cos (pan) * norm, pr = std::sin (pan) * norm;
        const auto amt = [this] (int i_) { return p (i_) * p (i_) * 2.0f; };
        const float aux = amt (pAux), mon = amt (pMon), f1 = amt (pFx1), f2 = amt (pFx2);
        for (int i = 0; i < n; ++i)
        {
            const float in = sig (iL, i);
            float x[2] = { in, stereo ? sig (iR, i, in) : 0.0f };
            for (int c = 0; c < (stereo ? 2 : 1); ++c)
            {
                float v = softClip (x[c] * gain);
                if (cut)
                {
                    v = ch[c].hp.process (v);
                    const float y = hpA * (ch[c].z + v - ch[c].x1);
                    ch[c].x1 = v; v = ch[c].z = y;
                }
                x[c] = ch[c].lo.process (ch[c].mid.process (ch[c].hi.process (v)));
            }
            if (! stereo) x[1] = x[0];
            g += (target - g) * smooth;
            const float m = 0.5f * (x[0] + x[1]), post = m * g, preM = mute ? 0.0f : m;
            out (oL)[i] = x[0] * g * pl; out (oR)[i] = x[1] * g * pr;
            out (oAux)[i] = (auxPre ? preM : post) * aux;
            out (oMon)[i] = (monPre ? preM : post) * mon;
            out (oFx1)[i] = post * f1; out (oFx2)[i] = post * f2;
            peak = std::max (std::abs (m), peak * fall);
        }
        report (peak);
    }
private:
    struct Chan { Bq hp, hi, mid, lo; float z = 0.0f, x1 = 0.0f; };
    const bool stereo;
    Chan ch[2];
    float g = 0.0f, peak = 0.0f;
    int pGain, pCut = 0, pHi, pMid, pLo, pAux, pMon, pAuxPre, pMonPre, pFx1, pFx2, pPan, pMute, pFader;
    int iL, iR = 0, oL, oR, oAux, oMon, oFx1, oFx2;
};

/** CMS 600: zwei unabhaengige Effektwerke. */
class CmsFx : public Desk
{
public:
    CmsFx() : Desk ("x500_cmsfx", 240, "CMS 600 DUAL FX", 0xff1d2a4a, 0xff0e1428)
    {
        for (int u = 0; u < 2; ++u)
        {
            const float y = u == 0 ? 0.0f : 260.0f;
            const String num (u + 1), n = "FX " + num + " ";
            pProg[u] = stp ("program" + num, n + "Program", kPrograms, u == 0 ? 0 : 11, 120, y + 90, 210, ("FX " + num + " PRESET").toRawUTF8());
            pPar[u] = kn ("par" + num, n + "Parameter", 0.5f, 60, y + 180, 50, "PARAM", kWht);
            pLvl[u] = kn ("rtn" + num, n + "Return", 0.75f, 132, y + 180, 50, "RETURN", kBl);
            pOn[u] = key ("on" + num, n + "On", 1, 200, y + 184, kOr, "ON");
        }
        iIn[0] = ji ("in1", "FX 1 Send In", 66, 640, "FX 1", -26); iIn[1] = ji ("in2", "FX 2 Send In", 174, 640, "FX 2", -26);
        oL = jo ("outl", "Return L", 66, 712, "RTN L", -26); oR = jo ("outr", "Return R", 174, 712, "RTN R", -26);
    }
    void prepare (double s) override { Module::prepare (s); for (auto& f : fx) f.prepare (s); reset(); }
    void reset() override { for (auto& f : fx) f.reset(); }
    void process (int n) override
    {
        float ret[2];
        bool active[2];
        for (int u = 0; u < 2; ++u) { fx[u].select (sel (pProg[u])); ret[u] = faderGain (p (pLvl[u])); active[u] = on (pOn[u]); }
        for (int i = 0; i < n; ++i)
        {
            float l = 0.0f, r = 0.0f;
            for (int u = 0; u < 2; ++u)
            {
                float a, b;
                fx[u].tick (active[u] ? clampv (sig (iIn[u], i), -4.0f, 4.0f) : 0.0f, p (pPar[u]), a, b);
                l += a * ret[u]; r += b * ret[u];
            }
            out (oL)[i] = clampv (l, -4.0f, 4.0f);
            out (oR)[i] = clampv (r, -4.0f, 4.0f);
        }
    }
private:
    FxEngine fx[2];
    int pProg[2], pPar[2], pLvl[2], pOn[2], iIn[2], oL, oR;
};

/** CMS 600: 9-Band-Summen-EQ, Master-Fader und die Wege AUX und MON. */
class CmsMaster : public Desk
{
public:
    CmsMaster() : Desk ("x500_cmsmst", 240, "CMS 600 SUMME", 0xff1f2748, 0xff0c0f22)
    {
        static const char* band[9] = { "63", "125", "250", "500", "1K", "2K", "4K", "6K3", "12K" };
        for (int b = 0; b < 9; ++b)
        {
            const float x = b < 5 ? column (b) : column (b - 5) + 23.0f;
            pBand[b] = kn ("eq" + String (b), String ("EQ ") + band[b], 0.5f, x, b < 5 ? 82.0f : 164.0f, 32, band[b], kSil);
        }
        pEq = key ("eqin", "EQ In", 1, 36, 250, kGn, "EQ IN");
        pAux = kn ("auxm", "AUX Master", 0.75f, 110, 254, 38, "AUX", kYl);
        pMon = kn ("monm", "MON Master", 0.75f, 190, 254, 38, "MON", kYl);
        pL = fader ("masterl", "Master L", 0.75f, 70, 306, 520, kRd); pR = fader ("masterr", "Master R", 0.75f, 120, 306, 520, kRd);
        text (95, 536, "MASTER L  R", 5);
        meter (170, 520, 10, 22); meter (202, 520, 10, 22);
        iL = ji ("inl", "Bus L", 36, 578, "BUS L", -26); iR = ji ("inr", "Bus R", 92, 578, "BUS R", -26);
        iRl = ji ("rtnl", "FX Return L", 148, 578, "FX L", -26); iRr = ji ("rtnr", "FX Return R", 204, 578, "FX R", -26);
        iAux = ji ("auxin", "AUX Bus", 36, 644, "AUX", -26); iMon = ji ("monin", "MON Bus", 92, 644, "MON", -26);
        oAux = jo ("auxo", "AUX Out", 148, 644, "AUX OUT", -26); oMon = jo ("mono", "MON Out", 204, 644, "MON OUT", -26);
        oL = jo ("outl", "Master Out L", 66, 712, "OUT L", -26); oR = jo ("outr", "Master Out R", 174, 712, "OUT R", -26);
    }
    void reset() override { for (auto& side : eq) for (auto& q : side) q.reset(); peak = 0.0f; }
    void process (int n) override
    {
        static const float f[9] = { 63.0f, 125.0f, 250.0f, 500.0f, 1000.0f, 2000.0f, 4000.0f, 6300.0f, 12000.0f };
        for (auto& side : eq)
            for (int b = 0; b < 9; ++b) side[b].peak (std::min (f[b], 0.4f * (float) sampleRate), 2.0f, (p (pBand[b]) - 0.5f) * 20.0f, sampleRate);
        const float fall = std::exp (-1.0f / (0.3f * (float) sampleRate));
        const float gl = faderGain (p (pL)), gr = faderGain (p (pR)), ag = faderGain (p (pAux)), mg = faderGain (p (pMon));
        const bool useEq = on (pEq);
        for (int i = 0; i < n; ++i)
        {
            const float rl = sig (iRl, i);
            float x[2] = { sig (iL, i) + rl, sig (iR, i) + sig (iRr, i, rl) };
            if (useEq)
                for (int c = 0; c < 2; ++c)
                    for (auto& q : eq[c]) x[c] = q.process (x[c]);
            const float l = softClip (x[0] * gl), r = softClip (x[1] * gr);
            out (oL)[i] = l; out (oR)[i] = r;
            out (oAux)[i] = softClip (sig (iAux, i) * ag);
            out (oMon)[i] = softClip (sig (iMon, i) * mg);
            peak = std::max (std::max (std::abs (l), std::abs (r)), peak * fall);
        }
        report (peak);
    }
private:
    Bq eq[2][9];
    int pBand[9], pEq, pAux, pMon, pL, pR, iL, iR, iRl, iRr, iAux, iMon, oAux, oMon, oL, oR;
    float peak = 0.0f;
};
} // namespace

void registerDeviceOutboard (std::vector<ModuleType>& list)
{
    more::addType<PassQ> (list, "x_passq", "PASS-Q 1650 Mastering-EQ", "Studio Outboard");
    more::addType<HgQ> (list, "x_hgq", "HG-Q Roehren-EQ", "Studio Outboard");
    more::addType<Hg2> (list, "x_hg2", "HG-2 Saettigung", "Studio Outboard");
    list.push_back ({ "x500_mgmono", "500 MG-12 Mono-Kanal", "500er MG-Pult", [] { return std::unique_ptr<Module> (new MgChannel (false)); } });
    list.push_back ({ "x500_mgst", "500 MG-12 Stereo-Kanal", "500er MG-Pult", [] { return std::unique_ptr<Module> (new MgChannel (true)); } });
    more::addType<MgFx> (list, "x500_mgfx", "500 MG-12 Effekt", "500er MG-Pult");
    more::addType<MgMaster> (list, "x500_mgmst", "500 MG-12 Summe", "500er MG-Pult");
    more::addType<BxPair> (list, "x500_bxch", "500 BX-800 Doppelkanal", "500er BX-800");
    more::addType<BxMaster> (list, "x500_bxmst", "500 BX-800 Summe", "500er BX-800");
    list.push_back ({ "x500_vlzm", "500 1642-VLZ Mono-Kanal", "500er 1642-VLZ", [] { return std::unique_ptr<Module> (new VlzChannel (false)); } });
    list.push_back ({ "x500_vlzst", "500 1642-VLZ Stereo-Kanal", "500er 1642-VLZ", [] { return std::unique_ptr<Module> (new VlzChannel (true)); } });
    more::addType<VlzBus> (list, "x500_vlzbus", "500 1642-VLZ Gruppen und Aux", "500er 1642-VLZ");
    more::addType<VlzMaster> (list, "x500_vlzmst", "500 1642-VLZ Summe", "500er 1642-VLZ");
    list.push_back ({ "x500_cmsm", "500 CMS 600 Mic-Kanal", "500er CMS 600", [] { return std::unique_ptr<Module> (new CmsChannel (false)); } });
    list.push_back ({ "x500_cmsst", "500 CMS 600 Stereo-Kanal", "500er CMS 600", [] { return std::unique_ptr<Module> (new CmsChannel (true)); } });
    more::addType<CmsFx> (list, "x500_cmsfx", "500 CMS 600 Dual FX", "500er CMS 600");
    more::addType<CmsMaster> (list, "x500_cmsmst", "500 CMS 600 Summe", "500er CMS 600");
}
} // namespace mod
