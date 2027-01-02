/*
    Sweep-Pult: dreistufiger Konsolen-EQ nach Art der 8-Bus-Pulte der 90er, dazu eine Einzelkanal-Fassung.
    Eckwerte nach Handbuch und Produktangaben eines Software-Vorbilds: HI MID 500 Hz-18 kHz, LO MID 45 Hz-3 kHz,
    Bandbreite 3 bis 1/12 Oktave, +-15 dB (x2: +-30 dB), Kuhschwaenze 12 kHz / 80 Hz, Low Cut 25-125 Hz mit
    18 dB/Oktave, Parallel/Daisy-Mischung. Saettigung, Rauschen und Alterung sind eigene Naeherungen,
    Frontplatte selbst gezeichnet.
*/
#include "DeviceMore.h"
#include "ModuleFactory.h"

#include <atomic>

namespace mod
{
namespace
{
using namespace more;

/** 0,75 = 0 dB, ganz oben +10 dB, unten stumm. */
inline float sweepFader (float x) { return x >= 0.75f ? std::pow (10.0f, (x - 0.75f) * 2.0f) : std::pow (x / 0.75f, 3.0f); }

/** Kennlinien: 0 Classic (Tanh), 1 Neural (weich, mit geraden Obertoenen), 2 Circuit (OpAmp, hart). */
inline float drive (float x, int mode)
{
    const float u = x * 0.5f;
    if (mode == 1)
    {
        const float v = u + 0.12f * u * u / (1.0f + u * u);
        return 2.0f * v / std::sqrt (1.0f + v * v * 0.8f);
    }
    if (mode == 2) return 2.0f * sat (u);
    return 2.0f * std::tanh (u);
}

/** Nichtlinearitaet mit linear interpolierter Ueberabtastung (1, 2 oder 4 fach). */
struct Shaper
{
    float prev = 0, slew = 0;
    void reset() { prev = slew = 0.0f; }
    float process (float x, int mode, float age, int os, float maxStep)
    {
        float sum = 0.0f;
        for (int k = 1; k <= os; ++k)
        {
            float v = prev + (x - prev) * (float) k / (float) os;
            // gealterte Bauteile: unsymmetrische Verzerrung, die Halbwellen ungleich staucht
            if (age > 0.0f) { const float c = clampv (v, -2.0f, 2.0f); v += age * 0.18f * c * c - age * 0.02f * c * c * c; }
            v = drive (v, mode);
            if (mode == 2) { slew += clampv (v - slew, -maxStep / (float) os, maxStep / (float) os); v = slew; }
            sum += v;
        }
        prev = x;
        return sum / (float) os;
    }
};

struct Side
{
    Bq hp2, hi, hm, lm, lo;
    float hpx = 0, hpy = 0, dc = 0, dcIn = 0;
    Shaper in, amp;
    void reset()
    {
        for (auto* q : { &hp2, &hi, &hm, &lm, &lo }) q->reset();
        in.reset(); amp.reset();
        hpx = hpy = dc = dcIn = 0.0f;
    }
};

class SweepBase : public Panel
{
public:
    SweepBase (const char* id, int channels, float viewW) : Panel (id, viewW, 760, 3), count (channels), strip ((size_t) channels)
    {
        face (0xff2c2d31, 0xff1a1b1e, true);
        a.plate (4, 4, X (viewW) - 4, 64);             // Titelleiste
        panel.plateTop = 0xff55565c;
        panel.plateBottom = 0xff36373c;
    }

    int panelState (const juce::String& key) const override
    {
        if (! key.startsWith ("@c")) return -1;
        const int i = key.substring (2).getIntValue();
        return juce::isPositiveAndBelow (i, count) && strip[(size_t) i].lit.load() ? 1 : 0;
    }

    void prepare (double s) override { sampleRate = s; reset(); }
    void reset() override
    {
        for (auto& s : strip) { for (auto& d : s.side) d.reset(); s.g = 0.0f; s.peak = 0.0f; s.lit.store (false); }
        outG = 0.0f;
        hum = 0.0;
        drift = driftTo = 0.0f;
        for (auto& v : pink) v = 0.0f;
    }

