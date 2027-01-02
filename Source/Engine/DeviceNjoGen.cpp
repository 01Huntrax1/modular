/*
    Die Noten-Generatoren aus Njohrr (GPL-3) als Eurorack-Module: 303, Euclid, Melodic, Generative,
    Galton, Bounce, Cellular, Plinko, Hanenbow und Luminaria. Der Rechenkern (Njo/NjoSeqGen.h) ist
    aus dem Original uebertragen; hier sitzen nur Bedienfeld, Takt und die vier Stimmausgaenge.
*/
#include "DeviceMore.h"
#include "MidiUtil.h"
#include "Njo/NjoSeqGen.h"
#include "Njo/NjoSeqTypes.h"

#include <cstring>

namespace mod
{
namespace
{
using namespace more;
using juce::String;
using juce::StringArray;

const StringArray kDivs { "8/1", "4/1", "2/1", "1/1", "1/2.", "1/2", "1/2T", "1/4.", "1/4", "1/4T", "1/8.", "1/8", "1/8T", "1/16.", "1/16", "1/16T", "1/32", "1/32T" };
const float kBeats[18] = { 32.0f, 16.0f, 8.0f, 4.0f, 3.0f, 2.0f, 4.0f / 3.0f, 1.5f, 1.0f, 2.0f / 3.0f, 0.75f, 0.5f, 1.0f / 3.0f, 0.375f, 0.25f, 1.0f / 6.0f, 0.125f, 1.0f / 12.0f };
const StringArray kScales { "Chromatic", "Major", "Minor", "Dorian", "Phrygian", "Lydian", "Mixolydian", "Harm. Minor", "Pent. Major", "Pent. Minor", "Blues", "Whole Tone" };
const StringArray kChords { "None", "Octave", "Fifth", "Major", "Minor", "Sus4", "Maj7", "Min7", "Dim" };
const StringArray kOffOn { "Off", "On" };
const StringArray kBoards { "Pegs", "Zigzag", "Funnel", "Staircase", "Random" };

constexpr uint32_t kAmber = 0xffffc98a;
constexpr int kTick = 8;   // der Kern rechnet alle 8 Samples

// Nummern wie Arp Mode im Original
struct GenDef { int mode; const char* id; const char* name; const char* title; int hp; float gate; };
const GenDef kGens[] = {
    { 5,  "x_nj_303",    "NJ 303 Sequencer", "NJ 303",        24, 0.6f },
    { 6,  "x_nj_euclid", "NJ Euclid",        "NJ EUCLID",     16, 0.6f },
    { 7,  "x_nj_melod",  "NJ Melodic",       "NJ MELODIC",    24, 0.6f },
    { 8,  "x_nj_gener",  "NJ Generative",    "NJ GENERATIVE", 16, 0.6f },
    { 9,  "x_nj_galton", "NJ Galton",        "NJ GALTON",     16, 0.6f },
    { 10, "x_nj_bounce", "NJ Bounce",        "NJ BOUNCE",     16, 0.6f },
    { 11, "x_nj_cell",   "NJ Cellular",      "NJ CELLULAR",   16, 0.6f },
    { 12, "x_nj_plinko", "NJ Plinko",        "NJ PLINKO",     16, 0.6f },
    { 13, "x_nj_hanen",  "NJ Hanenbow",      "NJ HANENBOW",   16, 0.6f },
    { 14, "x_nj_lumin",  "NJ Luminaria",     "NJ LUMINARIA",  16, 0.6f },
};

const njofx::NjoSeqParam& spec (int id)
{
    for (const auto& s : njofx::kSeqParams)
        if (s.id == id) return s;
    static const njofx::NjoSeqParam none { 0, 0.0f, 1.0f, 0.0f };
    jassertfalse;
    return none;
}

class NjoGen : public Panel
{
public:
    explicit NjoGen (const GenDef& d) : Panel (d.id, (float) d.hp * 30.0f, 760.0f, 3), def (d)
    {
        face (0xff2b2833, 0xff15131a, true);
        const float w = (float) d.hp * 30.0f;
        text (w * 0.5f, 22, d.title, 8);
        pSync = stp ("sync", "Sync", { "Free", "Sync" }, 1, 60, 66, 112, "SYNC");
        pDiv = stp ("div", "Division", kDivs, d.mode == 5 || d.mode == 6 || d.mode == 7 ? 14 : 11, 180, 66, 112, "DIVISION");
        pAuto = stp ("auto", "Play Without Keys", { "Keys Only", "Auto" }, 1, 300, 66, 112, "NOTES");
        pLatch = stp ("latch", "Latch", kOffOn, 0, 420, 66, 112, "LATCH");
        pRate = kn ("rate", "Rate", 0.25f, 30.0f, 6.0f, "Hz", 5.0f, 0.0f, 60, 120, "RATE", 34);
        pRoot = kn ("root", "Root Note", 24.0f, 84.0f, d.mode == 5 ? 36.0f : 48.0f, "", 0.0f, 1.0f, 180, 120, "ROOT", 34);
        pGate = kn ("gatelen", "Gate", 0.05f, 1.0f, d.gate, "", 0.0f, 0.0f, 300, 120, "GATE", 34);
        led (420, 120, 14, 0xffff8a1e, "@on", 1);
        layout();

        const auto x = [] (int k) { return 44.0f + 56.0f * (float) k; };
        iClock = ji ("clock", "Clock", x (0), 586, "CLOCK", -28);
        iReset = ji ("reset", "Reset", x (1), 586, "RESET", -28);
        iVoct = ji ("voct", "V/Oct In", x (2), 586, "V/OCT", -28);
        iGate = ji ("gate", "Gate In", x (3), 586, "GATE", -28);
        static const char* const pid[4] = { "p1", "p2", "p3", "p4" };
        static const char* const gid[4] = { "g1", "g2", "g3", "g4" };
        static const char* const vid[4] = { "v1", "v2", "v3", "v4" };
        for (int v = 0; v < 4; ++v)
        {
            const String n (v + 1);
            oPitch[v] = jo (pid[v], ("V/Oct " + n).toRawUTF8(), x (v), 644, ("V/OCT " + n).toRawUTF8(), -28);
            oGate[v] = jo (gid[v], ("Gate " + n).toRawUTF8(), x (v), 702, ("GATE " + n).toRawUTF8(), -28);
            oVel[v] = jo (vid[v], ("Velocity " + n).toRawUTF8(), x (v + 4), d.mode == 5 ? 644.0f : 702.0f, ("VEL " + n).toRawUTF8(), -28);
        }
    }

