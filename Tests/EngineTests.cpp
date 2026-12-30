// Headless-Tests fuer Engine, Patch-Graph und Module.
#include "Engine/History.h"
#include "Engine/AnalogWaves.h"
#include "Engine/Dsp.h"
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
        c.bpm = bpm;
        c.hostPlaying = playing;
        c.hostHasPosition = playing;
        c.ppq = ppq;
        patch.process (c, n);
        if (playing) ppq += (double) n * bpm / (60.0 * sampleRate);
    }

    double sampleRate = kSr;
    bool playing = false;
    double bpm = 120.0, ppq = 0.0;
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

void testNoInput()
{
    std::printf ("No-Input-Mixing\n");
    // Schleife ohne jede Quelle: muss aus dem Grundrauschen anschwingen und begrenzt bleiben
    Rig r;
    const int amp = r.patch.addModule ("x_pro_arena");
    r.patch.connect (amp, "outl", amp, "in");
    const int out = r.patch.addModule ("output");
    r.patch.connect (amp, "outl", out, "l");
    r.patch.setParam (out, "level", 1.5f);
    r.patch.setParam (out, "softclip", 0.0f);
    r.patch.setParam (amp, "amptype", 3.0f);
    r.patch.setParam (amp, "ampamt", 1.0f);
    CHECK (r.patch.hasFeedback());
    r.render (96000);
    CHECK (allFinite (r.L));
    CHECK (peak (r.L) > 0.05f);
    CHECK (peak (r.L) <= 0.9f);
    CHECK (r.patch.getModule (amp)->getFaults() == 0);
    r.patch.disconnect (r.patch.getCables().front().id);
    CHECK (! r.patch.hasFeedback());

    // Delay bei hoher Abtastrate mit Modulation: frueher Zugriff hinter den Puffer
    Patch p;
    p.prepare (192000.0);
    const int noise = p.addModule ("noise");
    const int dly = p.addModule ("delay");
    p.connect (noise, "white", dly, "in");
    p.connect (noise, "white", dly, "time");
    p.setParam (dly, "time", 1.0f);
    std::vector<float> l (512), rr (512);
    for (int b = 0; b < 2000; ++b)
    {
        ProcessContext c;
        c.outL = l.data(); c.outR = rr.data();
        c.sampleRate = 192000.0;
        CHECK (p.process (c, 512));
    }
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

        const bool needsAudio = preset.name != "Empty (Output only)" && preset.name != "Audio FX Chain"
                             && preset.name != "Effekt: Audio durchschleifen";   // ohne Eingang still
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

float lastOut (Rig& r, int moduleId, const char* port)
{
    auto* m = r.patch.getModule (moduleId);
    return m->getOutputBuffer (m->findOutput (port))[kBlock - 1];
}

int countRising (Rig& r, int moduleId, const char* port, int totalSamples)
{
    // Rendert in Chunks und zaehlt steigende Flanken des Ausgangs (erstes Sample jedes Chunks genuegt nicht,
    // daher jeweils 64 Samples und Pruefung des ganzen Puffers).
    int count = 0;
    bool prev = false;
    auto* m = r.patch.getModule (moduleId);
    const int idx = m->findOutput (port);
    for (int done = 0; done < totalSamples; done += kBlock)
    {
        r.render (kBlock);
        for (float v : m->getOutputBuffer (idx))
        {
            const bool now = v > 0.5f;
            if (now && ! prev) ++count;
            prev = now;
        }
    }
    return count;
}

void testWestCoast()
{
    std::printf ("West Coast modules\n");
    {   // Complex Osc: Hauptoszillator bei C4, Complex-Ausgang beschraenkt
        Rig r;
        const int co = r.patch.addModule ("wc_complex");
        addCleanOutput (r.patch, co, "principal");
        r.render (48000);
        int crossings = 0;
        for (size_t i = 1; i < r.L.size(); ++i)
            if (r.L[i - 1] < 0.0f && r.L[i] >= 0.0f) ++crossings;
        std::printf ("  principal crossings in 1 s: %d\n", crossings);
        CHECK (crossings >= 260 && crossings <= 264);

        Rig r2;
        const int c2 = r2.patch.addModule ("wc_complex");
        r2.patch.setParam (c2, "timbre", 1.0f);
        r2.patch.setParam (c2, "fmamt", 0.5f);
        addCleanOutput (r2.patch, c2, "complex");
        r2.render (24000);
        CHECK (allFinite (r2.L));
        CHECK (peak (r2.L) <= 1.0001f && peak (r2.L) > 0.5f);
    }
    {   // Lowpass Gate: ohne CV zu, mit Level offen
        Rig r;
        const int vco = r.patch.addModule ("vco");
        const int g = r.patch.addModule ("wc_lpg");
        r.patch.setParam (g, "decay", 0.1f);
        r.patch.connect (vco, "saw", g, "in");
        addCleanOutput (r.patch, g, "out");
        r.render (9600);
        const float closed = rms (r.L, 4800, 9600);
        CHECK (closed < 0.02f);

        Rig r2;
        const int v2 = r2.patch.addModule ("vco");
        const int g2 = r2.patch.addModule ("wc_lpg");
        r2.patch.setParam (g2, "decay", 0.1f);
        r2.patch.setParam (g2, "level", 1.0f);
        r2.patch.connect (v2, "saw", g2, "in");
        addCleanOutput (r2.patch, g2, "out");
        r2.render (9600);
        const float open = rms (r2.L, 4800, 9600);
        std::printf ("  LPG closed %.4f open %.4f\n", closed, open);
        CHECK (open > 0.2f);
    }
    {   // Function Gen: Trigger -> Anstieg auf 1 -> Abfall auf 0, EOC-Impuls, Verkettung
        Rig r;
        const int clk = r.patch.addModule ("clock");
        r.patch.setParam (clk, "bpm", 60.0f);
        const int fg = r.patch.addModule ("wc_function");
        r.patch.setParam (fg, "rise1", 0.01f);
        r.patch.setParam (fg, "fall1", 0.05f);
        r.patch.setParam (fg, "rise2", 0.01f);
        r.patch.setParam (fg, "fall2", 0.05f);
        r.patch.connect (clk, "clock", fg, "trig1");
        auto* m = r.patch.getModule (fg);
        float hi1 = 0.0f, hi2 = 0.0f, last = 1.0f;
        int eoc = 0;
        bool prev = false;
        for (int i = 0; i < 700; ++i)
        {
            r.render (kBlock);
            for (float v : m->getOutputBuffer (m->findOutput ("out1"))) hi1 = std::max (hi1, v);
            for (float v : m->getOutputBuffer (m->findOutput ("out2"))) hi2 = std::max (hi2, v);
            for (float v : m->getOutputBuffer (m->findOutput ("eoc1")))
            {
                const bool now = v > 0.5f;
                if (now && ! prev) ++eoc;
                prev = now;
            }
            last = m->getOutputBuffer (m->findOutput ("out1"))[kBlock - 1];
        }
        std::printf ("  hi1 %.3f hi2 (chained) %.3f eoc %d\n", hi1, hi2, eoc);
        CHECK (hi1 > 0.99f);
        CHECK (hi2 > 0.99f);
        CHECK (eoc >= 1);
        CHECK (last < 0.01f);
    }
    {   // Source of Uncertainty: interne Clock, Stepped im Bereich und veraenderlich
        Rig r;
        const int u = r.patch.addModule ("wc_uncertainty");
        r.patch.setParam (u, "rate", 20.0f);
        auto* m = r.patch.getModule (u);
        float lo = 10.0f, hi = -10.0f, flo = 10.0f, fhi = -10.0f;
        for (int i = 0; i < 600; ++i)
        {
            r.render (kBlock);
            for (float v : m->getOutputBuffer (m->findOutput ("stepped"))) { lo = std::min (lo, v); hi = std::max (hi, v); }
            for (float v : m->getOutputBuffer (m->findOutput ("fluct"))) { flo = std::min (flo, v); fhi = std::max (fhi, v); }
        }
        CHECK (hi - lo > 0.3f && lo >= -1.0001f && hi <= 1.0001f);
        CHECK (fhi - flo > 0.05f && flo >= -1.0001f && fhi <= 1.0001f);
    }
    {   // Seq Voltage: Skip und Stop
        Rig r;
        const int clk = r.patch.addModule ("clock");
        r.patch.setParam (clk, "bpm", 240.0f);
        const int sq = r.patch.addModule ("wc_seqvolt");
        r.patch.setParam (sq, "length", 4.0f);
        r.patch.setParam (sq, "v1", 0.1f);
        r.patch.setParam (sq, "v2", 0.2f);
        r.patch.setParam (sq, "v3", 0.3f);
        r.patch.setParam (sq, "v4", 0.4f);
        r.patch.setParam (sq, "skip2", 1.0f);
        r.patch.setParam (sq, "stop3", 1.0f);
        r.patch.connect (clk, "clock", sq, "clock");
        auto* m = r.patch.getModule (sq);
        r.render (96000);   // viele Clocks: Stufe 3 haelt an
        const float held = m->getOutputBuffer (m->findOutput ("cv"))[kBlock - 1];
        std::printf ("  held CV %.2f\n", held);
        CHECK (std::abs (held - 0.3f) < 1e-4f);
    }
}

void testNeutron()
{
    std::printf ("Semi-Modular Synth\n");
    {   // MIDI-Note -> Audio, ohne Note Stille
        Rig r;
        const int syn = r.patch.addModule ("neutron");
        addCleanOutput (r.patch, syn, "out");
        r.render (4800);
        CHECK (peak (r.L) < 1e-4f);
        auto on = noteOn (60, 0);
        r.render (24000, &on);
        const float level = rms (r.L, 12000, 28800);
        std::printf ("  rms with note: %.4f\n", level);
        CHECK (level > 0.02f);
        CHECK (allFinite (r.L));
        CHECK (peak (r.L) < 4.0f);
    }
    {   // Ohne Pitch-Kabel und ohne MIDI-Note spielt VCO1 die Standardnote C4
        Rig r;
        const int syn = r.patch.addModule ("neutron");
        r.patch.setParam (syn, "l1", 1.0f);
        r.patch.setParam (syn, "l2", 0.0f);
        r.patch.setParam (syn, "v1wave", 0.5f);
        r.patch.setParam (syn, "cutoff", 18000.0f);
        r.patch.setParam (syn, "drone", 1.0f);
        const int out = r.patch.addModule ("output");
        r.patch.setParam (out, "level", 1.0f);
        r.patch.setParam (out, "softclip", 0.0f);
        r.patch.connect (syn, "vco1", out, "l");
        r.render (48000);
        int crossings = 0;
        for (size_t i = 1; i < r.L.size(); ++i)
            if (r.L[i - 1] < 0.0f && r.L[i] >= 0.0f) ++crossings;
        std::printf ("  vco1 crossings: %d\n", crossings);
        CHECK (crossings >= 258 && crossings <= 265);
    }
    {   // Filter: niedrige Cutoff daempft deutlich gegenueber offener
        auto level = [] (float cutoff)
        {
            Rig r;
            const int syn = r.patch.addModule ("neutron");
            r.patch.setParam (syn, "cutoff", cutoff);
            r.patch.setParam (syn, "envamt", 0.0f);
            r.patch.setParam (syn, "keytrk", 0.0f);
            r.patch.setParam (syn, "res", 0.0f);
            r.patch.setParam (syn, "drone", 1.0f);
            addCleanOutput (r.patch, syn, "out");
            r.render (24000);
            return rms (r.L, 12000, 24000);
        };
        const float lo = level (60.0f), hi = level (15000.0f);
        std::printf ("  rms cutoff 60 Hz: %.4f, 15 kHz: %.4f\n", lo, hi);
        CHECK (hi > lo * 3.0f);
    }
}

void testMutableModules()
{
    std::printf ("Macro/Digital Osc, Resonator, Texture, Modal, Meta Modulator\n");
    auto crossings = [] (const std::vector<float>& v)
    {
        int c = 0;
        for (size_t i = 1; i < v.size(); ++i) if (v[i - 1] < 0.0f && v[i] >= 0.0f) ++c;
        return c;
    };
    for (double sr : { 44100.0, 48000.0, 96000.0 })
    {   // Macro-Oszillator: Ton bei C4 (Engine 0), stabile Tonhoehe auf jeder Samplerate
        Rig r (sr);
        const int m = r.patch.addModule ("macroosc");
        addCleanOutput (r.patch, m, "out");
        r.render ((int) sr);
        const int cr = crossings (r.L);
        std::printf ("  macroosc sr %.0f: rms %.3f, crossings %d\n", sr, rms (r.L, (size_t) sr / 2, (size_t) sr), cr);
        CHECK (allFinite (r.L));
        CHECK (rms (r.L, (size_t) sr / 2, (size_t) sr) > 0.02f);
        CHECK (cr >= 255 && cr <= 268);
    }
    {   // Digitaler Oszillator: Standard ist eine Oktave unter C4
        Rig r;
        const int m = r.patch.addModule ("digiosc");
        addCleanOutput (r.patch, m, "out");
        r.render (48000);
        const int cr = crossings (r.L);
        std::printf ("  digiosc: rms %.3f, crossings %d\n", rms (r.L, 24000, 48000), cr);
        CHECK (rms (r.L, 24000, 48000) > 0.02f);
        CHECK (cr >= 126 && cr <= 135);
    }
    {   // Resonator: Rauschen als Anreger bringt Klang
        Rig r;
        const int n = r.patch.addModule ("noise");
        const int m = r.patch.addModule ("resonator");
        r.patch.connect (n, "white", m, "audio");
        addCleanOutput (r.patch, m, "odd");
        r.render (48000);
        std::printf ("  resonator: rms %.4f\n", rms (r.L, 24000, 48000));
        CHECK (allFinite (r.L));
        CHECK (rms (r.L, 24000, 48000) > 1e-4f);
    }
    {   // Texture: trockenes Signal kommt durch
        Rig r;
        const int v = r.patch.addModule ("vco");
        const int m = r.patch.addModule ("texture");
        r.patch.setParam (m, "blend", 0.0f);
        r.patch.setParam (m, "ingain", 1.0f);
        r.patch.connect (v, "saw", m, "l");
        addCleanOutput (r.patch, m, "l");
        r.render (48000);
        std::printf ("  texture: rms %.3f\n", rms (r.L, 24000, 48000));
        CHECK (allFinite (r.L));
        CHECK (rms (r.L, 24000, 48000) > 0.02f);
    }
    {   // Modal-Synth: Play-Taste schlaegt an
        Rig r;
        const int m = r.patch.addModule ("modal");
        r.patch.setParam (m, "play", 1.0f);
        addCleanOutput (r.patch, m, "left");
        r.render (24000);
        std::printf ("  modal: peak %.4f\n", peak (r.L));
        CHECK (allFinite (r.L));
        CHECK (peak (r.L) > 1e-3f);
    }
    {   // Meta-Modulator: zwei Oszillatoren kreuzmoduliert
        Rig r;
        const int a = r.patch.addModule ("vco");
        const int b = r.patch.addModule ("vco");
        r.patch.setParam (b, "coarse", 7.0f);
        const int m = r.patch.addModule ("metamod");
        r.patch.connect (a, "sine", m, "carrier");
        r.patch.connect (b, "sine", m, "modulator");
        addCleanOutput (r.patch, m, "out");
        r.render (24000);
        std::printf ("  metamod: rms %.3f\n", rms (r.L, 12000, 24000));
        CHECK (allFinite (r.L));
        CHECK (rms (r.L, 12000, 24000) > 0.005f);
    }
}

} // namespace

