/*  Modular 100, Teil 1: Filter, Phaser und Effekte.  */
#include "A100Common.h"

namespace mod
{
namespace
{
using namespace a100;

// ---------------------------------------------------------------- 101-3: 12-stufiger Vactrol-Phaser
class Phaser101 : public Unit
{
public:
    Phaser101() : Unit ("m100_1013", "101-3 VACTROL PHASER", 2, 0, 497)
    {
        for (int h = 0; h < 2; ++h)
        {
            const float o = h * 248.0f;
            const juce::String n (h + 1);
            text (125 + o, 33, h == 0 ? "STAGE 1 - 6" : "STAGE 7 - 12", 6);
            const int base = h * 5;
            jin[base + 0] = in (("fb" + n).toRawUTF8(), "FB IN", 36 + o, 75);
            for (int s = 0; s < 6; ++s)
                jout[h * 8 + s] = out (("st" + juce::String (h * 6 + s + 1)).toRawUTF8(), s == 0 ? "STAGE OUT" : "", 85 + o, 75 + s * 44.6f);
            jin[base + 1] = in (("in" + n).toRawUTF8(), "AUDIO IN", 133 + o, 75);
            jin[base + 2] = in (("cv" + n).toRawUTF8(), "CV IN", 133 + o, 142);
            jin[base + 3] = in (("sh" + n).toRawUTF8(), "SHIFTED IN", 133 + o, 208);
            jout[h * 8 + 6] = out (("mix" + n).toRawUTF8(), "MIX OUT", 133 + o, 275);
            jout[h * 8 + 7] = out (("pol" + n).toRawUTF8(), "POL OUT", 36 + o, 342);
            jin[base + 4] = in (("polin" + n).toRawUTF8(), "POL IN", 108 + o, 342);
            prm[h][0] = k (("lev" + n).toRawUTF8(), "LEV", 0.7f, 200 + o, 75, 48);
            prm[h][1] = k (("cva" + n).toRawUTF8(), "CV", 0.5f, 200 + o, 140, 48);
            prm[h][2] = k (("shift" + n).toRawUTF8(), "SHIFT", 0.45f, 200 + o, 208, 48);
            prm[h][3] = k (("mx" + n).toRawUTF8(), "MIX", 0.5f, 200 + o, 275, 48);
            prm[h][4] = b (("pz" + n).toRawUTF8(), "POL", 0.0f, 200 + o, 342, 48);
        }
    }
    void reset() override { ap = {}; lag = {}; last = {}; }
    void process (int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            float prev = 0.0f;
            for (int h = 0; h < 2; ++h)
            {
                const int base = h * 5;
                const float pol = cv (jin[base + 4], i, last[(size_t) h]) * p (prm[h][4]);
                const float dry = cv (jin[base + 1], i, prev) * p (prm[h][0]) * 1.4f;
                float x = std::tanh (dry + cv (jin[base + 0], i, pol) * 0.9f);
                const float mod = lag[(size_t) h].process (clampv (p (prm[h][2]) + cv (jin[base + 2], i) * p (prm[h][1]), 0.0f, 1.0f), sampleRate);
                for (int s = 0; s < 6; ++s)
                {
                    x = ap[(size_t) (h * 6 + s)].process (x, 30.0f * std::exp2 (mod * 8.0f), sampleRate);
                    out (jout[h * 8 + s])[i] = x;
                }
                last[(size_t) h] = x;
                const float m = p (prm[h][3]);
                const float y = dry * (1.0f - m) + cv (jin[base + 3], i, x) * m;
                out (jout[h * 8 + 6])[i] = y;
                out (jout[h * 8 + 7])[i] = pol;
                prev = y;
            }
        }
    }
    int jin[10] {}, jout[16] {}, prm[2][5] {};
    std::array<Allpass1, 12> ap {};
    std::array<Vactrol, 2> lag {};
    std::array<float, 2> last {};
};

// ---------------------------------------------------------------- 101-9: zwei freie Vactrols
class DualVactrol : public Unit
{
public:
    DualVactrol() : Unit ("m100_1019", "101-9 VAC", 508, 0, 128)
    {
        for (int h = 0; h < 2; ++h)
        {
            const float o = h * 164.0f;
            const juce::String n (h + 1);
            in (("cv" + n).toRawUTF8(), "CV IN", 529, 92 + o);
            in (("a" + n).toRawUTF8(), "VAC 1", 529, 146 + o);
            out (("b" + n).toRawUTF8(), "VAC 2", 529, 198 + o);
            k (("amt" + n).toRawUTF8(), "CV", 0.5f, 595, 110 + o, 50);
            k (("man" + n).toRawUTF8(), "MAN", 0.3f, 595, 176 + o, 50);
            led (595, 68 + o);
        }
    }
    void reset() override { v = {}; }
    void process (int n) override
    {
        for (int h = 0; h < 2; ++h)
            for (int i = 0; i < n; ++i)
            {
                const float g = v[(size_t) h].process (clampv (p (h * 2 + 1) + cv (h * 2, i) * p (h * 2), 0.0f, 1.0f), sampleRate);
                out (h)[i] = cv (h * 2 + 1, i) * g * g;
            }
    }
    std::array<Vactrol, 2> v {};
};

// ---------------------------------------------------------------- 101-1: Vactrol-Multimodefilter
class VactrolVcf : public Unit
{
public:
    VactrolVcf() : Unit ("m100_1011", "101-1 VACTROL VCF", 1018, 0, 264)
    {
        const char* j[5] = { "cvf1", "cvf2", "cvf3", "cvq1", "cvq2" };
        const char* jl[5] = { "CVF IN 1", "CVF IN 2", "CVF IN 3", "CVQ IN 1", "CVQ IN 2" };
        for (int r = 0; r < 5; ++r) in (j[r], jl[r], 1040, 77 + r * 66.5f);
        in ("lpin", "LP IN", 1257, 77); in ("bpin", "BP IN", 1257, 143); in ("hpin", "HP IN", 1257, 209);
        out ("out1", "OUT 1", 1257, 276); out ("out2", "OUT 2", 1257, 343);
        k ("freq", "FREQU", 0.55f, 1107, 74, 48); b ("f2", "CVF 2", 0.0f, 1107, 141, 48); b ("f3", "CVF 3", 0.0f, 1107, 208, 48);
        k ("emph", "EMPH", 0.2f, 1107, 275, 48); b ("q2", "CVQ 2", 0.0f, 1107, 342, 48);
        k ("lp", "LP", 0.8f, 1190, 74, 48); k ("bp", "BP", 0.8f, 1190, 141, 48); k ("hp", "HP", 0.8f, 1190, 208, 48);
    }
    void reset() override { f = {}; lag = q = {}; }
    void process (int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            const float m = lag.process (clampv (p (0) + cv (0, i) * 0.5f + cv (1, i) * p (1) * 0.5f + cv (2, i) * p (2) * 0.5f, 0.0f, 1.0f), sampleRate);
            const float r = q.process (clampv (p (3) + cv (3, i) * 0.5f + cv (4, i) * p (4) * 0.5f, 0.0f, 1.0f), sampleRate);
            float y = 0.0f, notch = 0.0f;
            for (int s = 0; s < 3; ++s)
            {
                float lp, bp, hp;
                f[(size_t) s].process (cv (5 + s, i), hz20 (m), 0.6f + r * r * 25.0f, sampleRate, lp, bp, hp);
                y += (s == 0 ? lp : s == 1 ? bp : hp) * p (5 + s);
                if (s == 0) notch = (lp + hp) * p (5);
            }
            out (0)[i] = std::tanh (y);
            out (1)[i] = std::tanh (notch);
        }
    }
    std::array<Svf, 3> f {};
    Vactrol lag, q;
};

