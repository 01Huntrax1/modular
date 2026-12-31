#pragma once
/*
    Gemeinsames der Taschen-Synthesizer: Kopfzeile, 16 Schritt-Tasten mit LEDs, Noten je Schritt,
    Taktgeber, MIDI/Gate-Spiel und Speicherplaetze fuer mehrere Parts.
    Koordinaten sind Bildpunkte der Vorlagen (390 breit).
*/
#include "DeviceMore.h"

#include <atomic>

namespace mod::pocket
{
using namespace more;
using juce::String;
using juce::StringArray;

inline float expo (float lo, float hi, float t) { return lo * std::pow (hi / lo, clampv (t, 0.0f, 1.0f)); }

/** Zustandsvariables Filter (12 dB) mit Tief-, Band- und Hochpass. */
struct Tvf
{
    float s1 = 0, s2 = 0, lp = 0, bp = 0, hp = 0;
    void reset() { *this = {}; }
    void process (float x, float fc, float res, double sr)
    {
        const float g = std::tan (kPi * clampv (fc, 10.0f, 0.45f * (float) sr) / (float) sr);
        const float k = 2.0f - 1.96f * clampv (res, 0.0f, 1.0f);
        hp = (x - (g + k) * s1 - s2) / (1.0f + g * (g + k));
        bp = g * hp + s1; s1 = std::tanh ((g * hp + bp) * 0.5f) * 2.0f;
        lp = g * bp + s2; s2 = std::tanh ((g * bp + lp) * 0.25f) * 4.0f;
    }
};

/** Abklingende Huellkurve mit linearem Anstieg. */
struct Ad
{
    float v = 0.0f;
    bool rising = false;
    void trigger() { rising = true; }
    void reset() { v = 0.0f; rising = false; }
    float next (float attack, float decay, double sr)
    {
        if (rising)
        {
            v += 1.0f / std::max (1.0f, attack * (float) sr);
            if (v >= 1.0f) { v = 1.0f; rising = false; }
        }
        else
            v *= decayCoef (decay, sr);
        return v;
    }
};

class Pocket : public Panel
{
public:
    static constexpr int kSteps = 16;

    Pocket (const char* id, uint32_t top, uint32_t bottom, bool lightInk, const char* title, const char* sub,
            int numParts, bool stepNotes)
        : Panel (id, 390.0f, 300.0f, 3), parts (juce::jlimit (1, 12, numParts)), pitched (stepNotes)
    {
        face (top, bottom, lightInk);
        text (300, 12, title, 9);
        if (sub != nullptr) text (300, 23, sub, 4);
    }

    /** Am Ende des Konstruktors: Tempo, Start, Schritte, Buchsen. pattern: Bit 0 = Schritt 1. */
    void sequencer (float tempoX, float tempoY, float playX, float playY, std::initializer_list<int> pattern)
    {
        tempo = knob ("tempo", "Tempo", 40.0f, 240.0f, 120.0f, tempoX, tempoY, 17, "TEMPO", -16, kBlk, kWht);
        play = btn ("play", "Sequencer Start", playX, playY, 17, kRd, false);
        text (playX, playY + 14, "PLAY", 4);

        std::array<int, 12> pat {};
        int n = 0;
        for (int v : pattern) if (n < 12) pat[(size_t) n++] = v;

        for (int s = 0; s < kSteps; ++s)
        {
            const float x = 22.0f + 23.1f * (float) s;
            const String sid = "step" + String (s + 1);
            const int def = (pat[0] >> s) & 1;
            steps[(size_t) s] = push (sid.toRawUTF8(), ("Schritt " + String (s + 1)).toRawUTF8(), { "Off", "On" }, def, x, 207, 19,
                                      s % 4 == 0 ? 0xffb4b6bc : 0xff6a6c74, 6);
            text (x, 184, String (s + 1).toRawUTF8(), 4);
            led (x, 193, 7, kYl, sid.toRawUTF8(), 1);      // leuchtet: Schritt ist an
            led (x, 221, 5, kRd, ("@st" + String (s)).toRawUTF8(), 1);
            if (pitched)
            {
                notes[(size_t) s] = knob (("note" + String (s + 1)).toRawUTF8(), ("Note " + String (s + 1)).toRawUTF8(),
                                          -24.0f, 24.0f, 0.0f, x, 240, 17, nullptr, 0, kBlk, kWht);
                stored (notes[(size_t) s]);
            }
            stored (steps[(size_t) s]);
        }
        if (pitched) text (195, 254, "NOTE JE SCHRITT (HALBTOENE)", 4);

        iGate = ji ("gate", "Gate", 30, 280, "GATE", -13);
        iPitch = ji ("pitch", "Pitch", 68, 280, "PITCH", -13);
        iClock = ji ("clock", "Clock", 106, 280, "CLOCK", -13);
        iReset = ji ("reset", "Reset", 144, 280, "RESET", -13);
        oSync = jo ("sync", "Sync", 282, 280, "SYNC", -13);
        oL = jo ("outl", "Out L", 330, 280, "L", -13);
        oR = jo ("outr", "Out R", 368, 280, "R", -13);

        for (int p = 0; p < parts; ++p)
        {
            store[(size_t) p].resize (kept.size());
            for (size_t k = 0; k < kept.size(); ++k)
                store[(size_t) p][k] = paramInfo (kept[k]).def;
            const int bits = pat[(size_t) p];
            for (size_t k = 0; k < kept.size(); ++k)
                for (int s = 0; s < kSteps; ++s)
                    if (kept[k] == steps[(size_t) s]) store[(size_t) p][k] = (float) ((bits >> s) & 1);
        }
    }