    void prepare (double s) override { Module::prepare (s); build(); }
    void reset() override { build(); }
    int panelState (const String& key) const override { return key == "@on" ? lit.load() : -1; }

    void process (int n) override
    {
        if (core == nullptr) build();
        auto& c = *core;

        for (auto& b : binds)
        {
            const float v = p (b.param) + b.offset;
            if (v != b.last) { b.last = v; c.set (b.id, v); }
        }
        if (def.mode == 12 && sel (pBoard) != board) { board = sel (pBoard); writeBoard(); }

        const bool ext = isConnected (iClock), latch = sel (pLatch) == 1, autoPlay = sel (pAuto) == 1;
        const int div = sel (pDiv);
        const float bpm = ctx != nullptr && ctx->bpm > 1.0 ? (float) ctx->bpm : 120.0f;
        c.hostBpm = bpm;
        c.arpMode = (float) def.mode;
        c.arpGate = p (pGate);
        c.arpDiv = (float) div;
        c.arpLatch = latch ? 1.0f : 0.0f;
        c.arpSync = ! ext && sel (pSync) == 1 ? 1.0f : 0.0f;
        const float dt = (float) kTick / (float) sampleRate;

        std::array<MidiEv, 128> ev;
        const int numEv = collectMidi (ctx, n, ev);
        int e = 0;

        for (int i = 0; i < n; ++i)
        {
            while (e < numEv && ev[(size_t) e].pos <= i)
            {
                const auto& m = ev[(size_t) e++];
                const int type = m.status & 0xf0;
                if (type == 0x90 && m.d2 > 0) { dropAuto(); c.arpPress (m.d1, (float) m.d2 / 127.0f); ++held; }
                else if (type == 0x80 || type == 0x90) { c.arpRelease (m.d1); held = std::max (0, held - 1); }
                else if (type == 0xb0 && (m.d1 == 120 || m.d1 == 123)) panic();
            }
            const bool g = sig (iGate, i) > 0.5f;
            if (g && ! gateIn)
            {
                dropAuto();
                extNote = juce::jlimit (0, 127, 60 + (int) std::lround (12.0f * sig (iVoct, i)));
                c.arpPress (extNote, 1.0f); ++held; extHeld = true;
            }
            else if (! g && extHeld) { c.arpRelease (extNote); held = std::max (0, held - 1); extHeld = false; }
            gateIn = g;

            // ohne Tasten spielt der Grundton-Regler
            const int root = (int) std::lround (p (pRoot));
            if (autoPlay && held == 0 && (autoNote != root) && (! latch || c.arpN == 0 || autoNote >= 0))
            {
                dropAuto();
                c.arpKeys = 0; c.arpN = 0;
                c.arpPress (root, 0.8f);
                autoNote = root;
            }
            else if (! autoPlay) dropAuto();

            if (sig (iReset, i) > 0.5f && ! resetIn) restart();
            resetIn = sig (iReset, i) > 0.5f;

            bool edge = false;
            if (ext)
            {
                const bool k = sig (iClock, i) > 0.5f;
                edge = k && ! clockIn;
                clockIn = k;
                ++since;
                if (edge)
                {
                    if (since < (int) (4.0 * sampleRate)) period = since;
                    since = 0;
                }
            }

            if (--count <= 0 || edge)
            {
                count = kTick;
                if (ext)
                {
                    c.arpRate = period > 0 ? (float) (sampleRate / (double) period) : 0.01f;
                    if (edge) c.arpPh = 1.0f;
                }
                else c.arpRate = p (pRate);
                now = i;
                c.arpTick (edge ? 0.0f : dt);
                if (ext && ! edge && c.arpPh > 0.999f) c.arpPh = 0.999f;   // wartet auf den naechsten Takt
            }

            for (int v = 0; v < 4; ++v)
            {
                auto& o = voice[(size_t) v];
                o.pitch += (o.target - o.pitch) * o.glide;
                out (oPitch[v])[i] = o.pitch;
                const bool on = o.note >= 0 && o.gap <= 0;
                if (o.gap > 0) --o.gap;
                out (oGate[v])[i] = on ? 1.0f : 0.0f;
                out (oVel[v])[i] = o.vel;
            }
        }
        int playing = 0;
        for (const auto& o : voice) playing |= o.note >= 0 ? 1 : 0;
        lit.store (playing);
    }

private:
    struct Bind { int param, id; float offset, last = -1.0e9f; };
    struct Voice { int note = -1, gap = 0; float pitch = 0.0f, target = 0.0f, vel = 0.0f, glide = 1.0f; uint32_t age = 0; };

