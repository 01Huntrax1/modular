// Prueft alle Module: Regler ohne Wirkung, ungueltige Werte, hohe Pegel, Rechenzeit.
// Aufruf: ModularAudit [Modul-ID ...]
#include "Engine/ModuleFactory.h"
#include "Engine/Patch.h"

#include <chrono>
#include <cmath>
#include <cstdio>

using namespace mod;

namespace
{
struct Run
{
    std::vector<float> data;
    bool finite = true;
    float peak = 0.0f;
    double seconds = 0.0;
};

/** scenario: 0 nur MIDI, 1 alles verbunden, 2 nur Audio/CV, 3 nur Gates (schnell) */
Run render (const juce::String& type, int scenario, int param, float value, int extreme = 0, double sr = 48000.0)
{
    Patch patch;
    patch.prepare (sr);
    const int noise = patch.addModule ("noise");
    const int saw = patch.addModule ("vco");
    const int slow = patch.addModule ("lfo");
    const int gate = patch.addModule ("lfo");
    patch.setParam (slow, "rate", 1.7f);
    patch.setParam (gate, "rate", scenario == 3 ? 40.0f : 5.0f);
    patch.setParam (gate, "unipolar", 1.0f);
    const int m = patch.addModule (type);
    auto* mod = patch.getModule (m);
    int audio = 0;
    for (const auto& in : mod->inputs())
    {
        const auto id = in.id.toLowerCase();
        const bool isGate = id.contains ("gate") || id.contains ("trig") || id.contains ("clk") || id.contains ("clock")
                         || id.contains ("sync") || id.contains ("reset") || id.contains ("step") || id.contains ("run") || id.contains ("hit");
        const bool isCv = id.contains ("cv") || id.contains ("pitch") || id.contains ("voct") || id.contains ("fm") || id.contains ("mod");
        if (id.contains ("reset") || id.contains ("stop") || id.contains ("rst")) continue;   // hielte Sequencer fest
        if (scenario == 1 || (scenario == 2 && ! isGate) || (scenario == 3 && isGate))
        {
            if (isGate) patch.connect (gate, "square", m, in.id);
            else if (isCv) patch.connect (slow, "sine", m, in.id);
            else if (++audio % 2) patch.connect (saw, "saw", m, in.id);
            else patch.connect (noise, "white", m, in.id);
        }
    }
    if (std::abs (extreme) >= 2)   // Grundstellung: alles halb aufgedreht, Schalter auf 1
        for (int k = 0; k < mod->numParams(); ++k)
        {
            const auto& pi = mod->paramInfo (k);
            mod->setParam (k, pi.type == ParamInfo::Type::Knob ? pi.min + (pi.max - pi.min) * (extreme > 0 ? 0.73f : 0.31f)
                                                              : std::min (std::abs (extreme) == 2 ? 1.0f : std::abs (extreme) == 3 ? pi.max : std::abs (extreme) == 4 ? 2.0f : 0.0f, pi.max));
        }
    else if (extreme != 0)
        for (int k = 0; k < mod->numParams(); ++k)
            mod->setParam (k, extreme > 0 ? mod->paramInfo (k).max : mod->paramInfo (k).min);
    if (param >= 0)
        mod->setParam (param, value);

    Run run;
    const int blocks = (int) (sr * 2.0) / kBlock;
    std::vector<float> L (kBlock), R (kBlock), inL (kBlock), inR (kBlock);
    const auto t0 = std::chrono::steady_clock::now();
    for (int b = 0; b < blocks; ++b)
    {
        juce::MidiBuffer midi;
        const int beat = blocks / 8;
        if (b % beat == 0) midi.addEvent (juce::MidiMessage::noteOn (1, 48 + (b / beat) * 5 % 24, (juce::uint8) (60 + b % 60)), 0);
        if (b % beat == beat / 3) midi.addEvent (juce::MidiMessage::controllerEvent (1, 1, (b / beat) * 16 % 127), 0);
        if (b % beat == beat / 2) midi.addEvent (juce::MidiMessage::pitchWheel (1, 8192 + (b / beat) * 500), 1);
        if (b % beat == beat * 2 / 3) midi.addEvent (juce::MidiMessage::noteOff (1, 48 + (b / beat) * 5 % 24), 0);
        for (int i = 0; i < kBlock; ++i)
        {
            inL[(size_t) i] = 0.5f * std::sin ((float) (b * kBlock + i) * 0.03f);
            inR[(size_t) i] = 0.3f * std::sin ((float) (b * kBlock + i) * 0.07f);
            L[(size_t) i] = R[(size_t) i] = 0.0f;
        }
        ProcessContext c;
        c.midi = &midi;
        c.inL = inL.data(); c.inR = inR.data();
        c.outL = L.data(); c.outR = R.data();
        c.sampleRate = sr;
        c.hostPlaying = c.hostHasPosition = true;
        c.ppq = (double) (b * kBlock) * 120.0 / (60.0 * sr);
        c.macros.fill (0.5f);
        patch.process (c, kBlock);
        auto take = [&run] (float v)
        {
            if (! std::isfinite (v)) run.finite = false;
            run.peak = std::max (run.peak, std::abs (v));
            run.data.push_back (v);
        };
        for (int o = 0; o < (int) mod->outputs().size(); ++o)
            for (int i = 0; i < kBlock; i += 3)
                take (mod->getOutputBuffer (o)[(size_t) i]);
        if (mod->outputs().empty())
            for (int i = 0; i < kBlock; i += 3) { take (L[(size_t) i]); take (R[(size_t) i]); }
    }
    run.seconds = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
    return run;
}

bool differs (const Run& a, const Run& b)
{
    for (size_t i = 0; i < std::min (a.data.size(), b.data.size()); ++i)
        if (std::abs (a.data[i] - b.data[i]) > 1.0e-5f) return true;
    return false;
}
} // namespace