void testSystemModules()
{
    std::printf ("System modules\n");
    auto crossingsOf = [] (const std::vector<float>& v)
    {
        int c = 0;
        for (size_t i = 1; i < v.size(); ++i) if (v[i - 1] < 0.0f && v[i] >= 0.0f) ++c;
        return c;
    };
    struct Osc { const char* type; const char* port; };
    for (auto o : { Osc { "s100_dualvco", "outa1" }, Osc { "s55_osc", "saw" }, Osc { "s2500_vco", "out1" } })
    {
        Rig r;
        const int m = r.patch.addModule (o.type);
        addCleanOutput (r.patch, m, o.port);
        r.render (48000);
        const int c = crossingsOf (r.L);
        std::printf ("  %s %s crossings: %d\n", o.type, o.port, c);
        CHECK (c >= 258 && c <= 266);
        CHECK (allFinite (r.L));
    }
    {   // 121: Tiefpass daempft Hoehen
        auto run = [&] (float cut)
        {
            Rig r;
            const int v = r.patch.addModule ("vco");
            r.patch.setParam (v, "octave", 3.0f);
            const int f = r.patch.addModule ("s100_dualvcf");
            r.patch.setParam (f, "cut1", cut);
            r.patch.connect (v, "saw", f, "s11");
            addCleanOutput (r.patch, f, "out11");
            r.render (9600);
            return rms (r.L, 4800, 9600);
        };
        const float lo = run (200.0f), hi = run (8000.0f);
        std::printf ("  121 rms low-cut %.4f high-cut %.4f\n", lo, hi);
        CHECK (hi > 4.0f * lo);
    }
    {   // 904A / 1006 als Tiefpass
        struct F { const char* t; const char* in; const char* par; float val; };
        for (auto f : { F { "s55_ladder", "in", "fixed", 1.0f }, F { "s2500_filtamp", "ina", "filter", 150.0f } })
        {
            Rig r;
            const int v = r.patch.addModule ("vco");
            const int m = r.patch.addModule (f.t);
            r.patch.setParam (m, f.par, f.val);
            r.patch.setParam (m, "amp", 1.0f);
            r.patch.connect (v, "saw", m, f.in);
            addCleanOutput (r.patch, m, "out");
            r.render (9600);
            CHECK (allFinite (r.L));
            CHECK (rms (r.L, 4800, 9600) < 0.4f);
        }
    }
    {   // 904B Hochpass
        Rig r;
        const int v = r.patch.addModule ("vco");
        r.patch.setParam (v, "octave", -3.0f);
        const int h = r.patch.addModule ("s55_hpf");
        r.patch.setParam (h, "range", 1.0f);
        r.patch.setParam (h, "fixed", 8.0f);
        r.patch.connect (v, "saw", h, "in");
        addCleanOutput (r.patch, h, "out");
        r.render (9600);
        CHECK (rms (r.L, 4800, 9600) < 0.15f);
    }
    {   // Huellkurven
        struct E { const char* t; const char* gate; const char* out; };
        for (auto e : { E { "s55_env", "gate", "env" }, E { "s2500_env", "gate", "l" }, E { "s100_envlfo", "gate", "env1" } })
        {
            Rig r;
            const int c = r.patch.addModule ("lfo");
            r.patch.setParam (c, "rate", 1.0f);
            r.patch.setParam (c, "unipolar", 1.0f);
            const int m = r.patch.addModule (e.t);
            r.patch.connect (c, "square", m, e.gate);
            addCleanOutput (r.patch, m, e.out);
            r.render (48000);
            const float mx = peak (r.L);
            std::printf ("  %s env peak %.3f\n", e.t, mx);
            CHECK (mx > 0.3f && mx <= 1.0001f);
        }
    }
    {   // Sequencer: Stufenwerte erscheinen am CV-Ausgang
        struct S { const char* t; const char* s1; const char* s2; const char* clk; const char* out; };
        for (auto s : { S { "s100_seq", "c1s1", "c1s2", "trig", "cv1" }, S { "s2500_seq", "a1", "a2", "step", "a" } })
        {
            Rig r;
            const int c = r.patch.addModule ("clock");
            r.patch.setParam (c, "bpm", 240.0f);
            const int m = r.patch.addModule (s.t);
            r.patch.setParam (m, s.s1, 6.0f);
            r.patch.setParam (m, s.s2, 12.0f);
            if (juce::String (s.t) == "s2500_seq") r.patch.setParam (m, "ext", 1.0f);
            r.patch.connect (c, "clock", m, s.clk);
            addCleanOutput (r.patch, m, s.out);
            r.render (24000);
            bool a = false, b = false;
            for (float v : r.L) { if (std::abs (v - 0.5f) < 1e-4f) a = true; if (std::abs (v - 1.0f) < 1e-4f) b = true; }
            CHECK (a && b);
        }
    }
    {   // 911A: Ausgang folgt dem Gate erst nach der Verzoegerung
        Rig r;
        const int c = r.patch.addModule ("lfo");
        r.patch.setParam (c, "rate", 1.0f);
        r.patch.setParam (c, "unipolar", 1.0f);
        const int d = r.patch.addModule ("s55_trigdelay");
        r.patch.setParam (d, "time1", 0.1f);
        r.patch.connect (c, "square", d, "trig1");
        addCleanOutput (r.patch, d, "out1");
        r.render (48000);
        int first = -1;
        for (size_t i = 0; i < r.L.size(); ++i) if (r.L[i] > 0.5f) { first = (int) i; break; }
        std::printf ("  trigdelay first high at %d\n", first);
        CHECK (first > 4000);
    }
    {   // 1005: Ausgang aktiv
        Rig r;
        const int a = r.patch.addModule ("vco");
        const int m = r.patch.addModule ("s2500_modamp");
        r.patch.connect (a, "saw", m, "ina");
        addCleanOutput (r.patch, m, "out");
        r.render (9600);
        CHECK (allFinite (r.L));
        CHECK (rms (r.L, 4800, 9600) > 0.05f);
    }
    {   // Effekte, Mixer, Filterbank: endlich und aktiv
        struct Fx { const char* type; const char* in; const char* out; };
        for (auto fx : { Fx { "s100_phaser", "in", "out" }, Fx { "s100_eq", "in", "out" }, Fx { "s55_filterbank", "in1", "out1" }, Fx { "s100_305", "m1", "outl" },
                         Fx { "s55_mixer", "in1", "pos1" }, Fx { "s100_portamento", "pin1", "pout1" }, Fx { "s55_vca", "in1", "out1" },
                         Fx { "s55_cvsum", "cv1", "out1" } })
        {
            Rig r;
            const int v = r.patch.addModule ("vco");
            const int m = r.patch.addModule (fx.type);
            const juce::String t (fx.type);
            if (t == "s55_filterbank") for (int b = 1; b <= 12; ++b) r.patch.setParam (m, "b" + juce::String (b), 1.0f);
            if (t == "s55_vca") r.patch.setParam (m, "fixed", 10.0f);
            if (t == "s100_portamento") r.patch.setParam (m, "time1", 0.0f);
            r.patch.connect (v, "saw", m, fx.in);
            addCleanOutput (r.patch, m, fx.out);
            r.render (24000);
            const float rr = rms (r.L, 12000, 24000);
            std::printf ("  fx %s %s rms %.4f\n", fx.type, fx.out, rr);
            CHECK (allFinite (r.L));
            CHECK (rr > 0.005f);
        }
        Rig r;
        const int n = r.patch.addModule ("s55_noise");
        addCleanOutput (r.patch, n, "pink");
        r.render (9600);
        CHECK (allFinite (r.L) && rms (r.L, 2000, 9600) > 0.02f);
    }
    {   // Neue Module: Signale kommen an
        struct N { const char* type; const char* in; const char* out; };
        for (auto t : { N { "s55_filters", "lpin", "lp" }, N { "s55_atten", "in1", "out3" }, N { "s55_cp35", "in1", "out4" },
                        N { "s55_oscctrl", "cv1", "out1" }, N { "s55_seqswitch", "sig1", "out" }, N { "s100_voice", "", "high" },
                        N { "s100_outmixer", "in1", "left" }, N { "s100_mixproc", "m11", "non1" }, N { "s100_dualporta", "cv1", "out1" },
                        N { "s100_gates", "a1", "d1" }, N { "s2500_resonator", "in", "lp" }, N { "s2500_mixseq", "", "outa" },
                        N { "s2500_sh", "", "outb" }, N { "s55_oscslave", "", "saw" },
                        N { "x_cwg", "", "finala" }, N { "x_dwg", "", "outa" }, N { "x_suitcase", "pulse", "master" }, N { "x_dualfilter", "trig", "signal" }, N { "x_studio15", "envtrig", "audio" }, N { "x_azure", "ad2", "v1" } })
        {
            Rig r;
            const int m = r.patch.addModule (t.type);
            if (juce::String (t.type) == "s100_voice") r.patch.setParam (m, "gain", 10.0f);
            if (juce::String (t.type) == "s100_dualporta") r.patch.setParam (m, "init1", 0.0f);
            if (juce::String (t.in).isNotEmpty())
            {
                const int v = r.patch.addModule ("vco");
                r.patch.connect (v, "saw", m, t.in);
            }
            addCleanOutput (r.patch, m, t.out);
            r.render (24000);
            const float rr = rms (r.L, 12000, 24000);
            std::printf ("  neu %s %s rms %.4f\n", t.type, t.out, rr);
            CHECK (allFinite (r.L));
            CHECK (rr > 0.005f);
        }
        // 921A steuert 921B
        Rig r;
        const int d = r.patch.addModule ("s55_oscdriver");
        const int o = r.patch.addModule ("s55_oscslave");
        r.patch.connect (d, "freq", o, "link");
        r.patch.setParam (d, "mode", 1.0f);
        r.patch.setParam (d, "freq", 2.0f);
        addCleanOutput (r.patch, o, "saw");
        r.render (48000);
        const int c = crossingsOf (r.L);
        CHECK (c >= 518 && c <= 530);
    }
    {   // 960: Zeilenwerte und Stufengates erscheinen
        Rig r;
        const int m = r.patch.addModule ("s55_seq");
        r.patch.setParam (m, "range", 4.0f);
        addCleanOutput (r.patch, m, "a1");
        r.render (48000);
        bool half = false, one = false;
        for (float v : r.L) { if (std::abs (v - 0.5f) < 1e-4f) half = true; if (std::abs (v - 1.0f) < 1e-4f) one = true; }
        CHECK (half && one);
    }
    {   // 961, 1033: Triggern erzeugt Gate bzw. Huellkurve
        for (int k = 0; k < 2; ++k)
        {
            Rig r;
            const int c = r.patch.addModule ("lfo");
            r.patch.setParam (c, "rate", 1.0f);
            r.patch.setParam (c, "unipolar", 1.0f);
            const int m = r.patch.addModule (k == 0 ? "s55_interface" : "s2500_envdly");
            r.patch.connect (c, "square", m, k == 0 ? "v1b1" : "gate");
            addCleanOutput (r.patch, m, k == 0 ? "so1" : "l");
            r.render (48000);
            CHECK (peak (r.L) > 0.3f && peak (r.L) <= 1.0001f);
        }
    }
    {   // Zusatzmodule: Audio kommt durch bzw. wird erzeugt
        struct N { const char* type; const char* in; const char* out; };
        for (auto t : { N { "x_pvco_a", "", "saw" }, N { "x_pvco_b", "", "pulse" }, N { "x_pvcf_a", "in1", "lp" },
                        N { "x_pvcf_b", "in1", "bp" }, N { "x_kickperf", "in", "out" }, N { "x_distmatrix", "inl", "outr" },
                        N { "x_multifx", "inl", "outl" }, N { "x_donut_a", "", "main" }, N { "x_donut_b", "", "main" }, N { "x_morphtable", "", "internal" },
                        N { "x_blades", "in1", "main" }, N { "x_funcpair", "sig1", "unity1" }, N { "x_tides", "", "out1" }, N { "x_dspspace", "inl", "outl" } })
        {
            Rig r;
            const int m = r.patch.addModule (t.type);
            if (juce::String (t.in).isNotEmpty())
            {
                const int v = r.patch.addModule ("vco");
                r.patch.connect (v, "saw", m, t.in);
            }
            addCleanOutput (r.patch, m, t.out);
            r.render (24000);
            const float rr = rms (r.L, 12000, 24000);
            std::printf ("  extra %s %s rms %.4f\n", t.type, t.out, rr);
            CHECK (allFinite (r.L));
            CHECK (rr > 0.005f && peak (r.L) < 4.0f);
        }
        for (const char* id : { "x_kick", "x_kickgroove" })
        {
            Rig r;
            const int c = r.patch.addModule ("lfo");
            r.patch.setParam (c, "rate", 4.0f);
            r.patch.setParam (c, "unipolar", 1.0f);
            const int m = r.patch.addModule (id);
            r.patch.connect (c, "square", m, juce::String (id) == "x_kick" ? "hit" : "trig");
            addCleanOutput (r.patch, m, juce::String (id) == "x_kick" ? "outl" : "out");
            r.render (24000);
            CHECK (allFinite (r.L));
            CHECK (rms (r.L, 0, 24000) > 0.02f);
        }
    }
    {   // Jeder Panel-Eintrag verweist auf Param/Port; jeder Param/Port ist platziert
        for (const auto& t : moduleTypes())
        {
            if (! t.id.startsWith ("s100_") && ! t.id.startsWith ("s55_") && ! t.id.startsWith ("s2500_") && ! t.id.startsWith ("x_")
                && ! juce::StringArray { "macroosc", "digiosc", "resonator", "texture", "metamod", "mama32", "dfmdrum", "subharmonix", "spectravoice", "labyrinx" }.contains (t.id)) continue;
            auto m = t.create();
            const auto* pl = m->customPanel();
            CHECK (pl != nullptr);
            if (pl == nullptr) continue;
            std::printf ("  panel %s: %d HP\n", t.id.toRawUTF8(), pl->widthHp);
            for (const auto& it : pl->items)
            {
                bool ok = false;
                if (it.kind == PanelLayout::Item::Kind::Param) { for (int k = 0; k < m->numParams(); ++k) ok |= m->paramInfo (k).id == it.id; }
                else if (it.kind == PanelLayout::Item::Kind::Input) { for (const auto& q : m->inputs()) ok |= q.id == it.id; }
                else { for (const auto& q : m->outputs()) ok |= q.id == it.id; }
                if (! ok) std::printf ("    unknown panel id %s in %s\n", it.id.toRawUTF8(), t.id.toRawUTF8());
                CHECK (ok);
            }
            auto placed = [&] (PanelLayout::Item::Kind k, const juce::String& id)
            {
                for (const auto& it : pl->items) if (it.kind == k && it.id == id) return true;
                return false;
            };
            for (int k = 0; k < m->numParams(); ++k) { const auto& pi = m->paramInfo (k);
                // Diese vier werden wie beim Vorbild ueber Tasten und Encoder eingestellt
                if (t.id == "x_stepacid" && juce::StringArray { "tempo", "swing", "pattern", "ppqn" }.contains (pi.id)) continue;
                const bool ok = placed (PanelLayout::Item::Kind::Param, pi.id); if (! ok) std::printf ("    unplaced param %s in %s\n", pi.id.toRawUTF8(), t.id.toRawUTF8()); CHECK (ok); }
            for (const auto& q : m->inputs()) { const bool ok = placed (PanelLayout::Item::Kind::Input, q.id); if (! ok) std::printf ("    unplaced input %s in %s\n", q.id.toRawUTF8(), t.id.toRawUTF8()); CHECK (ok); }
            for (const auto& q : m->outputs()) { const bool ok = placed (PanelLayout::Item::Kind::Output, q.id); if (! ok) std::printf ("    unplaced output %s in %s\n", q.id.toRawUTF8(), t.id.toRawUTF8()); CHECK (ok); }
        }
    }
}

