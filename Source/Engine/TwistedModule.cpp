/*
    Digitaler Doppeloszillator mit Wellenform-Tabellen ("Twisted Waveform Generator", Typ 259e).
    Aufbau nach der oeffentlichen Beschreibung; die Tabellen sind eigene Naeherungen,
    Grafik und DSP sind selbst erstellt.
*/
#include "ModuleFactory.h"
#include "DspBlocks.h"
#include "PanelHelpers.h"
#include "PlayBlocks.h"

#include <array>
#include <vector>

namespace mod
{
namespace
{
using namespace blocks;
using panels::Abs;

constexpr uint32_t kBlue = 0xff1c6fb4, kSkirt = 0xff17181c, kInk = 0xff2c3a78, kGrey = 0xff7d7e84, kTeal = 0xff2fa57c,
                   kAmber = 0xffe08a18, kGreen = 0xff1f9a58, kRed = 0xffc0203a;
constexpr int kSize = 512, kBankSize = 4096;

class Twisted259e : public Module
{
public:
    enum P { Remote, Sync, Index, IdxAmt, ModType, TimbreG, TimbreR, Morph, MorphAmt, Warp, WarpAmt,
             Range, Shape, MKey, PKey, MPitch, MSkew, MCvAmt, PPitch, PSkew, PCvAmt };
    enum In { IIdx, IMorph, IWarp, IMFm, IMCv, IPFm, IPCv };
    enum Out { OModCv, OMod, OPriA, OPriB };

    Twisted259e() : Module ("x_259e")
    {
        addInput ("idx", "Index CV"); addInput ("morph", "Morph CV"); addInput ("warp", "Warp CV");
        addInput ("mfm", "Mod FM"); addInput ("mcv", "Mod CV (1V/Oct)"); addInput ("pfm", "FM"); addInput ("pcv", "CV (1V/Oct)");
        addOutput ("modcv", "Mod CV"); addOutput ("mod", "Mod Osc"); addOutput ("outa", "Principal"); addOutput ("outb", "Principal 2");

        const juce::StringArray tables { "1", "2", "3", "4", "5", "Memory a", "Memory b", "Memory c" };
        sw ("remote", "Remote Enable", { "Off", "On" }, 0);
        sw ("sync", "Mod Osc Sync", { "Off", "MIDI Note On", "Hard", "Soft" }, 0);
        kn ("index", "Mod Index", 0.0f, 1.0f, 0.2f); kn ("idxamt", "Index CV Amount", -1.0f, 1.0f, 0.0f);
        sw ("modtype", "Mod Type", { "Off", "Morph", "Warp", "Morph + Warp", "Pitch", "Morph + Pitch", "Warp + Pitch", "All" }, 2);
        sw ("tableg", "Timbre Green", tables, 0); sw ("tabler", "Timbre Red", tables, 2);
        kn ("morph", "Morph", 0.0f, 1.0f, 0.3f); kn ("morphamt", "Morph CV Amount", -1.0f, 1.0f, 0.0f);
        kn ("warp", "Warp", 0.0f, 1.0f, 0.6f); kn ("warpamt", "Warp CV Amount", -1.0f, 1.0f, 0.0f);
        sw ("range", "Mod Range", { "Low", "High", "Pitch Track" }, 1);
        sw ("shape", "Mod Shape", { "Saw", "Square", "Triangle" }, 2);
        sw ("mkey", "Mod Keyboard", { "Off", "On" }, 0); sw ("pkey", "Principal Keyboard", { "Off", "On" }, 1);
        // Tonhoehe in Oktaven ueber 27,5 Hz: so liegen die Skalenwerte gleichmaessig
        kn ("mpitch", "Mod Pitch (Oct)", 0.0f, 8.0f, 2.0f); kn ("mskew", "Mod FM / Mem Skew", 0.0f, 1.0f, 0.0f);
        kn ("mcvamt", "Mod CV Amount", -1.0f, 1.0f, 1.0f);
        kn ("ppitch", "Principal Pitch (Oct)", 0.0f, 8.0f, 3.25f); kn ("pskew", "FM / Mem Skew", 0.0f, 1.0f, 0.0f);
        kn ("pcvamt", "CV Amount", -1.0f, 1.0f, 1.0f);

        buildTables();
        buildPanel();
    }

    const PanelLayout* customPanel() const override { return &panel; }

    int panelState (const juce::String& key) const override
    {
        const int type = sel (ModType);
        if (key == "@morph") return (type & 1) != 0;
        if (key == "@warp")  return (type & 2) != 0;
        if (key == "@pitch") return (type & 4) != 0;
        if (key == "@memg")  return sel (TimbreG) >= 5;
        if (key == "@memr")  return sel (TimbreR) >= 5;
        return -1;
    }

