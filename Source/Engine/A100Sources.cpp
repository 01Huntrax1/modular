/*  Modular 100, Teil 2: Oszillatoren und Klangquellen.  */
#include "A100Common.h"

namespace mod
{
namespace
{
using namespace a100;

/** Frequenz aus Oktavlage (0 = C4) mit Begrenzung. */
inline double pitchHz (float oct, double sr) { return clampv ((double) kC4Hz * std::exp2 ((double) oct), 0.01, 0.45 * sr); }

/** Oszillator, dessen Phase auch rueckwaerts laufen kann (Through-Zero). */
struct TzOsc
{
    double ph = 0.0;
    float t = 0.0f, d = 0.0f;
    void reset() { *this = {}; }
    void tick (double hz, double sr)
    {
        const double inc = clampv (hz / sr, -0.45, 0.45);
        ph += inc;
        ph -= std::floor (ph);
        t = (float) ph;
        d = (float) std::abs (inc);
    }
    float sine() const { return std::sin (kTwoPi * t); }
    float cosine() const { return std::cos (kTwoPi * t); }
    float saw() const { return 2.0f * t - 1.0f - polyBlep (t, d); }
    float tri() const { return 1.0f - 4.0f * std::abs (t - 0.5f); }
    float pulse (float pw) const
    {
        float t2 = t - pw; if (t2 < 0.0f) t2 += 1.0f;
        return (t < pw ? 1.0f : -1.0f) + polyBlep (t, d) - polyBlep (t2, d);
    }
};

// ---------------------------------------------------------------- 110: Standard-VCO (ca. 15 Hz .. 8 kHz)
class Vco110 : public Unit
{
public:
    Vco110() : Unit ("m100_110", "110 VCO", 643, 450, 164)
    {
        in ("sync", "SYNC IN", 664, 503); in ("cv1", "CV1", 664, 552); in ("cv2", "CV2", 664, 620); in ("pw1", "PW CV1", 664, 687); in ("pw2", "PW CV2", 664, 752);
        rot ("range", "Range", { "-2", "-1", "0", "+1", "+2" }, 2, 707, 498, 36, "RANGE");
        b ("tune", "TUNE", 0.0f, 730, 554, 46); k ("cv2a", "CV2", 0.0f, 730, 620, 46);
        k ("pw", "PW", 0.5f, 730, 686, 46); k ("pw2a", "PW CV2", 0.0f, 730, 750, 46);
        out ("saw", "SAW", 664, 810); out ("pulse", "PULSE", 706, 810); out ("tri", "TRI", 748, 810); out ("sine", "SINE", 788, 810);
    }
    void reset() override { v.reset(); sync = {}; }
    void process (int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            const float oct = (float) (sel (0) - 2) + p (1) * 0.5f + cv (1, i) + cv (2, i) * p (2);
            const float pw = p (3) + cv (3, i) * 0.4f + cv (4, i) * p (4) * 0.4f;
            float s, t, w, q;
            v.tick (clampv (pitchHz (oct, sampleRate), 15.0, 8000.0), sampleRate, pw, sync.rising (cv (0, i)), s, t, w, q);
            out (0)[i] = w; out (1)[i] = q; out (2)[i] = t; out (3)[i] = s;
        }
    }
    Vco v;
    EdgeDetector sync;
};

// ---------------------------------------------------------------- 110-3 / 110-4: Through-Zero
class Tzvco : public Unit
{
public:
    Tzvco (bool quad) : Unit (quad ? "m100_1104" : "m100_1103", quad ? "110-4 QZVCO" : "110-3 TZVCO", quad ? 689.0f : 830.0f, 450, quad ? 132.0f : 129.0f), quadrature (quad)
    {
        const float jx = quad ? 712.0f : 852.0f, kx = quad ? 778.0f : 912.0f;
        in ("voct", "1V/OCT", jx, 525); in ("xfm", "XFM", jx, 591); in (quad ? "tz" : "sync", quad ? "TZ CV" : "SYNC", jx, 658); in ("lfm", "LFM", jx, 724);
        b ("tune", "XTUNE", 0.0f, kx, 525, 50); b ("xfma", "XFM", 0.0f, kx, 591, 50); b ("lfrq", "LFRQ", 0.0f, kx, 658, 50); b ("lfma", "LFM", 0.0f, kx, 724, 50);
        if (quad)
        {
            out ("sine", "SINE", 712, 800); out ("cos", "COSINE", 778, 800);
        }
        else
        {
            out ("tri", "TRI", 852, 800); out ("saw", "SAW", 896, 800); out ("pulse", "PULSE", 940, 800);
        }
    }
    void reset() override { o.reset(); sync = {}; }
    void process (int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            if (! quadrature && sync.rising (cv (2, i))) o.ph = 0.0;
            const double base = pitchHz (p (0) * 4.0f + cv (0, i) + cv (1, i) * p (1) * 3.0f, sampleRate);
            // lineare FM darf die Frequenz durch null ziehen
            const float lin = p (2) + cv (3, i) * p (3) * 2.0f + (quadrature ? cv (2, i) * 2.0f : 0.0f);
            o.tick (base * (1.0 + (double) lin * 2.0), sampleRate);
            if (quadrature) { out (0)[i] = o.sine(); out (1)[i] = o.cosine(); }
            else { out (0)[i] = o.tri(); out (1)[i] = o.saw(); out (2)[i] = o.pulse (0.5f); }
        }
    }
    bool quadrature;
    TzOsc o;
    EdgeDetector sync;
};