void testPolyMidi()
{
    std::printf ("Poly MIDI\n");
    Rig r;
    const int m = r.patch.addModule ("polymidi");
    addCleanOutput (r.patch, m, "cv1");
    auto* mod = r.patch.getModule (m);
    CHECK (mod->displayText() == "1M");
    // Schrittfolge: zwei Schritte und eine Pause laden, Anzeige und Zustand bleiben erhalten
    mod->setExtraState ("60,72,-1");
    CHECK (mod->getExtraState() == "60,72,-1");
    r.patch.setParam (m, "tempo", 120.0f);
    r.render (512);
    r.patch.setParam (m, "play", 1.0f);
    r.render (48000);
    CHECK (peak (r.L) > 0.9f);      // zweiter Schritt liegt eine Oktave hoeher
    CHECK (allFinite (r.L));
}

void testRetiredModules()
{
    std::printf ("Retired modules\n");
    for (auto& preset : factoryPresets())
    {
        Patch patch;
        patch.prepare (kSr);
        preset.build (patch);
        for (auto& m : patch.getModules())
            for (auto& t : moduleTypes())
                if (t.id == m->typeId)
                    CHECK (! t.hidden);
    }
}

void testRack()
{
    std::printf ("Rack\n");
    Patch a;
    a.prepare (kSr);
    const int tile = a.addModule ("u1_mix");
    const int big = a.addModule ("s55_vca");
    CHECK (a.getModule (tile)->rackUnits == 1);
    CHECK (a.getModule (big)->rackUnits == 5);

    a.setRack ({ 104, { 1, 3, 5 } });
    const auto json = a.toJson();
    Patch b;
    b.prepare (kSr);
    CHECK (b.fromJson (json));
    CHECK (b.getRack() == a.getRack());
    b.clear();
    CHECK (b.getRack().rows.empty());

    std::vector<int> rows;
    const auto where = rack::deriveRows ({ { 16.0f, 3 }, { 16.0f, 5 }, { 428.0f, 3 } }, rows);
    CHECK ((rows == std::vector<int> { 3, 5, 3, 3 }));
    CHECK ((where == std::vector<int> { 0, 1, 2 }));
    CHECK ((rack::rowsNear ({ 3, 1, 3 }, 3, 1000.0f) == std::vector<int> { 2, 0 }));
    CHECK (rack::rowsNear ({ 3 }, 5, 0.0f).empty());

    for (const char* id : { "u1_mult", "u1_atten", "u1_noise", "u1_mix" })
    {
        Rig r;
        CHECK (r.patch.addModule (id) >= 0);
        r.render (4800);
        CHECK (allFinite (r.L));
    }
}

