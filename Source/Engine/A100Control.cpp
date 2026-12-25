/*  Modular 100, Teil 3: VCAs, Mischer, Huellkurven, LFOs, Sequencer und Hilfsmodule.  */
#include "A100Common.h"
#include "MidiUtil.h"

namespace mod
{
namespace
{
using namespace a100;

constexpr float kTile = 0.619f;   // Massstab der 1U-Vorlagen

/** Zeitkonstante eines Schritts in Richtung Ziel. */
inline float coeff (float seconds, double sr) { return 1.0f - std::exp (-1.0f / (std::max (1.0e-5f, seconds) * (float) sr)); }

/** Analoge ADSR mit freien Zeiten. */
struct Env
{
    float v = 0.0f;
    bool attack = false, gate = false;
    EdgeDetector g, rt;

    void reset() { *this = {}; }
    float process (float gateIn, float retrig, float a, float d, float s, float r, double sr)
    {
        if (g.rising (gateIn)) attack = true;
        gate = g.high;
        if (rt.rising (retrig) && gate) attack = true;
        if (! gate) attack = false;
        if (attack)
        {
            v += (1.3f - v) * coeff (a / 1.47f, sr);
            if (v >= 1.0f) { v = 1.0f; attack = false; }
        }
        else
            v += ((gate ? s : 0.0f) - v) * coeff ((gate ? d : r) / 4.0f, sr);
        return v;
    }
};

// ---------------------------------------------------------------- 130 / 131: VCA
class Vca130 : public Unit
{
public:
    Vca130 (bool exp) : Unit (exp ? "m100_131" : "m100_130", exp ? "131 EXP VCA" : "130 LINEAR VCA", exp ? 614.0f : 338.0f, 450, 127), expo (exp)
    {
        const float jx = exp ? 636.0f : 360.0f, kx = exp ? 699.0f : 423.0f;
        in ("cv1", "CV1", jx, 527); in ("cv2", "CV2", jx, 592); in ("in1", "AUDIO IN1", jx, 658); in ("in2", "AUDIO IN2", jx, 725); out ("out", "AUDIO OUT", jx, 793);
        k ("gain", "GAIN", 0.0f, kx, 525, 48); k ("cv2a", "CV2", 0.5f, kx, 591, 48); k ("in1a", "IN1", 0.7f, kx, 658, 48); k ("in2a", "IN2", 0.7f, kx, 724, 48); k ("outa", "OUT", 0.7f, kx, 793, 48);
    }
    void process (int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            const float c = clampv (p (0) + cv (0, i) + cv (1, i) * p (1), 0.0f, 1.2f);
            const float g = expo ? (c <= 0.0f ? 0.0f : std::exp2 ((c - 1.0f) * 10.0f) * std::min (1.0f, c * 20.0f)) : c;
            const float x = std::tanh (cv (2, i) * p (2) * 1.43f + cv (3, i) * p (3) * 1.43f);
            out (0)[i] = x * g * p (4) * 1.43f;
        }
    }
    bool expo;
};

class TileVca1303 : public Unit
{
public:
    TileVca1303() : Unit ("m100_1303", "130-3 DUAL LIN/EXP VCA", 0, 450, 1087, kTile)
    {
        k ("g1", "GAIN", 0.0f, 92, 672, 74); k ("c1", "CV", 0.7f, 242, 672, 74); k ("g2", "GAIN", 0.0f, 392, 672, 74); k ("c2", "CV", 0.7f, 542, 672, 74);
        lever ("m1", "VCA 1 Response", { "Lin", "Off", "Exp" }, 0, 680, 712);
        lever ("m2", "VCA 2 Response", { "Lin", "Off", "Exp" }, 0, 680, 608);
        in ("cv1", "", 794, 610); in ("cv2", "", 794, 712); in ("in1", "", 906, 610); in ("in2", "", 906, 712); out ("out1", "", 1021, 610); out ("out2", "", 1021, 712);
        text (794, 540, "CV", 6); text (906, 540, "IN", 6); text (1021, 540, "OUT", 6); text (170, 555, "1", 6); text (466, 555, "2", 6);
    }
    void process (int n) override
    {
        for (int h = 0; h < 2; ++h)
            for (int i = 0; i < n; ++i)
            {
                const int mode = sel (4 + h);
                const float c = clampv (p (h * 2) + cv (h, i) * p (h * 2 + 1), 0.0f, 1.2f);
                const float g = mode == 0 ? c : mode == 2 ? (c <= 0.0f ? 0.0f : std::exp2 ((c - 1.0f) * 10.0f) * std::min (1.0f, c * 20.0f)) : 0.0f;
                out (h)[i] = (h == 0 ? cv (2, i) : cv (3, i, cv (2, i))) * g;
            }
    }
};

// ---------------------------------------------------------------- 135-1: vierfacher VCA / Mischer
class Quad1351 : public Unit
{
public:
    Quad1351() : Unit ("m100_1351", "135-1 QUAD VCA / VC MIXER", 1393, 0, 297)
    {
        for (int r = 0; r < 4; ++r)
        {
            const float y = 75 + r * 66.6f;
            const juce::String s (r + 1);
            in (("in" + s).toRawUTF8(), "", 1424, y); in (("cv" + s).toRawUTF8(), "", 1659, y);
            k (("lev" + s).toRawUTF8(), "IN", 0.7f, 1474, y, 44); k (("gain" + s).toRawUTF8(), "GAIN", 0.0f, 1540, y, 44); k (("cva" + s).toRawUTF8(), "CV", 0.7f, 1606, y, 44);
            text (1400, y, s.toRawUTF8(), 7);
        }
        for (int r = 0; r < 4; ++r) out (("out" + juce::String (r + 1)).toRawUTF8(), juce::String (r + 1).toRawUTF8(), 1456 + r * 42.0f, 345);
        out ("sum", "SUM", 1624, 345);
    }
    void process (int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            float sum = 0.0f;
            for (int r = 0; r < 4; ++r)
            {
                const float g = clampv (p (r * 3 + 1) + cv (r * 2 + 1, i) * p (r * 3 + 2), 0.0f, 1.2f);
                const float y = cv (r * 2, i) * p (r * 3) * 1.43f * g;
                out (r)[i] = y;
                sum += y;
            }
            out (4)[i] = std::tanh (sum);
        }
    }
};

