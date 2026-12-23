#pragma once

#include "Dsp.h"
#include "DspBlocks.h"
#include "MidiUtil.h"

#include <algorithm>
#include <vector>

namespace mod
{
namespace blocks
{
/** Monophone MIDI-Notenverwaltung (letzte Taste hat Vorrang). */
struct MonoMidi
{
    std::vector<int> stack;
    int note = 60;
    bool gate = false;
    float bend = 0.0f;

    MonoMidi() { stack.reserve (128); }
    void reset() { stack.clear(); note = 60; gate = false; bend = 0.0f; }

    void handle (const MidiEv& e)
    {
        const int type = e.status & 0xF0;
        if (type == 0x90 && e.d2 > 0)
        {
            stack.erase (std::remove (stack.begin(), stack.end(), (int) e.d1), stack.end());
            stack.push_back (e.d1);
            note = e.d1;
            gate = true;
        }
        else if (type == 0x80 || (type == 0x90 && e.d2 == 0))
        {
            stack.erase (std::remove (stack.begin(), stack.end(), (int) e.d1), stack.end());
            if (stack.empty()) gate = false; else note = stack.back();
        }
        else if (type == 0xE0)
            bend = ((float) (e.d1 | (e.d2 << 7)) - 8192.0f) / 8192.0f;
        else if (type == 0xB0 && (e.d1 == 123 || e.d1 == 120))
        {
            stack.clear();
            gate = false;
        }
    }
};

/** Schrittgeber: interner Takt (BPM) oder externer Takt, mit Swing. */
struct StepClock
{
    double acc = 0.0;
    long long since = 1LL << 40;      // Samples seit dem letzten Schritt
    double period = 12000.0;
    bool odd = false;
    EdgeDetector ext;

    void reset() { acc = 1.0; since = 1LL << 40; odd = false; ext = {}; }

    /** @return true, wenn in diesem Sample ein Schritt faellig ist. */
    bool tick (bool extPatched, float extIn, float bpm, float stepsPerBeat, float swing, bool run, double sr)
    {
        bool fire = false;
        if (extPatched)
        {
            fire = ext.rising (extIn) && run;
        }
        else if (run)
        {
            const double rate = (double) bpm / 60.0 * (double) stepsPerBeat;   // Schritte pro Sekunde
            acc += rate / sr;
            const double len = odd ? 1.0 - (double) swing * 0.33 : 1.0 + (double) swing * 0.33;
            if (acc >= len) { acc -= len; fire = true; }
        }
        if (fire)
        {
            if (since < (1LL << 39)) period = 0.8 * period + 0.2 * (double) since;
            since = 0;
            odd = ! odd;
        }
        else if (since < (1LL << 39))
            ++since;
        return fire;
    }

    bool gateOn (float frac) const { return (double) since < (double) frac * period; }
};
} // namespace blocks
} // namespace mod