// ---------------------------------------------------------------- 110-6: Trapez-VCO mit Through-Zero
class Vco1106 : public Unit
{
public:
    Vco1106() : Unit ("m100_1106", "110-6 TRAPEZOID TZ VCO", 967, 450, 196)
    {
        const float y[7] = { 508, 550, 595, 640, 684, 727, 769 };
        const char* id[7] = { "trsin", "trcos", "sinout", "cosout", "rect", "saw", "trap" };
        const char* lab[7] = { "TRSIN", "TRCOS", "SIN", "COS", "REC", "SAW", "TRAP" };
        for (int j = 0; j < 7; ++j) out (id[j], lab[j], 1002, y[j]);
        out ("tracos", "TRACOS", 1130, 800); out ("tri", "TRI", 1002, 810); out ("sine", "SINE", 1052, 810);
        in ("voct", "1V/OCT", 1052, 525); in ("xfm", "XFM", 1052, 592); in ("lfm", "LFM", 1052, 726);
        lever ("mode", "Mode", { "VCO", "LFO" }, 0, 1052, 678, "LFO");
        b ("tune", "XTUNE", 0.0f, 1118, 525, 50); b ("xfma", "XFM", 0.0f, 1118, 592, 50); b ("lfrq", "LFRQ", 0.0f, 1118, 658, 50); b ("lfma", "LFM", 0.0f, 1118, 725, 50);
    }
    void reset() override { o.reset(); }
    void process (int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            const float oct = p (1) * 4.0f + cv (0, i) + cv (1, i) * p (2) * 3.0f - (sel (0) == 1 ? 9.0f : 0.0f);
            o.tick (pitchHz (oct, sampleRate) * (1.0 + (double) (p (3) + cv (2, i) * p (4) * 2.0f) * 2.0), sampleRate);
            const float s = o.sine(), c = o.cosine();
            out (0)[i] = clampv (s * 2.0f, -1.0f, 1.0f); out (1)[i] = clampv (c * 2.0f, -1.0f, 1.0f);
            out (2)[i] = s; out (3)[i] = c; out (4)[i] = o.pulse (0.5f); out (5)[i] = o.saw();
            out (6)[i] = clampv (o.tri() * 2.0f, -1.0f, 1.0f);
            out (7)[i] = clampv (-s * 2.0f, -1.0f, 1.0f); out (8)[i] = o.tri(); out (9)[i] = s;
        }
    }
    TzOsc o;
};

