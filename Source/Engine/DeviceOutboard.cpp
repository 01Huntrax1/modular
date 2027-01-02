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
    void prepare (double s) override
    {
        Module::prepare (s);
        rev.prepare (s);
        for (auto& l : dl) l.prepare ((size_t) (1.1 * s) + 16);
        shift.prepare (s);
        reset();
    }
    void reset() override
    {
        rev.clear(); for (auto& l : dl) l.clear(); shift.clear(); band.reset(); low.reset();
        ph = 0.0; z = {}; env = 0.0f; damp = 0.0f; peak = 0.0f; prog = -1;
    }
    void process (int n) override
    {
        const float sr = (float) sampleRate;
        if (sel (pProg) != prog) { prog = sel (pProg); for (auto& l : dl) l.clear(); rev.clear(); z = {}; }
        const float fall = std::exp (-1.0f / (0.3f * sr)), ret = faderGain (p (pLevel));
        const bool active = on (pOn);
        if (prog == 21) { band.peak (1500.0f, 1.2f, 6.0f, sampleRate); low.shelf (500.0f, -24.0f, false, sampleRate); }
        for (int i = 0; i < n; ++i)
        {
            const float v = clampv (p (pParam) + sig (iCv, i), 0.0f, 1.0f);
            const float x = active ? clampv (sig (iIn, i), -4.0f, 4.0f) : 0.0f;
            float l = 0.0f, r = 0.0f;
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
            out (oL)[i] = clampv (l * ret, -4.0f, 4.0f);
            out (oR)[i] = clampv (r * ret, -4.0f, 4.0f);
            peak = std::max (std::abs (l * ret), peak * fall);
        }
        report (peak);
    }
private:
    Fdn rev;
    Line dl[2];
    Shifter shift;
    Bq band, low;
    std::array<float, 8> z {};
    double ph = 0.0;
    float env = 0.0f, damp = 0.0f, peak = 0.0f;
    int pProg = 0, pParam = 0, pLevel = 0, pOn = 0, iIn = 0, iCv = 0, oL = 0, oR = 0, prog = -1;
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
}
} // namespace mod