    void reset() override
    {
        mo.reset(); po.reset(); midi.reset(); gateWas = false;
        dcX = dcY = 0.0f;
    }

    void process (int n) override
    {
        std::array<MidiEv, 64> events;
        const int numEv = collectMidi (ctx, n, events);
        int ev = 0;
        const bool remote = sel (Remote) == 1;
        const int sync = sel (Sync), type = sel (ModType), range = sel (Range), shape = sel (Shape);
        const int tg = sel (TimbreG), tr = sel (TimbreR);
        const float mBase = 27.5f * std::exp2 (p (MPitch)), pBase = 27.5f * std::exp2 (p (PPitch));

        for (int i = 0; i < n; ++i)
        {
            while (ev < numEv && events[(size_t) ev].pos <= i) midi.handle (events[(size_t) ev++]);
            const float kb = remote ? ((float) midi.note - 60.0f) / 12.0f + midi.bend / 6.0f : 0.0f;
            const bool newNote = remote && midi.gate && ! gateWas;
            gateWas = midi.gate;

            // Im Speicherbereich verschiebt der FM-Regler den Ausschnitt statt die Tonhoehe zu modulieren
            const bool memG = tg >= 5, memR = tr >= 5;
            float fp = pBase * std::exp2 (in (IPCv)[i] * p (PCvAmt) + (sel (PKey) == 1 ? kb : 0.0f));
            if (! memR) fp += in (IPFm)[i] * p (PSkew) * 2000.0f;

            float fm = mBase * std::exp2 (in (IMCv)[i] * p (MCvAmt) + (sel (MKey) == 1 ? kb : 0.0f));
            if (range == 0) fm /= 110.0f;                 // 0,25 .. 64 Hz
            if (range == 2) fm = fp * mBase / 440.0f;     // folgt dem Hauptoszillator, Versatz 0 bei 440 Hz
            if (! memG) fm += in (IMFm)[i] * p (MSkew) * 2000.0f;
            fm = std::max (0.0f, fm);

            if (sync == 3 && fm > 0.01f && fp > 0.01f)    // weich: auf ganzzahliges Verhaeltnis ziehen
                fm = fm < fp ? fp / std::max (1.0f, std::round (fp / fm)) : fp * std::max (1.0f, std::round (fm / fp));

            const bool hard = (sync == 2 && po.wrapped) || (sync == 1 && newNote);
            float ms, mt, mw, mq;
            mo.tick (fm, sampleRate, 0.5f, hard, ms, mt, mw, mq);
            const float modSig = shape == 0 ? mw : shape == 1 ? mq : mt;
            out (OModCv)[i] = modSig * 0.5f + 0.5f;
            out (OMod)[i] = modSig;

            const float idx = clampv (p (Index) + in (IIdx)[i] * p (IdxAmt), 0.0f, 1.0f);
            if ((type & 4) != 0) fp *= std::exp2 (modSig * idx * 2.0f);

            float s, t, w, q;
            po.tick (std::max (0.0f, fp), sampleRate, 0.5f, false, s, t, w, q);

            float morph = p (Morph) + in (IMorph)[i] * p (MorphAmt);
            if ((type & 1) != 0) morph += modSig * idx * 0.5f;
            morph = clampv (morph, 0.0f, 1.0f);

            float drive = clampv (p (Warp) + in (IWarp)[i] * p (WarpAmt), 0.0f, 1.0f);
            drive = 0.05f + 0.95f * drive;
            if ((type & 2) != 0) drive *= 1.0f - idx * (0.5f - 0.5f * modSig);
            const float x = s * drive;

            const float a = lookup (tg, x, p (MSkew) + (memG ? in (IMFm)[i] * 0.5f : 0.0f));
            const float b = lookup (tr, x, p (PSkew) + (memR ? in (IPFm)[i] * 0.5f : 0.0f));
            const float mix = a + (b - a) * morph;

            dcY = mix - dcX + 0.995f * dcY;
            dcX = mix;
            out (OPriA)[i] = dcY;
            out (OPriB)[i] = dcY;
        }
    }

private:
    int sel (int i) const { return (int) std::lround (p (i)); }
    void kn (const char* id, const char* name, float lo, float hi, float def) { addParam (ParamInfo::knob (id, name, lo, hi, def)); }
    void sw (const char* id, const char* name, juce::StringArray items, int def) { addParam (ParamInfo::choice (id, name, items, def)); }

    /** x in -1..1 durch Tabelle t; skew 0..1 verschiebt den Ausschnitt der Speicherbaenke. */
    float lookup (int t, float x, float skew) const
    {
        const float unit = clampv (x * 0.5f + 0.5f, 0.0f, 1.0f);
        const float* data;
        float pos;
        if (t < 5)
        {
            data = tables[(size_t) t].data();
            pos = unit * (float) (kSize - 1);
        }
        else
        {
            data = banks[(size_t) (t - 5)].data();
            pos = clampv (skew, 0.0f, 1.0f) * (float) (kBankSize - kSize) + unit * (float) (kSize - 1);
        }
        const int i = (int) pos;
        const int j = std::min (i + 1, (t < 5 ? kSize : kBankSize) - 1);
        return data[i] + (pos - (float) i) * (data[j] - data[i]);
    }