// ---------------------------------------------------------------- 101-8: Foto-Phaser
class PhotoPhaser : public Unit
{
public:
    PhotoPhaser() : Unit ("m100_1018", "101-8 PHASING", 931, 0, 66)
    {
        k ("man", "MAN", 0.5f, 964, 54, 36); k ("cva", "CV", 0.5f, 964, 111, 36); k ("fb", "FEEDB", 0.3f, 964, 169, 36);
        k ("mix", "MIX", 0.5f, 964, 226, 36); k ("lvl", "LEVEL", 0.7f, 964, 284, 24);
        in ("in", "IN", 948, 332); in ("cv", "CV", 981, 332); out ("out1", "OUT 1", 948, 376); out ("out2", "OUT 2", 981, 376);
    }
    void reset() override { ap = {}; v = {}; z = 0.0f; }
    void process (int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            const float m = v.process (clampv (p (0) + cv (1, i) * p (1), 0.0f, 1.0f), sampleRate);
            const float dry = cv (0, i) * p (4) * 1.4f;
            float x = std::tanh (dry + z * p (2) * 0.9f);
            for (auto& s : ap) x = s.process (x, 40.0f * std::exp2 (m * 8.0f), sampleRate);
            z = x;
            out (0)[i] = dry * (1.0f - p (3)) + x * p (3);
            out (1)[i] = dry * (1.0f - p (3)) - x * p (3);
        }
    }
    std::array<Allpass1, 8> ap {};
    Vactrol v;
    float z = 0.0f;
};

// ---------------------------------------------------------------- Tiefpaesse mit 3 CV/Pegel/Resonanz
class DiodeVcf : public Unit
{
public:
    DiodeVcf (bool tb) : Unit (tb ? "m100_103" : "m100_102", tb ? "103 VCF6 18dB" : "102 VCF9 DIODE", tb ? 786 : 646, 0, 130), ladder18 (tb)
    {
        const float jx = tb ? 807 : 668, kx = tb ? 873 : 733;
        in ("cv1", "CV1", jx, 77); in ("cv2", "CV2", jx, 143); in ("cv3", "CV3", jx, 209); in ("in", "AUDIO IN", jx, 276); out ("out", "OUT", jx, 343);
        k ("freq", "FRQ", 0.55f, kx, 75, 48); b ("cv2a", "CV2", 0.0f, kx, 141, 48); b ("cv3a", "CV3", 0.0f, kx, 208, 48);
        k ("lev", "LEV", 0.6f, kx, 275, 48); k ("res", "RES", 0.3f, kx, 342, 48);
    }
    void reset() override { f.reset(); }
    void process (int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            const float m = cv (0, i) * 5.0f + cv (1, i) * p (1) * 5.0f + cv (2, i) * p (2) * 5.0f;
            f.process (cv (3, i) * p (3) * (ladder18 ? 2.0f : 3.0f), hz20 (p (0), m), p (4) * (ladder18 ? 0.95f : 1.05f), sampleRate);
            out (0)[i] = ladder18 ? f.y[3] : 0.7f * f.y[3] + 0.3f * f.y[4];
        }
    }
    bool ladder18;
    Pole4 f;
};

/** Gleiche Bedienung: Eingang, FCV1, FCV2, QCV, Ausgang mit Lev, Frq, FCV, QCV, Res. */
class VcfQcv : public Unit
{
public:
    enum Kind { Ssm, Cem, High };
    VcfQcv (Kind kd, const char* id, const char* title, float x0, float jx, float kx) : Unit (id, title, x0, 0, 128), kind (kd)
    {
        in ("in", "AUDIO IN", jx, 77); in ("fcv1", "FCV1", jx, 143); in ("fcv2", "FCV2", jx, 209); in ("qcv", "QCV", jx, 276); out ("out", "AUDIO OUT", jx, 343);
        k ("lev", "LEV", 0.6f, kx, 75, 48); k ("freq", "FRQ", kind == High ? 0.3f : 0.55f, kx, 141, 48); b ("fcva", "FCV", 0.0f, kx, 208, 48);
        b ("qcva", "QCV", 0.0f, kx, 275, 48); k ("res", "RES", 0.3f, kx, 342, 48);
    }
    void reset() override { f.reset(); g = h = {}; }
    void process (int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            const float fc = hz20 (p (1), cv (1, i) * 5.0f + cv (2, i) * p (2) * 5.0f);
            const float r = clampv (p (4) + cv (3, i) * p (3), 0.0f, 1.0f);
            const float x = cv (0, i) * p (0) * (kind == Ssm ? 2.2f : 1.6f);
            if (kind == High)
            {
                float lp, bp, hp, lp2, bp2, hp2;
                g.process (x, fc, 0.54f, sampleRate, lp, bp, hp);
                h.process (hp, fc, 1.3f + r * r * 20.0f, sampleRate, lp2, bp2, hp2);
                out (0)[i] = std::tanh (hp2);
            }
            else
            {
                f.process (x, fc, r * (kind == Ssm ? 1.1f : 1.02f), sampleRate);
                out (0)[i] = f.y[4] * (kind == Cem ? 1.0f + r : 1.0f);
            }
        }
    }
    Kind kind;
    Pole4 f;
    Svf g, h;
};

// ---------------------------------------------------------------- 104: Formantfilter (4 Baender)
class Formant : public Unit
{
public:
    Formant() : Unit ("m100_104", "104 FORMANT FILTER", 926, 0, 327)
    {
        k ("inlvl", "INPUT LEVEL", 0.6f, 972, 76, 48);
        const float def[4] = { 0.32f, 0.5f, 0.64f, 0.74f };
        for (int r = 0; r < 4; ++r)
        {
            const float y = 76 + r * 89.0f;
            const juce::String n (r + 1);
            k (("f" + n).toRawUTF8(), "FREQ", def[r], 1038, y, 48);
            k (("q" + n).toRawUTF8(), "RESO", 0.5f, 1104, y, 48);
            lever (("m" + n).toRawUTF8(), "Mode", { "Low", "Band" }, 1, 1154, y + 16);
            k (("l" + n).toRawUTF8(), "LEVEL", 0.6f, 1203, y, 48);
            text (1240, y, n.toRawUTF8(), 8);
        }
        in ("in", "AUDIO INPUT", 970, 164); out ("out", "AUDIO OUTPUT", 970, 343);
    }
    void reset() override { f = {}; }
    void process (int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            const float x = cv (0, i) * p (0) * 1.6f;
            float sum = 0.0f;
            for (int r = 0; r < 4; ++r)
            {
                const int o = 1 + r * 4;
                float lp, bp, hp;
                const float q = 0.7f + p (o + 1) * p (o + 1) * 30.0f;
                f[(size_t) r].process (x, hz20 (p (o)), q, sampleRate, lp, bp, hp);
                sum += (sel (o + 2) == 1 ? bp * (0.4f + 0.6f / std::sqrt (q)) : lp * 0.6f) * p (o + 3);
            }
            out (0)[i] = std::tanh (sum);
        }
    }
    std::array<Svf, 4> f {};
};

// ---------------------------------------------------------------- Polmischung (Xpander-Art)
struct Mode { const char* name; float c[5]; };
const Mode kModes[16] = {
    { "3A",   { 1, -6, 12, -8, 0 } },  { "2N",   { 1, -2, 2, 0, 0 } },  { "2H",   { 1, -2, 1, 0, 0 } },  { "3H",   { 1, -3, 3, -1, 0 } },
    { "2H1L", { 0, 1, -2, 1, 0 } },    { "1H",   { 1, -1, 0, 0, 0 } },  { "3L",   { 0, 0, 0, 1, 0 } },   { "1L",   { 0, 1, 0, 0, 0 } },
    { "3A1L", { 0, 1, -6, 12, -8 } },  { "2N1L", { 0, 1, -2, 2, 0 } },  { "2H1L", { 0, 1, -2, 1, 0 } },  { "4B",   { 0, 0, 4, -8, 4 } },
    { "3H1L", { 0, 1, -3, 3, -1 } },   { "2B",   { 0, 2, -2, 0, 0 } },  { "4L",   { 0, 0, 0, 0, 1 } },   { "2L",   { 0, 0, 1, 0, 0 } } };

inline float mixPoles (const Pole4& f, const float* c)
{
    float y = 0.0f;
    for (int i = 0; i < 5; ++i) y += c[i] * f.y[i];
    return y;
}