// ---------------------------------------------------------------- 111-1: High-End VCO
class Vco1111 : public Unit
{
public:
    Vco1111() : Unit ("m100_1111", "111-1 VCO", 817, 450, 225)
    {
        in ("cv1", "CV1", 836, 525); in ("cv2", "CV2", 836, 590); in ("lfm", "LIN FM", 836, 657); in ("ssync", "S SYNC", 836, 725); in ("hsync", "H SYNC", 836, 797);
        rot ("oct", "Octave", { "-3", "-2", "-1", "0", "+1", "+2", "+3" }, 3, 884, 530, 40, "OCTAVE");
        k ("cv2a", "CV2", 0.0f, 906, 592, 40); b ("lfma", "LIN FM", 0.0f, 906, 658, 40); in ("pcv", "PCV", 926, 725);
        b ("tune", "TUNE", 0.0f, 990, 525, 52); b ("fine", "FINE", 0.0f, 990, 592, 46); k ("pw", "PW", 0.5f, 990, 658, 46); b ("pcva", "PCV", 0.0f, 990, 725, 46);
        out ("pulse", "PULSE", 880, 800); out ("saw", "SAW", 924, 800); out ("tri", "TRI", 969, 800); out ("sine", "SINE", 1014, 800);
    }
    void reset() override { o.reset(); hs = ss = {}; dir = 1.0; }
    void process (int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            if (hs.rising (cv (4, i))) { o.ph = 0.0; dir = 1.0; }
            if (ss.rising (cv (3, i))) dir = -dir;                      // Soft Sync: Richtungswechsel
            const float oct = (float) (sel (0) - 3) + p (3) * 0.5f + p (4) / 12.0f + cv (0, i) + cv (1, i) * p (1);
            const double hz = pitchHz (oct, sampleRate) * (1.0 + (double) (cv (2, i) * p (2)));
            o.tick (hz * dir, sampleRate);
            out (0)[i] = o.pulse (clampv (p (5) + cv (5, i) * p (6) * 0.5f, 0.03f, 0.97f));
            out (1)[i] = o.saw(); out (2)[i] = o.tri(); out (3)[i] = o.sine();
        }
    }
    TzOsc o;
    EdgeDetector hs, ss;
    double dir = 1.0;
};

// ---------------------------------------------------------------- 111-2: High-End VCO II mit LFO-Modus
class Vco1112 : public Unit
{
public:
    Vco1112() : Unit ("m100_1112", "111-2 HIGH END VCO", 1310, 450, 230)
    {
        in ("cv", "CV 1V/OCT", 1334, 526); in ("xfm", "XFM", 1334, 592); in ("lfm", "LFM", 1334, 658); in ("pwm", "PWM", 1334, 725);
        rot ("oct", "Octave", { "-2", "-1", "0", "+1", "+2" }, 2, 1385, 526, 34, "OCTAVE");
        lever ("mode", "Mode", { "VCO", "LFO" }, 0, 1432, 526, "LFO");
        b ("xfma", "XFM", 0.0f, 1398, 592, 46); b ("lfma", "LFM", 0.0f, 1398, 658, 46); b ("pwma", "PWM", 0.0f, 1398, 725, 46);
        b ("tune", "TUNE", 0.0f, 1487, 525, 52); b ("fine", "FINE", 0.0f, 1487, 592, 46); b ("lf", "LF", 0.0f, 1487, 658, 46); k ("pw", "PW", 0.5f, 1487, 725, 46);
        in ("ssync", "S SYNC", 1333, 800); in ("hsync", "H SYNC", 1365, 800);
        out ("saw", "SAW", 1396, 800); out ("rect", "RECT", 1428, 800); out ("tri", "TRI", 1460, 800); out ("sine", "SINE", 1492, 800);
    }
    void reset() override { o.reset(); hs = ss = {}; dir = 1.0; }
    void process (int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            if (hs.rising (cv (5, i))) { o.ph = 0.0; dir = 1.0; }
            if (ss.rising (cv (4, i))) dir = -dir;
            const float oct = (float) (sel (0) - 2) + p (5) * 0.5f + p (6) / 12.0f + cv (0, i) + cv (1, i) * p (2) * 3.0f
                              + (sel (1) == 1 ? -9.0f + p (7) * 4.0f : 0.0f);
            o.tick (pitchHz (oct, sampleRate) * (1.0 + (double) (cv (2, i) * p (3))) * dir, sampleRate);
            out (0)[i] = o.saw(); out (1)[i] = o.pulse (clampv (p (8) + cv (3, i) * p (4) * 0.5f, 0.03f, 0.97f));
            out (2)[i] = o.tri(); out (3)[i] = o.sine();
        }
    }
    TzOsc o;
    EdgeDetector hs, ss;
    double dir = 1.0;
};