    void buildTables()
    {
        for (int i = 0; i < kSize; ++i)
        {
            const float x = 2.0f * (float) i / (float) (kSize - 1) - 1.0f;
            const float h = x * 1.5707963f;
            tables[0][(size_t) i] = std::sin (h) * 0.7f + 0.3f * std::sin (3.0f * h);
            tables[1][(size_t) i] = std::tanh (x * 6.0f) * (1.0f - 0.35f * std::abs (x));
            tables[2][(size_t) i] = std::sin (x * 10.9955743f);
            tables[3][(size_t) i] = 0.5f * (4.0f * x * x * x - 3.0f * x)
                                  + 0.5f * (16.0f * x * x * x * x * x - 20.0f * x * x * x + 5.0f * x);
            tables[4][(size_t) i] = std::round (std::sin (x * 4.7123890f) * 3.0f) / 3.0f;
        }
        // Speicherbaenke: feste Zufallsfolgen mit Rauschen, Stufen und Pausen
        for (int b = 0; b < 3; ++b)
        {
            uint32_t r = 0x2590u + 7919u * (uint32_t) b;
            auto next = [&r] { r = r * 1664525u + 1013904223u; return r >> 8; };
            int at = 0;
            while (at < kBankSize)
            {
                const int len = 16 + (int) (next() % 112u);
                const int kind = (int) (next() % 4u);
                const int hold = 1 + (int) (next() % 12u);
                float v = 0.0f;
                for (int k = 0; k < len && at < kBankSize; ++k, ++at)
                {
                    if (kind != 0 && k % hold == 0) v = (float) (next() & 0xffffu) / 32767.5f - 1.0f;
                    banks[(size_t) b][(size_t) at] = kind == 0 ? 0.0f : kind == 3 ? v * 0.3f : v;
                }
            }
        }
    }

    // Koordinaten: Bildpunkte der vierfach vergroesserten Vorlage (992 x 1652)
    static int X (float x) { return (int) std::lround (x * 450.0f / 992.0f); }
    static int Y (float y) { return (int) std::lround (y * 0.46f); }
    static int D (float d) { return (int) std::lround (d * 0.46f); }