int main (int argc, char** argv)
{
    juce::StringArray only;
    for (int i = 1; i < argc; ++i) only.add (argv[i]);

    for (const auto& t : moduleTypes())
    {
        if (! only.isEmpty() && ! only.contains (t.id)) continue;
        auto probe = t.create();
        Run base[4];
        for (int s = 0; s < 4; ++s) base[s] = render (t.id, s, -1, 0.0f);

        float peakAll = 0.0f;
        bool finite = true;
        for (auto& b : base) { peakAll = std::max (peakAll, b.peak); finite &= b.finite; }
        for (int ext : { -1, 1 })
            for (double sr : { 22050.0, 96000.0 })
            {
                const auto r = render (t.id, 1, -1, 0.0f, ext, sr);
                finite &= r.finite;
                peakAll = std::max (peakAll, r.peak);
            }
        if (! finite) std::printf ("NAN   %s\n", t.id.toRawUTF8());
        if (peakAll > 6.0f) std::printf ("LOUD  %s %.1f\n", t.id.toRawUTF8(), peakAll);
        if (base[1].seconds > 0.06) std::printf ("CPU   %s %.1f%%\n", t.id.toRawUTF8(), base[1].seconds / 2.0 * 100.0);
        if (probe->outputs().size() > 0 && std::max ({ base[0].peak, base[1].peak, base[2].peak, base[3].peak }) < 1.0e-4f)
            std::printf ("MUTE  %s\n", t.id.toRawUTF8());

        for (int k = 0; k < probe->numParams(); ++k)
        {
            const auto& pi = probe->paramInfo (k);
            bool alive = false;
            std::vector<float> values;
            if (pi.type == ParamInfo::Type::Knob) values = { pi.max, pi.min, pi.min + (pi.max - pi.min) * 0.37f };
            else for (int v = 0; v <= (int) pi.max; ++v) values.push_back ((float) v);
            for (int s : { 1, 0, 2, 3 })
            {
                for (float v : values)
                    if (std::abs (v - pi.def) > 1.0e-6f && differs (base[s], render (t.id, s, k, v))) { alive = true; break; }
                if (alive) break;
            }
            // zweiter Versuch mit anderer Grundstellung (manche Regler wirken nur zusammen mit anderen)
            for (int ext : { 2, -2, 3, -4, 5 })
            {
                if (alive) break;
                for (int s : { 1, 3 })
                {
                    const auto ref = render (t.id, s, -1, 0.0f, ext);
                    for (float v : values)
                        if (differs (ref, render (t.id, s, k, v, ext))) { alive = true; break; }
                    if (alive) break;
                }
            }
            if (! alive) std::printf ("DEAD  %s %s\n", t.id.toRawUTF8(), pi.id.toRawUTF8());
        }
        std::fflush (stdout);
    }
    std::printf ("DONE\n");
    return 0;
}