// ---------------------------------------------------------------- 111-4: vierfacher VCO
class Quad1114 : public Unit
{
public:
    Quad1114() : Unit ("m100_1114", "111-4 QUAD VCO", 0, 0, 297)
    {
        for (int v = 0; v < 4; ++v)
        {
            const float y = 62 + v * 66.0f;
            const juce::String s (v + 1);
            in (("cv" + s).toRawUTF8(), "1V", 18, y); in (("mod" + s).toRawUTF8(), "MOD", 18, y + 32);
            rot (("oct" + s).toRawUTF8(), "Octave", { "-2", "-1", "0", "+1", "+2" }, 2, 58, y, 24);
            b (("tune" + s).toRawUTF8(), "TUNE", 0.0f, 99, y + 14, 44);
            lever (("dest" + s).toRawUTF8(), "Mod Target", { "PW", "FM" }, 0, 141, y + 30);
            b (("depth" + s).toRawUTF8(), "MOD", 0.0f, 182, y + 14, 40);
            out (("saw" + s).toRawUTF8(), "SAW", 236, y); out (("sq" + s).toRawUTF8(), "SQUARE", 236, y + 32);
            out (("tri" + s).toRawUTF8(), "TRI", 277, y); out (("sin" + s).toRawUTF8(), "SINE", 277, y + 32);
        }
        in ("mcv", "M CV", 18, 328); in ("xm", "XM", 18, 362);
        rot ("moct", "Master Octave", { "-2", "-1", "0", "+1", "+2" }, 2, 58, 328, 24, "OCT");
        b ("mtune", "TUNE", 0.0f, 99, 344, 44); b ("mxm", "XM", 0.0f, 182, 344, 40);
        out ("sum1", "SUM", 236, 328); out ("sum2", "SUM SAW", 236, 362); out ("cvo", "CV OUT", 277, 362);
    }
    void reset() override { for (auto& x : o) x.reset(); }
    void process (int n) override
    {
        // je Stimme: Parameter oct, tune, dest, depth; Eingaenge cv, mod; Ausgaenge saw, sq, tri, sin
        for (int i = 0; i < n; ++i)
        {
            const float master = (float) (sel (16) - 2) + p (17) * 0.5f + cv (8, i) + cv (9, i) * p (18) * 2.0f;
            float sumSin = 0.0f, sumSaw = 0.0f;
            for (int v = 0; v < 4; ++v)
            {
                const float m = cv (v * 2 + 1, i) * p (v * 4 + 3);
                const bool fm = sel (v * 4 + 2) == 1;
                // unbelegte 1V-Buchsen folgen der darueberliegenden Stimme
                float pitch = 0.0f;
                for (int u = v; u >= 0; --u)
                    if (isConnected (u * 2)) { pitch = cv (u * 2, i); break; }
                const float oct = (float) (sel (v * 4) - 2) + p (v * 4 + 1) * 0.5f + pitch + master + (fm ? m : 0.0f);
                auto& x = o[(size_t) v];
                x.tick (pitchHz (oct, sampleRate), sampleRate);
                out (v * 4)[i] = x.saw(); out (v * 4 + 1)[i] = x.pulse (clampv (0.5f + (fm ? 0.0f : m * 0.45f), 0.03f, 0.97f));
                out (v * 4 + 2)[i] = x.tri(); out (v * 4 + 3)[i] = x.sine();
                sumSin += x.sine(); sumSaw += x.saw();
            }
            out (16)[i] = sumSin * 0.25f; out (17)[i] = sumSaw * 0.25f; out (18)[i] = master;
        }
    }
    std::array<TzOsc, 4> o {};
};