    /** Regler, der je Part getrennt gespeichert wird (nur bei mehreren Parts wirksam). */
    void stored (int param) { kept.push_back (param); }
    void partSelector (int param) { partParam = param; }
    /** Grundwert eines Parts setzen (nur im Konstruktor) und ihn anzeigen. */
    void setStored (int partIndex, int param, float value)
    {
        for (size_t k = 0; k < kept.size(); ++k)
            if (kept[k] == param) store[(size_t) partIndex][k] = value;
        if (partIndex == lastPart) setParam (param, value);
    }
    void showPart() { for (size_t k = 0; k < kept.size(); ++k) setParam (kept[k], store[(size_t) lastPart][k]); }
    int part() const { return partParam < 0 ? 0 : juce::jlimit (0, parts - 1, sel (partParam)); }
    int numParts() const { return parts; }

    /** Wert eines gespeicherten Reglers fuer einen beliebigen Part (Audio-Thread). */
    float partValue (int partIndex, int param) const
    {
        if (partIndex == part()) return p (param);
        for (size_t k = 0; k < kept.size(); ++k)
            if (kept[k] == param) return store[(size_t) partIndex][k];
        return p (param);
    }

    int getParamRevision() const override { return revision.load(); }
    int panelState (const String& key) const override
    {
        return key.startsWith ("@st") ? (shownStep.load() == key.substring (3).getIntValue() ? 1 : 0) : -1;
    }

    void prepare (double s) override { sampleRate = s; prepareVoice(); reset(); }
    void reset() override
    {
        clk.reset(); gateEdge = {}; resetEdge = {}; midi.reset();
        step = -1; running = false; gateLeft = 0; held = 0.0f; syncLeft = 0;
        shownStep.store (-1);
        resetVoice();
    }

    String getExtraState() const override
    {
        if (parts <= 1) return extraData();
        String t = "P";
        for (int pt = 0; pt < parts; ++pt)
        {
            t << (pt > 0 ? "/" : "");
            for (size_t k = 0; k < kept.size(); ++k)
                t << (k > 0 ? "," : "") << String (pt == lastPart ? getParam (kept[k]) : store[(size_t) pt][k]);
        }
        const auto d = extraData();
        if (d.isNotEmpty()) t << "|" << d;
        return t;
    }

    void setExtraState (const String& s) override
    {
        if (parts <= 1) { setExtraData (s); return; }
        if (s.startsWith ("P"))
        {
            const auto all = StringArray::fromTokens (s.substring (1).upToFirstOccurrenceOf ("|", false, false), "/", "");
            for (int pt = 0; pt < juce::jmin (parts, all.size()); ++pt)
            {
                const auto vals = StringArray::fromTokens (all[pt], ",", "");
                for (size_t k = 0; k < kept.size() && (int) k < vals.size(); ++k)
                    store[(size_t) pt][k] = vals[(int) k].getFloatValue();
            }
            setExtraData (s.fromFirstOccurrenceOf ("|", false, false));
        }
        lastPart = part();
        showPart();
        revision.fetch_add (1);
    }