    void buildPanel()
    {
        Abs a (panel, 15, 2);
        panel.dials = 2;
        panel.ink = kInk;
        panel.inkDim = kInk;

        auto text = [&a] (float x, float y, const char* s, int size = 6) { a.text (X (x), Y (y), s, size); };
        auto knob = [&a] (const char* id, float x, float y, float d) { a.knob (id, X (x), Y (y), D (d), kBlue, kSkirt); };
        auto button = [&a] (const char* id, float x, float y, float d, uint32_t cap, int style)
        {
            const int size = D (d);
            a.add (Abs::K::Param, id, X (x) / 2 - size / 4 - 1, Y (y) / 2 - size / 4 - 1, size / 2 + 2, size / 2 + 2, style, cap);
        };
        auto led = [&a] (float x, float y, uint32_t colour, const char* param, int value) { a.dot (X (x), Y (y), D (30), colour, param, value); };
        auto hline = [&a] (float x0, float x1, float y) { a.hline (X (x0), X (x1), Y (y)); };
        auto vline = [&a] (float x, float y0, float y1) { a.vline (X (x), Y (y0), Y (y1)); };

        hline (0, 992, 64); hline (0, 992, 205); hline (0, 438, 345); hline (0, 438, 693); hline (0, 992, 835); hline (0, 992, 1585);
        vline (730, 64, 205); vline (438, 205, 835); vline (553, 835, 1585);

        text (496, 32, "TWISTED WAVEFORM GENERATOR  259e", 7);
        a.out ("modcv", X (88), Y (135)); a.out ("mod", X (222), Y (135)); a.out ("outa", X (515), Y (135)); a.out ("outb", X (645), Y (135));
        text (350, 92, "mod"); text (366, 135, "OUTS", 7); text (368, 176, "principal");
        text (800, 92, "remote"); text (800, 178, "enable");
        button ("remote", 918, 135, 90, kGrey, 6); led (812, 135, kAmber, "remote", 1);

        text (68, 238, "MIDI"); led (138, 240, kAmber, "sync", 1); text (232, 238, "note on");
        text (74, 274, "prin"); led (174, 276, kAmber, "sync", 2); text (238, 276, "hard");
        text (76, 312, "SYNC"); led (208, 312, kAmber, "sync", 3); text (270, 312, "soft");
        button ("sync", 363, 278, 90, kGrey, 10);

        text (274, 376, "MODULATION"); text (316, 414, "INDEX");
        a.in ("idx", X (90), Y (432)); knob ("idxamt", 90, 595, 122); knob ("index", 292, 565, 165);

        text (58, 748, "MOD"); text (84, 780, "TYPE");
        led (140, 730, kAmber, "@morph", 1); text (232, 726, "morph");
        led (175, 766, kAmber, "@warp", 1); text (252, 764, "warp");
        led (210, 802, kAmber, "@pitch", 1); text (274, 798, "ptch");
        button ("modtype", 363, 765, 90, kGrey, 10);

        // Tabellen: je Zeile links gruen, rechts rot
        const char* names[8] = { "1", "2", "3", "4", "5", "a", "b", "c" };
        const float ry[8] = { 587, 540, 492, 445, 397, 349, 300, 253 };
        for (int i = 0; i < 8; ++i)
        {
            led (474, ry[i], kGreen, "tableg", i); led (508, ry[i], kRed, "tabler", i);
            text (536, ry[i], names[i]);
        }
        text (622, 228, "memory", 5); text (612, 256, "bank", 5);
        a.dot (X (474), Y (646), D (30), kGreen); a.dot (X (530), Y (646), D (30), kRed);
        button ("tableg", 474, 732, 62, kGrey, 10); button ("tabler", 556, 732, 62, kGrey, 10);
        text (520, 803, "TIMBRE");

        knob ("morph", 697, 395, 165); a.in ("morph", X (895), Y (285)); knob ("morphamt", 897, 440, 122); text (697, 523, "morph", 7);
        knob ("warp", 697, 680, 165); a.in ("warp", X (895), Y (582)); knob ("warpamt", 897, 740, 122); text (697, 804, "warp", 7);

        text (128, 860, "MODULATION"); text (62, 896, "OSC");
        text (648, 860, "PRINCIPAL"); text (616, 896, "OSC");
        button ("mkey", 375, 885, 62, kSkirt, 6); button ("pkey", 918, 885, 62, kSkirt, 6);
        knob ("mpitch", 208, 1085, 220); knob ("ppitch", 765, 1085, 220);

        led (482, 872, kGreen, "range", 2); text (482, 909, "pitch", 5); text (482, 936, "track", 5);
        led (482, 977, kGreen, "range", 1); text (482, 1014, "high", 5);
        led (482, 1060, kGreen, "range", 0); text (482, 1096, "low", 5);
        button ("range", 482, 1170, 90, kTeal, 10); text (482, 1240, "RANGE");

        led (447, 1300, kAmber, "shape", 0); led (447, 1347, kAmber, "shape", 1); led (447, 1394, kAmber, "shape", 2);
        a.poly ({ X (478), Y (1314), X (478), Y (1288), X (503), Y (1314), X (503), Y (1288), X (528), Y (1314) });
        a.poly ({ X (478), Y (1360), X (478), Y (1334), X (495), Y (1334), X (495), Y (1360), X (512), Y (1360), X (512), Y (1334), X (528), Y (1334) });
        a.poly ({ X (478), Y (1408), X (491), Y (1382), X (503), Y (1408), X (516), Y (1382), X (528), Y (1408) });
        button ("shape", 482, 1480, 90, kGrey, 10); text (482, 1550, "SHAPE");

        text (62, 1254, "mem"); led (128, 1253, kGreen, "@memg", 1); text (196, 1254, "skew");
        text (628, 1254, "mem"); led (695, 1253, kRed, "@memr", 1); text (763, 1254, "skew");
        knob ("mskew", 120, 1362, 115); knob ("mcvamt", 325, 1362, 115);
        knob ("pskew", 695, 1362, 115); knob ("pcvamt", 895, 1362, 115);
        a.in ("mfm", X (128), Y (1515)); a.in ("mcv", X (325), Y (1515)); a.in ("pfm", X (695), Y (1515)); a.in ("pcv", X (895), Y (1515));
        text (42, 1498, "fm"); text (42, 1535, "in"); text (238, 1498, "cv"); text (242, 1535, "in");
        text (606, 1498, "fm"); text (606, 1535, "in"); text (806, 1498, "cv"); text (810, 1535, "in");
    }

    PanelLayout panel;
    std::array<std::array<float, kSize>, 5> tables {};
    std::array<std::array<float, kBankSize>, 3> banks {};
    Vco mo, po;
    MonoMidi midi;
    float dcX = 0.0f, dcY = 0.0f;
    bool gateWas = false;
};
} // namespace

void registerTwistedModule (std::vector<ModuleType>& list)
{
    list.push_back ({ "x_259e", "Twisted Waveform 259e", "West Coast", [] { return std::unique_ptr<Module> (new Twisted259e()); } });
}
} // namespace mod