    void process (int n) override
    {
        const double sr = sampleRate;
        const int mode = sel (pSat), os = 1 << sel (pQuality);
        const float age = p (pAge), noise = p (pNoise), trim = std::pow (10.0f, (p (pTrim) - 0.5f) * 4.0f);
        const float range = on (pGain2) ? 60.0f : 30.0f, top = on (pFreq2) ? 2.0f : 1.0f;
        const float cut = 25.0f * std::pow (5.0f, p (pCutF));
        const float maxStep = 60000.0f / (float) sr;
        const float smooth = 1.0f - std::exp (-1.0f / (0.005f * (float) sr));
        const float fall = std::exp (-1.0f / (0.3f * (float) sr));
        const float hpA = std::exp (-kTwoPi * cut / (float) sr);
        const float w = kTwoPi * cut / (float) sr, c = std::cos (w), al = std::sin (w) * 0.5f;
        const float dcA = 1.0f - kTwoPi * 8.0f / (float) sr;

        for (auto& s : strip)
        {
            const auto q = [] (float v) { const float r = std::pow (2.0f, 3.0f * std::pow (1.0f / 36.0f, v)); return std::sqrt (r) / (r - 1.0f); };
            const float hmF = 500.0f * std::pow (36.0f * top, p (s.hmF)), lmF = 45.0f * std::pow (3000.0f * top / 45.0f, p (s.lmF));
            s.gain = std::pow (10.0f, p (s.pGain) * 2.0f);
            for (auto& d : s.side)
            {
                d.hp2.set ((1 + c) * 0.5f, -(1 + c), (1 + c) * 0.5f, 1 + al, -2 * c, 1 - al);
                d.hm.peak (hmF, q (p (s.hmW)), (p (s.hmG) - 0.5f) * range, sr);
                d.lm.peak (lmF, q (p (s.lmW)), (p (s.lmG) - 0.5f) * range, sr);
                d.hi.shelf (12000.0f, (p (s.hiG) - 0.5f) * range, true, sr);
                d.lo.shelf (80.0f, (p (s.loG) - 0.5f) * range, false, sr);
            }
        }

        const float blend = count > 1 ? p (pBlend) : 0.0f, mix = p (pMix);
        const float outTarget = pOut >= 0 ? sweepFader (p (pOut)) : 1.0f;

        for (int i = 0; i < n; ++i)
        {
            const float dryL = sig (iL, i), dryR = sig (iR, i, dryL);
            const float src[2] = { dryL * trim, dryR * trim };
            float chain[2] = { src[0], src[1] }, sum[2] = { 0, 0 };

            // Rauschen mit 50-Hz-Brummen und langsamem Wandern
            float hiss = 0.0f;
            if (noise > 0.0f)
            {
                const float white = rnd.next();
                pink[0] = 0.99765f * pink[0] + white * 0.0990460f;
                pink[1] = 0.96300f * pink[1] + white * 0.2965164f;
                pink[2] = 0.57000f * pink[2] + white * 1.0526913f;
                hum += 50.0 / sr;
                hum -= std::floor (hum);
                if (std::abs (rnd.next()) < 4.0f / (float) sr) driftTo = rnd.next();
                drift += (driftTo - drift) * (2.0f / (float) sr);
                hiss = noise * noise * (0.0025f * (pink[0] + pink[1] + pink[2] + white * 0.1848f) * (1.0f + 0.5f * drift)
                                        + 0.0015f * sine ((float) hum));
            }

            for (auto& s : strip)
            {
                const bool bypass = on (s.bypass), eqIn = on (s.eqIn), flip = on (s.flip), lowCut = on (s.cut);
                s.g += (sweepFader (p (s.fader)) - s.g) * smooth;
                float peak = 0.0f;
                for (int c2 = 0; c2 < 2; ++c2)
                {
                    auto& d = s.side[c2];
                    const float par = chainStep (s, d, src[c2], bypass, eqIn, flip, lowCut, hiss, hpA, dcA, mode, age, os, maxStep);
                    float ser = par;
                    // Daisy: jede Stufe bekommt den Ausgang der vorigen (eigene Filterzustaende)
                    if (count > 1)
                    {
                        auto& d2 = s.chained[c2];
                        d2.copyCoefficients (d);
                        ser = chainStep (s, d2, chain[c2], bypass, eqIn, flip, lowCut, hiss, hpA, dcA, mode, age, os, maxStep);
                        chain[c2] = ser;
                    }
                    sum[c2] += par;
                    peak = std::max (peak, std::abs (par));
                }
                s.peak = std::max (peak, s.peak * fall);
            }

            outG += (outTarget - outG) * smooth;
            float res[2];
            for (int c2 = 0; c2 < 2; ++c2)
            {
                const float wet = (count > 1 ? sum[c2] / (float) count * (1.0f - blend) + chain[c2] * blend : sum[c2]) * outG;
                const float dry = c2 == 0 ? dryL : dryR;
                res[c2] = clampv (dry + (wet - dry) * mix, -4.0f, 4.0f);
            }
            out (oL)[i] = res[0];
            out (oR)[i] = res[1];
        }
        for (auto& s : strip) s.lit.store (s.peak > 1.0f);
    }

protected:
    struct Chained : public Side
    {
        void copyCoefficients (const Side& o)
        {
            const auto copy = [] (Bq& to, const Bq& from) { to.b0 = from.b0; to.b1 = from.b1; to.b2 = from.b2; to.a1 = from.a1; to.a2 = from.a2; };
            copy (hp2, o.hp2); copy (hi, o.hi); copy (hm, o.hm); copy (lm, o.lm); copy (lo, o.lo);
        }
    };
    struct Strip
    {
        int pGain = 0, bypass = 0, flip = 0, hmG = 0, hmF = 0, hmW = 0, lmG = 0, lmF = 0, lmW = 0, loG = 0, hiG = 0, cut = 0,
            eqIn = 0, fader = 0;
        Side side[2];
        Chained chained[2];
        float g = 0, gain = 1, peak = 0;
        std::atomic<bool> lit { false };
    };