void testStudio()
{
    std::printf ("Studio modules\n");
    {   // Twin Out schreibt in den Host-Ausgang
        Rig r;
        const int v = r.patch.addModule ("vco");
        const int o = r.patch.addModule ("x_twinout");
        r.patch.connect (v, "saw", o, "l");
        r.render (24000);
        CHECK (rms (r.L, 4000, 24000) > 0.05f);
    }
    {   // Twin VCA: Regler zu = still, offen = Signal
        Rig r;
        const int src = r.patch.addModule ("atten");
        r.patch.setParam (src, "off1", 0.5f);
        const int a = r.patch.addModule ("x_twinvca");
        r.patch.connect (src, "out1", a, "in1");
        r.render (4800);
        CHECK (std::abs (lastOut (r, a, "out1")) < 1e-5f);
        r.patch.setParam (a, "level1", 1.0f);
        r.render (4800);
        CHECK (std::abs (lastOut (r, a, "mix") - 0.5f) < 1e-3f);
    }
    for (auto [type, output] : { std::pair<const char*, const char*> { "x_osc258", "wave1" }, { "x_nwave", "out" } })
    {
        Rig r;
        const int m = r.patch.addModule (type);
        addCleanOutput (r.patch, m, output);
        r.render (48000);
        CHECK (allFinite (r.L));
        CHECK (rms (r.L, 4000, 48000) > 0.05f);
        CHECK (peak (r.L) < 3.0f);
    }
}