    const GenDef& def;
    std::vector<Bind> binds;
    std::unique_ptr<njofx::NjoSeqCore> core;
    std::array<Voice, 4> voice;
    int pSync = 0, pDiv = 0, pAuto = 0, pLatch = 0, pRate = 0, pRoot = 0, pGate = 0, pBoard = 0;
    int iClock = 0, iReset = 0, iVoct = 0, iGate = 0, oPitch[4] {}, oGate[4] {}, oVel[4] {};
    int held = 0, extNote = 0, autoNote = -1, since = 0, period = 0, count = 0, board = 0, now = 0;
    bool gateIn = false, extHeld = false, resetIn = false, clockIn = false;
    uint32_t order = 0;
    std::atomic<int> lit { 0 };

    // ---------------------------------------------------------------- Rechenkern
    void build()
    {
        core.reset (new njofx::NjoSeqCore());
        auto& c = *core;
        c.sampleRate = sampleRate;
        c.period = 1.0 / sampleRate;
        for (int k = 0; k < 18; ++k) c.divBeats.at (k) = kBeats[k];
        c.syncBpmOver = 0.0f;
        c.hostBpm = 120.0f;
        c.noiseState = 22222;
        c.onNote = [] (int, float) {};
        c.offNote = [] (int) {};
        for (const auto& s : njofx::kSeqParams) c.set (s.id, s.def);

        // Aufwaermen, damit alle Speicher angelegt sind, bevor der Audio-Thread rechnet
        c.arpOn = 1.0f; c.arpMode = (float) def.mode; c.arpSync = 0.0f; c.arpRate = 20.0f; c.arpGate = 0.6f;
        c.arpPress (48, 0.8f);
        for (int k = 0; k < 3000; ++k) c.arpTick (0.001f);
        c.arpRelease (48);
        c.arpTick (0.001f);
        c.noiseState = 22222;

        c.onNote = [this] (int note, float v) { noteOn (note, v); };
        c.offNote = [this] (int note) { noteOff (note); };
        for (auto& b : binds) b.last = -1.0e9f;
        voice = {};
        held = 0; autoNote = -1; since = 0; period = 0; count = 0; board = 0;
        gateIn = extHeld = resetIn = clockIn = false;
    }
    void dropAuto()
    {
        if (autoNote < 0) return;
        core->arpKeys = 0; core->arpN = 0;
        autoNote = -1;
    }
    void panic()
    {
        core->sqAllOff();
        core->arpKeys = 0; core->arpN = 0; held = 0; autoNote = -1;
        for (auto& o : voice) o.note = -1;
    }
    void restart()
    {
        core->sqAllOff();
        core->arpStep = 0;
        core->arpPh = 1.0f;
        for (auto& o : voice) o.note = -1;
        count = 0;
    }