class XpVcf : public Unit
{
public:
    XpVcf() : Unit ("m100_1066", "106-6 XP VCF", 1399, 0, 195)
    {
        in ("in", "AUDIO IN", 1419, 76); in ("fcv1", "FCV1", 1419, 142); in ("fcv2", "FCV2", 1419, 208); in ("qcv", "QCV", 1419, 275);
        k ("lev", "LEV", 0.6f, 1487, 74, 48); k ("freq", "FRQ", 0.55f, 1487, 141, 48); b ("fcva", "FCV", 0.0f, 1487, 208, 48);
        b ("qcva", "QCV", 0.0f, 1487, 275, 48); k ("res", "Q", 0.3f, 1487, 342, 48);
        lever ("group", "Filter Group", { "A", "B" }, 0, 1419, 343, "GROUP");
        for (int r = 0; r < 8; ++r)
        {
            const juce::String n (r + 1);
            out (("o" + n).toRawUTF8(), "", 1558, 52 + r * 44.8f);
            text (1532, 45 + r * 44.8f, kModes[r].name, 4);
            text (1532, 58 + r * 44.8f, kModes[8 + r].name, 4);
        }
    }
    void reset() override { f.reset(); }
    void process (int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            const float r = clampv (p (4) + cv (3, i) * p (3), 0.0f, 1.0f);
            f.process (cv (0, i) * p (0) * 1.6f, hz20 (p (1), cv (1, i) * 5.0f + cv (2, i) * p (2) * 5.0f), r, sampleRate);
            const int g = sel (5) * 8;
            for (int o = 0; o < 8; ++o) out (o)[i] = std::tanh (mixPoles (f, kModes[g + o].c) * 0.8f);
        }
    }
    Pole4 f;
};

// ---------------------------------------------------------------- 107: Filter mit Typfolge und Ueberblenden
class MorphVcf : public Unit
{
public:
    MorphVcf() : Unit ("m100_107", "107 MORPHING FILTER", 0, 450, 428)
    {
        const char* row[5] = { "step", "morph", "freq", "res", "amp" };
        const char* lab[5] = { "STEP", "MORPH", "FREQU", "RES", "AMP" };
        const float def[5] = { 0.0f, 0.0f, 0.55f, 0.3f, 0.7f };
        for (int r = 0; r < 5; ++r)
        {
            const float y = 525 + r * 67.0f;
            const juce::String s (row[r]);
            in ((s + "1").toRawUTF8(), "CV1", 20, y); in ((s + "2").toRawUTF8(), "CV2", 87, y);
            b ((s + "a").toRawUTF8(), "ATT CV2", 0.0f, 153, y, 42);
            k (row[r], lab[r], def[r], 237, y, 42);
        }
        rot ("chain", "Chain", { "1", "2", "3", "4", "5", "6", "7", "8" }, 0, 330, 661, 34, "CHAIN");
        lever ("auto", "Step Mode", { "Manual", "Clock" }, 0, 372, 661, "CLOCK");
        in ("clk", "STEP CLOCK", 397, 610); in ("rst", "STEP RESET", 397, 727);
        k ("level", "IN", 0.6f, 330, 725, 42);
        in ("in", "AUDIO IN", 330, 793); out ("out", "AUDIO OUT", 397, 793);
        a.display (X (285), Y (498), X (408), Y (555));
    }
    void reset() override { f.reset(); clk = rst = {}; pos = 0; shown = 0; }
    juce::String displayText() const override
    {
        const int s = shown.load();
        return "S" + juce::String (s + 1).paddedLeft ('0', 2) + " " + juce::String (kModes[type (s)].name);
    }
    int type (int step) const
    {
        const int c = sel (10);
        return (step * (2 * c + 1) + c * 3) % 16;
    }
    void process (int n) override
    {
        // Eingaenge: je Zeile CV1, CV2; dann Clock, Reset, Audio
        for (int i = 0; i < n; ++i)
        {
            if (rst.rising (cv (11, i))) pos = 0;
            if (clk.rising (cv (10, i))) pos = (pos + 1) % 32;
            auto row = [this, i] (int r) { return cv (r * 2, i) + cv (r * 2 + 1, i) * p (r * 2); };
            const float sp = clampv (p (1) + row (0), 0.0f, 1.0f) * 31.0f;
            const int step = sel (11) == 1 ? (pos + (int) sp) % 32 : (int) sp;
            const float m = clampv (p (3) + row (1), 0.0f, 1.0f);
            f.process (cv (12, i) * p (12) * 1.6f, hz20 (p (5), row (2) * 5.0f), clampv (p (7) + row (3), 0.0f, 1.0f), sampleRate);
            float c[5];
            const auto& a0 = kModes[type (step)];
            const auto& a1 = kModes[type ((step + 1) % 32)];
            for (int j = 0; j < 5; ++j) c[j] = a0.c[j] + (a1.c[j] - a0.c[j]) * m;
            out (0)[i] = std::tanh (mixPoles (f, c) * clampv (p (9) + row (4), 0.0f, 1.0f) * 1.2f);
            shown = step;
        }
    }
    Pole4 f;
    EdgeDetector clk, rst;
    int pos = 0;
    std::atomic<int> shown { 0 };
};

// ---------------------------------------------------------------- 108: 6/12/24/48 dB
class Vcf108 : public Unit
{
public:
    Vcf108() : Unit ("m100_108", "108 VCF8", 437, 450, 196)
    {
        out ("bp", "BP", 457, 527); out ("lp48", "48dB LP", 457, 593); out ("lp24", "24dB LP", 457, 660); out ("lp12", "12dB LP", 457, 727); out ("lp6", "6dB LP", 457, 793);
        in ("cv1", "CV1", 506, 527); in ("cv2", "CV2", 506, 593); in ("cv3", "CV3", 506, 660); in ("in", "AUDIO IN", 506, 727); in ("fbin", "FEEDB", 506, 793);
        k ("freq", "FREQU", 0.55f, 569, 527, 48); b ("cv2a", "CV2", 0.0f, 569, 593, 48); b ("cv3a", "CV3", 0.0f, 569, 660, 48);
        k ("lev", "AUDIO LEVEL", 0.6f, 569, 727, 48); k ("emph", "EMPH", 0.3f, 569, 793, 48);
    }
    void reset() override { f.reset(); g.reset(); last = 0.0f; }
    void process (int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            const float fc = hz20 (p (0), cv (0, i) * 5.0f + cv (1, i) * p (1) * 5.0f + cv (2, i) * p (2) * 5.0f);
            // Feedb-Buchse ersetzt die interne Rueckfuehrung
            const bool ext = isConnected (4);
            const float x = cv (3, i) * p (3) * 2.0f - (ext ? cv (4, i) * p (4) * 2.0f : 0.0f);
            f.process (x, fc, ext ? 0.0f : p (4) * 1.08f, sampleRate);
            g.process (f.y[4], fc, 0.0f, sampleRate);
            out (0)[i] = std::tanh (4.0f * (f.y[2] - 2.0f * f.y[3] + f.y[4]));
            out (1)[i] = g.y[4]; out (2)[i] = f.y[4]; out (3)[i] = f.y[2]; out (4)[i] = f.y[1];
        }
    }
    Pole4 f, g;
    float last = 0.0f;
};

// ---------------------------------------------------------------- 120: 24 dB Leiter
class Vcf120 : public Unit
{
public:
    Vcf120() : Unit ("m100_120", "120 VCF1 LOW PASS", 420, 0, 131)
    {
        in ("cv1", "CV1", 440, 77); in ("cv2", "CV2", 440, 143); in ("cv3", "CV3", 440, 210); in ("in", "AUDIO IN", 440, 277); out ("out", "AUDIO OUT", 440, 343);
        k ("freq", "FRQ", 0.55f, 505, 77, 48); b ("cv2a", "CV2", 0.0f, 505, 143, 48); b ("cv3a", "CV3", 0.0f, 505, 210, 48);
        k ("lev", "LEV", 0.6f, 505, 277, 48); k ("res", "RES", 0.3f, 505, 343, 48);
    }
    void reset() override { f.reset(); }
    void process (int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            const float fc = hz20 (p (0), cv (0, i) * 5.0f + cv (1, i) * p (1) * 5.0f + cv (2, i) * p (2) * 5.0f);
            out (0)[i] = f.process (cv (3, i), fc, p (4) * 1.1f, 0.5f + p (3) * 3.0f, sampleRate);
        }
    }
    Ladder f;
};