void testDesk32()
{
    std::printf ("Mischpult 32x8\n");
    Rig r;
    const int src = r.patch.addModule ("atten");
    r.patch.setParam (src, "off1", 0.25f);
    const int d = r.patch.addModule ("x_desk32");
    r.patch.setParam (d, "eqin1", 0.0f);
    r.patch.connect (src, "out1", d, "in1");

    // Trim und Fader auf 0 dB: Gleichspannung kommt mit Mittenpan (-3 dB) auf L-R an
    r.render (4800);
    CHECK (std::abs (lastOut (r, d, "outl") - 0.25f * 0.7071f) < 1e-3f);
    CHECK (std::abs (lastOut (r, d, "direct1") - 0.25f) < 1e-3f);
    CHECK (std::abs (lastOut (r, d, "sub_out1")) < 1e-5f);

    // nur auf Subgruppe 1 (Pan ganz links) statt L-R
    r.patch.setParam (d, "to4_1", 0.0f);
    r.patch.setParam (d, "to0_1", 1.0f);
    r.patch.setParam (d, "pan1", 0.0f);
    r.render (4800);
    CHECK (std::abs (lastOut (r, d, "sub_out1") - 0.25f) < 1e-3f);
    CHECK (std::abs (lastOut (r, d, "outl") - 0.25f) < 1e-3f);    // Subgruppe 1 liegt links auf L-R
    CHECK (std::abs (lastOut (r, d, "outr")) < 1e-4f);

    // Mute nimmt auch den Direct Out weg; Aux pre-Fader bleibt
    r.patch.setParam (d, "pre1", 1.0f);
    r.patch.setParam (d, "auxa1", 0.7f);
    r.patch.setParam (d, "mute1", 1.0f);
    r.render (4800);
    CHECK (std::abs (lastOut (r, d, "direct1")) < 1e-4f);
    CHECK (std::abs (lastOut (r, d, "aux1send") - 0.25f) < 2e-3f);
}