    void noteOn (int note, float v)
    {
        const bool mono = def.mode == 5;
        size_t pick = 0;
        if (! mono)
        {
            uint32_t best = 0xffffffffu;
            for (size_t k = 0; k < voice.size(); ++k)
            {
                const auto& o = voice[k];
                // frei vor belegt, sonst die aelteste
                const uint32_t rank = o.note == note ? 0u : (o.note < 0 ? o.age + 1u : o.age + 0x80000000u);
                if (rank < best) { best = rank; pick = k; }
            }
        }
        auto& o = voice[pick];
        const bool slide = mono && o.note >= 0;
        if (! slide && o.age != 0) o.gap = (int) (0.001 * sampleRate);   // neu anschlagen
        o.note = note;
        o.vel = v;
        o.target = (float) (note - 60) / 12.0f;
        o.glide = slide ? 1.0f - std::exp (-1.0f / (0.02f * (float) sampleRate)) : 1.0f;
        o.age = ++order;
    }
    void noteOff (int note)
    {
        for (auto& o : voice)
            if (o.note == note) o.note = -1;
    }

    // ---------------------------------------------------------------- Bedienfeld
    int stp (const char* id, const char* name, const StringArray& items, int d, float x, float y, float w, const char* label)
    {
        const int i = addParam (ParamInfo::choice (id, name, items, d));
        a.add (Abs::K::Param, id, X (x - w * 0.5f) / 2, X (y - 13) / 2, X (w) / 2, X (26) / 2, 12, kAmber);
        if (label != nullptr) text (x, y - 20, label, 4);
        return i;
    }
    int kn (const String& id, const String& name, float lo, float hi, float d, const char* unit, float mid, float step,
            float x, float y, const char* label, float size)
    {
        const int i = addParam (ParamInfo::knob (id, name, lo, hi, d, unit, mid, step));
        a.knob (id, X (x), X (y), D (size), kBlk, kWht);
        if (label != nullptr) text (x, y + size * 0.5f + 12.0f, label, 4);
        return i;
    }
    // Regler, Wahlfeld, Taster und Drehschalter des Rechenkerns; Bereich und Vorgabe aus dem Original
    void bind (int param, int id, float offset) { binds.push_back ({ param, id, offset }); }
    void ck (int id, const String& name, float x, float y, const char* label, float size = 34.0f)
    {
        const auto& s = spec (id);
        const float step = s.hi - s.lo > 1.5f ? 1.0f : 0.0f;
        bind (kn ("n" + String (id), name, s.lo, s.hi, s.def, "", 0.0f, step, x, y, label, size), id, 0.0f);
    }
    void cs (int id, const char* name, const StringArray& items, float x, float y, float w, const char* label)
    {
        const auto& s = spec (id);
        const String pid = "n" + String (id);
        bind (stp (pid.toRawUTF8(), name, items, (int) (s.def - s.lo), x, y, w, label), id, s.lo);
    }
    void cb (int id, const String& name, float x, float y, float size = 20.0f)
    {
        const String pid = "n" + String (id);
        bind (push (pid.toRawUTF8(), name.toRawUTF8(), kOffOn, (int) spec (id).def, x, y, size, 0xffff8a1e, 6), id, 0.0f);
    }
    void cr (int id, const String& name, const StringArray& items, float x, float y, float size)
    {
        const auto& s = spec (id);
        const String pid = "n" + String (id);
        bind (rot (pid.toRawUTF8(), name.toRawUTF8(), items, (int) (s.def - s.lo), x, y, size, kBlk), id, s.lo);
    }
    void grid (std::initializer_list<std::pair<int, const char*>> list, int cols, float x0, float dx, float y0, float dy)
    {
        int k = 0;
        for (const auto& it : list)
        {
            ck (it.first, it.second, x0 + dx * (float) (k % cols), y0 + dy * (float) (k / cols), it.second);
            ++k;
        }
    }