// ---------------------------------------------------------------- 121: Multimode 12 dB
class Vcf121 : public Unit
{
public:
    Vcf121() : Unit ("m100_121", "121 VCF2 MULTIMODE", 560, 0, 197)
    {
        in ("in", "AUDIO IN", 628, 76); out ("notch", "NOTCH", 579, 143); out ("high", "HIGH", 579, 209); out ("band", "BAND", 579, 276); out ("low", "LOW", 579, 343);
        in ("fcv1", "FCV1", 628, 143); in ("fcv2", "FCV2", 628, 209); in ("qcv1", "QCV1", 628, 276); in ("qcv2", "QCV2", 628, 343);
        k ("lev", "AUDIO LEVEL", 0.6f, 694, 76, 48); k ("freq", "FREQU", 0.55f, 694, 143, 48); b ("fcva", "FCV2", 0.0f, 694, 209, 48);
        k ("res", "RES", 0.3f, 694, 276, 48); b ("qcva", "QCV2", 0.0f, 694, 343, 48);
    }
    void reset() override { f.reset(); }
    void process (int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            const float fc = hz20 (p (1), cv (1, i) * 5.0f + cv (2, i) * p (2) * 5.0f);
            const float r = clampv (p (3) + cv (3, i) + cv (4, i) * p (4), 0.0f, 1.0f);
            float lp, bp, hp;
            f.process (std::tanh (cv (0, i) * p (0) * 1.6f), fc, 0.6f + r * r * 40.0f, sampleRate, lp, bp, hp);
            out (0)[i] = std::tanh (lp + hp); out (1)[i] = std::tanh (hp); out (2)[i] = std::tanh (bp); out (3)[i] = std::tanh (lp);
        }
    }
    Svf f;
};

class Vcf1212 : public Unit
{
public:
    Vcf1212() : Unit ("m100_1212", "121-2 VCF 12dB", 1173, 450, 129)
    {
        in ("in", "AUDIO IN", 1195, 502); in ("fcv1", "FCV1", 1195, 546); in ("fcv2", "FCV2", 1195, 591); in ("qcv", "FCQ", 1195, 636);
        out ("lp", "LP", 1195, 681); out ("hp", "HP", 1195, 725); out ("bp", "BP", 1195, 769); out ("n", "N", 1195, 814);
        k ("lev", "LEV", 0.6f, 1268, 524, 48); k ("freq", "FRQ", 0.55f, 1268, 590, 48); b ("fcva", "FCV", 0.0f, 1268, 656, 48);
        k ("res", "Q", 0.3f, 1268, 722, 48); b ("qcva", "CVQ", 0.0f, 1268, 794, 48);
    }
    void reset() override { f.reset(); }
    void process (int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            const float fc = hz20 (p (1), cv (1, i) * 5.0f + cv (2, i) * p (2) * 5.0f);
            const float r = clampv (p (3) + cv (3, i) * p (4), 0.0f, 1.0f);
            float lp, bp, hp;
            f.process (cv (0, i) * p (0) * 1.6f, fc, 0.6f + r * r * 40.0f, sampleRate, lp, bp, hp);
            out (0)[i] = std::tanh (lp); out (1)[i] = std::tanh (hp); out (2)[i] = std::tanh (bp); out (3)[i] = std::tanh (lp + hp);
        }
    }
    Svf f;
};

// ---------------------------------------------------------------- 121s: Stereo-Multimodefilter
class StereoVcf : public Unit
{
public:
    StereoVcf() : Unit ("m100_121s", "121s STEREO VCF", 727, 0, 196)
    {
        k ("type1", "TYPE 1", 0.0f, 750, 98, 36);
        k ("freq", "F", 0.55f, 825, 66, 66);
        k ("type2", "TYPE 2", 0.0f, 900, 98, 36);
        lever ("link", "Type 2", { "Own", "As 1" }, 0, 906, 52, "LINK");
        b ("sfm1", "SFM1", 0.0f, 757, 156, 38); b ("cfm", "CFM", 0.0f, 825, 156, 38); b ("sfm2", "SFM2", 0.0f, 890, 156, 38);
        b ("dfm", "D FM", 0.0f, 757, 222, 38); b ("df", "D F", 0.0f, 825, 222, 38); k ("q", "Q", 0.3f, 890, 222, 38);
        k ("lvl1", "LVL 1", 0.6f, 749, 280, 22); k ("lvl2", "LVL 2", 0.6f, 787, 280, 22); b ("qm1", "QM1", 0.0f, 861, 280, 22); b ("qm2", "QM2", 0.0f, 898, 280, 22);
        const float x[6] = { 741, 774, 808, 841, 874, 906 };
        in ("in1", "IN1", x[0], 330); out ("out1", "OUT1", x[1], 330); in ("f", "F", x[2], 330); in ("sfm1in", "SFM1", x[3], 330); in ("cfm1", "CFM1", x[4], 330); in ("qm1in", "QM1", x[5], 330);
        in ("in2", "IN2", x[0], 374); out ("out2", "OUT2", x[1], 374); in ("dfmin", "D FM", x[2], 374); in ("sfm2in", "SFM2", x[3], 374); in ("cfm2", "CFM2", x[4], 374); in ("qm2in", "QM2", x[5], 374);
    }
    void reset() override { f = {}; }
    void process (int n) override
    {
        // Parameter: 0 type1, 1 f, 2 type2, 3 link, 4 sfm1, 5 cfm, 6 sfm2, 7 dfm, 8 df, 9 q, 10/11 lvl, 12/13 qm
        for (int i = 0; i < n; ++i)
            for (int c = 0; c < 2; ++c)
            {
                // Eingaenge: 0 in1, 1 f, 2 sfm1, 3 cfm1, 4 qm1, 5 in2, 6 dfm, 7 sfm2, 8 cfm2, 9 qm2
                const float common = cv (1, i) * 5.0f + (cv (3, i) + cv (8, i)) * p (5) * 5.0f;
                const float own = c == 0 ? cv (2, i) * p (4) * 5.0f : cv (7, i, cv (2, i)) * p (6) * 5.0f;
                const float delta = (c == 0 ? -0.5f : 0.5f) * (p (8) * 3.0f + cv (6, i) * p (7) * 3.0f);
                const float r = clampv (p (9) + cv (c == 0 ? 4 : 9, i) * p (12 + c), 0.0f, 1.0f);
                float lp, bp, hp;
                const float x = c == 0 ? cv (0, i) : cv (5, i, cv (0, i));
                f[(size_t) c].process (x * p (10 + c) * 1.6f, hz20 (p (1), common + own + delta), 0.6f + r * r * 40.0f, sampleRate, lp, bp, hp);
                const float t = (c == 1 && sel (3) == 1 ? p (0) : p (c == 0 ? 0 : 2)) * 2.0f;
                out (c)[i] = std::tanh (t < 1.0f ? lp + (bp - lp) * t : bp + (hp - bp) * (t - 1.0f));
            }
    }
    std::array<Svf, 2> f {};
};

// ---------------------------------------------------------------- 124: Wespen-Filter
class Wasp : public Unit
{
public:
    Wasp() : Unit ("m100_124", "124 VCF5 WASP", 1048, 0, 127)
    {
        in ("in", "AUDIO IN", 1068, 76); in ("cv1", "CV1", 1068, 143); in ("cv2", "CV2", 1068, 209); out ("bp", "BP OUT", 1068, 276); out ("lphp", "LP/HP OUT", 1068, 343);
        k ("lev", "LEV", 0.6f, 1135, 76, 48); k ("freq", "FRQ", 0.55f, 1135, 143, 48); b ("cv2a", "CV2", 0.0f, 1135, 209, 48);
        k ("res", "RES", 0.4f, 1135, 276, 48); k ("mix", "MIX LP-HP", 0.0f, 1135, 343, 48);
    }
    void reset() override { f.reset(); }
    void process (int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            const float fc = hz20 (p (1), cv (1, i) * 5.0f + cv (2, i) * p (2) * 5.0f);
            float lp, bp, hp;
            // CMOS-Stufen verzerren frueh und unsymmetrisch
            const float x = std::tanh (cv (0, i) * p (0) * 3.0f + 0.2f) - 0.197f;
            f.process (x, fc, 0.6f + p (3) * p (3) * 14.0f, sampleRate, lp, bp, hp);
            out (0)[i] = std::tanh (bp * 1.2f);
            out (1)[i] = std::tanh ((lp * (1.0f - p (4)) + hp * p (4)) * 1.2f);
        }
    }
    Svf f;
};

// ---------------------------------------------------------------- Frequenzschieber
struct Shifter
{
    std::array<float, 4> ax1 {}, ax2 {}, ay1 {}, ay2 {}, bx1 {}, bx2 {}, by1 {}, by2 {};
    float delayed = 0.0f;
    double ph = 0.0;