void testDeskParts()
{
    std::printf ("Pult in Einzelteilen\n");
    Rig r;
    const int src = r.patch.addModule ("atten");
    r.patch.setParam (src, "off1", 0.25f);
    const int a = r.patch.addModule ("x_ds_strip");
    const int b = r.patch.addModule ("x_ds_strip");
    const int m = r.patch.addModule ("x_ds_master");
    for (int strip : { a, b })
    {
        r.patch.setParam (strip, "eqin", 0.0f);
        r.patch.connect (src, "out1", strip, "in");
    }
    r.patch.connect (a, "l", b, "c_l");      // Kette: zwei Zuege summieren
    r.patch.connect (b, "l", m, "l");
    r.render (4800);
    CHECK (std::abs (lastOut (r, m, "outl") - 0.5f * 0.7071f) < 2e-3f);

    // Solo am zweiten Zug: die Abhoere bekommt nur diesen
    r.patch.setParam (b, "solo", 1.0f);
    for (auto* port : { "sl", "sr", "sg" }) r.patch.connect (b, port, m, port);
    r.patch.setParam (m, "room", 0.7f);
    r.render (4800);
    CHECK (std::abs (lastOut (r, m, "monl") - 0.25f * 0.7071f) < 2e-3f);
}

void testFaceModules()
{
    std::printf ("Creme-, schwarze und silberne Module\n");
    const auto runFor = [] (const char* type, const char* output, int samples)
    {
        Rig r;
        const int m = r.patch.addModule (type);
        addCleanOutput (r.patch, m, output);
        r.render (samples);
        CHECK (allFinite (r.L));
        CHECK (peak (r.L) < 3.0f);
        return rms (r.L, 0, samples);
    };
    CHECK (runFor ("x_omikro", "sinea", 24000) > 0.05f);
    CHECK (runFor ("x_gamma", "vout", 24000) > 0.05f);
    CHECK (runFor ("x_teta", "lfoa", 48000) > 0.1f);
    CHECK (runFor ("x_ypsi", "out", 48000) > 0.05f);
    {   // Sequencer: steht, bis Run gedrueckt wird; dann Noten, Gates, Akzente
        Rig r;
        const int q = r.patch.addModule ("x_stepacid");
        r.render (4800);
        CHECK (lastOut (r, q, "gate") == 0.0f);
        r.patch.setParam (q, "runbtn", 1.0f);
        float gates = 0.0f, accents = 0.0f, lo = 10.0f, hi = -10.0f;
        for (int k = 0; k < 200; ++k)
        {
            r.render (512);
            gates += lastOut (r, q, "gate"); accents += lastOut (r, q, "accent");
            lo = std::min (lo, lastOut (r, q, "cv")); hi = std::max (hi, lastOut (r, q, "cv"));
        }
        CHECK (gates > 20.0f);
        CHECK (accents > 0.0f);
        CHECK (hi - lo > 0.5f);
        const auto* seq = r.patch.getModule (q);
        CHECK (seq->panelState ("@run") == 1);
        CHECK (seq->panelState ("@m0") == 1 && seq->panelState ("@m1") == 0 && seq->panelState ("@mn") == 0);
        int lit = 0;
        for (int k = 0; k < 16; ++k) lit += seq->panelState ("@s" + juce::String (k));
        CHECK (lit >= 1);
    }
    {   // Filterstation und Filter lassen ein Signal durch, alle Effekte bleiben begrenzt
        for (int type = 0; type < 8; ++type)
        {
            Rig r;
            const int v = r.patch.addModule ("vco");
            const int m = r.patch.addModule ("x_grand");
            r.patch.connect (v, "saw", m, "audio1");
            r.patch.setParam (m, "type", (float) type);
            r.patch.setParam (m, "mix", 1.0f);
            r.patch.setParam (m, "fever", 1.0f);
            addCleanOutput (r.patch, m, "mono");
            r.render (48000);
            CHECK (allFinite (r.L));
            CHECK (rms (r.L, 8000, 48000) > 0.01f);
            CHECK (peak (r.L) < 1.5f);
        }
        for (int type = 0; type < 6; ++type)
        {
            Rig r;
            const int v = r.patch.addModule ("vco");
            const int m = r.patch.addModule ("x_lambda");
            r.patch.connect (v, "saw", m, "in");
            r.patch.setParam (m, "type", (float) type);
            r.patch.setParam (m, "reson", 1.0f);
            addCleanOutput (r.patch, m, "out");
            r.render (24000);
            CHECK (allFinite (r.L));
            CHECK (rms (r.L, 4000, 24000) > 0.005f);
            CHECK (peak (r.L) < 2.0f);
        }
    }
    {   // Delay: Echo kommt nach der eingestellten Zeit
        Rig r;
        const int src = r.patch.addModule ("atten");
        r.patch.setParam (src, "off1", 0.5f);
        const int d = r.patch.addModule ("x_delta");
        r.patch.connect (src, "out1", d, "in");
        r.render (4800);
        CHECK (std::abs (lastOut (r, d, "weta")) < 1e-4f);
        r.render (24000);
        CHECK (lastOut (r, d, "weta") > 0.2f);
    }
    {   // Omikro: Audio-Interface liefert Sub, Gate und Sync aus dem Eingang
        Rig r;
        const int v = r.patch.addModule ("vco");
        const int o = r.patch.addModule ("x_omikro");
        r.render (4800);
        CHECK (lastOut (r, o, "gate") == 0.0f);
        r.patch.connect (v, "saw", o, "in");
        r.render (9600);
        CHECK (lastOut (r, o, "gate") == 1.0f);
    }
    {   // Sequencer: Clear verwirft ungesicherte Aenderungen, Save behaelt sie
        Rig r;
        const int q = r.patch.addModule ("x_stepacid");
        const auto state = [&] { return r.patch.getModule (q)->getExtraState(); };
        const auto press = [&] (const char* id) { r.patch.setParam (q, id, 1.0f); r.render (256); r.patch.setParam (q, id, 0.0f); r.render (256); };
        r.render (256);
        const auto before = state();
        press ("accbtn");
        CHECK (state() != before);
        CHECK (r.patch.getModule (q)->panelState ("@unsaved") == 1);
        press ("clear");
        CHECK (state() == before);
        press ("accbtn"); press ("save"); press ("clear");   // gesichert: Clear loescht
        const auto erased = state();
        CHECK (erased != before);
        press ("clear");                                     // noch einmal: zurueck
        CHECK (state() != erased);
    }
    {   // Huellkurven folgen dem Gate
        Rig r;
        const int src = r.patch.addModule ("atten");
        r.patch.setParam (src, "off1", 1.0f);
        const int e = r.patch.addModule ("x_alfaenv");
        r.render (2400);
        CHECK (lastOut (r, e, "outa") == 0.0f);
        r.patch.connect (src, "out1", e, "gatea");
        r.render (48000);
        CHECK (std::abs (lastOut (r, e, "outa") - 0.6f) < 0.02f);
    }
    {   // Encoder verstellt das Tempo erst nach einer Bewegung
        Rig r;
        const int q = r.patch.addModule ("x_stepacid");
        r.patch.setParam (q, "encoder", 5.0f);
        r.render (512);
        CHECK (r.patch.getModule (q)->displayText().trim() == "130");
        r.patch.setParam (q, "encoder", 8.0f);
        r.render (512);
        CHECK (r.patch.getModule (q)->displayText().trim() == "133");
    }
    {   // Pattern bleibt im Patch erhalten
        auto a = mod::createModule ("x_stepacid"), b = mod::createModule ("x_stepacid");
        const auto state = a->getExtraState();
        b->setExtraState ("0=16,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16;");
        CHECK (b->getExtraState() != state);
        b->setExtraState (state);
        CHECK (b->getExtraState() == state);
    }
}