// ---------------------------------------------------------------- 138p: Performance-Mischer
class Mix138p : public Unit
{
public:
    Mix138p() : Unit ("m100_138p", "138p PERFORMANCE MIXER", 1549, 450, 266)
    {
        const float x[4] = { 1572, 1640, 1712, 1778 };
        for (int c = 0; c < 4; ++c)
        {
            const juce::String s (c + 1);
            in (("in" + s).toRawUTF8(), "INPUT", x[c], 528);
            k (("aux" + s).toRawUTF8(), "AUX", 0.0f, x[c], 578, 34);
            b (("pan" + s).toRawUTF8(), "PAN", 0.0f, x[c], 645, 34);
            k (("lev" + s).toRawUTF8(), "LEVEL", 0.7f, x[c], 720, 46);
            button (("gain" + s).toRawUTF8(), "Gain", x[c] - 14, 790, "GAIN");
            lever (("on" + s).toRawUTF8(), "Channel", { "Off", "On" }, 1, x[c] + 15, 790, "ON");
        }
        out ("l", "L", 1600, 848); out ("r", "R", 1682, 848); out ("aux", "AUX", 1764, 848);
    }
    void process (int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            float l = 0.0f, r = 0.0f, a0 = 0.0f;
            for (int c = 0; c < 4; ++c)
            {
                const int o = c * 5;
                const float x = cv (c, i) * p (o + 2) * 1.43f * (sel (o + 3) == 1 ? 3.0f : 1.0f) * (float) sel (o + 4);
                const float pan = p (o + 1);
                l += x * std::min (1.0f, 1.0f - pan);
                r += x * std::min (1.0f, 1.0f + pan);
                a0 += x * p (o);
            }
            out (0)[i] = std::tanh (l); out (1)[i] = std::tanh (r); out (2)[i] = std::tanh (a0);
        }
    }
};

class TileMix1386 : public Unit
{
public:
    TileMix1386() : Unit ("m100_1386", "138-6 MIXER", 0, 450, 1383, kTile)
    {
        const float jx[3] = { 60, 171, 282 };
        for (int c = 0; c < 6; ++c)
            in (("in" + juce::String (c + 1)).toRawUTF8(), ("IN " + juce::String (c + 1)).toRawUTF8(), jx[c / 2], c % 2 == 0 ? 607.0f : 718.0f);
        const float x[6] = { 422, 570, 718, 866, 1014, 1162 };
        for (int c = 0; c < 6; ++c)
        {
            const juce::String s (c + 1);
            lever (("as" + s).toRawUTF8(), "Assign", { "1", "1+2", "2" }, 1, x[c], 572);
            k (("lev" + s).toRawUTF8(), ("LEVEL " + s).toRawUTF8(), 0.5f, x[c], 712, 76);
        }
        out ("out1", "OUT 1", 1326, 607); out ("out2", "OUT 2", 1326, 718);
    }
    void process (int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            float a0 = 0.0f, b0 = 0.0f;
            for (int c = 0; c < 6; ++c)
            {
                const float x = cv (c, i) * p (c * 2 + 1) * 1.6f;
                if (sel (c * 2) <= 1) a0 += x;
                if (sel (c * 2) >= 1) b0 += x;
            }
            out (0)[i] = std::tanh (a0); out (1)[i] = std::tanh (b0);
        }
    }
};

// ---------------------------------------------------------------- 140-1: ADSR mit 3 Zeitbereichen
class Adsr1401 : public Unit
{
public:
    Adsr1401() : Unit ("m100_1401", "140-1 ADSR", 1367, 450, 131)
    {
        in ("gate", "GATE", 1390, 528); in ("retrig", "RETRIG", 1390, 593); out ("out1", "OUTPUT", 1390, 660); out ("out2", "OUTPUT", 1390, 726); out ("inv", "INV OUT", 1390, 795);
        k ("a", "A", 0.2f, 1453, 527, 48); k ("d", "D", 0.5f, 1453, 593, 48); k ("s", "S", 0.6f, 1453, 660, 48); k ("r", "R", 0.45f, 1453, 725, 48);
        lever ("range", "Time Range", { "Low", "Medium", "High" }, 1, 1435, 795, "RANGE");
        led (1475, 795);
    }
    void reset() override { e.reset(); }
    void process (int n) override
    {
        static const float mult[3] = { 1.0f, 20.0f, 1000.0f };
        const float m = mult[sel (4)];
        auto t = [m] (float k0) { return 20.0e-6f * m * std::pow (5000.0f, k0); };
        for (int i = 0; i < n; ++i)
        {
            const float v = e.process (cv (0, i), cv (1, i), t (p (0)), t (p (1)), p (2), t (p (3)), sampleRate);
            out (0)[i] = v; out (1)[i] = v; out (2)[i] = -v;
        }
    }
    Env e;
};

// ---------------------------------------------------------------- 140-2: zwei ADSR
class Adsr1402 : public Unit
{
public:
    Adsr1402() : Unit ("m100_1402", "140-2 DUAL ADSR", 304, 0, 134)
    {
        for (int h = 0; h < 2; ++h)
        {
            const float x = h * 67.0f;
            const juce::String s (h + 1);
            const float kx = 337 + x;
            k (("a" + s).toRawUTF8(), "A", 0.1f, kx, 52, 40); k (("d" + s).toRawUTF8(), "D", 0.4f, kx, 112, 40);
            k (("s" + s).toRawUTF8(), "S", 0.6f, kx, 171, 40); k (("r" + s).toRawUTF8(), "R", 0.4f, kx, 232, 40);
            b (("cvt" + s).toRawUTF8(), "CVT", 0.0f, 322 + x, 298, 22);
            in (("gate" + s).toRawUTF8(), "GATE", 355 + x, 298);
            in (("cv" + s).toRawUTF8(), "CV", 321 + x, 339); in (("rt" + s).toRawUTF8(), "RETR", 355 + x, 339);
            out (("oa" + s).toRawUTF8(), "OUT", 321 + x, 377); out (("ob" + s).toRawUTF8(), "OUT", 355 + x, 377);
            led (359 + x, 36);
        }
    }
    void reset() override { e = {}; }
    void process (int n) override
    {
        for (int h = 0; h < 2; ++h)
            for (int i = 0; i < n; ++i)
            {
                const int o = h * 5, j = h * 3;
                const float m = std::exp2 (-cv (j + 1, i) * p (o + 4) * 5.0f);
                auto t = [m] (float k0) { return 0.001f * std::pow (30000.0f, k0) * m; };
                const float v = e[(size_t) h].process (cv (j, i, h == 1 ? cv (0, i) : 0.0f), cv (j + 2, i), t (p (o)), t (p (o + 1)), p (o + 2), t (p (o + 3)), sampleRate);
                out (h * 2)[i] = v; out (h * 2 + 1)[i] = v;
            }
    }
    std::array<Env, 2> e {};
};