    void reset() { *this = {}; }
    void process (float x, double hz, double sr, float& up, float& down)
    {
        static constexpr float ca[4] = { 0.6923878f, 0.9360654323f, 0.9882295227f, 0.9987488453f };
        static constexpr float cb[4] = { 0.4021921162f, 0.8561710882f, 0.9722909546f, 0.9952884791f };
        auto chain = [] (float v, const float* c, auto& x1, auto& x2, auto& y1, auto& y2)
        {
            for (size_t k = 0; k < 4; ++k)
            {
                const float y = c[k] * c[k] * (v + y2[k]) - x2[k];
                x2[k] = x1[k]; x1[k] = v; y2[k] = y1[k]; y1[k] = y; v = y;
            }
            return v;
        };
        const float a = chain (x, ca, ax1, ax2, ay1, ay2);
        const float im = chain (x, cb, bx1, bx2, by1, by2);
        const float re = delayed;
        delayed = a;
        ph += hz / sr;
        ph -= std::floor (ph);
        const float c = std::cos (kTwoPi * (float) ph), s = std::sin (kTwoPi * (float) ph);
        up = re * c - im * s;
        down = re * c + im * s;
    }
};

class Shift126 : public Unit
{
public:
    Shift126() : Unit ("m100_126", "126 FREQ SHIFTER", 1185, 0, 131)
    {
        in ("in", "AUDIO IN", 1206, 77); out ("audio", "AUDIO OUT", 1206, 144); in ("cv", "CV1", 1206, 210); out ("mixo", "MIX OUT", 1206, 276);
        out ("down", "DOWN", 1206, 343); out ("up", "UP", 1271, 343);
        k ("lev", "LEVEL", 0.6f, 1272, 77, 48); b ("shift", "SHIFT", 0.2f, 1272, 144, 48); b ("cva", "CV", 0.0f, 1272, 210, 48); k ("mix", "MIX", 0.5f, 1272, 277, 48);
    }
    void reset() override { s.reset(); }
    void process (int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            const float x = std::tanh (cv (0, i) * p (0) * 1.6f);
            const float a = clampv (p (1) + cv (1, i) * p (2), -1.0f, 1.0f);
            float u, d;
            s.process (x, (double) (a * std::abs (a) * 5000.0f), sampleRate, u, d);
            out (0)[i] = x; out (1)[i] = d + (u - d) * p (3); out (2)[i] = d; out (3)[i] = u;
        }
    }
    Shifter s;
};

class Shift1262 : public Unit
{
public:
    Shift1262() : Unit ("m100_1262", "126-2 SHIFTER", 445, 0, 133)
    {
        k ("f1", "FREQU 1", 0.55f, 511, 68, 52); b ("f2", "FREQU 2", 0.0f, 481, 142, 36); k ("mix", "MIX", 0.5f, 543, 142, 36);
        b ("fcv", "FCV", 0.0f, 478, 192, 24); k ("squelch", "SQUELCH", 0.0f, 544, 192, 24); k ("lev", "LEVEL", 0.6f, 478, 238, 24); b ("mcv", "MIX CV", 0.0f, 544, 238, 24);
        in ("fcvin", "CV", 511, 294);
        in ("in", "AUDIO IN", 462, 332); in ("sin", "SIN", 495, 332); in ("cos", "COS", 528, 332); in ("mixcv", "MIX CV", 561, 332);
        out ("out", "AUDIO OUT", 462, 370); out ("qsin", "VCO SIN", 495, 370); out ("qcos", "VCO COS", 528, 370); out ("down", "DOWN", 561, 370);
    }
    void reset() override { s.reset(); env = 0.0f; ph = 0.0; }
    void process (int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            const float hz = clampv (std::exp2 (p (0) * 13.0f) - 1.0f + (p (1) * 50.0f) + cv (0, i) * p (3) * 1000.0f, -5000.0f, 5000.0f);
            float x = std::tanh (cv (1, i) * p (5) * 1.6f);
            env += (std::abs (x) - env) * 0.002f;
            if (env < p (4) * 0.2f) x = 0.0f;
            float u, d;
            s.process (x, (double) hz, sampleRate, u, d);
            ph += (double) hz / sampleRate;
            ph -= std::floor (ph);
            // externe Quadratur ersetzt den internen Oszillator
            if (isConnected (2) && isConnected (3))
            {
                const float re = s.delayed;
                u = re * cv (3, i) - x * cv (2, i);
                d = re * cv (3, i) + x * cv (2, i);
            }
            const float m = clampv (p (2) + cv (4, i) * p (6), 0.0f, 1.0f);
            out (0)[i] = d + (u - d) * m;
            out (1)[i] = std::sin (kTwoPi * (float) ph);
            out (2)[i] = std::cos (kTwoPi * (float) ph);
            out (3)[i] = d;
        }
    }
    Shifter s;
    float env = 0.0f;
    double ph = 0.0;
};

// ---------------------------------------------------------------- 127: drei Resonanzfilter mit je eigenem LFO
class Triple127 : public Unit
{
public:
    Triple127() : Unit ("m100_127", "127 TRIPLE RESONANCE FILTER", 1325, 0, 465)
    {
        const float x[5] = { 1422, 1490, 1556, 1623, 1690 };
        const float def[3] = { 0.35f, 0.55f, 0.72f };
        for (int r = 0; r < 3; ++r)
        {
            const float y = 75 + r * 87.0f;
            const juce::String n (r + 1);
            in (("ext" + n).toRawUTF8(), "EXT CV", 1356, y + 24); out (("vcf" + n).toRawUTF8(), "VCF", 1758, y + 24);
            k (("lfo" + n).toRawUTF8(), "LFO FRQ", 0.3f + r * 0.1f, x[0], y, 46);
            k (("amp" + n).toRawUTF8(), "CV AMPL", 0.2f, x[1], y, 46);
            k (("frq" + n).toRawUTF8(), "VCF FRQ", def[r], x[2], y, 46);
            k (("res" + n).toRawUTF8(), "RESO", 0.6f, x[3], y, 46);
            k (("lev" + n).toRawUTF8(), "LEVEL", 0.7f, x[4], y, 46);
        }
        in ("in", "AUDIO IN", 1356, 360); k ("inlvl", "IN LEVEL", 0.6f, x[0], 340, 46); k ("orig", "ORIGINAL", 0.0f, x[4], 340, 46); out ("mix", "MIX", 1758, 360);
    }
    void reset() override { f = {}; ph = {}; }
    void process (int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            const float x = cv (3, i) * p (15) * 1.6f;
            float sum = x * p (16);
            for (int r = 0; r < 3; ++r)
            {
                const int o = r * 5;
                ph[(size_t) r] += (double) (0.02f * std::pow (1000.0f, p (o))) / sampleRate;
                ph[(size_t) r] -= std::floor (ph[(size_t) r]);
                const float tri = 1.0f - 4.0f * std::abs ((float) ph[(size_t) r] - 0.5f);
                float lp, bp, hp;
                const float q = 0.7f + p (o + 3) * p (o + 3) * 40.0f;
                f[(size_t) r].process (x, hz20 (p (o + 2), cv (r, i, tri) * p (o + 1) * 4.0f), q, sampleRate, lp, bp, hp);
                const float y = std::tanh (bp * (0.3f + 1.0f / std::sqrt (q))) * p (o + 4);
                out (r)[i] = y;
                sum += y;
            }
            out (3)[i] = std::tanh (sum * 0.8f);
        }
    }
    std::array<Svf, 3> f {};
    std::array<double, 3> ph {};
};

// ---------------------------------------------------------------- 128: feste Filterbank
constexpr float kBands[15] = { 50, 75, 110, 150, 220, 350, 500, 750, 1100, 1600, 2200, 3600, 5200, 7500, 11000 };

class Bank128 : public Unit
{
public:
    Bank128() : Unit ("m100_128", "128 FIXED FILTER BANK", 2, 450, 326)
    {
        const float x[3] = { 89, 172, 256 };
        for (int j = 0; j < 15; ++j)
        {
            const float y = 525 + (j % 5) * 67.0f;
            const juce::String n ((int) kBands[j]);
            k (("b" + n).toRawUTF8(), "", 0.7f, x[j / 5], y, 48);
            text (x[j / 5] + 30, y - 26, n.toRawUTF8(), 5);
        }
        in ("in", "AUDIO IN", 22, 527); out ("out", "AUDIO OUT", 22, 793);
    }
    void reset() override { a1 = a2 = {}; }
    void process (int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            const float x = cv (0, i);
            float sum = 0.0f;
            for (size_t j = 0; j < 15; ++j)
            {
                float lp, bp, hp, lp2, bp2, hp2;
                // etwa eine halbe Oktave Bandbreite
                a1[j].process (x, kBands[j], 2.2f, sampleRate, lp, bp, hp);
                a2[j].process (bp / 2.2f, kBands[j], 2.2f, sampleRate, lp2, bp2, hp2);
                sum += bp2 / 2.2f * p ((int) j) * p ((int) j) * 2.0f;
            }
            out (0)[i] = std::tanh (sum);
        }
    }
    std::array<Svf, 15> a1 {}, a2 {};
};