void testStarve()
{
    std::printf ("Starve Filter\n");
    // Selbstoszillation folgt 1V/Oktave (ohne Eingang)
    float hz[2] {};
    for (int k = 0; k < 2; ++k)
    {
        Rig r;
        const int m = r.patch.addModule ("x_starve");
        r.patch.setParam (m, "cutoff", 0.8f + 0.1f * (float) k);   // 1 Oktave Unterschied
        r.patch.setParam (m, "res", 1.0f);
        addCleanOutput (r.patch, m, "out");
        r.render (48000);
        int crossings = 0;
        for (int i = 24001; i < 48000; ++i) if (r.L[(size_t) i - 1] < 0.0f && r.L[(size_t) i] >= 0.0f) ++crossings;
        hz[k] = (float) crossings * 2.0f;
        std::printf ("  Oszillation %.0f Hz, rms %.3f\n", hz[k], rms (r.L, 24000, 48000));
        CHECK (rms (r.L, 24000, 48000) > 0.05f);
    }
    CHECK (hz[0] > 0.0f && std::abs (hz[1] / hz[0] - 2.0f) < 0.1f);
    // Extremwerte bleiben stabil, in jeder Betriebsart
    for (int mode = 0; mode < 5; ++mode)
        for (float cut : { 0.0f, 0.5f, 1.0f })
            for (float starve : { 0.0f, 1.0f })
            {
                Rig r;
                const int v = r.patch.addModule ("vco");
                const int m = r.patch.addModule ("x_starve");
                r.patch.connect (v, "saw", m, "in");
                addCleanOutput (r.patch, m, "out");
                r.patch.setParam (m, "resp", (float) mode);
                r.patch.setParam (m, "cutoff", cut);
                r.patch.setParam (m, "starve", starve);
                r.patch.setParam (m, "res", 1.0f);
                r.patch.setParam (m, "fdrive", 1.0f);
                r.patch.setParam (m, "adrive", 1.0f);
                r.render (9600);
                CHECK (allFinite (r.L));
                CHECK (peak (r.L) < 4.0f);
            }
}

void testPaket5()
{
    std::printf ("Paket 5\n");
    struct N { const char* type; const char* in; const char* out; };
    for (auto t : { N { "x_mini_vco", "", "out" }, N { "x_vco20", "", "mix" }, N { "x_vco1023", "", "outa" }, N { "x_mini_vcf", "in", "out" },
                    N { "x_starve", "in", "out" }, N { "x_vcf20", "hpin", "mix" }, N { "x_peakfilter", "in1", "mix" }, N { "x_eg20", "gate1", "out1" },
                    N { "x_mini_vca", "in", "out" }, N { "x_mini_mix", "in1", "out" }, N { "x_kbd958", "", "" }, N { "x_esp", "in", "bpf" },
                    N { "x_fshift", "in", "mix1" }, N { "x_phaser12", "inl", "outr" } })
    {
        if (juce::String (t.out).isEmpty()) continue;
        Rig r;
        const int m = r.patch.addModule (t.type);
        CHECK (m >= 0);
        if (juce::String (t.type) == "x_mini_vca") r.patch.setParam (m, "volt", 5.0f);
        if (juce::String (t.in).isNotEmpty())
        {
            const bool gate = juce::String (t.type) == "x_eg20";   // braucht ein langsames Gate
            const int v = r.patch.addModule (gate ? "lfo" : "vco");
            if (gate) { r.patch.setParam (v, "rate", 4.0f); r.patch.setParam (v, "unipolar", 1.0f); }
            r.patch.connect (v, gate ? "square" : "saw", m, t.in);
        }
        addCleanOutput (r.patch, m, t.out);
        r.render (24000);
        const float rr = rms (r.L, 0, 24000);
        std::printf ("  %s %s rms %.4f\n", t.type, t.out, rr);
        CHECK (allFinite (r.L));
        CHECK (rr > 0.005f && peak (r.L) < 4.0f);
    }
    {   // Sampler: aufnehmen, abspielen, mit dem Patch speichern
        Rig r;
        const int v = r.patch.addModule ("vco");
        const int m = r.patch.addModule ("x_sampler");
        r.patch.connect (v, "saw", m, "l");
        addCleanOutput (r.patch, m, "outl");
        r.patch.setParam (m, "record", 1.0f);
        r.render (9600);
        r.patch.setParam (m, "record", 0.0f);
        r.render (960);
        auto* s = dynamic_cast<SamplerModule*> (r.patch.getModule (m));
        CHECK (s != nullptr);
        juce::AudioBuffer<float> copy;
        double rate = 0.0;
        CHECK (s->copySample (copy, rate, false));
        CHECK (copy.getNumSamples() > 8000 && copy.getMagnitude (0, copy.getNumSamples()) > 0.3f);

        r.patch.setParam (m, "mode", 2.0f);   // Drone
        r.patch.setParam (m, "loopon", 1.0f);
        r.render (24000);
        CHECK (allFinite (r.L));
        CHECK (rms (r.L, 0, 24000) > 0.05f);

        const auto saved = r.patch.toVar();
        Rig r2;
        CHECK (r2.patch.fromVar (saved));
        bool found = false;
        for (const auto& mod : r2.patch.getModules())
            if (auto* s2 = dynamic_cast<SamplerModule*> (mod.get()))
            {
                juce::AudioBuffer<float> again;
                found = s2->copySample (again, rate, false) && again.getNumSamples() == copy.getNumSamples();
            }
        CHECK (found);

        r.patch.setParam (m, "start", 0.25f);
        r.patch.setParam (m, "end", 0.75f);
        r.patch.setParam (m, "crop", 1.0f);
        r.render (960);
        juce::AudioBuffer<float> cropped;
        CHECK (s->copySample (cropped, rate, false));
        CHECK (std::abs (cropped.getNumSamples() - copy.getNumSamples() / 2) < 4);
    }
}

void testFixes()
{
    std::printf ("Korrekturen\n");
    {   // Loop startet ohne Trigger
        Rig r;
        const int m = r.patch.addModule ("wc_function");
        r.patch.setParam (m, "loop1", 1.0f);
        r.patch.setParam (m, "fall1", 0.05f);
        addCleanOutput (r.patch, m, "out1");
        r.render (24000);
        CHECK (peak (r.L) > 0.9f);
    }
    {   // Studio 15: Noten aufnehmen und als Sequenz abspielen, Zustand bleibt im Patch
        Rig r;
        const int m = r.patch.addModule ("x_studio15");
        addCleanOutput (r.patch, m, "audio");
        r.patch.setParam (m, "arpmode", 2.0f);
        for (int note : { 48, 55, 60 })
        {
            const auto on = noteOn (note), off = noteOff (note);
            r.render (2400, &on);
            r.render (2400, &off);
        }
        CHECK (r.patch.getModule (m)->getExtraState() == "48,55,60");
        r.patch.setParam (m, "arpmode", 1.0f);
        r.patch.setParam (m, "play", 1.0f);
        const size_t from = r.L.size();
        r.render (48000);
        CHECK (rms (r.L, from, r.L.size()) > 0.01f);
        Rig r2;
        CHECK (r2.patch.fromVar (r.patch.toVar()));
        bool found = false;
        for (const auto& mo : r2.patch.getModules())
            found |= mo->getExtraState() == "48,55,60";
        CHECK (found);
    }
}