    void layout()
    {
        switch (def.mode)
        {
            case 5:
                for (int s = 0; s < 16; ++s)
                {
                    const float x = 66.0f + 41.0f * (float) s;
                    const int base = 5200 + 4 * s;
                    const String n = "Step " + String (s + 1);
                    ck (base, n + " Note", x, 220, nullptr, 30);
                    cb (base + 3, n + " Gate", x, 300);
                    cb (base + 1, n + " Accent", x, 365);
                    cb (base + 2, n + " Slide", x, 430);
                    text (x, 262, String (s + 1).toRawUTF8(), 4);
                }
                text (26, 220, "NOTE", 4); text (26, 300, "GATE", 4); text (26, 365, "ACC", 4); text (26, 430, "SLIDE", 4);
                ck (5264, "Length", 66, 500, "LENGTH");
                break;
            case 6:
            {
                static const char* const head[7] = { "ON", "STEPS", "PULSES", "ROTATE", "OFFSET", "PROB", "RATCHET" };
                for (int c = 0; c < 7; ++c) text (48.0f + 64.0f * (float) c, 185, head[c], 4);
                for (int l = 0; l < 4; ++l)
                {
                    const float y = 235.0f + 90.0f * (float) l;
                    const int base = 5710 + 7 * l;
                    const String n = "Lane " + String (l + 1) + " ";
                    cb (base, n + "On", 48, y, 26);
                    static const char* const part[6] = { "Steps", "Pulses", "Rotation", "Offset", "Probability", "Ratchet" };
                    for (int c = 0; c < 6; ++c) ck (base + 1 + c, n + part[c], 112.0f + 64.0f * (float) c, y, nullptr);
                    text (48, y + 30, String (l + 1).toRawUTF8(), 4);
                }
                break;
            }
            case 7:
            {
                // Zeilen: Note, Velocity, Length, Chord, Probability, Ratchet, Gate
                static const char* const row[7] = { "NOTE", "VEL", "LEN %", "CHORD", "PROB", "RATCH", "GATE" };
                static const char* const name[6] = { " Note", " Velocity", " Length", " Chord", " Probability", " Ratchet" };
                for (int r = 0; r < 7; ++r) text (24, 190.0f + 49.0f * (float) r, row[r], 4);
                for (int s = 0; s < 16; ++s)
                {
                    const float x = 66.0f + 41.0f * (float) s;
                    const String n = "Step " + String (s + 1);
                    for (int r = 0; r < 6; ++r) ck (5801 + 64 * r + s, n + name[r], x, 190.0f + 49.0f * (float) r, nullptr, 28);
                    cb (5801 + 64 * 6 + s, n + " Gate", x, 484);
                    text (x, 514, String (s + 1).toRawUTF8(), 4);
                }
                text (360, 540, "CHORD: 0 NONE - OCT - 5TH - MAJ - MIN - SUS4 - MAJ7 - MIN7 - DIM", 4);
                ck (5800, "Length", 690, 120, "LENGTH");
                break;
            }
            case 8:
                cs (5750, "Type", { "Turing Machine", "Random Walk" }, 130, 205, 190, "TYPE");
                cs (5751, "Scale", kScales, 350, 205, 190, "SCALE");
                grid ({ { 5752, "RANGE" }, { 5753, "SHIFT" }, { 5754, "LOOP" }, { 5755, "MUTATION" }, { 5756, "MAX STEP" }, { 5757, "BIAS" },
                        { 5758, "REST" }, { 5759, "RATCHET" } }, 4, 60, 120, 300, 100);
                break;
            case 9:
                cs (6301, "Scale", kScales, 130, 205, 190, "SCALE");
                cs (6310, "Chord", kChords, 350, 205, 190, "CHORD");
                grid ({ { 6300, "ROWS" }, { 6302, "RANGE" }, { 6303, "SHIFT" }, { 6304, "DROP X" }, { 6305, "BIAS" }, { 6306, "MOMENTUM" }, { 6307, "BALLS" },
                        { 6308, "NOTE LEN" }, { 6309, "LOOP" }, { 6311, "VELOCITY" }, { 6312, "REST" }, { 6313, "SEED" }, { 6314, "VEL SPRD" } }, 5, 48, 96, 290, 95);
                break;
            case 10:
                cs (6324, "Scale", kScales, 86, 205, 140, "SCALE");
                cs (6330, "Chord", kChords, 240, 205, 140, "CHORD");
                cs (6333, "Direction", { "Up", "Down", "Ping Pong" }, 394, 205, 140, "DIRECTION");
                grid ({ { 6320, "START GAP" }, { 6321, "DECAY" }, { 6322, "BOUNCES" }, { 6323, "PITCH STEP" }, { 6325, "RANGE" }, { 6326, "SHIFT" },
                        { 6327, "VEL DECAY" }, { 6328, "PAUSE" }, { 6329, "NOTE LEN" }, { 6331, "VELOCITY" }, { 6332, "REST" } }, 4, 60, 120, 290, 95);
                break;
            case 11:
                cs (6342, "Scale", kScales, 130, 205, 190, "SCALE");
                cs (6351, "Chord", kChords, 350, 205, 190, "CHORD");
                grid ({ { 6340, "RULE" }, { 6341, "CELLS" }, { 6343, "RANGE" }, { 6344, "SHIFT" }, { 6345, "MUTATION" }, { 6346, "NOTE LEN" },
                        { 6347, "VELOCITY" }, { 6348, "MAX NOTES" }, { 6349, "REST" }, { 6350, "EVERY" } }, 4, 60, 120, 300, 100);
                break;
            case 12:
                pBoard = stp ("board", "Board", kBoards, 0, 86, 205, 140, "BOARD");
                cs (6365, "Scale", kScales, 240, 205, 140, "SCALE");
                cs (6370, "Chord", kChords, 394, 205, 140, "CHORD");
                grid ({ { 6360, "BALLS" }, { 6361, "SPEED" }, { 6364, "GRAVITY" }, { 6362, "BOUNCE" }, { 6363, "SWAY" }, { 6374, "SIZE" }, { 6372, "DROP X" },
                        { 6373, "SPREAD" }, { 6366, "RANGE" }, { 6367, "SHIFT" }, { 6368, "NOTE LEN" }, { 6369, "VELOCITY" }, { 6371, "REST" } }, 5, 48, 96, 290, 95);
                break;
            case 13:
            {
                cs (6705, "Scale", kScales, 130, 178, 190, nullptr);
                cs (6710, "Chord", kChords, 350, 178, 190, nullptr);
                grid ({ { 6700, "FROGS" }, { 6701, "SPEED" }, { 6702, "GRAVITY" }, { 6703, "JUMP" }, { 6704, "BOUNCE" }, { 6706, "RANGE" }, { 6707, "SHIFT" },
                        { 6708, "LENGTH" }, { 6709, "VEL" }, { 6711, "REST" }, { 6712, "SPAWN" }, { 6713, "SPREAD" }, { 6714, "HITS" }, { 6715, "STEP" },
                        { 6716, "LEAF" }, { 6717, "AIM" }, { 6718, "STEM" } }, 9, 36, 51, 223, 58);
                static const char* const row[5] = { "ON", "SIDE", "HEIGHT", "ANGLE", "NOTE" };
                for (int r = 0; r < 5; ++r) text (24, 345.0f + 44.0f * (float) r, row[r], 4);
                for (int l = 0; l < 8; ++l)
                {
                    const float x = 70.0f + 54.0f * (float) l;
                    const int base = 6720 + 5 * l;
                    const String n = "Leaf " + String (l + 1);
                    cb (base, n + " On", x, 345, 22);
                    ck (base + 1, n + " Side", x, 389, nullptr, 28);
                    ck (base + 2, n + " Height", x, 433, nullptr, 28);
                    ck (base + 3, n + " Angle", x, 477, nullptr, 28);
                    ck (base + 4, n + " Note", x, 521, nullptr, 28);
                }
                break;
            }
            case 14:
            {
                cs (6761, "Scale", kScales, 60, 178, 112, nullptr);
                cs (6766, "Chord", kChords, 180, 178, 112, nullptr);
                cs (6769, "Pitch By", { "Column", "Row", "Both" }, 300, 178, 112, nullptr);
                cs (6768, "Rotate Arrows", { "Fixed", "Rotate" }, 420, 178, 112, nullptr);
                grid ({ { 6760, "EVERY" }, { 6762, "RANGE" }, { 6763, "SHIFT" }, { 6764, "NOTE LEN" }, { 6765, "VEL" }, { 6767, "REST" } }, 6, 36, 60, 228, 60);
                cs (6770, "Wrap", { "Walls", "Wrap" }, 425, 228, 100, nullptr);
                const StringArray cells { "Empty", "Up", "Right", "Down", "Left" };
                for (int y = 0; y < 8; ++y)
                    for (int x = 0; x < 8; ++x)
                        cr (6800 + 8 * y + x, "Cell " + String (x + 1) + "/" + String (y + 1), cells, 34.0f + 33.0f * (float) x, 286.0f + 31.0f * (float) y, 24);
                static const char* const row[5] = { "ON", "X", "Y", "DIR", "OCT" };
                for (int r = 0; r < 5; ++r) text (292, 300.0f + 50.0f * (float) r, row[r], 4);
                for (int w = 0; w < 4; ++w)
                {
                    const float x = 325.0f + 43.0f * (float) w;
                    const int base = 6780 + 5 * w;
                    const String n = "Walker " + String (w + 1);
                    cb (base, n + " On", x, 300, 22);
                    ck (base + 1, n + " X", x, 350, nullptr, 28);
                    ck (base + 2, n + " Y", x, 400, nullptr, 28);
                    cr (base + 3, n + " Direction", { "Up", "Right", "Down", "Left" }, x, 450, 28);
                    ck (base + 4, n + " Octave", x, 500, nullptr, 28);
                }
                text (240, 532, "CELLS: EMPTY - UP - RIGHT - DOWN - LEFT", 4);
                break;
            }
            default: break;
        }
    }