// ---------------------------------------------------------------- 116: Wellenform-Prozessor
class Wave116 : public Unit
{
public:
    Wave116() : Unit ("m100_116", "116 WAVE PROC", 141, 0, 130)
    {
        in ("in", "AUDIO IN", 162, 77); in ("ccv", "CLIPPING CV", 162, 210); in ("scv", "SYMM CV", 162, 277); out ("out", "AUDIO OUT", 162, 343);
        k ("lev", "LEV", 0.5f, 225, 77, 48); k ("clip", "CLIP LEVEL", 0.6f, 225, 143, 48); b ("ccva", "CCV", 0.0f, 225, 210, 48);
        b ("scva", "SCV", 0.0f, 225, 277, 48); b ("sym", "SYM", 0.0f, 225, 343, 48);
    }
    void process (int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            const float level = clampv (p (1) + cv (1, i) * p (2), 0.02f, 1.0f);
            const float sym = clampv (p (4) + cv (2, i) * p (3), -1.0f, 1.0f);
            const float x = cv (0, i) * p (0) * 3.0f;
            out (0)[i] = clampv (x, -level * (1.0f - std::max (0.0f, sym) * 0.9f), level * (1.0f + std::min (0.0f, sym) * 0.9f));
        }
    }
};

// ---------------------------------------------------------------- 136: Verzerrer / Waveshaper
class Dist136 : public Unit
{
public:
    Dist136() : Unit ("m100_136", "136 DIS", 751, 450, 132)
    {
        in ("in", "INPUT", 775, 525); in ("extp", "EXT LEVEL +", 775, 593); in ("extm", "EXT LEVEL -", 775, 727); out ("out", "OUTPUT", 775, 793);
        k ("lev", "INPUT LEV", 0.5f, 841, 525, 46); b ("pa", "+A", 0.3f, 841, 593, 46); k ("pl", "+L", 0.5f, 841, 660, 46);
        b ("ma", "-A", 0.3f, 841, 727, 46); k ("ml", "-L", 0.5f, 841, 793, 46);
    }
    void process (int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            const float x = cv (0, i) * p (0) * 4.0f;
            const float hi = clampv (p (2) + cv (1, i), 0.0f, 1.0f), lo = -clampv (p (4) + cv (2, i), 0.0f, 1.0f);
            // jenseits der Schwelle laeuft die Kennlinie mit der Steigung A weiter (negativ = Faltung)
            float y = x;
            if (x > hi) y = hi + (x - hi) * p (1);
            else if (x < lo) y = lo + (x - lo) * p (3);
            out (0)[i] = clampv (y, -3.0f, 3.0f);
        }
    }
};

// ---------------------------------------------------------------- 137: Wellenvervielfacher
class Mult1371 : public Unit
{
public:
    Mult1371() : Unit ("m100_1371", "137-1 WAVE MULT I", 891, 450, 229)
    {
        const char* id[4] = { "multi", "fold", "symm", "harm" };
        const char* lab[4] = { "MULTIPLES", "FOLDING", "SYMMETRY", "HARMONICS" };
        const char* j[4] = { "cvm", "cvf", "cvs", "cvh" };
        for (int r = 0; r < 4; ++r)
        {
            const float y = 525 + r * 66.5f;
            in (j[r], juce::String (j[r]).toUpperCase().toRawUTF8(), 913, y);
            b ((juce::String (id[r]) + "a").toRawUTF8(), "CV", 0.0f, 978, y, 48);
            if (r == 2) b (id[r], lab[r], 0.0f, 1074, y, 48);
            else k (id[r], lab[r], r == 1 ? 0.6f : 0.3f, 1074, y, 48);
        }
        in ("in", "IN", 913, 793); k ("lev", "LEVEL", 0.6f, 978, 793, 48); out ("out", "OUT", 1076, 793);
    }
    void process (int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            auto v = [this, i] (int r) { return p (r * 2 + 1) + cv (r, i) * p (r * 2); };
            const float x = cv (4, i) * p (8) * 1.6f + clampv (v (2), -1.0f, 1.0f) * 0.5f;
            const float m = clampv (v (0), 0.0f, 1.0f), f = clampv (v (1), 0.0f, 1.0f), h = clampv (v (3), 0.0f, 1.0f);
            float y = std::sin (x * (1.0f + m * 6.0f) * kPi * 0.5f);
            y = x + (y - x) * f;
            y += h * 0.4f * std::sin (y * 3.0f * kPi);
            out (0)[i] = std::tanh (y);
        }
    }
};

class Mult1372 : public Unit
{
public:
    Mult1372() : Unit ("m100_1372", "137-2 WAVE MULT II", 1128, 450, 230)
    {
        for (int r = 0; r < 4; ++r)
        {
            const float y = 525 + r * 66.5f;
            const juce::String n (r + 1);
            in (("cv" + n).toRawUTF8(), ("CV" + n).toRawUTF8(), 1151, y);
            b (("cva" + n).toRawUTF8(), "CV", 0.0f, 1215, y, 48);
            b (("man" + n).toRawUTF8(), "MAN", -0.6f + r * 0.4f, 1311, y, 48);
            text (1263, y, ("SHIFT " + n).toRawUTF8(), 5);
        }
        in ("in", "IN", 1151, 793); k ("lev", "LEVEL", 0.6f, 1215, 793, 48); out ("out", "OUT", 1292, 793);
    }
    void process (int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            const float x = cv (4, i) * p (8) * 1.6f;
            float y = x;
            for (int r = 0; r < 4; ++r)
            {
                const float s = p (r * 2 + 1) + cv (r, i) * p (r * 2);
                y += 0.3f * std::tanh ((s - x) * 40.0f);
            }
            out (0)[i] = std::tanh (y * 0.8f);
        }
    }
};

// ---------------------------------------------------------------- 199: Federhall
class Spring199 : public Unit
{
public:
    Spring199() : Unit ("m100_199", "199 SPRING REV", 507, 0, 130)
    {
        in ("in", "AUDIO IN", 528, 144); in ("fbin", "EXT FEEDB IN", 528, 210); out ("rev", "REVERB OUT", 528, 276); out ("mix", "MIX OUT", 528, 343);
        k ("lev", "LEVEL", 0.6f, 597, 142, 48); k ("fb", "FEEDB", 0.0f, 597, 208, 48); k ("emph", "EMPH", 0.5f, 597, 275, 48); k ("mx", "MIX", 0.35f, 597, 342, 48);
    }
    void prepare (double sr) override
    {
        Module::prepare (sr);
        const float len[3] = { 0.0297f, 0.0371f, 0.0461f };
        for (int j = 0; j < 3; ++j) d[(size_t) j].prepare ((size_t) (len[j] * sr) + 8);
        reset();
    }
    void reset() override { for (auto& l : d) l.clear(); ap = {}; lpz = {}; last = 0.0f; tone.reset(); }
    void process (int n) override
    {
        if (d[0].d.empty()) prepare (sampleRate);
        for (int i = 0; i < n; ++i)
        {
            const float dry = cv (0, i);
            float x = std::tanh (dry * p (0) * 1.6f + cv (1, i, last) * p (1) * 0.9f);
            for (auto& s : ap) x = s.process (x, 2500.0f, sampleRate);   // Dispersion der Feder
            float y = 0.0f;
            for (size_t j = 0; j < 3; ++j)
            {
                const float v = d[j].read ((float) d[j].d.size() - 4.0f);
                lpz[j] += (v - lpz[j]) * 0.4f;
                d[j].write (x * 0.35f + lpz[j] * 0.82f);
                y += v;
            }
            float lp, bp, hp;
            tone.process (y * 0.7f, 2200.0f, 1.2f, sampleRate, lp, bp, hp);
            y = lp * 0.8f + bp * p (2);
            last = y;
            out (0)[i] = std::tanh (y);
            out (1)[i] = std::tanh (dry * (1.0f - p (3)) + y * p (3));
        }
    }
    std::array<Line, 3> d {};
    std::array<Allpass1, 24> ap {};
    std::array<float, 3> lpz {};
    float last = 0.0f;
    Svf tone;
};