void testHistory()
{
    std::printf ("Rueckgaengig\n");
    Rig r;
    History h;
    const int a = r.patch.addModule ("vco");
    h.commit (r.patch);
    const int b = r.patch.addModule ("output");
    h.commit (r.patch);
    r.patch.connect (a, "saw", b, "l");
    h.commit (r.patch);
    r.patch.setParam (a, "octave", 2.0f);
    h.commit (r.patch);
    auto* vco = r.patch.getModule (a);
    const int oct = vco->findParam ("octave");

    CHECK (h.undo (r.patch));
    CHECK (vco->getParam (oct) == 0.0f && r.patch.getCables().size() == 1);
    CHECK (h.undo (r.patch));
    CHECK (r.patch.getCables().empty());
    CHECK (h.undo (r.patch));
    CHECK (r.patch.getModule (b) == nullptr && r.patch.getModule (a) == vco);
    CHECK (! h.undo (r.patch));
    CHECK (h.redo (r.patch) && h.redo (r.patch) && h.redo (r.patch));
    CHECK (r.patch.getModule (b) != nullptr && r.patch.getCables().size() == 1 && vco->getParam (oct) == 2.0f);
    CHECK (! h.redo (r.patch));

    // geloeschtes Sampler-Modul kommt mitsamt Sample zurueck
    const int s = r.patch.addModule ("x_sampler");
    juce::AudioBuffer<float> buf (2, 1000);
    for (int i = 0; i < 1000; ++i) { buf.setSample (0, i, 0.5f); buf.setSample (1, i, 0.5f); }
    dynamic_cast<SamplerModule*> (r.patch.getModule (s))->setSample (buf, 48000.0);
    h.commit (r.patch);
    r.patch.removeModule (s);
    CHECK (h.undo (r.patch));
    auto* back = dynamic_cast<SamplerModule*> (r.patch.getModule (s));
    juce::AudioBuffer<float> got; double rate = 0.0;
    CHECK (back != nullptr && back->copySample (got, rate, false) && got.getNumSamples() == 1000);
}

void testSound()
{
    std::printf ("Klang\n");
    {   // Regler gleiten statt zu springen
        Rig r;
        const int m = r.patch.addModule ("x_mini_vca");
        const int l = r.patch.addModule ("lfo");
        r.patch.setParam (l, "rate", 0.02f);
        r.patch.setParam (l, "unipolar", 1.0f);
        r.patch.connect (l, "square", m, "in");   // praktisch Gleichspannung 1
        addCleanOutput (r.patch, m, "out");
        r.render (4800);
        r.patch.setParam (m, "volt", 5.0f);
        r.render (4800);
        float step = 0.0f;
        for (size_t i = 1; i < r.L.size(); ++i) step = std::max (step, std::abs (r.L[i] - r.L[i - 1]));
        CHECK (step < 0.3f);
        CHECK (std::abs (r.L.back() - 1.0f) < 0.02f);
    }
    {   // Bandbegrenztes Dreieck: gleiche Grundform, Spitzen leicht gerundet
        for (float t = 0.0f; t < 1.0f; t += 0.01f)
            CHECK (std::abs (blTriangle (t, 0.01f) - (1.0f - 4.0f * std::abs (t - 0.5f))) < 0.03f);
    }
}

void testWaveShapes()
{
    std::printf ("Wellenformen der Systeme\n");
    // Saegezaehne ueber eine Periode vergleichen
    auto saw = [] (const char* type, const char* port, int wave)
    {
        Rig r;
        const int m = r.patch.addModule (type);
        if (wave >= 0) r.patch.setParam (m, "wave1", (float) wave);
        addCleanOutput (r.patch, m, port);
        r.render (48000);
        int up = 0, down = 0;
        for (size_t i = 1; i < r.L.size(); ++i)
        {
            if (r.L[i] > r.L[i - 1]) ++up; else ++down;
        }
        CHECK (allFinite (r.L) && peak (r.L) <= 1.4f && rms (r.L, 0, 48000) > 0.3f);
        return up > down;
    };
    CHECK (saw ("s55_osc", "saw", -1));             // Moog steigt
    CHECK (saw ("s55_oscslave", "saw", -1));
    CHECK (saw ("s100_dualvco", "outa1", 2));       // Roland steigt wie in der Aufnahme
    CHECK (saw ("s100_voice", "vco", -1));

    // Moog-Formen aus der Aufnahme: Saegezahn gewoelbt, Rechteck mit rundem Dach
    CHECK (waves::moogSaw (-0.75f, 0.125f) < waves::moogSaw (-1.0f, 0.02f));   // faellt nach dem Sprung noch weiter
    CHECK (waves::moogPulse (1.0f, 0.2f, 0.5f) > waves::moogPulse (1.0f, 0.01f, 0.5f) + 0.2f);
    CHECK (waves::moogTriangle (1.0f, 0.5f) > 0.85f && waves::moogTriangle (-1.0f, 0.0f) < -0.85f);
    // ARP-Sinus weicht leicht vom Sinus ab
    float diff = 0.0f;
    for (float t = 0.0f; t < 1.0f; t += 0.01f)
        diff = std::max (diff, std::abs (waves::arpSine (1.0f - 4.0f * std::abs (t - 0.5f), t) + std::cos (kTwoPi * t)));
    CHECK (diff > 0.02f && diff < 0.1f);
}

void testSemiModular()
{
    std::printf ("Semi-modular synths\n");
    for (const char* t : { "mama32", "dfmdrum", "subharmonix", "spectravoice", "labyrinx" })
    {
        const juce::String type (t);
        Rig r;
        const int m = r.patch.addModule (t);
        CHECK (m >= 0);
        if (type == "mama32") r.patch.setParam (m, "run", 1.0f);
        if (type == "spectravoice")
        {
            const int n = r.patch.addModule ("noise");
            r.patch.connect (n, "white", m, "mod");
        }
        addCleanOutput (r.patch, m, type == "labyrinx" ? "mix" : "out");
        r.render (48000 * 2);
        CHECK (allFinite (r.L));
        const float rm = rms (r.L, 0, r.L.size());
        std::printf ("  %s peak %.3f rms %.4f\n", t, peak (r.L), rm);
        CHECK (rm > 0.005f);
        CHECK (peak (r.L) < 8.0f);
    }
    {   // Vocoder: ohne Modulator still, im Filterbank-Modus hoerbar
        Rig r;
        const int m = r.patch.addModule ("spectravoice");
        addCleanOutput (r.patch, m, "out");
        r.render (24000);
        const float silent = rms (r.L, 4000, 24000);
        Rig r2;
        const int m2 = r2.patch.addModule ("spectravoice");
        r2.patch.setParam (m2, "mode", 1.0f);
        addCleanOutput (r2.patch, m2, "out");
        r2.render (24000);
        const float bank = rms (r2.L, 4000, 24000);
        std::printf ("  spectravoice vocoder (no mod) %.5f, bank %.4f\n", silent, bank);
        CHECK (silent < 0.001f && bank > 0.05f);
    }
}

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
    testNoInput();
    testSerialization();
    testPresetsRender();
    testAllModulesRobust();
    testOddBlockSizes();
    testRemoveModule();
    testWestCoast();
    testNeutron();
    testMutableModules();
    testSystemModules();
    testSemiModular();
    testPaket5();
    testFixes();
    testHistory();
    testSound();
    testWaveShapes();
    testStarve();
    testStudio();
    testDesk32();
    testDeskParts();
    testRack();
    testFaceModules();
    testRetiredModules();
    testPolyMidi();

    std::printf ("\n%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