    void process (int n) override
    {
        switchPart();
        std::array<MidiEv, 64> events;
        const int numEv = collectMidi (ctx, n, events);
        int ev = 0;

        beginBlock();
        const bool run = on (play);
        if (run && ! running) { step = -1; clk.acc = 1.0; }
        running = run;
        if (! run) shownStep.store (-1);

        for (int i = 0; i < n; ++i)
        {
            bool newNote = false;
            while (ev < numEv && events[(size_t) ev].pos <= i)
            {
                const auto& e = events[(size_t) ev++];
                midi.handle (e);
                if ((e.status & 0xF0) == 0x90 && e.d2 > 0) newNote = true;
            }

            if (resetEdge.rising (sig (iReset, i))) { step = -1; clk.acc = 1.0; }
            const bool fire = clk.tick (isConnected (iClock), sig (iClock, i), p (tempo), 4.0f, swingAmount(), run, sampleRate);
            bool gate = false;

            if (isConnected (iGate))
            {
                if (gateEdge.rising (sig (iGate, i))) { held = sig (iPitch, i); triggerAll (held); }
                gate = gateEdge.high;
                if (gate) held = sig (iPitch, i);
            }
            else if (run)
            {
                if (fire)
                {
                    step = (step + 1) % kSteps;
                    shownStep.store (step);
                    syncLeft = (int) (0.004 * sampleRate);
                    for (int pt = 0; pt < parts; ++pt)
                        if (partValue (pt, steps[(size_t) step]) > 0.5f)
                        {
                            const float note = pitched ? std::round (partValue (pt, notes[(size_t) step])) / 12.0f : 0.0f;
                            held = note + sig (iPitch, i);
                            gateLeft = (int) (0.6 * clk.period);
                            trigger (pt, held);
                        }
                }
                gate = gateLeft > 0;
                if (gateLeft > 0) --gateLeft;
            }
            else
            {
                gate = midi.gate;
                if (gate) held = (float) (midi.note - 60) / 12.0f + midi.bend / 6.0f + sig (iPitch, i);
                if (newNote) triggerAll (held);
            }

            float l = 0.0f, r = 0.0f;
            render (i, gate, held, l, r);
            out (oL)[i] = sat (l);
            out (oR)[i] = sat (r);
            out (oSync)[i] = syncLeft > 0 ? 1.0f : 0.0f;
            if (syncLeft > 0) --syncLeft;
        }
    }

protected:
    virtual void prepareVoice() {}
    virtual void resetVoice() = 0;
    virtual void beginBlock() {}
    virtual void trigger (int partIndex, float pitch) = 0;
    virtual void render (int i, bool gate, float pitch, float& l, float& r) = 0;
    virtual float swingAmount() const { return 0.0f; }
    virtual String extraData() const { return {}; }
    virtual void setExtraData (const String&) {}

    /** Von Hand / MIDI gespielt: klingt der gewaehlte Part. */
    void triggerAll (float pitch) { trigger (part(), pitch); }

    MonoMidi midi;

private:
    /** Bei Wechsel des Parts die Regler umladen. */
    void switchPart()
    {
        if (parts <= 1) return;
        const int now = part();
        if (now == lastPart)
        {
            for (size_t k = 0; k < kept.size(); ++k) store[(size_t) now][k] = getParam (kept[k]);
            return;
        }
        for (size_t k = 0; k < kept.size(); ++k) setParamNow (kept[k], store[(size_t) now][k]);
        lastPart = now;
        revision.fetch_add (1);
    }

    int parts;
    bool pitched, running = false;
    int tempo = 0, play = 0, partParam = -1, step = -1, gateLeft = 0, lastPart = 0, syncLeft = 0;
    int iGate = 0, iPitch = 0, iClock = 0, iReset = 0, oSync = 0, oL = 0, oR = 0;
    float held = 0.0f;
    std::array<int, kSteps> steps {}, notes {};
    std::vector<int> kept;
    std::array<std::vector<float>, 12> store;
    std::atomic<int> shownStep { -1 }, revision { 0 };
    StepClock clk;
    EdgeDetector gateEdge, resetEdge;
};
} // namespace mod::pocket