// ---------------------------------------------------------------- 141 / 141-2: spannungsgesteuerte ADSR
class VcAdsr141 : public Unit
{
public:
    VcAdsr141() : Unit ("m100_141", "141 VCADSR", 1505, 450, 232)
    {
        const char* id[4] = { "a", "d", "s", "r" };
        const char* lab[4] = { "A", "D", "S", "R" };
        const float def[4] = { 0.1f, 0.4f, 0.6f, 0.4f };
        for (int r = 0; r < 4; ++r)
        {
            const float y = 526 + r * 66.6f;
            const juce::String s (id[r]);
            in (("cv" + s).toRawUTF8(), ("CV" + juce::String (lab[r])).toRawUTF8(), 1529, y);
            b (("cv" + s + "a").toRawUTF8(), "CV", 0.0f, 1594, y, 48);
            k (id[r], lab[r], def[r], 1697, y, 48);
        }
        in ("gate", "GATE", 1529, 797); in ("retrig", "RETRIGGER", 1593, 797); out ("out", "ADSR OUT", 1669, 797); led (1712, 797);
    }
    void reset() override { e.reset(); }
    void process (int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            auto v = [this, i] (int r) { return p (r * 2 + 1) + cv (r, i) * p (r * 2); };
            auto t = [] (float k0) { return 0.0005f * std::pow (40000.0f, clampv (k0, -0.2f, 1.2f)); };
            out (0)[i] = e.process (cv (4, i), cv (5, i), t (v (0)), t (v (1)), clampv (v (2), 0.0f, 1.0f), t (v (3)), sampleRate);
        }
    }
    Env e;
};

class VcAdsr1412 : public Unit
{
public:
    VcAdsr1412() : Unit ("m100_1412", "141-2 VCADSR / LFO", 0, 450, 229)
    {
        const char* id[4] = { "a", "d", "s", "r" };
        const char* lab[4] = { "A", "D", "S", "R" };
        const float def[4] = { 0.1f, 0.4f, 0.6f, 0.4f };
        for (int r = 0; r < 4; ++r)
        {
            const float y = 518 + r * 65.5f;
            const juce::String s (id[r]);
            in (("cv" + s).toRawUTF8(), ("CV" + juce::String (lab[r])).toRawUTF8(), 21, y);
            b (("cv" + s + "a").toRawUTF8(), "CV", 0.0f, 89, y, 46);
            k (id[r], lab[r], def[r], 186, y, 46);
        }
        lever ("range", "Range", { "x1", "x10", "x100" }, 0, 43, 776, "RANGE");
        out ("eoa", "EOA", 84, 778); out ("eod", "EOD", 122, 778); out ("inv", "INV OUT", 162, 778); in ("levcv", "LEV CV", 201, 778);
        in ("comm", "COMM CV", 43, 824); in ("gate", "GATE", 84, 824); in ("retrig", "RETRIG", 122, 824); out ("fixed", "FIXED OUT", 162, 824); out ("var", "VAR OUT", 201, 824);
    }
    void reset() override { e.reset(); lfo = false; prevAttack = false; }
    void process (int n) override
    {
        // Eingaenge: cva, cvd, cvs, cvr, levcv, comm, gate, retrig
        static const float mult[3] = { 1.0f, 10.0f, 100.0f };
        const float m = mult[sel (8)];
        for (int i = 0; i < n; ++i)
        {
            const float comm = std::exp2 (-cv (5, i) * 4.0f);
            auto v = [this, i] (int r) { return p (r * 2 + 1) + cv (r, i) * p (r * 2); };
            auto t = [m, comm] (float k0) { return 0.0005f * std::pow (10000.0f, clampv (k0, -0.2f, 1.2f)) * m * comm; };
            // ohne Gate-Kabel laeuft die Huellkurve als LFO (Attack / Decay im Wechsel)
            const bool free = ! isConnected (6);
            float gate = cv (6, i);
            if (free) gate = lfo ? 1.0f : 0.0f;
            const float sus = free ? 0.0f : clampv (v (2), 0.0f, 1.0f);
            const bool was = e.attack;
            const float y = e.process (gate, cv (7, i), t (v (0)), t (v (1)), sus, t (v (3)), sampleRate);
            if (free)
            {
                if (! lfo && y < 0.02f) lfo = true;
                else if (lfo && ! e.attack && ! was && y < 0.02f) lfo = false;
            }
            out (0)[i] = e.gate && ! e.attack ? 1.0f : 0.0f;
            out (1)[i] = e.gate && ! e.attack && y <= sus + 0.02f ? 1.0f : 0.0f;
            out (2)[i] = -y;
            out (3)[i] = y;
            out (4)[i] = y * (isConnected (4) ? clampv (cv (4, i), 0.0f, 1.0f) : 1.0f);
        }
    }
    Env e;
    bool lfo = false, prevAttack = false;
};

// ---------------------------------------------------------------- 143-1: vierfache AD / LFO mit Komparatoren
class Complex1431 : public Unit
{
public:
    Complex1431() : Unit ("m100_1431", "143-1 COMPLEX ENVELOPE / LFO", 0, 0, 462)
    {
        for (int c = 0; c < 4; ++c)
        {
            const float y = 76 + c * 86.5f;
            const juce::String s (c + 1);
            in (("trig" + s).toRawUTF8(), "", 34, y + 20); out (("eoa" + s).toRawUTF8(), "", 53, y - 20);
            lever (("mode" + s).toRawUTF8(), "Mode", { "LFO", "AD" }, 1, 74, y + 18);
            k (("a" + s).toRawUTF8(), "ATT", 0.2f + c * 0.05f, 124, y, 48); k (("d" + s).toRawUTF8(), "DEC", 0.4f, 190, y, 48);
            b (("mix" + s).toRawUTF8(), "MIX POL", 0.5f, 257, y, 48); k (("thr" + s).toRawUTF8(), "THRESH", 0.5f, 323, y, 48);
            out (("cp" + s).toRawUTF8(), "", 381, y + 18); out (("env" + s).toRawUTF8(), "", 424, y + 18);
            text (450, y, s.toRawUTF8(), 8);
            text (381, y + 39, ("Cp" + s).toRawUTF8(), 4); text (424, y + 39, ("Env" + s).toRawUTF8(), 4);
        }
        out ("mix", "MIX OUT", 422, 56);
    }
    void reset() override { v = {}; up = {}; e = {}; cmp = {}; }
    void process (int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            float mix = 0.0f;
            for (int c = 0; c < 4; ++c)
            {
                const int o = c * 5;
                const auto u = (size_t) c;
                auto t = [] (float k0) { return 0.0002f * std::pow (50000.0f, k0); };
                // unbelegter Trigger folgt dem Komparator der vorigen Stufe
                const bool trig = e[u].rising (cv (c, i, cmp[(size_t) ((c + 3) % 4)] ? 1.0f : 0.0f));
                if (trig) up[u] = true;
                bool eoa = false;
                if (up[u])
                {
                    v[u] += (float) (1.0 / (t (p (o + 1)) * sampleRate));
                    if (v[u] >= 1.0f) { v[u] = 1.0f; up[u] = false; }
                }
                else
                {
                    v[u] -= (float) (1.0 / (t (p (o + 2)) * sampleRate));
                    eoa = v[u] > 0.0f;
                    if (v[u] <= 0.0f) { v[u] = 0.0f; if (sel (o) == 0) up[u] = true; }
                }
                cmp[u] = v[u] > p (o + 4);
                out (c * 3)[i] = eoa ? 1.0f : 0.0f;
                out (c * 3 + 1)[i] = cmp[u] ? 1.0f : 0.0f;
                out (c * 3 + 2)[i] = v[u];
                mix += v[u] * p (o + 3);
            }
            out (12)[i] = clampv (mix, -2.0f, 2.0f);
        }
    }
    std::array<float, 4> v {};
    std::array<bool, 4> up {}, cmp {};
    std::array<EdgeDetector, 4> e {};
};