    /** Hindernisse des Plinko-Bretts: Typ (1 Stift, 2 Linie), x1, y1, x2, y2, Art (1 Feder). */
    void writeBoard()
    {
        auto& c = *core;
        int e = 0;
        auto put = [&] (int type, float x1, float y1, float x2, float y2, int kind)
        {
            if (e >= 48) return;
            const float v[6] = { (float) type, x1, y1, x2, y2, (float) kind };
            for (int j = 0; j < 6; ++j) c.set (6400 + 6 * e + j, v[j]);
            ++e;
        };
        if (board == 0)
            for (int id = 6400; id < 6688; ++id) c.set (id, spec (id).def);
        else if (board == 1)
            for (int r = 0; r < 5; ++r)
                put (2, r % 2 == 0 ? 0.08f : 0.92f, 0.16f + 0.16f * (float) r, r % 2 == 0 ? 0.62f : 0.38f, 0.25f + 0.16f * (float) r, 0);
        else if (board == 2)
        {
            put (2, 0.05f, 0.2f, 0.4f, 0.55f, 0); put (2, 0.95f, 0.2f, 0.6f, 0.55f, 0);
            for (int r = 0; r < 3; ++r) put (1, 0.5f, 0.65f + 0.1f * (float) r, 0.5f, 0.65f + 0.1f * (float) r, 1);
            put (1, 0.35f, 0.75f, 0.35f, 0.75f, 0); put (1, 0.65f, 0.75f, 0.65f, 0.75f, 0);
        }
        else if (board == 3)
            for (int r = 0; r < 6; ++r)
                put (2, 0.08f + 0.14f * (float) r, 0.2f + 0.12f * (float) r, 0.22f + 0.14f * (float) r, 0.22f + 0.12f * (float) r, r % 3 == 2 ? 1 : 0);
        else
        {
            juce::Random rng (7);
            for (int k = 0; k < 24; ++k)
            {
                const float x = 0.06f + 0.88f * rng.nextFloat(), y = 0.18f + 0.72f * rng.nextFloat();
                put (1, x, y, x, y, k % 8 == 0 ? 1 : 0);
            }
        }
        if (board != 0)
            while (e < 48) put (0, 0.0f, 0.0f, 0.0f, 0.0f, 0);
    }
};
} // namespace

void registerDeviceNjoGen (std::vector<ModuleType>& list)
{
    for (const auto& d : kGens)
        list.push_back ({ d.id, d.name, "Njohrr Sequencer", [&d] { return std::unique_ptr<Module> (new NjoGen (d)); } });
}
} // namespace mod