// ---------------------------------------------------------------- 111-5: komplette Synthesizerstimme
class Voice1115 : public Unit
{
public:
    Voice1115() : Unit ("m100_1115", "111-5 MINI SYNTHESIZER", 1053, 450, 396)
    {
        const float r[4] = { 527, 594, 661, 727 };
        text (1118, 486, "VCO", 6); text (1217, 486, "VCF", 6); text (1337, 486, "VCA", 6); text (1409, 486, "ADSR", 6);
        b ("tune", "TUNE", 0.0f, 1093, r[0], 46); rot ("range", "Range", { "-2", "-1", "0", "+1", "+2" }, 2, 1144, r[0], 26, "RANGE");
        k ("fm", "FM", 0.0f, 1093, r[1], 46); lever ("fmsrc", "FM Source", { "LFO1", "ADSR" }, 0, 1144, r[1], "SRC");
        k ("pw", "PW", 0.5f, 1093, r[2], 46); lever ("shape", "Waveform", { "Saw", "Pulse", "Tri" }, 0, 1144, r[2], "WAVE");
        k ("pwm", "PWM", 0.0f, 1093, r[3], 46); lever ("pwsrc", "PWM Source", { "LFO1", "ADSR" }, 0, 1144, r[3], "SRC");
        k ("freq", "FRQ", 0.5f, 1191, r[0], 46); lever ("track", "Keyboard Tracking", { "Off", "Half", "Full" }, 0, 1244, r[0], "TRK");
        b ("xm", "XM", 0.3f, 1191, r[1], 46); lever ("xmsrc", "XM Source", { "LFO1", "ADSR" }, 1, 1244, r[1], "SRC");
        k ("lm", "LM", 0.0f, 1191, r[2], 46); lever ("l1range", "LFO1 Range", { "Low", "Mid", "High" }, 1, 1244, r[2], "LFO1");
        lever ("l1shape", "LFO1 Wave", { "Tri", "Square" }, 0, 1275, r[2]);
        k ("res", "RES", 0.2f, 1191, r[3], 46); lever ("l2range", "LFO2 Range", { "Low", "Mid", "High" }, 1, 1244, r[3], "LFO2");
        lever ("l2shape", "LFO2 Wave", { "Tri", "Square" }, 0, 1275, r[3]);
        lever ("adsrrange", "ADSR Range", { "Short", "Mid", "Long" }, 1, 1276, r[0], "TIME");
        k ("vcaa", "A", 0.0f, 1326, r[0], 46); k ("am", "AM", 0.0f, 1326, r[1], 46); k ("lfo1", "LFO1 F", 0.4f, 1326, r[2], 46); k ("lfo2", "LFO2 F", 0.25f, 1326, r[3], 46);
        k ("a", "A", 0.05f, 1409, r[0], 46); k ("d", "D", 0.4f, 1409, r[1], 46); k ("s", "S", 0.6f, 1409, r[2], 46); k ("r", "R", 0.3f, 1409, r[3], 46);
        in ("voct", "VCO F", 1074, 800); in ("pwin", "VCO PW", 1118, 800); in ("fin", "VCF F", 1162, 800); in ("ain", "VCA A", 1207, 800);
        in ("gate", "GATE", 1250, 800); in ("ext", "EXT AUDIO", 1294, 800); out ("lfoout", "LFO1", 1339, 800); out ("env", "ADSR", 1384, 800); out ("out", "AUDIO", 1428, 800);
    }
    void reset() override { o.reset(); env.reset(); f.reset(); ph1 = ph2 = 0.0; }
    void process (int n) override
    {
        // Parameterindizes in der Reihenfolge der Anlage oben
        enum { Tune, Range, Fm, FmSrc, Pw, Shape, Pwm, PwSrc, Freq, Track, Xm, XmSrc, Lm, L1R, L1S, Res, L2R, L2S, EnvR, VcaA, Am, L1F, L2F, A, D, S, R };
        static const float lfoBase[3] = { 0.01f, 0.2f, 8.0f };
        static const float envScale[3] = { 0.1f, 1.0f, 10.0f };
        auto lfo = [this] (double& ph, int range, int shape, float knob)
        {
            ph += (double) (lfoBase[range] * std::pow (200.0f, knob)) / sampleRate;
            ph -= std::floor (ph);
            const float t = (float) ph;
            return shape == 0 ? 1.0f - 4.0f * std::abs (t - 0.5f) : (t < 0.5f ? 1.0f : -1.0f);
        };
        for (int i = 0; i < n; ++i)
        {
            const float l1 = lfo (ph1, sel (L1R), sel (L1S), p (L1F));
            const float l2 = lfo (ph2, sel (L2R), sel (L2S), p (L2F));
            const float ts = envScale[sel (EnvR)];
            auto t = [ts] (float k) { return (0.001f + k * k * k * 8.0f) * ts; };
            const float e = env.process (cv (4, i), t (p (A)), t (p (D)), p (S), t (p (R)), 0.0f, sampleRate);
            const float pitch = cv (0, i);
            const float oct = (float) (sel (Range) - 2) + p (Tune) * 0.6f + pitch + p (Fm) * p (Fm) * (sel (FmSrc) == 0 ? l1 : e) * 2.0f;
            o.tick (pitchHz (oct, sampleRate), sampleRate);
            const float pw = clampv (p (Pw) + cv (1, i) * 0.4f + p (Pwm) * 0.45f * (sel (PwSrc) == 0 ? l1 : e), 0.03f, 0.97f);
            const float wave = sel (Shape) == 0 ? o.saw() : sel (Shape) == 1 ? o.pulse (pw) : o.tri();
            const float mod = p (Xm) * 6.0f * (sel (XmSrc) == 0 ? l1 : e) + p (Lm) * 3.0f * l2 + cv (2, i) * 5.0f + (float) sel (Track) * 0.5f * pitch;
            const float y = f.process (wave * 0.7f + cv (5, i), hz20 (p (Freq), mod), p (Res) * 1.1f, 1.0f, sampleRate);
            const float gain = clampv (p (VcaA) + e * (1.0f - p (VcaA)) * (1.0f - p (Am)) + p (Am) * e * (0.5f + 0.5f * l2) + cv (3, i), 0.0f, 1.0f);
            out (0)[i] = l1; out (1)[i] = e; out (2)[i] = y * gain;
        }
    }
    TzOsc o;
    Adsr env;
    Ladder f;
    double ph1 = 0.0, ph2 = 0.0;
};