// ---------------------------------------------------------------- LFOs
struct Phasor
{
    double ph = 0.0;
    float tick (double hz, double sr) { ph += clampv (hz / sr, -0.45, 0.45); ph -= std::floor (ph); return (float) ph; }
};
inline float triOf (float t) { return 1.0f - 4.0f * std::abs (t - 0.5f); }

class Quad1433 : public Unit
{
public:
    Quad1433() : Unit ("m100_1433", "143-3 QUAD LFO", 470, 0, 229)
    {
        for (int c = 0; c < 4; ++c)
        {
            const float y = 77 + c * 86.0f;
            const juce::String s (c + 1);
            k (("f" + s).toRawUTF8(), "FREQ", 0.3f + c * 0.1f, 504, y, 52);
            lever (("r" + s).toRawUTF8(), "Range", { "Low", "Mid", "High" }, 1, 556, y + 22);
            out (("tri" + s).toRawUTF8(), "TRI", 593, y + 22); out (("sq" + s).toRawUTF8(), "SQR", 635, y + 22); out (("saw" + s).toRawUTF8(), "SAW", 676, y + 22);
        }
    }
    void reset() override { a0 = b0 = {}; }
    void process (int n) override
    {
        static const float base[3] = { 0.033f, 0.3f, 10.0f };
        for (int c = 0; c < 4; ++c)
        {
            const double hz = base[sel (c * 2 + 1)] * std::pow (150.0f, p (c * 2));
            for (int i = 0; i < n; ++i)
            {
                const float t = a0[(size_t) c].tick (hz, sampleRate);
                out (c * 3)[i] = triOf (t);
                out (c * 3 + 1)[i] = t < 0.5f ? 1.0f : -1.0f;
                out (c * 3 + 2)[i] = 2.0f * b0[(size_t) c].tick (hz * 2.0, sampleRate) - 1.0f;   // doppelte Frequenz
            }
        }
    }
    std::array<Phasor, 4> a0 {}, b0 {};
};

class Quad1434 : public Unit
{
public:
    Quad1434() : Unit ("m100_1434", "143-4 QUAD VCLFO / VCO", 647, 0, 363)
    {
        const char* nm[4] = { "A", "B", "C", "D" };
        for (int c = 0; c < 4; ++c)
        {
            const float y = 76 + c * 66.5f;
            const juce::String s (c + 1);
            in (("cva" + s).toRawUTF8(), "", 669, y); in (("cvb" + s).toRawUTF8(), "", 711, y); in (("rd" + s).toRawUTF8(), "", 959, y + (c == 3 ? 0.0f : 0.0f));
            b (("amt" + s).toRawUTF8(), "CV2", 0.0f, 762, y, 46); k (("f" + s).toRawUTF8(), "FREQ", 0.4f, 828, y, 46);
            out (("sq" + s).toRawUTF8(), "", 877, y); out (("tri" + s).toRawUTF8(), "", 918, y);
            lever (("rg" + s).toRawUTF8(), "Range", { "LFO", "VCO" }, 0, 993, y);
            text (690, y - 24, nm[c], 6);
        }
        in ("cvca", "", 669, 343); in ("cvcb", "", 711, 343);
        b ("camt", "CV2", 0.0f, 762, 343, 46); b ("cf", "FREQ", 0.0f, 828, 343, 46);
        out ("sumsq", "", 877, 343); out ("sumtri", "", 918, 343); in ("reset", "", 959, 343);
        lever ("dir", "Reset Mode", { "Reset", "Direction" }, 0, 993, 343);
        text (690, 319, "COMMON", 5); text (877, 40, "SQR", 4); text (918, 40, "TRI", 4); text (959, 40, "RES/DIR", 4);
    }
    void reset() override { ph = {}; dir = { 1, 1, 1, 1 }; e = {}; all = {}; }
    void process (int n) override
    {
        // Parameter je Kanal: amt, f, range; dann camt, cf, dir. Eingaenge je Kanal: cva, cvb, rd
        for (int i = 0; i < n; ++i)
        {
            const float common = cv (12, i) + cv (13, i) * p (12) + p (13) * 3.0f;
            const bool reverse = sel (14) == 1;
            const bool rst = all.rising (cv (14, i));
            float sq = 0.0f, tr = 0.0f;
            for (int c = 0; c < 4; ++c)
            {
                const auto u = (size_t) c;
                const bool own = e[u].rising (cv (c * 3 + 2, i));
                if (own || rst)
                {
                    if (reverse) dir[u] = -dir[u]; else ph[u].ph = 0.0;
                }
                const float m = cv (c * 3, i) + cv (c * 3 + 1, i) * p (c * 3) + common;
                const bool audio = sel (c * 3 + 2) == 1;
                const double hz = (audio ? 16.0 : 0.01) * std::exp2 ((double) (p (c * 3 + 1) * (audio ? 10.0f : 11.0f) + m));
                const float t = ph[u].tick (hz * dir[u], sampleRate);
                const float s0 = t < 0.5f ? 1.0f : -1.0f;
                out (c * 2)[i] = s0; out (c * 2 + 1)[i] = triOf (t);
                sq += s0; tr += triOf (t);
            }
            out (8)[i] = sq * 0.25f; out (9)[i] = tr * 0.25f;
        }
    }
    std::array<Phasor, 4> ph {};
    std::array<int, 4> dir { 1, 1, 1, 1 };
    std::array<EdgeDetector, 4> e {};
    EdgeDetector all;
};