    float chainStep (const Strip& s, Side& d, float x, bool bypass, bool eqIn, bool flip, bool lowCut, float hiss, float hpA,
                     float dcA, int mode, float age, int os, float maxStep)
    {
        if (bypass) return x;
        if (lowCut)
        {
            x = d.hp2.process (x);
            d.hpy = hpA * (d.hpy + x - d.hpx);
            d.hpx = x;
            x = d.hpy;
        }
        x = d.in.process (x * s.gain, mode, age, os, maxStep);
        const auto eq = [&d] (float v) { return d.lo.process (d.hi.process (d.lm.process (d.hm.process (v)))); };
        if (eqIn && ! flip) x = eq (x);
        x = d.amp.process (x, mode, 0.0f, os, maxStep);
        if (eqIn && flip) x = eq (x);
        d.dc = x - d.dcIn + dcA * d.dc;
        d.dcIn = x;
        return (d.dc + (flip ? hiss * 0.3f : hiss)) * s.g;
    }

    // ------------------------------------------------------------------ Frontplatte (Koordinaten der Vorlage)
    static float u (float x) { return x * 1.166f; }
    static float v (float y) { return (y - 60.0f) * 1.166f; }

    int kn (const juce::String& id, const juce::String& name, float def, float x, float y, float d, uint32_t cap)
    { return k (id.toRawUTF8(), name.toRawUTF8(), def, u (x), v (y), u (d), nullptr, cap); }
    /** Eckige Taste (w/h in Bildschirmpunkten). */
    int key_ (const juce::String& id, const juce::String& name, const char* label, float x, float y, uint32_t cap, int def = 0,
              int w = 22, int h = 13)
    {
        const int i = addParam (ParamInfo::choice (id, name, { "Off", "On" }, def));
        place (id, x, y, w, h, 11, cap);
        if (label[0] != 0) text (u (x), v (y) - (float) h - 8.0f, label, 7);
        return i;
    }
    int stepper (const juce::String& id, const juce::String& name, juce::StringArray items, float x, float y, int w, uint32_t colour)
    {
        const int i = addParam (ParamInfo::choice (id, name, items, 0));
        place (id, x, y, w, 13, 12, colour);
        return i;
    }
    void place (const juce::String& id, float x, float y, int w, int h, int style, uint32_t cap)
    {
        a.add (Abs::K::Param, id, X (u (x)) / 2 - w / 2, X (v (y)) / 2 - h / 2, w, h, style, cap);
    }
    void label (float x, float y, const char* t, int size = 7) { text (u (x), v (y), t, size); }
    void rule (float x0, float y0, float x1, float y1) { line (u (x0), v (y0), u (x1), v (y1)); }

    int scaleFader (const juce::String& id, const juce::String& name, float x)
    {
        static const char* mark[] = { "10", "5", "U", "5", "10", "20", "30", "40", "60", "oo" };
        static const float at[] = { 233, 263, 293, 323, 353, 383, 413, 443, 460, 487 };
        for (int i = 0; i < 10; ++i)
        {
            label (x - 21.0f, at[i], mark[i], 6);
            rule (x - 13.0f, at[i], x - 8.0f, at[i]);
            rule (x + 8.0f, at[i], x + 15.0f, at[i]);
        }
        for (float y = 243.0f; y < 480.0f; y += 10.0f) rule (x + 8.0f, y, x + 12.0f, y);
        label (x - 21.0f, 220, "dB", 6);
        return fader (id.toRawUTF8(), name.toRawUTF8(), 0.75f, u (x), v (225), v (505), kSil);
    }