// ---------------------------------------------------------------- Quadratur-VCO/VCF mit Through-Zero
class Qvco : public Unit
{
public:
    Qvco() : Unit ("m100_qvco", "THRU ZERO QVCO", 412, 450, 128)
    {
        in ("cv1", "CV1", 434, 526); in ("cv2", "CV2", 434, 592); in ("in", "AUDIO IN", 434, 658); out ("sin", "SINE/LP", 434, 725); out ("cos", "COS/BP", 434, 793);
        k ("freq", "FRQ", 0.55f, 497, 525, 48); b ("cv2a", "CV2", 0.0f, 497, 591, 48); k ("lev", "LEV", 0.6f, 497, 658, 48); k ("res", "RES", 0.3f, 497, 724, 48);
        lever ("mode", "Mode", { "VCO", "VCF" }, 0, 480, 782, "VCF"); lever ("lin", "CV2 Law", { "Exp", "Lin" }, 0, 515, 782, "LIN");
    }
    void reset() override { o.reset(); f = {}; }
    void process (int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            const bool lin = sel (5) == 1;
            const float mod = cv (0, i) * (sel (4) == 1 ? 5.0f : 1.0f) + (lin ? 0.0f : cv (1, i) * p (1) * 3.0f);
            const double k = lin ? 1.0 + (double) (cv (1, i) * p (1)) * 4.0 : 1.0;
            if (sel (4) == 0)
            {
                o.tick (pitchHz (p (0) * 10.0f - 5.0f + mod, sampleRate) * k, sampleRate);
                out (0)[i] = o.sine(); out (1)[i] = o.cosine();
            }
            else
            {
                float lp, bp, hp;
                f.process (cv (2, i) * p (2) * 1.6f, clampv (hz20 (p (0), mod) * (float) std::abs (k), 5.0f, 20000.0f), 0.6f + p (3) * p (3) * 60.0f, sampleRate, lp, bp, hp);
                out (0)[i] = std::tanh (lp); out (1)[i] = std::tanh (bp);
            }
        }
    }
    TzOsc o;
    Svf f;
};