/** Bereiche der einfachen LFOs: Low 0.005..5 Hz, Mid 0.1..50 Hz, High 10 Hz..4.5 kHz. */
inline double lfoHz (int range, float knob)
{
    static const float lo[3] = { 0.005f, 0.1f, 10.0f }, hi[3] = { 5.0f, 50.0f, 4500.0f };
    return lo[range] * std::pow (hi[range] / lo[range], clampv (knob, 0.0f, 1.0f));
}

class Quadrature1439 : public Unit
{
public:
    Quadrature1439() : Unit ("m100_1439", "143-9 QUAD LFO", 708, 0, 130)
    {
        in ("cv1", "CV1", 730, 77); in ("cv2", "CV2", 730, 143);
        k ("freq", "FRQ", 0.4f, 795, 76, 48); b ("cv2a", "CV2", 0.0f, 795, 142, 48);
        lever ("range", "Range", { "Low", "Mid", "High" }, 1, 797, 195, "RANGE");
        out ("o0", "0 SINE", 730, 228); out ("o90", "90 COS", 730, 270); out ("o180", "180", 730, 312); out ("o270", "270", 730, 357);
    }
    void reset() override { ph = {}; }
    void process (int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            const float t = ph.tick (lfoHz (sel (2), p (0)) * std::exp2 ((double) (cv (0, i) + cv (1, i) * p (1))), sampleRate);
            const float s = std::sin (kTwoPi * t), c = std::cos (kTwoPi * t);
            out (0)[i] = s; out (1)[i] = c; out (2)[i] = -s; out (3)[i] = -c;
        }
    }
    Phasor ph;
};

class Lfo145 : public Unit
{
public:
    Lfo145() : Unit ("m100_145", "145 LFO", 847, 0, 129)
    {
        out ("saw", "SAW", 869, 69); out ("isaw", "INV SAW", 869, 118); out ("sine", "SINE", 869, 168); out ("tri", "TRI", 869, 218); out ("sq", "SQUARE", 869, 268);
        in ("reset", "RESET IN", 869, 332);
        k ("freq", "FREQU", 0.4f, 934, 272, 52); lever ("range", "Range", { "Low", "Mid", "High" }, 1, 914, 332, "RANGE");
    }
    void reset() override { ph = {}; e = {}; }
    void process (int n) override
    {
        const double hz = lfoHz (sel (1), p (0));
        for (int i = 0; i < n; ++i)
        {
            if (e.rising (cv (0, i))) ph.ph = 0.0;
            const float t = ph.tick (hz, sampleRate);
            out (0)[i] = 2.0f * t - 1.0f; out (1)[i] = 1.0f - 2.0f * t; out (2)[i] = std::sin (kTwoPi * t); out (3)[i] = triOf (t); out (4)[i] = t < 0.5f ? 1.0f : -1.0f;
        }
    }
    Phasor ph;
    EdgeDetector e;
};

class Lfo146 : public Unit
{
public:
    Lfo146() : Unit ("m100_146", "146 LFO2", 985, 0, 129)
    {
        k ("freq", "FREQU", 0.4f, 1072, 76, 52); lever ("range", "Range", { "Low", "Mid", "High" }, 1, 1052, 143, "RANGE");
        k ("wave", "WAVE FORM", 0.5f, 1072, 212, 52);
        out ("pulse", "PULSE", 1009, 264); out ("inv", "INV PULSE", 1009, 309); out ("tri", "SAW-TRI", 1009, 354);
    }
    void reset() override { ph = {}; }
    void process (int n) override
    {
        const double hz = lfoHz (sel (1), p (0));
        for (int i = 0; i < n; ++i)
        {
            const float t = ph.tick (hz, sampleRate);
            const float w = clampv (p (2), 0.01f, 0.99f);
            const float pu = t < w ? 1.0f : -1.0f;
            out (0)[i] = pu; out (1)[i] = -pu;
            out (2)[i] = t < w ? -1.0f + 2.0f * t / w : 1.0f - 2.0f * (t - w) / (1.0f - w);
        }
    }
    Phasor ph;
};

class VcLfo147 : public Unit
{
public:
    VcLfo147() : Unit ("m100_147", "147 VCLFO", 1123, 0, 129)
    {
        in ("reset", "RESET", 1144, 77); in ("cv", "CV", 1144, 143);
        k ("freq", "FREQU", 0.45f, 1208, 76, 52); b ("cva", "CV", 0.0f, 1208, 142, 52);
        out ("tri", "TRI", 1144, 211); out ("sine", "SINE", 1144, 255); out ("sq", "SQUARE", 1144, 299); out ("saw", "SAW", 1144, 344);
    }
    void reset() override { ph = {}; e = {}; }
    void process (int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            if (e.rising (cv (0, i))) ph.ph = 0.0;
            const double hz = clampv (0.005 * std::pow (40000.0, (double) p (0)) * std::exp2 ((double) (cv (1, i) * p (1) * 5.0f)), 0.0002, 1000.0);
            const float t = ph.tick (hz, sampleRate);
            out (0)[i] = triOf (t); out (1)[i] = std::sin (kTwoPi * t); out (2)[i] = t < 0.5f ? 1.0f : -1.0f; out (3)[i] = 2.0f * t - 1.0f;
        }
    }
    Phasor ph;
    EdgeDetector e;
};

// ---------------------------------------------------------------- 149-1: quantisierte und gespeicherte Zufallsspannungen
class Rcv1491 : public Unit
{
public:
    Rcv1491() : Unit ("m100_1491", "149-1 RANDOM VOLTAGES", 1261, 0, 196)
    {
        text (1359, 48, "QUANTIZED", 5); text (1359, 225, "STORED", 5);
        in ("cvn", "CV N IN", 1281, 108); in ("clkn", "CLK IN", 1281, 176); in ("cvd", "CV D IN", 1281, 276); in ("clkd", "CLK IN", 1281, 344);
        b ("cvna", "CV N", 0.0f, 1346, 108, 48); k ("mann", "MAN N", 0.4f, 1346, 175, 48); b ("cvda", "CV D", 0.0f, 1346, 276, 48); k ("mand", "DISTRIB", 0.5f, 1346, 343, 48);
        out ("qn1", "N+1", 1416, 108); out ("q2n", "2^N", 1416, 176); out ("s", "EVEN", 1416, 276); out ("d", "DISTRIB", 1416, 344);
    }
    void reset() override { e1 = e2 = {}; v = {}; }
    void process (int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            if (e1.rising (cv (1, i)))
            {
                const int bits = 1 + (int) std::lround (clampv (p (1) + cv (0, i) * p (0), 0.0f, 1.0f) * 5.0f);   // N = 1..6
                v[0] = (float) std::min (bits, (int) ((rng.white() * 0.5f + 0.5f) * (float) (bits + 1))) / 12.0f;  // N+1 Halbtoene
                v[1] = (float) std::min ((1 << bits) - 1, (int) ((rng.white() * 0.5f + 0.5f) * (float) (1 << bits))) / 12.0f;   // 2^N Halbtoene
            }
            if (e2.rising (cv (3, i)))
            {
                v[2] = std::floor ((rng.white() * 0.5f + 0.5f) * 255.999f) / 255.0f;
                const float centre = clampv (p (3) + cv (2, i) * p (2), 0.0f, 1.0f);
                const float r = (rng.white() + rng.white() + rng.white()) / 3.0f;
                v[3] = clampv (centre + r * 0.6f, 0.0f, 1.0f);
            }
            for (int o = 0; o < 4; ++o) out (o)[i] = v[(size_t) o];
        }
    }
    Rng rng;
    EdgeDetector e1, e2;
    std::array<float, 4> v {};
};

