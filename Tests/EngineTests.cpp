// Headless-Tests fuer Engine, Patch-Graph und Module.
#include "Engine/ModuleFactory.h"
#include "Engine/Patch.h"
#include "Engine/Presets.h"

#include <cmath>
#include <cstdio>
#include <functional>

using namespace mod;

static int failures = 0;
static int checks = 0;

#define CHECK(cond)                                                                      \
    do {                                                                                 \
        ++checks;                                                                        \
        if (! (cond)) { ++failures; std::printf ("  FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } \
    } while (0)

namespace
{
constexpr double kSr = 48000.0;

struct Rig
{
    Patch patch;
    std::vector<float> L, R;

    explicit Rig (double sr = kSr) { patch.prepare (sr); sampleRate = sr; }

    /** Rendert n Samples; midi-Positionen sind relativ zum Start dieses Aufrufs. */
    void render (int n, const juce::MidiBuffer* midi = nullptr)
    {
        static const juce::MidiBuffer empty;
        const size_t start = L.size();
        L.resize (start + (size_t) n);
        R.resize (start + (size_t) n);

        ProcessContext c;
        c.midi = midi != nullptr ? midi : &empty;
        c.outL = L.data() + start;
        c.outR = R.data() + start;
        c.sampleRate = sampleRate;
        patch.process (c, n);
    }

    double sampleRate = kSr;
};

/** Verdrahtet Modul-Ausgang auf einen Output ohne Soft-Clip, Level 1. */
int addCleanOutput (Patch& p, int src, const char* port)
{
    const int out = p.addModule ("output");
    p.setParam (out, "level", 1.0f);
    p.setParam (out, "softclip", 0.0f);
    p.connect (src, port, out, "l");
    return out;
}

float rms (const std::vector<float>& v, size_t from, size_t to)
{
    double s = 0.0;
    for (size_t i = from; i < to; ++i) s += (double) v[i] * v[i];
    return (float) std::sqrt (s / (double) (to - from));
}

float peak (const std::vector<float>& v)
{
    float m = 0.0f;
    for (float x : v) m = std::max (m, std::abs (x));
    return m;
}

bool allFinite (const std::vector<float>& v)
{
    for (float x : v) if (! std::isfinite (x)) return false;
    return true;
}

juce::MidiBuffer noteOn (int note, int pos = 0)
{
    juce::MidiBuffer b;
    b.addEvent (juce::MidiMessage::noteOn (1, note, (juce::uint8) 100), pos);
    return b;
}

juce::MidiBuffer noteOff (int note, int pos = 0)
{
    juce::MidiBuffer b;
    b.addEvent (juce::MidiMessage::noteOff (1, note), pos);
    return b;
}

// ---------------------------------------------------------------------------
void testVcoPitch()
{
    std::printf ("VCO pitch\n");
    Rig r;
    const int vco = r.patch.addModule ("vco");
    addCleanOutput (r.patch, vco, "saw");
    r.render (48000);

    int crossings = 0;
    for (size_t i = 1; i < r.L.size(); ++i)
        if (r.L[i - 1] < 0.0f && r.L[i] >= 0.0f) ++crossings;

    std::printf ("  C4 crossings in 1 s: %d\n", crossings);
    CHECK (crossings >= 260 && crossings <= 264);
    CHECK (peak (r.L) <= 1.1f);

    // +1 V = eine Oktave hoeher
    Rig r2;
    const int v2 = r2.patch.addModule ("vco");
    r2.patch.setParam (v2, "octave", 1.0f);
    addCleanOutput (r2.patch, v2, "saw");
    r2.render (48000);
    crossings = 0;
    for (size_t i = 1; i < r2.L.size(); ++i)
        if (r2.L[i - 1] < 0.0f && r2.L[i] >= 0.0f) ++crossings;
    CHECK (crossings >= 521 && crossings <= 526);
}

void testPatchRouting()
{
    std::printf ("Routing / VCA / disconnect\n");
    Rig r;
    const int vco = r.patch.addModule ("vco");
    const int vca = r.patch.addModule ("vca");
    r.patch.connect (vco, "saw", vca, "in");
    const int cable = r.patch.connect (vco, "saw", vca, "in");   // Duplikat -> gleiche ID
    CHECK (cable == r.patch.connect (vco, "saw", vca, "in"));
    addCleanOutput (r.patch, vca, "out");

    r.render (4800);
    CHECK (rms (r.L, 1000, 4800) > 0.3f);

    r.patch.setParam (vca, "gain", 0.0f);
    r.render (4800);
    CHECK (rms (r.L, 4800 + 2000, 9600) < 0.001f);

    r.patch.setParam (vca, "gain", 1.0f);
    r.patch.disconnect (cable);
    r.render (4800);
    CHECK (rms (r.L, 9600 + 100, 14400) < 0.001f);

    // Ungueltige Verbindungen
    CHECK (r.patch.connect (vco, "gibtsnicht", vca, "in") < 0);
    CHECK (r.patch.connect (999, "saw", vca, "in") < 0);
    CHECK (r.patch.addModule ("gibtsnicht") < 0);
}

void testMultipleCablesSum()
{
    std::printf ("Summing cables\n");
    Rig r;
    const int a = r.patch.addModule ("atten");
    r.patch.setParam (a, "off1", 0.25f);
    r.patch.setParam (a, "off2", 0.5f);
    const int out = r.patch.addModule ("output");
    r.patch.setParam (out, "level", 1.0f);
    r.patch.setParam (out, "softclip", 0.0f);
    r.patch.connect (a, "out1", out, "l");
    r.patch.connect (a, "out2", out, "l");
    r.render (2048);
    CHECK (std::abs (r.L.back() - 0.75f) < 0.01f);
    CHECK (std::abs (r.R.back() - 0.75f) < 0.01f);   // R ist auf L normalisiert
}

void testMidi()
{
    std::printf ("MIDI -> CV\n");
    Rig r;
    const int midi = r.patch.addModule ("midi");
    addCleanOutput (r.patch, midi, "pitch");
    const int gateOut = addCleanOutput (r.patch, midi, "gate");
    (void) gateOut;

    r.render (256);
    CHECK (std::abs (r.L.back()) < 0.001f);

    auto on = noteOn (69, 10);
    r.render (256, &on);
    // Pitch (A4 = +0.75 V) + Gate (1.0) werden im Output addiert
    CHECK (std::abs (r.L.back() - 1.75f) < 0.01f);

    auto off = noteOff (69, 5);
    r.render (256, &off);
    CHECK (std::abs (r.L.back() - 0.75f) < 0.01f);   // Pitch bleibt stehen, Gate faellt
}

void testAdsr()
{
    std::printf ("ADSR\n");
    Rig r;
    const int midi = r.patch.addModule ("midi");
    const int env = r.patch.addModule ("adsr");
    r.patch.setParam (env, "attack", 0.01f);
    r.patch.setParam (env, "decay", 0.1f);
    r.patch.setParam (env, "sustain", 0.5f);
    r.patch.setParam (env, "release", 0.2f);
    r.patch.connect (midi, "gate", env, "gate");
    addCleanOutput (r.patch, env, "env");

    auto on = noteOn (60);
    r.render (64, &on);
    r.render (48000);
    CHECK (std::abs (r.L.back() - 0.5f) < 0.02f);

    auto off = noteOff (60);
    r.render (64, &off);
    r.render (48000);
    CHECK (r.L.back() < 0.001f);
    CHECK (peak (r.L) <= 1.001f);
}

void testFilter()
{
    std::printf ("VCF lowpass\n");
    auto level = [] (float cutoff)
    {
        Rig r;
        const int vco = r.patch.addModule ("vco");
        r.patch.setParam (vco, "octave", 3.0f);
        const int vcf = r.patch.addModule ("vcf");
        r.patch.setParam (vcf, "cutoff", cutoff);
        r.patch.setParam (vcf, "res", 0.0f);
        r.patch.connect (vco, "sine", vcf, "in");
        addCleanOutput (r.patch, vcf, "lp");
        r.render (24000);
        return rms (r.L, 12000, 24000);
    };

    const float open = level (18000.0f);
    const float closed = level (200.0f);
    std::printf ("  open %.3f closed %.4f\n", open, closed);
    CHECK (open > 0.6f);
    CHECK (closed < open * 0.05f);
}

void testDelay()
{
    std::printf ("Delay timing\n");
    Rig r;
    const int midi = r.patch.addModule ("midi");
    const int dly = r.patch.addModule ("delay");
    r.patch.setParam (dly, "time", 100.0f);
    r.patch.setParam (dly, "feedback", 0.0f);
    r.patch.setParam (dly, "mix", 1.0f);
    r.patch.connect (midi, "gate", dly, "in");
    addCleanOutput (r.patch, dly, "out");

    auto on = noteOn (60, 1000);
    r.render (12000, &on);

    CHECK (std::abs (r.L[5790]) < 1e-4f);
    CHECK (r.L[5815] > 0.7f);
}

void testSequencer()
{
    std::printf ("Clock + Sequencer\n");
    Rig r;
    const int clk = r.patch.addModule ("clock");
    r.patch.setParam (clk, "sync", 0.0f);
    r.patch.setParam (clk, "bpm", 120.0f);
    r.patch.setParam (clk, "div", 2.0f);   // 1/4 -> 2 Hz
    const int seq = r.patch.addModule ("sequencer");
    r.patch.connect (clk, "clock", seq, "clock");
    addCleanOutput (r.patch, seq, "pitch");

    r.render (48000 * 2);

    // Mehrere unterschiedliche Tonhoehen muessen aufgetreten sein (default pattern 0,3,7,12,...)
    bool sawLow = false, sawHigh = false;
    for (float v : r.L)
    {
        if (std::abs (v - 0.0f) < 0.01f) sawLow = true;
        if (std::abs (v - 1.0f) < 0.01f) sawHigh = true;
    }
    CHECK (sawLow);
    CHECK (sawHigh);
}

void testFeedbackCycle()
{
    std::printf ("Feedback cycle\n");
    Rig r;
    const int vco = r.patch.addModule ("vco");
    const int mix = r.patch.addModule ("mixer");
    const int vca = r.patch.addModule ("vca");
    r.patch.connect (vco, "saw", mix, "in1");
    r.patch.connect (mix, "out", vca, "in");
    r.patch.connect (vca, "out", mix, "in2");   // Rueckkopplung
    addCleanOutput (r.patch, vca, "out");
    r.render (48000);
    CHECK (allFinite (r.L));
    CHECK (peak (r.L) > 0.1f);
}

void testSerialization()
{
    std::printf ("Serialisierung\n");
    for (auto& preset : factoryPresets())
    {
        Patch a;
        a.prepare (kSr);
        preset.build (a);
        const auto json = a.toJson();

        Patch b;
        b.prepare (kSr);
        CHECK (b.fromJson (json));
        CHECK (b.toJson() == json);
        CHECK (b.getModules().size() == a.getModules().size());
        CHECK (b.getCables().size() == a.getCables().size());
    }

    Patch c;
    CHECK (! c.fromJson ("das ist kein json"));
    CHECK (! c.fromJson ("{\"foo\":1}"));
}

void testPresetsRender()
{
    std::printf ("Factory presets\n");
    for (auto& preset : factoryPresets())
    {
        Rig r;
        preset.build (r.patch);
        auto on = noteOn (57);
        r.render (4800, &on);
        r.render (48000 * 2);

        const bool finite = allFinite (r.L) && allFinite (r.R);
        const float pk = peak (r.L);
        std::printf ("  %-24s peak %.3f\n", preset.name.toRawUTF8(), pk);
        CHECK (finite);
        CHECK (pk < 4.0f);

        const bool needsAudio = preset.name != "Empty (Output only)" && preset.name != "Audio FX Chain";
        if (needsAudio)
            CHECK (pk > 0.01f);
    }
}

void testAllModulesRobust()
{
    std::printf ("Alle Module: Rauschen auf allen Eingaengen, Extremparameter, mehrere Samplerates\n");

    for (double sr : { 44100.0, 96000.0 })
    {
        for (auto& type : moduleTypes())
        {
            for (int mode = 0; mode < 3; ++mode)
            {
                Patch p;
                p.prepare (sr);
                const int noise = p.addModule ("noise");
                const int lfo = p.addModule ("lfo");
                p.setParam (lfo, "rate", 40.0f);
                const int id = p.addModule (type.id);
                auto* m = p.getModule (id);

                for (int i = 0; i < (int) m->inputs().size(); ++i)
                    p.connect (noise, (i % 2) ? "pink" : "white", id, m->inputs()[(size_t) i].id);
                if (! m->inputs().empty())
                    p.connect (lfo, "square", id, m->inputs()[0].id);

                // mode 0: Defaults, 1: alle Parameter min, 2: alle Parameter max
                if (mode > 0)
                    for (int k = 0; k < m->numParams(); ++k)
                        m->setParam (k, mode == 1 ? m->paramInfo (k).min : m->paramInfo (k).max);

                bool ok = true;
                for (int block = 0; block < 400 && ok; ++block)
                {
                    juce::MidiBuffer mb;
                    if (block == 5) mb.addEvent (juce::MidiMessage::noteOn (1, 64, (juce::uint8) 120), 3);
                    if (block == 200) mb.addEvent (juce::MidiMessage::noteOff (1, 64), 3);

                    std::array<float, kBlock> l {}, rr {};
                    ProcessContext c;
                    c.midi = &mb;
                    c.outL = l.data();
                    c.outR = rr.data();
                    c.sampleRate = sr;
                    p.process (c, kBlock);

                    for (int o = 0; o < (int) m->outputs().size(); ++o)
                        for (float v : m->getOutputBuffer (o))
                            if (! std::isfinite (v) || std::abs (v) > 1000.0f) ok = false;
                    for (float v : l) if (! std::isfinite (v)) ok = false;
                }

                if (! ok)
                    std::printf ("  unstable: %s (mode %d, sr %.0f)\n", type.id.toRawUTF8(), mode, sr);
                CHECK (ok);
            }
        }
    }
}

void testOddBlockSizes()
{
    std::printf ("Ungerade Blockgroessen\n");
    Rig r;
    r.patch.clear();
    factoryPresets()[1].build (r.patch);

    for (int n : { 1, 7, 63, 64, 65, 129, 500, 1000 })
    {
        auto on = noteOn (60, 0);
        r.render (n, &on);
    }
    CHECK (allFinite (r.L));
}

void testRemoveModule()
{
    std::printf ("Modul entfernen\n");
    Rig r;
    const int vco = r.patch.addModule ("vco");
    const int vca = r.patch.addModule ("vca");
    r.patch.connect (vco, "saw", vca, "in");
    addCleanOutput (r.patch, vca, "out");
    CHECK (r.patch.getCables().size() == 2);
    r.patch.removeModule (vca);
    CHECK (r.patch.getCables().empty());
    r.render (1024);
    CHECK (allFinite (r.L));
}
} // namespace

int main()
{
    testVcoPitch();
    testPatchRouting();
    testMultipleCablesSum();
    testMidi();
    testAdsr();
    testFilter();
    testDelay();
    testSequencer();
    testFeedbackCycle();
    testSerialization();
    testPresetsRender();
    testAllModulesRobust();
    testOddBlockSizes();
    testRemoveModule();

    std::printf ("\n%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