// ---------------------------------------------------------------- 113: Subharmonischer Generator
class Sub113 : public Unit
{
public:
    Sub113() : Unit ("m100_113", "113 SUBHARMONIC GENERATOR", 1459, 450, 431)
    {
        juce::StringArray divs;
        for (int d = 1; d <= 24; ++d) divs.add (juce::String (d));
        const int def[4] = { 2, 3, 4, 6 };
        const float y[4] = { 525, 610, 702, 795 };
        a.display (X (1485), Y (502), X (1602), Y (548));
        for (int v = 0; v < 4; ++v)
        {
            const juce::String s (v + 1);
            rot (("div" + s).toRawUTF8(), "Divisor", divs, def[v] - 1, 1636, y[v], 40, "DIVISOR");
            k (("lev" + s).toRawUTF8(), "LEVEL", 0.6f, 1752, y[v], 48);
            out (("s" + s).toRawUTF8(), "SINGLE OUT", 1815, y[v]);
        }
        in ("in", "PULSE IN", 1866, 525); in ("foot1", "FOOT CTR 1", 1866, 613); in ("foot2", "FOOT CTR 2", 1866, 702); out ("mix", "MIX OUT", 1866, 797);
        button ("store", "Store", 1560, 700, "STORE");
        rot ("preset", "Mixture", { "1", "2", "3", "4" }, 0, 1560, 793, 40, "MIXTURE");
    }
    juce::String displayText() const override
    {
        juce::String t;
        for (int v = 0; v < 4; ++v) t << juce::String (shown[(size_t) v].load()).paddedLeft ('0', 2) << (v < 3 ? " " : "");
        return t;
    }
    void reset() override { edge = f1 = f2 = st = {}; count = {}; level = {}; mixture = -1; }
    void process (int n) override
    {
        // Parameter: div1, lev1, ..., store, preset
        for (int i = 0; i < n; ++i)
        {
            // Store merkt die Teiler in der gewaehlten Mixtur, die Fussschalter waehlen eine Mixtur
            if (st.rising ((float) sel (8)))
                for (int v = 0; v < 4; ++v) memory[(size_t) sel (9)][(size_t) v] = sel (v * 2) + 1;
            const bool c1 = cv (1, i) > 0.5f, c2 = cv (2, i) > 0.5f;
            const int ctl = isConnected (1) || isConnected (2) ? (c1 ? 1 : 0) + (c2 ? 2 : 0) : -1;
            const bool e = edge.rising (cv (0, i));
            float mix = 0.0f;
            for (int v = 0; v < 4; ++v)
            {
                const int div = ctl >= 0 && memory[(size_t) ctl][(size_t) v] > 0 ? memory[(size_t) ctl][(size_t) v] : sel (v * 2) + 1;
                shown[(size_t) v] = div;
                auto& c = count[(size_t) v];
                if (e) c = (c + 1) % (div * 2);
                level[(size_t) v] = c < div ? 0.5f : -0.5f;
                out (v)[i] = level[(size_t) v];
                mix += level[(size_t) v] * p (v * 2 + 1);
            }
            out (4)[i] = std::tanh (mix);
        }
    }
    EdgeDetector edge, f1, f2, st;
    std::array<int, 4> count {};
    std::array<float, 4> level {};
    std::array<std::array<int, 4>, 4> memory {};
    std::array<std::atomic<int>, 4> shown { 2, 3, 4, 6 };
    int mixture = -1;
    juce::String getExtraState() const override
    {
        juce::StringArray s;
        for (auto& m : memory) for (int d : m) s.add (juce::String (d));
        return s.joinIntoString (" ");
    }
    void setExtraState (const juce::String& s) override
    {
        const auto t = juce::StringArray::fromTokens (s, " ", "");
        for (int i = 0; i < std::min (16, t.size()); ++i) memory[(size_t) (i / 4)][(size_t) (i % 4)] = clampv (t[i].getIntValue(), 0, 24);
    }
};