// ---------------------------------------------------------------- Sequencer
struct StepSeq
{
    int step = 0, dirSign = 1, repeat = 0;
    double phase = 0.0, period = 6000.0;
    long long since = 0;
    EdgeDetector clk, rst;
    Rng rng;
    bool started = false;

    void reset() { step = 0; dirSign = 1; repeat = 0; phase = 0.0; since = 0; clk = rst = {}; started = false; period = 6000.0; }

    /** @return Schrittbeginn */
    void advance (int dir, int len)
    {
        if (! started) { started = true; step = dir == 1 ? len - 1 : 0; return; }
        switch (dir)
        {
            case 1: step = (step + len - 1) % len; break;                          // rueckwaerts
            case 2: case 3:                                                       // Pendeln (mit / ohne doppelte Enden)
                if (len < 2) { step = 0; break; }
                if ((dirSign > 0 && step >= len - 1) || (dirSign < 0 && step <= 0))
                {
                    dirSign = -dirSign;
                    if (dir == 2 && repeat == 0) { repeat = 1; dirSign = -dirSign; return; }
                    if (dir == 2) { dirSign = step <= 0 ? 1 : -1; repeat = 0; }
                }
                step = std::max (0, std::min (len - 1, step + dirSign)); break;
            case 4: step = std::min (len - 1, (int) ((rng.white() * 0.5f + 0.5f) * (float) len)); break;
            case 5: step = (step + 2) % len; break;
            case 6: step = step <= 0 || step >= len - 1 ? (step + 1) % len : (rng.white() > 0.0f ? step + 1 : step - 1); break;
            case 7: step = (step + len - 2 % len) % len; break;
            default: step = (step + 1) % len; break;
        }
    }
};

const juce::StringArray kDirs { "Forward", "Backward", "Pendulum 1", "Pendulum 2", "Random", "Skip Forward", "Walk", "Skip Back" };

class Seq155 : public Unit
{
public:
    Seq155 (bool tile)
        : Unit (tile ? "m100_1553" : "m100_1552", tile ? "155-3 RATCHETING SEQUENCER" : "155-2 MINI SEQUENCER",
                tile ? 0.0f : 1010.0f, 0.0f, tile ? 1580.0f : 195.0f, tile ? kTile : 1.8095f)
    {
        const float tx[8] = { 66, 199, 340, 467, 610, 745, 883, 1022 };
        for (int s = 0; s < 8; ++s)
        {
            const juce::String n (s + 1);
            const float def = (float) ((s * 5) % 8) / 8.0f;
            if (tile) { k (("v" + n).toRawUTF8(), n.toRawUTF8(), def, tx[s], 150, 70); }
            else { k (("v" + n).toRawUTF8(), "", def, s % 2 == 0 ? 1047.0f : 1110.0f, 45 + s * 34.0f, 34); text (1141, 45 + s * 34.0f, n.toRawUTF8(), 5); }
        }
        for (int s = 0; s < 8; ++s)
        {
            const juce::String n (s + 1);
            button (("g" + n).toRawUTF8(), "Gate", tile ? tx[s] : 1180.0f, tile ? 270.0f : 45 + s * 34.0f, nullptr, false, 1);
        }
        if (tile)
        {
            button ("stop", "Stop", 1160, 158, "STA/STP"); button ("rstb", "Reset", 1160, 270, "RESET", true);
            rot ("dir", "Direction", kDirs, 0, 1232, 158, 56, "DIRECT"); rot ("ratchet", "Ratcheting", { "1x", "2x", "3x", "4x" }, 0, 1306, 158, 56, "RATCH");
            lever ("range", "CV Range", { "1V", "2V", "4V" }, 1, 1232, 278, "RANGE"); rot ("len", "Length", { "1", "2", "3", "4", "5", "6", "7", "8" }, 7, 1306, 278, 56, "LENGTH");
            in ("clock", "CLOCK", 1423, 158); in ("reset", "RESET", 1423, 270); out ("cv", "CV", 1531, 158); out ("gate", "GATE", 1531, 270);
        }
        else
        {
            button ("stop", "Stop", 1180, 327, "STA/STP"); button ("rstb", "Reset", 1180, 367, "RESET", true);
            rot ("dir", "Direction", kDirs, 0, 1131, 322, 22, "DIR"); rot ("ratchet", "Ratcheting", { "1x", "2x", "3x", "4x" }, 0, 1099, 322, 22, "RATCH");
            lever ("range", "CV Range", { "1V", "2V", "4V" }, 1, 1032, 322, "RANGE"); rot ("len", "Length", { "1", "2", "3", "4", "5", "6", "7", "8" }, 7, 1065, 322, 22, "LEN");
            in ("clock", "CLOCK", 1099, 377); in ("reset", "RESET", 1131, 377); out ("cv", "CV", 1031, 377); out ("gate", "GATE", 1065, 377);
        }
        for (int s = 0; s < 8; ++s) a.dot (X (tile ? tx[s] : 1160.0f), Y (tile ? 308.0f : 45 + s * 34.0f), 10, kRed, "@step", s);
    }
    int panelState (const juce::String&) const override { return shown.load(); }
    void reset() override { q.reset(); }
    void process (int n) override
    {
        // Parameter: v1..v8, g1..g8, stop, rst, dir, ratchet, range, len
        static const float volts[3] = { 1.0f, 2.0f, 4.0f };
        for (int i = 0; i < n; ++i)
        {
            const bool run = sel (16) == 0;
            if (q.rst.rising (std::max (cv (1, i), (float) sel (17)))) { q.started = false; q.dirSign = 1; q.step = 0; }
            ++q.since;
            bool tick = false;
            if (isConnected (0))
                tick = q.clk.rising (cv (0, i));
            else
            {
                // ohne Clock-Kabel: Sechzehntel im Host-Tempo
                q.phase += (ctx != nullptr ? ctx->bpm : 120.0) / 15.0 / sampleRate;
                if (q.phase >= 1.0 || ! q.started) { q.phase -= std::floor (q.phase); tick = true; }
            }
            if (tick && run)
            {
                if (q.since > 0 && q.started) q.period = (double) q.since;
                q.since = 0;
                q.advance (sel (18), sel (21) + 1);
            }
            const double pos = (double) q.since / std::max (1.0, q.period) * (double) (sel (19) + 1);
            const bool gate = run && q.started && pos < (double) (sel (19) + 1) && pos - std::floor (pos) < 0.5 && sel (8 + q.step) == 1;
            out (0)[i] = p (q.step) * volts[sel (20)];
            out (1)[i] = gate ? 1.0f : 0.0f;
        }
        shown = q.step;
    }
    StepSeq q;
    std::atomic<int> shown { 0 };
};