// ---------------------------------------------------------------- 188-1: Eimerkettenspeicher
class Bbd1881 : public Unit
{
public:
    Bbd1881() : Unit ("m100_1881", "188-1 BBD", 543, 450, 229)
    {
        rot ("stages", "Stages", { "128", "256", "512", "1024", "2048", "4096" }, 3, 657, 492, 24);
        text (608, 492, "STAGES", 5);
        in ("cv1", "CV1", 567, 527); lever ("pol1", "CV1 Polarity", { "-", "0", "+" }, 2, 612, 527);
        out ("clkout", "CLK OUT", 657, 527); k ("delay", "DELAY CLOCK", 0.6f, 722, 525, 46);
        in ("cv2", "CV2", 567, 594); lever ("pol2", "CV2 Polarity", { "-", "0", "+" }, 1, 612, 594);
        in ("clkin", "EXT CLK IN", 657, 594); b ("cv2a", "CV2", 0.0f, 722, 592, 46);
        out ("cvout", "CV OUT", 567, 661); in ("in", "AUDIO IN", 657, 661); k ("lev", "LEVEL", 0.6f, 722, 659, 46);
        in ("fbin", "EXT FB IN", 567, 727); lever ("pfb", "Feedback Polarity", { "-", "0", "+" }, 2, 612, 727);
        k ("fb", "FEEDB", 0.3f, 722, 727, 46);
        out ("bbd", "BBD OUT", 567, 793); lever ("pmix", "BBD Polarity", { "-", "0", "+" }, 2, 612, 793);
        out ("mix", "MIX OUT", 657, 793); k ("mx", "MIX", 0.5f, 722, 794, 46);
    }
    void prepare (double sr) override { Module::prepare (sr); line.prepare ((size_t) (sr * 3.0) + 8); reset(); }
    void reset() override { line.clear(); ph = 0.0; held = out1 = sm = 0.0f; edge = {}; period = 100.0f; since = 0; }
    void process (int n) override
    {
        if (line.d.empty()) prepare (sampleRate);
        const float stages = (float) (128 << sel (0));
        for (int i = 0; i < n; ++i)
        {
            const float cvs = cv (0, i) * (float) (sel (1) - 1) + cv (1, i) * (float) (sel (3) - 1) * p (4);
            // Takt 1,5 kHz .. 200 kHz; CV hoeher = schnellerer Takt
            float fclk = clampv (200000.0f * std::exp2 (-p (2) * 7.0f + cvs * 4.0f), 500.0f, 600000.0f);
            ++since;
            if (isConnected (2))
            {
                if (edge.rising (cv (2, i))) { period = (float) since; since = 0; }
                fclk = (float) sampleRate / std::max (1.0f, period);
            }
            const float delay = stages / fclk * (float) sampleRate;
            const float fbv = cv (4, i, out1) * (float) (sel (6) - 1) * p (7) * 1.05f;
            const float x = std::tanh (cv (3, i) * p (5) * 1.6f + fbv);
            ph += (double) fclk / sampleRate;
            const bool tick = ph >= 1.0;
            if (tick) { ph -= std::floor (ph); held = x; }
            line.write (fclk >= (float) sampleRate ? x : held);
            const float wet = line.read (delay);
            sm += (wet - sm) * clampv (fclk * 4.0f / (float) sampleRate, 0.05f, 1.0f);
            out1 = sm;
            const float w = wet * (float) (sel (8) - 1);
            out (0)[i] = ph < 0.5 ? 1.0f : 0.0f;
            out (1)[i] = std::log2 (fclk / 17000.0f) / 4.0f;
            out (2)[i] = w;
            out (3)[i] = x * (1.0f - p (9)) + w * p (9);
        }
    }
    Line line;
    double ph = 0.0;
    float held = 0.0f, out1 = 0.0f, sm = 0.0f, period = 100.0f;
    int since = 0;
    EdgeDetector edge;
};

// ---------------------------------------------------------------- 188-2: angezapfter Eimerkettenspeicher
constexpr float kTaps[6] = { 3328, 2790, 1726, 1194, 662, 396 };

class Bbd1882 : public Unit
{
public:
    Bbd1882() : Unit ("m100_1882", "188-2 TAPPED BBD", 0, 0, 500)
    {
        const float x[7] = { 42, 108, 175, 241, 309, 375, 442 };
        for (int r = 0; r < 2; ++r)
        {
            const float y = 68 + r * 92.0f;
            const juce::String n (r + 1);
            for (int t = 0; t < 6; ++t)
                k (("l" + n + "_" + juce::String (t + 1)).toRawUTF8(), juce::String ((int) kTaps[t]).toRawUTF8(), (t + r) % 2 == 0 ? 0.6f : 0.0f, x[t], y, 48);
            k (("mix" + n).toRawUTF8(), "MIX", 0.5f, x[6], y, 48);
        }
        k ("delay", "DELAY", 0.6f, x[0], 250, 48); b ("cv2a", "CV2", 0.0f, x[1], 250, 48); out ("clkout", "CLK OUT", x[2], 254);
        k ("lev", "INPUT LEVEL", 0.6f, x[3], 250, 48); k ("fb", "FEEDBACK", 0.3f, x[4], 250, 48);
        in ("cv1", "CV1", x[0], 320); in ("cv2", "CV2", x[1], 320); in ("clkin", "CLK IN", x[2], 320); in ("in", "AUDIO IN", x[3], 320); in ("fbin", "EXT FB IN", x[4], 320);
        out ("out1", "OUTPUT 1", x[5], 320); out ("out2", "OUTPUT 2", x[6], 320);
        for (int t = 0; t < 6; ++t)
            out (("t" + juce::String (t + 1)).toRawUTF8(), juce::String ((int) kTaps[t]).toRawUTF8(), x[t], 374);
        out ("cvout", "CV OUT", x[6], 374);
    }
    void prepare (double sr) override { Module::prepare (sr); line.prepare ((size_t) (sr * 3.0) + 8); reset(); }
    void reset() override { line.clear(); ph = 0.0; held = last = period = 0.0f; edge = {}; since = 0; }
    void process (int n) override
    {
        if (line.d.empty()) prepare (sampleRate);
        for (int i = 0; i < n; ++i)
        {
            float fclk = clampv (200000.0f * std::exp2 (-p (14) * 6.0f + (cv (0, i) + cv (1, i) * p (15)) * 4.0f), 3000.0f, 600000.0f);
            ++since;
            if (isConnected (2))
            {
                if (edge.rising (cv (2, i))) { period = (float) since; since = 0; }
                fclk = (float) sampleRate / std::max (1.0f, period);
            }
            const float x = std::tanh (cv (3, i) * p (16) * 1.6f + cv (4, i, last) * p (17) * 0.95f);
            ph += (double) fclk / sampleRate;
            if (ph >= 1.0) { ph -= std::floor (ph); held = x; }
            line.write (fclk >= (float) sampleRate ? x : held);
            float m1 = 0.0f, m2 = 0.0f;
            for (int t = 0; t < 6; ++t)
            {
                const float v = line.read (kTaps[t] / fclk * (float) sampleRate);
                out (3 + t)[i] = v;
                m1 += v * p (t);
                m2 += v * p (7 + t);
                if (t == 0) last = v;
            }
            out (0)[i] = ph < 0.5 ? 1.0f : 0.0f;
            out (1)[i] = std::tanh (x * (1.0f - p (6)) + m1 * p (6) * 0.6f);
            out (2)[i] = std::tanh (x * (1.0f - p (13)) + m2 * p (13) * 0.6f);
            out (9)[i] = std::log2 (fclk / 17000.0f) / 4.0f;
        }
    }
    Line line;
    double ph = 0.0;
    float held = 0.0f, last = 0.0f, period = 0.0f;
    int since = 0;
    EdgeDetector edge;
};

// ---------------------------------------------------------------- 187-1: digitale Effekte
const char* const kFx[8] = { "DELAY", "CHORUS", "FLANGER", "RINGMOD", "BITCRUSH", "FILTER", "REVERB", "TREMOLO" };

