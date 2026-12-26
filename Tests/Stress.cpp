// Haertetest fuer Rueckkopplungen (No-Input-Mixing): jedes Modul auf sich selbst gepatcht und
// zufaellige Netze mit Umstecken im laufenden Betrieb. Aufruf: ModularStress [self|net] [Start] [Anzahl]
#include "Engine/ModuleFactory.h"
#include "Engine/Patch.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#ifndef _WIN32
#include <unistd.h>
#endif

using namespace mod;

namespace
{
void runBlocks (Patch& patch, juce::Random& rng, double sr, int blocks)
{
    static float outL[2048], outR[2048], inL[2048], inR[2048];
    for (int b = 0; b < blocks; ++b)
    {
        const int n = 1 + rng.nextInt (b % 4 == 0 ? 1024 : 256);
        juce::MidiBuffer midi;
        if (rng.nextInt (6) == 0) midi.addEvent (juce::MidiMessage::noteOn (1 + rng.nextInt (16), rng.nextInt (128), (juce::uint8) (1 + rng.nextInt (127))), rng.nextInt (n));
        if (rng.nextInt (8) == 0) midi.addEvent (juce::MidiMessage::noteOff (1, rng.nextInt (128)), rng.nextInt (n));
        if (rng.nextInt (20) == 0) midi.addEvent (juce::MidiMessage::pitchWheel (1, rng.nextInt (16384)), rng.nextInt (n));
        if (rng.nextInt (20) == 0) midi.addEvent (juce::MidiMessage::controllerEvent (1, rng.nextInt (128), rng.nextInt (128)), rng.nextInt (n));
        for (int i = 0; i < n; ++i) { inL[i] = rng.nextFloat() * 2 - 1; inR[i] = rng.nextFloat() * 2 - 1; }
        ProcessContext c;
        c.midi = &midi; c.sampleRate = sr;
        c.inL = inL; c.inR = inR; c.outL = outL; c.outR = outR;
        c.bpm = 20.0 + rng.nextInt (280); c.hostPlaying = c.hostHasPosition = rng.nextBool();
        c.ppq = (double) b * 0.37;
        c.macros.fill (rng.nextFloat());
        patch.process (c, n);
    }
}

void shake (Patch& patch, juce::Random& rng)
{
    for (auto& m : patch.getModules())
        for (int k = 0; k < m->numParams(); ++k)
        {
            if (rng.nextInt (3) != 0) continue;
            const auto& pi = m->paramInfo (k);
            const int pick = rng.nextInt (4);
            m->setParam (k, pick == 0 ? pi.min : pick == 1 ? pi.max : pi.min + (pi.max - pi.min) * rng.nextFloat());
        }
}

void allToAll (Patch& patch, int src, int dst, juce::Random& rng, int percent)
{
    auto* s = patch.getModule (src);
    auto* d = patch.getModule (dst);
    for (int o = 0; o < (int) s->outputs().size(); ++o)
        for (int i = 0; i < (int) d->inputs().size(); ++i)
            if (rng.nextInt (100) < percent) patch.connect (src, o, dst, i);
}
} // namespace

int main (int argc, char** argv)
{
    const bool net = argc > 1 && std::strcmp (argv[1], "net") == 0;
    const int start = argc > 2 ? std::atoi (argv[2]) : 0;
    const auto& types = moduleTypes();
    const int count = argc > 3 ? std::atoi (argv[3]) : (net ? 400 : (int) types.size());
    const double rates[4] = { 44100.0, 22050.0, 96000.0, 192000.0 };

    for (int n = start; n < std::min (start + count, net ? start + count : (int) types.size()); ++n)
    {
        juce::Random rng (1234 + n);
        const double sr = rates[n % 4];
        Patch patch;
        patch.prepare (sr);
        const int noise = patch.addModule ("noise");
        const int out = patch.addModule ("output");
#ifndef _WIN32
        alarm (90);      // Haenger wird als Absturz gemeldet
#endif
        auto report = [&patch]
        {
            for (auto& mm : patch.getModules())
                if (mm->getFaults() > 0) std::printf ("FAULT %s %d\n", mm->typeId.toRawUTF8(), mm->getFaults());
        };

        if (! net)
        {
            std::printf ("CASE %d %s\n", n, types[(size_t) n].id.toRawUTF8());
            std::fflush (stdout);
            const int m = patch.addModule (types[(size_t) n].id);
            allToAll (patch, m, m, rng, 100);
            allToAll (patch, noise, m, rng, 30);
            allToAll (patch, m, out, rng, 100);
            for (int round = 0; round < 12; ++round)
            {
                if (round > 0) shake (patch, rng);
                runBlocks (patch, rng, sr, 25);
            }
            report();
        }
        else
        {
            std::vector<int> ids;
            juce::String names;
            for (int k = 0; k < 8; ++k)
            {
                const auto& t = types[(size_t) rng.nextInt ((int) types.size())];
                ids.push_back (patch.addModule (t.id));
                names << t.id << " ";
            }
            std::printf ("CASE %d %s\n", n, names.toRawUTF8());
            std::fflush (stdout);
            for (int round = 0; round < 10; ++round)
            {
                for (int k = 0; k < 5; ++k)
                    allToAll (patch, ids[(size_t) rng.nextInt (8)], ids[(size_t) rng.nextInt (8)], rng, 25);
                allToAll (patch, ids[(size_t) rng.nextInt (8)], out, rng, 40);
                while (patch.getCables().size() > 60)
                    patch.disconnect (patch.getCables()[(size_t) rng.nextInt ((int) patch.getCables().size())].id);
                if (rng.nextInt (3) == 0)
                {
                    const size_t slot = (size_t) rng.nextInt (8);
                    patch.removeModule (ids[slot]);
                    ids[slot] = patch.addModule (types[(size_t) rng.nextInt ((int) types.size())].id);
                }
                shake (patch, rng);
                runBlocks (patch, rng, sr, 15);
                report();
            }
        }
    }
    std::printf ("DONE\n");
    return 0;
}