// ---------------------------------------------------------------- 156: zweifacher Quantisierer
class Quant156 : public Unit
{
public:
    Quant156() : Unit ("m100_156", "156 DUAL QUANTIZER", 1465, 0, 132)
    {
        for (int h = 0; h < 2; ++h)
        {
            const float y = 77 + h * 87.0f;
            const juce::String s (h + 1);
            in (("cv" + s).toRawUTF8(), "CV IN", 1501, y); out (("q" + s).toRawUTF8(), "CV OUT", 1561, y);
            in (("trig" + s).toRawUTF8(), "TRIG IN", 1501, y + 45); out (("to" + s).toRawUTF8(), "TRIG OUT", 1561, y + 45);
        }
        lever ("minor", "Major Minor", { "Major", "Minor" }, 0, 1561, 255, "MAJ/MIN");
        lever ("scale", "Scale Mode", { "Semitones", "Scale", "Chord" }, 1, 1561, 298, "SCALE");
        lever ("extra", "Chord Option", { "Triad", "+6", "+7" }, 0, 1561, 341, "+6/+7");
        in ("trans", "TRANSPOSE", 1501, 336);
    }
    void reset() override { e = {}; held = {}; pulse = {}; }
    void process (int n) override
    {
        for (int i = 0; i < n; ++i)
            for (int h = 0; h < 2; ++h)
            {
                const auto u = (size_t) h;
                const bool clocked = isConnected (h * 2 + 1);
                const bool take = e[u].rising (cv (h * 2 + 1, i));
                if (! clocked || take)
                {
                    const float v = quantise (cv (h * 2, i, h == 1 ? cv (0, i) : 0.0f), h == 1) + cv (4, i);
                    if (std::abs (v - held[u]) > 1.0e-4f) pulse[u].trigger (sampleRate);
                    held[u] = v;
                }
                out (h * 2)[i] = held[u];
                out (h * 2 + 1)[i] = pulse[u].process() ? 1.0f : 0.0f;
            }
    }
    /** Quantisierer 1 rastet auf Halbtoene, die Optionen gelten fuer Quantisierer 2. */
    float quantise (float volts, bool options) const
    {
        static const int major[7] = { 0, 2, 4, 5, 7, 9, 11 }, minor[7] = { 0, 2, 3, 5, 7, 8, 10 };
        const float semis = volts * 12.0f;
        const int mode = options ? sel (1) : 0;
        if (mode == 0) return std::round (semis) / 12.0f;
        const int* sc0 = sel (0) == 0 ? major : minor;
        std::array<int, 7> set {};
        int count = 0;
        if (mode == 1) for (int j = 0; j < 7; ++j) set[(size_t) count++] = sc0[j];
        else
        {
            for (int j : { 0, 2, 4 }) set[(size_t) count++] = sc0[j];
            if (sel (2) == 1) set[(size_t) count++] = sc0[5];
            if (sel (2) == 2) set[(size_t) count++] = sc0[6];
        }
        const int oct = (int) std::floor (semis / 12.0f);
        float best = 0.0f, bestD = 1.0e9f;
        for (int o = oct - 1; o <= oct + 1; ++o)
            for (int j = 0; j < count; ++j)
            {
                const float c = (float) (o * 12 + set[(size_t) j]);
                if (std::abs (c - semis) < bestD) { bestD = std::abs (c - semis); best = c; }
            }
        return best / 12.0f;
    }
    std::array<EdgeDetector, 2> e {};
    std::array<float, 2> held {};
    std::array<PulseGen, 2> pulse {};
};

// ---------------------------------------------------------------- 160: Taktteiler
class Clk160 : public Unit
{
public:
    Clk160() : Unit ("m100_160", "160 CLK DIV", 1605, 0, 64)
    {
        in ("trig", "TRIG", 1642, 53); in ("reset", "RES", 1642, 99);
        for (int d = 0; d < 6; ++d)
        {
            const float y = 143 + d * 44.7f;
            out (("d" + juce::String (2 << d)).toRawUTF8(), "", 1642, y);
            text (1615, y, ("/" + juce::String (2 << d)).toRawUTF8(), 5);
        }
    }
    void reset() override { c = r = {}; count = 63; }
    void process (int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            if (r.rising (cv (1, i))) count = 63;
            if (c.rising (cv (0, i))) count = (count + 1) & 63;
            for (int d = 0; d < 6; ++d) out (d)[i] = ((count >> d) & 1) == 0 && ! (count == 63 && ! c.high) ? 1.0f : 0.0f;
        }
    }
    EdgeDetector c, r;
    int count = 63;
};

// ---------------------------------------------------------------- 171: spannungsgesteuerter Slew
class Slew171 : public Unit
{
public:
    Slew171() : Unit ("m100_171", "171 VC SLEW", 1685, 0, 129)
    {
        in ("cv1", "CV1", 1707, 77); in ("cv2", "CV2", 1707, 143); in ("sign", "SIGN IN", 1707, 210); in ("in", "IN", 1707, 277); out ("out", "OUT", 1707, 343);
        k ("rate", "RATE", 0.5f, 1772, 76, 48); b ("cv2a", "CV2", 0.0f, 1772, 142, 48);
        led (1755, 343); led (1785, 343);
    }
    void reset() override { v = 0.0f; }
    void process (int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            const float r = clampv (p (0) + cv (0, i) + cv (1, i) * p (1), 0.0f, 1.2f);
            const float t = 4.0f * std::pow (0.000025f, r);
            // mit Kabel an "Sign" bremst nur die steigende Flanke, bei Gate 1 nur die fallende
            const float x = cv (3, i);
            const bool limit = ! isConnected (2) || (cv (2, i) > 0.5f ? x < v : x > v);
            v += (x - v) * (limit ? coeff (t, sampleRate) : 1.0f);
            out (0)[i] = v;
        }
    }
    float v = 0.0f;
};