    void globals (float o)
    {
        label (o + 46, 124, "TRIM");
        pTrim = kn ("trim", "Trim", 0.5f, o + 46, 150, 30, kSil);
        label (o + 46, 212, "CONSOLE"); label (o + 46, 221, "NOISE");
        pNoise = kn ("noise", "Console Noise", 0.0f, o + 46, 245, 30, kBlk);
        label (o + 46, 320, "CONSOLE"); label (o + 46, 329, "AGE");
        pAge = kn ("age", "Console Age", 0.0f, o + 46, 353, 30, kBlk);
        pGain2 = key_ ("gain2", "Gain x2", "GAIN X2", o + 48, 442, kOr, 0, 26, 14);
        pFreq2 = key_ ("freq2", "Freq x2", "FREQ X2", o + 48, 549, kOr, 0, 26, 14);
        rule (o + 14, 585, o + 76, 585);
        label (o + 46, 601, "LOWCUT"); label (o + 46, 610, "FREQ");
        pCutF = kn ("cutf", "Low Cut Frequenz", 0.683f, o + 46, 637, 30, kBlk);
        label (o + 46, 663, "QUALITY", 7);
        pQuality = stepper ("quality", "Quality", { "ECO", "NORM", "HIGH" }, o + 46, 677, 46, 0xff7ee8a0);
    }

    void channel (int i, float o, const juce::String& pre, const juce::String& nm)
    {
        auto& s = strip[(size_t) i];
        static const char* num[] = { "1", "2", "3" };
        rule (o, 105, o, 700);
        label (o + 10, 114, num[i], 13);
        s.pGain = kn (pre + "gain", nm + "Mic/Line Gain", 0.0f, o + 36, 150, 36, kCrm);
        for (int k_ = 0; k_ < 20; ++k_)      // Bogen um den Gain-Regler
        {
            const auto at = [o] (int n) { const float g = -2.36f + 0.2f * (float) n; return std::pair<float, float> (o + 36 + 27.0f * std::sin (g), 150 - 27.0f * std::cos (g)); };
            rule (at (k_).first, at (k_).second, at (k_ + 1).first, at (k_ + 1).second);
        }
        label (o + 82, 128, "MIC/LINE", 6); label (o + 82, 137, "GAIN", 6); label (o + 17, 180, "U"); label (o + 55, 177, "40dB");
        s.bypass = key_ (pre + "bypass", nm + "Bypass", "BYPASS", o + 146, 143, kRd, 0, 28, 14);
        label (o + 92, 188, "EQ FLIP");
        s.flip = key_ (pre + "flip", nm + "EQ Flip", "", o + 92, 200, kWht, 0, 22, 8);
        led (u (o + 148), v (193), 9, kRd, ("@c" + juce::String (i)).toRawUTF8(), 1);

        const auto band = [&] (const char* title, int& g, int& f, int& w, const char* id, float top, float fDef)
        {
            g = kn (pre + id + "g", nm + title + " Gain", 0.5f, o + 37, top, 33, kBl);
            label (o + 82, top - 2, title, 8);
            // Klammer und Raststellung "Normal" wie auf der Vorlage
            rule (o + 98, top, o + 103, top); rule (o + 103, top, o + 103, top + 127);
            rule (o + 100, top + 63, o + 103, top + 63); rule (o + 98, top + 127, o + 103, top + 127);
            rule (o + 37, top + 97, o + 58, top + 97); rule (o + 37, top + 97, o + 37, top + 101);
            label (o + 80, top + 97, "NORMAL", 6);
            f = kn (pre + id + "f", nm + title + " Frequenz", fDef, o + 37, top + 63, 28, kBlk);
            label (o + 82, top + 63, "FREQ");
            w = kn (pre + id + "w", nm + title + " Bandbreite", 0.5f, o + 37, top + 127, 28, kBlk);
            label (o + 82, top + 116, "BAND", 6); label (o + 82, top + 125, "WIDTH", 6); label (o + 82, top + 134, "OCTAVES", 6);
        };
        band ("HI MID", s.hmG, s.hmF, s.hmW, "hm", 231, 0.5f);
        rule (o + 6, 392, o + 76, 392);
        band ("LO MID", s.lmG, s.lmF, s.lmW, "lm", 426, 0.408f);
        rule (o + 6, 586, o + 170, 586);
        label (o + 37, 593, "LO 80");
        s.loG = kn (pre + "lo", nm + "Low 80 Hz", 0.5f, o + 37, 634, 36, kBl);
        label (o + 146, 593, "HI 12k");
        s.hiG = kn (pre + "hi", nm + "High 12 kHz", 0.5f, o + 146, 634, 36, kBl);
        s.cut = key_ (pre + "lowcut", nm + "Low Cut", "", o + 79, 678, kOr, 0, 26, 14);
        label (o + 38, 674, "HPF", 6); label (o + 38, 683, "18dB/oct", 6);
        label (o + 79, 696, "LOW CUT");
        s.eqIn = key_ (pre + "eqin", nm + "EQ In", "", o + 146, 678, kBl, 1, 26, 14);
        label (o + 146, 696, "EQ IN");
        s.fader = scaleFader (pre + "fader", nm + "Fader", o + 148);
    }