// ---------------------------------------------------------------- 115: Frequenzteiler
class Div115 : public Unit
{
public:
    Div115() : Unit ("m100_115", "115 DIVIDER", 0, 0, 131)
    {
        in ("in", "IN", 23, 77); out ("out", "OUT", 23, 343);
        k ("orig", "ORIG", 0.5f, 89, 77, 48); k ("f2", "F/2", 0.5f, 89, 143, 48); k ("f4", "F/4", 0.0f, 89, 210, 48); k ("f8", "F/8", 0.0f, 89, 276, 48); k ("f16", "F/16", 0.0f, 89, 343, 48);
    }
    void reset() override { edge = {}; count = 0; }
    void process (int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            const float x = cv (0, i);
            const bool now = edge.high ? x > -0.05f : x > 0.05f;
            if (now && ! edge.high) count = (count + 1) & 15;
            edge.high = now;
            float y = x * p (0);
            for (int d = 0; d < 4; ++d) y += ((count >> d) & 1 ? 0.5f : -0.5f) * p (1 + d);
            out (0)[i] = std::tanh (y);
        }
    }
    EdgeDetector edge;
    int count = 0;
};

// ---------------------------------------------------------------- 118: Rauschen und Zufallsspannung
class Noise118 : public Unit
{
public:
    Noise118() : Unit ("m100_118", "118 NOISE / RANDOM", 278, 0, 130)
    {
        out ("white", "WHITE", 300, 77); out ("col", "COLORED", 300, 143); out ("rnd", "RANDOM OUT", 300, 343);
        k ("blue", "BLUE", 0.5f, 367, 77, 48); k ("red", "RED", 0.5f, 367, 143, 48); k ("rate", "RATE", 0.4f, 367, 210, 48); k ("level", "LEVEL", 0.6f, 367, 277, 48);
        led (300, 250); led (300, 290);
    }
    void reset() override { pink = {}; red = prev = smooth = 0.0f; }
    void process (int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            const float w = rng.white();
            red = red * 0.995f + w * 0.1f;
            const float blue = (w - prev) * 0.7f;
            prev = w;
            const float col = pink.process (w) * 0.15f + blue * p (0) + red * 0.6f * p (1);
            // Zufallsspannung: tiefpassgefiltertes Rauschen
            const float fc = 0.1f * std::pow (500.0f, p (2));
            smooth += (w - smooth) * (1.0f - std::exp (-kTwoPi * fc / (float) sampleRate));
            out (0)[i] = w; out (1)[i] = clampv (col, -2.0f, 2.0f);
            out (2)[i] = clampv (smooth * (float) std::sqrt (sampleRate / (2.0 * kPi * fc)) * p (3), -1.0f, 1.0f);
        }
    }
    Rng rng;
    Pink pink;
    float red = 0.0f, prev = 0.0f, smooth = 0.0f;
};
} // namespace

void registerA100Sources (std::vector<ModuleType>& list)
{
    addUnit (list, "m100_110", "110 VCO", [] { return std::make_unique<Vco110>(); });
    addUnit (list, "m100_1103", "110-3 Through Zero VCO", [] { return std::make_unique<Tzvco> (false); });
    addUnit (list, "m100_1104", "110-4 Quadrature TZ VCO", [] { return std::make_unique<Tzvco> (true); });
    addUnit (list, "m100_1106", "110-6 Trapezoid VCO", [] { return std::make_unique<Vco1106>(); });
    addUnit (list, "m100_1111", "111-1 High End VCO", [] { return std::make_unique<Vco1111>(); });
    addUnit (list, "m100_1112", "111-2 High End VCO II", [] { return std::make_unique<Vco1112>(); });
    addUnit (list, "m100_1114", "111-4 Quad VCO", [] { return std::make_unique<Quad1114>(); });
    addUnit (list, "m100_1115", "111-5 Synthesizer Voice", [] { return std::make_unique<Voice1115>(); });
    addUnit (list, "m100_qvco", "Thru Zero Quadrature VCO", [] { return std::make_unique<Qvco>(); });
    addUnit (list, "m100_113", "113 Subharmonic Generator", [] { return std::make_unique<Sub113>(); });
    addUnit (list, "m100_115", "115 Audio Divider", [] { return std::make_unique<Div115>(); });
    addUnit (list, "m100_118", "118 Noise Random", [] { return std::make_unique<Noise118>(); });
}
} // namespace mod