// ---------------------------------------------------------------- 174-2: zwei Raeder
class Wheels1742 : public Unit
{
public:
    Wheels1742() : Unit ("m100_1742", "174-2 WHEELS", 0, 450, 229)
    {
        out ("a1", "", 36, 527); out ("a2", "", 80, 527); out ("b1", "", 148, 527); out ("b2", "", 192, 527);
        text (58, 560, "OUT 1", 5); text (170, 560, "OUT 2", 5);
        for (int h = 0; h < 2; ++h)
        {
            const float x = h == 0 ? 60.0f : 172.0f;
            addParam (ParamInfo::knob (h == 0 ? "w1" : "w2", h == 0 ? "Wheel 1" : "Wheel 2", -1.0f, 1.0f, 0.0f));
            a.fader (h == 0 ? "w1" : "w2", X (x), Y (612), Y (812), kBlack);
            text (x, 835, h == 0 ? "WHEEL 1" : "WHEEL 2", 6);
        }
    }
    void process (int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            out (0)[i] = out (1)[i] = p (0);
            out (2)[i] = out (3)[i] = p (1);
        }
    }
};

// ---------------------------------------------------------------- 190-8: Takt aus dem Host-Transport
class Sync1908 : public Unit
{
public:
    Sync1908() : Unit ("m100_1908", "190-8 SYNC", 1290, 0, 93)
    {
        text (1336, 62, "HOST SYNC", 6); led (1336, 95);
        button ("wait", "Wait", 1358, 168, "WAIT");
        const char* id[5] = { "c96", "c32", "c16", "c8", "c1" };
        const char* lab[5] = { "96", "32", "16", "8", "1" };
        for (int j = 0; j < 5; ++j) out (id[j], lab[j], 1319, 168 + j * 43.8f);
        out ("res", "RES", 1363, 256); out ("stp", "STP", 1363, 300); out ("sta", "STA", 1363, 344);
    }
    void reset() override { beat = 0.0; was = false; res = sta = stp = {}; }
    void process (int n) override
    {
        const double bpm = ctx != nullptr ? ctx->bpm : 120.0;
        const bool host = ctx != nullptr && ctx->hostHasPosition;
        const bool playing = host ? ctx->hostPlaying : true;
        if (host) beat = ctx->ppq;
        const bool run = playing && sel (0) == 0;
        for (int i = 0; i < n; ++i)
        {
            if (run && ! was) { sta.trigger (sampleRate); res.trigger (sampleRate); }
            if (! run && was) stp.trigger (sampleRate);
            was = run;
            static const double perBar[5] = { 96.0, 32.0, 16.0, 8.0, 1.0 };
            for (int j = 0; j < 5; ++j)
            {
                const double t = beat * perBar[j] / 4.0;
                out (j)[i] = run && t - std::floor (t) < 0.5 ? 1.0f : 0.0f;
            }
            out (5)[i] = res.process() ? 1.0f : 0.0f;
            out (6)[i] = stp.process() ? 1.0f : 0.0f;
            out (7)[i] = sta.process() ? 1.0f : 0.0f;
            if (run) beat += bpm / 60.0 / sampleRate;
        }
    }
    double beat = 0.0;
    bool was = false;
    PulseGen res, sta, stp;
};
} // namespace

void registerA100Control (std::vector<ModuleType>& list)
{
    addUnit (list, "m100_130", "130 Linear VCA", [] { return std::make_unique<Vca130> (false); });
    addUnit (list, "m100_131", "131 Exponential VCA", [] { return std::make_unique<Vca130> (true); });
    addTile (list, "m100_1303", "130-3 Dual VCA 1U", [] { return std::make_unique<TileVca1303>(); });
    addUnit (list, "m100_1351", "135-1 Quad VCA Mixer", [] { return std::make_unique<Quad1351>(); });
    addUnit (list, "m100_138p", "138p Performance Mixer", [] { return std::make_unique<Mix138p>(); });
    addTile (list, "m100_1386", "138-6 Mixer 1U", [] { return std::make_unique<TileMix1386>(); });
    addUnit (list, "m100_1401", "140-1 ADSR", [] { return std::make_unique<Adsr1401>(); });
    addUnit (list, "m100_1402", "140-2 Dual ADSR", [] { return std::make_unique<Adsr1402>(); });
    addUnit (list, "m100_141", "141 VC ADSR", [] { return std::make_unique<VcAdsr141>(); });
    addUnit (list, "m100_1412", "141-2 VC ADSR LFO", [] { return std::make_unique<VcAdsr1412>(); });
    addUnit (list, "m100_1431", "143-1 Complex Envelope", [] { return std::make_unique<Complex1431>(); });
    addUnit (list, "m100_1433", "143-3 Quad LFO", [] { return std::make_unique<Quad1433>(); });
    addUnit (list, "m100_1434", "143-4 Quad VC LFO", [] { return std::make_unique<Quad1434>(); });
    addUnit (list, "m100_1439", "143-9 Quadrature LFO", [] { return std::make_unique<Quadrature1439>(); });
    addUnit (list, "m100_145", "145 LFO", [] { return std::make_unique<Lfo145>(); });
    addUnit (list, "m100_146", "146 Variable LFO", [] { return std::make_unique<Lfo146>(); });
    addUnit (list, "m100_147", "147 VC LFO", [] { return std::make_unique<VcLfo147>(); });
    addUnit (list, "m100_1491", "149-1 Random Voltages", [] { return std::make_unique<Rcv1491>(); });
    addUnit (list, "m100_1552", "155-2 Mini Sequencer", [] { return std::make_unique<Seq155> (false); });
    addTile (list, "m100_1553", "155-3 Ratcheting Sequencer 1U", [] { return std::make_unique<Seq155> (true); });
    addUnit (list, "m100_156", "156 Dual Quantizer", [] { return std::make_unique<Quant156>(); });
    addUnit (list, "m100_160", "160 Clock Divider", [] { return std::make_unique<Clk160>(); });
    addUnit (list, "m100_171", "171 VC Slew Limiter", [] { return std::make_unique<Slew171>(); });
    addUnit (list, "m100_1742", "174-2 Modulation Wheels", [] { return std::make_unique<Wheels1742>(); });
    addUnit (list, "m100_1908", "190-8 Clock Sync", [] { return std::make_unique<Sync1908>(); });
}
} // namespace mod