class Dsp1871 : public Unit
{
public:
    Dsp1871() : Unit ("m100_1871", "187-1 VC DSP EFFECTS", 239, 450, 296)
    {
        a.display (X (291), Y (523), X (485), Y (575));
        rot ("effect", "Effect", { "Delay", "Chorus", "Flanger", "Ringmod", "Bitcrush", "Filter", "Reverb", "Tremolo" }, 0, 322, 603, 26, "EFFECT");
        button ("bypass", "Bypass", 388, 605, "BYPASS");
        const float x[4] = { 288, 355, 421, 486 };
        const char* lab[4] = { "PARAM 1", "PARAM 2", "MIX", "LEVEL" };
        const float def[4] = { 0.4f, 0.4f, 0.5f, 0.7f };
        for (int j = 0; j < 4; ++j)
        {
            const juce::String n (j + 1);
            k (("man" + n).toRawUTF8(), lab[j], def[j], x[j], 645, 48);
            b (("cva" + n).toRawUTF8(), "CV", 0.0f, x[j], 710, 48);
            in (("cv" + n).toRawUTF8(), ("CV" + n).toRawUTF8(), x[j], 762);
        }
        in ("in1", "IN 1", x[0], 805); in ("in2", "IN 2", x[1], 805); out ("out1", "OUT 1", x[2], 805); out ("out2", "OUT 2", x[3], 805);
    }
    juce::String displayText() const override { return kFx[clampv ((int) std::lround (getParam (0)), 0, 7)]; }
    void prepare (double sr) override { Module::prepare (sr); for (auto& l : line) l.prepare ((size_t) (sr * 1.5) + 8); reset(); }
    void reset() override { for (auto& l : line) l.clear(); ph = 0.0; hold = {}; count = 0; flt = {}; }
    void process (int n) override
    {
        if (line[0].d.empty()) prepare (sampleRate);
        const int fx = sel (0);
        const float sr = (float) sampleRate;
        for (int i = 0; i < n; ++i)
        {
            float v[4];
            for (int j = 0; j < 4; ++j) v[j] = clampv (p (2 + j * 2) + cv (j, i) * p (3 + j * 2), 0.0f, 1.0f);
            ph += (double) (fx == 3 ? 20.0f * std::pow (200.0f, v[0]) : 0.05f + v[0] * v[0] * 10.0f) / sampleRate;
            ph -= std::floor (ph);
            const float lfo = std::sin (kTwoPi * (float) ph);
            if (++count > (int) (v[0] * v[0] * 40.0f)) count = 0;
            for (int c = 0; c < 2; ++c)
            {
                const float x = c == 0 ? cv (4, i) : cv (5, i, cv (4, i));
                auto& l = line[(size_t) c];
                float y = x, feed = x;
                switch (fx)
                {
                    case 0: y = l.read ((0.01f + v[0] * v[0] * 1.4f) * sr); feed = x + y * v[1] * 0.95f; break;
                    case 1: y = l.read ((0.012f + 0.006f * v[1] * lfo * (c ? -1.0f : 1.0f)) * sr); break;
                    case 2: y = l.read ((0.0025f + 0.002f * lfo) * sr); feed = x + y * v[1] * 0.9f; break;
                    case 3: y = x * lfo; break;
                    case 4:
                    {
                        if (count == 0) hold[(size_t) c] = x;
                        const float q = std::exp2 (1.0f + (1.0f - v[1]) * 11.0f);
                        y = std::round (hold[(size_t) c] * q) / q;
                        break;
                    }
                    case 5:
                    {
                        float lp, bp, hp;
                        flt[(size_t) c].process (x, hz20 (v[0]), 0.7f + v[1] * 12.0f, sampleRate, lp, bp, hp);
                        y = std::tanh (lp);
                        break;
                    }
                    case 6:
                    {
                        const float a1 = l.read ((0.031f + c * 0.003f) * sr), a2 = l.read ((0.053f + c * 0.004f) * sr), a3 = l.read ((0.079f - c * 0.002f) * sr);
                        y = (a1 + a2 + a3) * 0.55f;
                        feed = x * 0.5f + (a1 - a2 + a3) * (0.2f + v[0] * 0.12f);
                        break;
                    }
                    default: y = x * (1.0f - v[1] * (0.5f + 0.5f * lfo)); break;
                }
                l.write (std::tanh (feed));
                const float mixed = sel (1) == 1 ? x : (x * (1.0f - v[2]) + y * v[2]) * v[3] * 1.4f;
                out (c)[i] = clampv (mixed, -3.0f, 3.0f);
            }
        }
    }
    std::array<Line, 2> line {};
    std::array<float, 2> hold {};
    std::array<Svf, 2> flt {};
    double ph = 0.0;
    int count = 0;
};
} // namespace

void registerA100Filters (std::vector<ModuleType>& list)
{
    addUnit (list, "m100_1011", "101-1 Vactrol VCF", [] { return std::make_unique<VactrolVcf>(); });
    addUnit (list, "m100_1013", "101-3 Vactrol Phaser", [] { return std::make_unique<Phaser101>(); });
    addUnit (list, "m100_1018", "101-8 Photo Phaser", [] { return std::make_unique<PhotoPhaser>(); });
    addUnit (list, "m100_1019", "101-9 Dual Vactrol", [] { return std::make_unique<DualVactrol>(); });
    addUnit (list, "m100_102", "102 Diode Low Pass", [] { return std::make_unique<DiodeVcf> (false); });
    addUnit (list, "m100_103", "103 18dB Low Pass", [] { return std::make_unique<DiodeVcf> (true); });
    addUnit (list, "m100_104", "104 Formant Filter", [] { return std::make_unique<Formant>(); });
    addUnit (list, "m100_105", "105 24dB Low Pass", [] { return std::make_unique<VcfQcv> (VcfQcv::Ssm, "m100_105", "105 VCF 24dB LP", 1263.0f, 1284.0f, 1349.0f); });
    addUnit (list, "m100_1066", "106-6 XP VCF", [] { return std::make_unique<XpVcf>(); });
    addUnit (list, "m100_107", "107 Morphing Filter", [] { return std::make_unique<MorphVcf>(); });
    addUnit (list, "m100_108", "108 VCF8", [] { return std::make_unique<Vcf108>(); });
    addUnit (list, "m100_116", "116 Waveform Processor", [] { return std::make_unique<Wave116>(); });
    addUnit (list, "m100_120", "120 VCF1 Low Pass", [] { return std::make_unique<Vcf120>(); });
    addUnit (list, "m100_121", "121 VCF2 Multimode", [] { return std::make_unique<Vcf121>(); });
    addUnit (list, "m100_1212", "121-2 VCF 12dB", [] { return std::make_unique<Vcf1212>(); });
    addUnit (list, "m100_121s", "121s Stereo VCF", [] { return std::make_unique<StereoVcf>(); });
    addUnit (list, "m100_122", "122 VCF3 Low Pass", [] { return std::make_unique<VcfQcv> (VcfQcv::Cem, "m100_122", "122 VCF3 24dB LP II", 766.0f, 789.0f, 852.0f); });
    addUnit (list, "m100_123", "123 VCF4 High Pass", [] { return std::make_unique<VcfQcv> (VcfQcv::High, "m100_123", "123 VCF4 24dB HP", 907.0f, 929.0f, 995.0f); });
    addUnit (list, "m100_124", "124 VCF5 Wasp Filter", [] { return std::make_unique<Wasp>(); });
    addUnit (list, "m100_126", "126 Frequency Shifter", [] { return std::make_unique<Shift126>(); });
    addUnit (list, "m100_1262", "126-2 Frequency Shifter", [] { return std::make_unique<Shift1262>(); });
    addUnit (list, "m100_127", "127 Triple Resonance Filter", [] { return std::make_unique<Triple127>(); });
    addUnit (list, "m100_128", "128 Fixed Filter Bank", [] { return std::make_unique<Bank128>(); });
    addUnit (list, "m100_136", "136 Distortion", [] { return std::make_unique<Dist136>(); });
    addUnit (list, "m100_1371", "137-1 Wave Multiplier I", [] { return std::make_unique<Mult1371>(); });
    addUnit (list, "m100_1372", "137-2 Wave Multiplier II", [] { return std::make_unique<Mult1372>(); });
    addUnit (list, "m100_1871", "187-1 DSP Effects", [] { return std::make_unique<Dsp1871>(); });
    addUnit (list, "m100_1881", "188-1 BBD Delay", [] { return std::make_unique<Bbd1881>(); });
    addUnit (list, "m100_1882", "188-2 Tapped BBD", [] { return std::make_unique<Bbd1882>(); });
    addUnit (list, "m100_199", "199 Spring Reverb", [] { return std::make_unique<Spring199>(); });
}
} // namespace mod