    void sockets (float left, float right, float title, const char* name)
    {
        iL = ji ("inl", "In L", u (left), v (93), "IN L", -23.0f);
        iR = ji ("inr", "In R", u (left + 34), v (93), "IN R", -23.0f);
        oL = jo ("outl", "Out L", u (right - 34), v (93), "OUT L", -23.0f);
        oR = jo ("outr", "Out R", u (right), v (93), "OUT R", -23.0f);
        label (title, 90, name, 13);
    }

    int count;
    std::vector<Strip> strip;
    int iL = 0, iR = 0, oL = 0, oR = 0, pTrim = 0, pNoise = 0, pAge = 0, pGain2 = 0, pFreq2 = 0, pCutF = 0, pQuality = 0,
        pSat = 0, pOut = -1, pBlend = 0, pMix = 0;
    Noise rnd;
    float outG = 0, drift = 0, driftTo = 0, pink[3] {};
    double hum = 0.0;
};

class Sweep3 : public SweepBase
{
public:
    Sweep3() : SweepBase ("x_sweep3", 3, 900)
    {
        sockets (48, 730, 389, "SWEEP-PULT 3");
        globals (0);
        for (int i = 0; i < 3; ++i)
            channel (i, 119.0f + 187.0f * (float) i, "c" + juce::String (i + 1), "Ch " + juce::String (i + 1) + " ");
        rule (680, 105, 680, 700);
        label (736, 114, "OUTPUT", 9); label (736, 131, "SATURATION", 6);
        pSat = stepper ("sat", "Saturation", { "CLASSIC", "NEURAL", "CIRCUIT" }, 736, 146, 56, 0xffe29cf0);
        pOut = scaleFader ("out", "Output Fader", 737);
        label (736, 522, "PARALLEL", 7); label (736, 533, "<> DAISY", 7);
        pBlend = kn ("blend", "Parallel / Daisy", 0.0f, 736, 573, 30, kSil);
        label (736, 609, "MIX");
        pMix = kn ("mix", "Mix", 1.0f, 736, 649, 30, kSil);
    }
};

class SweepStrip : public SweepBase
{
public:
    SweepStrip() : SweepBase ("x_sweepcs", 1, 336)
    {
        sockets (32, 258, 145, "SWEEP-ZUG");
        globals (0);
        pSat = stepper ("sat", "Saturation", { "CLASSIC", "NEURAL", "CIRCUIT" }, 46, 181, 46, 0xffe29cf0);
        channel (0, 89.0f, "c1", "");
        label (236, 522, "MIX");
        pMix = kn ("mix", "Mix", 1.0f, 236, 555, 30, kSil);
    }
};
// ================================================================ Einzelteile als 500er-Kassetten
/** Gemeinsames der Kassetten: Stereo-Buchsen unten, Wahlfeld, Taste mit Beschriftung. */
class SweepCassette : public Panel
{
public:
    SweepCassette (const char* id, const char* title) : Panel (id, 240, 760, 3)
    {
        face (0xff2c2d31, 0xff1a1b1e, true);
        a.plate (4, 4, X (240) - 4, 64);
        panel.plateTop = 0xff55565c;
        panel.plateBottom = 0xff36373c;
        text (120, 20, title, 8);
    }

protected:
    /** Regler mit Beschriftung knapp ueber der Skala. */
    int k (const char* id, const char* name, float def, float x, float y, float d, const char* label, uint32_t cap = kBlk)
    {
        text (x, y - d * 0.5f - 15.0f, label, 5);
        return Panel::k (id, name, def, x, y, d, nullptr, cap);
    }
    void stereo()
    {
        iL = ji ("inl", "In L", 36, 714, "IN L", -28);
        iR = ji ("inr", "In R", 92, 714, "IN R", -28);
        oL = jo ("outl", "Out L", 148, 714, "OUT L", -28);
        oR = jo ("outr", "Out R", 204, 714, "OUT R", -28);
    }
    int stp (const char* id, const char* name, juce::StringArray items, int def, float x, float y, float w, const char* label)
    {
        const int i = addParam (ParamInfo::choice (id, name, items, def));
        a.add (Abs::K::Param, id, X (x - w * 0.5f) / 2, X (y - 13) / 2, X (w) / 2, X (26) / 2, 12, 0xffffc98a);
        text (x, y - 20, label, 5);
        return i;
    }
    int key (const char* id, const char* name, int def, float x, float y, uint32_t cap, const char* label)
    {
        const int i = addParam (ParamInfo::choice (id, name, { "Off", "On" }, def));
        a.add (Abs::K::Param, id, X (x) / 2 - 14, X (y) / 2 - 7, 28, 14, 11, cap);
        text (x, y - 22, label, 5);
        return i;
    }
    int iL = 0, iR = 0, oL = 0, oR = 0;
};

class SweepEqModule : public SweepCassette
{
public:
    SweepEqModule() : SweepCassette ("x500_sweq", "SWEEP-EQ")
    {
        const auto band = [this] (const char* title, const char* id, float y, float fDef, int& g, int& f, int& w)
        {
            const juce::String pre (id), nm (title);
            text (120, y - 42, title, 7);
            g = k ((pre + "g").toRawUTF8(), (nm + " Gain").toRawUTF8(), 0.5f, 44, y, 40, "GAIN", kBl);
            f = k ((pre + "f").toRawUTF8(), (nm + " Frequenz").toRawUTF8(), fDef, 120, y, 34, "FREQ");
            w = k ((pre + "w").toRawUTF8(), (nm + " Bandbreite").toRawUTF8(), 0.5f, 196, y, 34, "WIDTH");
        };
        band ("HI MID", "hm", 124, 0.5f, hmG, hmF, hmW);
        band ("LO MID", "lm", 232, 0.408f, lmG, lmF, lmW);
        lo = k ("lo", "Low 80 Hz", 0.5f, 66, 344, 44, "LO 80", kBl);
        hi = k ("hi", "High 12 kHz", 0.5f, 174, 344, 44, "HI 12k", kBl);
        pGain2 = key ("gain2", "Gain x2", 0, 66, 440, kOr, "GAIN X2");
        pFreq2 = key ("freq2", "Freq x2", 0, 174, 440, kOr, "FREQ X2");
        pCutF = k ("cutf", "Low Cut Frequenz", 0.683f, 66, 528, 36, "HPF 25-125");
        pCut = key ("lowcut", "Low Cut", 0, 174, 530, kOr, "LOW CUT");
        pIn = key ("eqin", "EQ In", 1, 120, 618, kBl, "EQ IN");
        stereo();
    }
    void prepare (double s) override { sampleRate = s; reset(); }
    void reset() override { for (auto& d : side) d.reset(); }
    void process (int n) override
    {
        const double sr = sampleRate;
        const float range = on (pGain2) ? 60.0f : 30.0f, top = on (pFreq2) ? 2.0f : 1.0f;
        const float cut = 25.0f * std::pow (5.0f, p (pCutF));
        const float w = kTwoPi * cut / (float) sr, c = std::cos (w), al = std::sin (w) * 0.5f, hpA = std::exp (-w);
        const auto q = [] (float v) { const float r = std::pow (2.0f, 3.0f * std::pow (1.0f / 36.0f, v)); return std::sqrt (r) / (r - 1.0f); };
        for (auto& d : side)
        {
            d.hp2.set ((1 + c) * 0.5f, -(1 + c), (1 + c) * 0.5f, 1 + al, -2 * c, 1 - al);
            d.hm.peak (500.0f * std::pow (36.0f * top, p (hmF)), q (p (hmW)), (p (hmG) - 0.5f) * range, sr);
            d.lm.peak (45.0f * std::pow (3000.0f * top / 45.0f, p (lmF)), q (p (lmW)), (p (lmG) - 0.5f) * range, sr);
            d.hi.shelf (12000.0f, (p (hi) - 0.5f) * range, true, sr);
            d.lo.shelf (80.0f, (p (lo) - 0.5f) * range, false, sr);
        }
        const bool eqIn = on (pIn), lowCut = on (pCut);
        for (int i = 0; i < n; ++i)
        {
            const float l = sig (iL, i), in2[2] = { l, sig (iR, i, l) };
            for (int c2 = 0; c2 < 2; ++c2)
            {
                auto& d = side[c2];
                float x = in2[c2];
                if (lowCut)
                {
                    x = d.hp2.process (x);
                    d.hpy = hpA * (d.hpy + x - d.hpx);
                    d.hpx = x;
                    x = d.hpy;
                }
                if (eqIn) x = d.lo.process (d.hi.process (d.lm.process (d.hm.process (x))));
                out (c2 == 0 ? oL : oR)[i] = clampv (x, -8.0f, 8.0f);
            }
        }
    }
private:
    Side side[2];
    int hmG = 0, hmF = 0, hmW = 0, lmG = 0, lmF = 0, lmW = 0, lo = 0, hi = 0, pGain2 = 0, pFreq2 = 0, pCutF = 0, pCut = 0, pIn = 0;
};

class SweepPreModule : public SweepCassette
{
public:
    SweepPreModule() : SweepCassette ("x500_swpre", "SWEEP-PRE")
    {
        pGain = k ("gain", "Mic/Line Gain", 0.0f, 120, 132, 80, "MIC/LINE GAIN", kCrm);
        pTrim = k ("trim", "Trim", 0.5f, 66, 248, 40, "TRIM", kSil);
        pOut = k ("level", "Ausgangspegel", 0.75f, 174, 248, 40, "OUTPUT", kSil);
        pSat = stp ("sat", "Saturation", { "CLASSIC", "NEURAL", "CIRCUIT" }, 0, 120, 348, 140, "SATURATION");
        pQuality = stp ("quality", "Quality", { "ECO", "NORM", "HIGH" }, 0, 120, 414, 140, "QUALITY");
        pNoise = k ("noise", "Console Noise", 0.0f, 66, 506, 40, "NOISE");
        pAge = k ("age", "Console Age", 0.0f, 174, 506, 40, "AGE");
        pOn = key ("on", "Preamp", 1, 120, 608, kRd, "IN");
        led (196, 608, 12, kRd, "@c0", 1);
        stereo();
    }
    int panelState (const juce::String& key_) const override { return key_ == "@c0" && lit.load() ? 1 : 0; }
    void prepare (double s) override { sampleRate = s; reset(); }
    void reset() override { for (auto& d : side) d.reset(); hum = 0.0; peak = 0.0f; for (auto& v : pink) v = 0.0f; }
    void process (int n) override
    {
        const float sr = (float) sampleRate;
        const int mode = sel (pSat), os = 1 << sel (pQuality);
        const float age = p (pAge), noise = p (pNoise), trim = std::pow (10.0f, (p (pTrim) - 0.5f) * 4.0f);
        const float gain = std::pow (10.0f, p (pGain) * 2.0f), level = sweepFader (p (pOut));
        const float maxStep = 60000.0f / sr, dcA = 1.0f - kTwoPi * 8.0f / sr, fall = std::exp (-1.0f / (0.3f * sr));
        const bool active = on (pOn);
        for (int i = 0; i < n; ++i)
        {
            const float l = sig (iL, i), in2[2] = { l, sig (iR, i, l) };
            float hiss = 0.0f;
            if (noise > 0.0f)
            {
                const float white = rnd.next();
                pink[0] = 0.99765f * pink[0] + white * 0.0990460f;
                pink[1] = 0.96300f * pink[1] + white * 0.2965164f;
                pink[2] = 0.57000f * pink[2] + white * 1.0526913f;
                hum += 50.0 / sampleRate;
                hum -= std::floor (hum);
                hiss = noise * noise * (0.0025f * (pink[0] + pink[1] + pink[2] + white * 0.1848f) + 0.0015f * sine ((float) hum));
            }
            for (int c2 = 0; c2 < 2; ++c2)
            {
                auto& d = side[c2];
                float x = in2[c2];
                if (active)
                {
                    x = d.in.process (x * trim * gain, mode, age, os, maxStep);
                    x = d.amp.process (x, mode, 0.0f, os, maxStep);
                    d.dc = x - d.dcIn + dcA * d.dc;
                    d.dcIn = x;
                    x = (d.dc + hiss) * level;
                }
                out (c2 == 0 ? oL : oR)[i] = clampv (x, -4.0f, 4.0f);
                peak = std::max (std::abs (x), peak * fall);
            }
        }
        lit.store (peak > 1.0f);
    }
private:
    Side side[2];
    Noise rnd;
    int pGain = 0, pTrim = 0, pOut = 0, pSat = 0, pQuality = 0, pNoise = 0, pAge = 0, pOn = 0;
    float pink[3] {}, peak = 0.0f;
    double hum = 0.0;
    std::atomic<bool> lit { false };
};

class SweepSumModule : public SweepCassette
{
public:
    SweepSumModule() : SweepCassette ("x500_swsum", "SWEEP-SUMME")
    {
        static const char* const fid[3] = { "f1", "f2", "f3" };
        static const char* const lid[3] = { "in1l", "in2l", "in3l" };
        static const char* const rid[3] = { "in1r", "in2r", "in3r" };
        for (int i = 0; i < 3; ++i)
        {
            const float x = 34.0f + 50.0f * (float) i;
            const juce::String num (i + 1);
            text (x, 60, num.toRawUTF8(), 8);
            f[i] = fader (fid[i], ("Fader " + num).toRawUTF8(), 0.75f, x, 82, 332, kSil);
            inL[i] = ji (lid[i], ("In " + num + " L").toRawUTF8(), x, 590, (num + " L").toRawUTF8(), -28);
            inR[i] = ji (rid[i], ("In " + num + " R").toRawUTF8(), x, 652, (num + " R").toRawUTF8(), -28);
        }
        text (202, 60, "OUT", 7);
        pOut = fader ("out", "Output Fader", 0.75f, 202, 82, 332, kRd);
        pSat = stp ("sat", "Saturation", { "CLASSIC", "NEURAL", "CIRCUIT" }, 0, 120, 400, 140, "SATURATION");
        pMix = k ("mix", "Mix", 1.0f, 120, 490, 40, "DRY / MIX", kSil);
        led (202, 490, 12, kRd, "@c0", 1);
        oL = jo ("outl", "Out L", 190, 590, "OUT L", -28);
        oR = jo ("outr", "Out R", 190, 652, "OUT R", -28);
    }
    int panelState (const juce::String& key_) const override { return key_ == "@c0" && lit.load() ? 1 : 0; }
    void prepare (double s) override { sampleRate = s; reset(); }
    void reset() override { for (auto& s : shaper) s.reset(); for (auto& v : g) v = 0.0f; dc[0] = dc[1] = dcIn[0] = dcIn[1] = 0.0f; peak = 0.0f; }
    void process (int n) override
    {
        const float sr = (float) sampleRate;
        const int mode = sel (pSat);
        const float smooth = 1.0f - std::exp (-1.0f / (0.005f * sr)), fall = std::exp (-1.0f / (0.3f * sr));
        const float dcA = 1.0f - kTwoPi * 8.0f / sr, maxStep = 60000.0f / sr, mix = p (pMix);
        for (int i = 0; i < n; ++i)
        {
            for (int c = 0; c < 3; ++c) g[c] += (sweepFader (p (f[c])) - g[c]) * smooth;
            g[3] += (sweepFader (p (pOut)) - g[3]) * smooth;
            float sum[2] = { 0, 0 }, dry[2] = { 0, 0 };
            for (int c = 0; c < 3; ++c)
            {
                const float l = sig (inL[c], i), r = sig (inR[c], i, l);
                dry[0] += l; dry[1] += r;
                sum[0] += l * g[c]; sum[1] += r * g[c];
            }
            for (int c2 = 0; c2 < 2; ++c2)
            {
                const float y = shaper[c2].process (sum[c2], mode, 0.0f, 2, maxStep);
                dc[c2] = y - dcIn[c2] + dcA * dc[c2];
                dcIn[c2] = y;
                const float res = clampv (dry[c2] + (dc[c2] * g[3] - dry[c2]) * mix, -4.0f, 4.0f);
                out (c2 == 0 ? oL : oR)[i] = res;
                peak = std::max (std::abs (res), peak * fall);
            }
        }
        lit.store (peak > 1.0f);
    }
private:
    Shaper shaper[2];
    int f[3] {}, inL[3] {}, inR[3] {}, pOut = 0, pSat = 0, pMix = 0;
    float g[4] {}, dc[2] {}, dcIn[2] {}, peak = 0.0f;
    std::atomic<bool> lit { false };
};
} // namespace

void registerDeviceSweep (std::vector<ModuleType>& list)
{
    more::addType<Sweep3> (list, "x_sweep3", "Sweep-Pult 3 Kanaele", "Mischpult");
    more::addType<SweepStrip> (list, "x_sweepcs", "Sweep-Pult Einzelzug", "Mischpult");
    more::addType<SweepEqModule> (list, "x500_sweq", "500 Sweep-EQ", "500er");
    more::addType<SweepPreModule> (list, "x500_swpre", "500 Sweep-Preamp", "500er");
    more::addType<SweepSumModule> (list, "x500_swsum", "500 Sweep-Summe", "500er");
}
} // namespace mod
