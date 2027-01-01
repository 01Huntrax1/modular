/* Die Klangerzeuger aus Njohrr (eigener Synth des Autors) als Eurorack-Module.
   Die Rechenkerne liegen uebertragen in Njo/NjoSrcGen.h (siehe tools/njo/transpile.py). */
#include "DeviceMore.h"
#include "ModuleFactory.h"

#include "Njo/NjoSrcGen.h"
#include "Njo/NjoSrcTypes.h"

#include <set>

namespace mod
{
namespace
{
using namespace more;
using njofx::F2;
using njofx::NjoSrcParam;
using juce::String;
using juce::StringArray;

enum class Src { Terrain, Juno, Kick, Jp, Additive, Swarm, Bagpipe, Spectral };

struct SrcDef { Src src; const char* id; const char* name; const char* prefix; bool pm; };
const SrcDef kSources[] = {
    { Src::Terrain,  "x_nj_ter",   "NJ Wave Terrain", "Terrain ",  true },
    { Src::Juno,     "x_nj_juno",  "NJ AJ Poly",      "Juno ",     true },
    { Src::Jp,       "x_nj_jp",    "NJ JP Wave",      "JP ",       true },
    { Src::Additive, "x_nj_add",   "NJ Additive",     "Additive ", false },
    { Src::Spectral, "x_nj_spec",  "NJ Spectral",     "Spectral ", false },
    { Src::Swarm,    "x_nj_swarm", "NJ Swarm",        "Swarm ",    false },
    { Src::Bagpipe,  "x_nj_bag",   "NJ Bagpipe",      "Bagpipe ",  false },
    { Src::Kick,     "x_nj_kick",  "NJ Kick",         "Kick ",     true },
};

/** Ein Regler oder Wahlfeld des Rechenkerns: set = 'o' fuer opSet, sonst der Setter der Quelle. */
struct Ctl
{
    const NjoSrcParam* def;
    bool op;
    int param = -1;
    float last = -1.0e9f;
};

std::vector<Ctl> controlsOf (Src s)
{
    std::vector<Ctl> r;
    auto add = [&r] (const auto& table, bool op, std::initializer_list<int> only = {})
    {
        for (const auto& d : table)
            if (only.size() == 0 || std::find (only.begin(), only.end(), d.index) != only.end())
                r.push_back ({ &d, op });
    };
    switch (s)
    {
        case Src::Terrain:  add (njofx::kSrc_op, true, { 24, 25, 26, 27 }); add (njofx::kSrc_ter, false); break;
        case Src::Juno:     add (njofx::kSrc_phy, false); add (njofx::kSrc_op, true, { 13, 14, 16, 28 }); break;
        case Src::Jp:       add (njofx::kSrc_jp, false); break;
        case Src::Additive: add (njofx::kSrc_ad, false); break;
        case Src::Spectral: add (njofx::kSrc_sp, false); break;
        case Src::Swarm:    add (njofx::kSrc_sw, false); break;
        case Src::Bagpipe:  add (njofx::kSrc_bp, false); break;
        case Src::Kick:     add (njofx::kSrc_kick, false); break;
    }
    // Spektrum ohne Sample: die Betriebsart "Resynth" und was nur dort wirkt, entfallen
    if (s == Src::Spectral)
        r.erase (std::remove_if (r.begin(), r.end(), [] (const Ctl& c) { return c.def->index == 0 || c.def->index == 4 || c.def->index == 11; }), r.end());
    return r;
}

bool isChoice (const Ctl& c) { return c.def->choices[0] != nullptr; }

int widthOf (Src s)
{
    int knobs = 3;   // Oktave, Feinstimmung, Pegel
    for (auto& c : controlsOf (s))
        knobs += isChoice (c) ? 0 : 1;
    return juce::jlimit (4, 5, (knobs + 4) / 5) * 96 + 36;
}

class NjoOsc : public Panel
{
public:
    explicit NjoOsc (const SrcDef& d) : Panel (d.id, (float) widthOf (d.src), 760, 3), def (d), ctls (controlsOf (d.src))
    {
        const float w = (float) widthOf (d.src);
        face (0xff232833, 0xff12141b, true);
        text (w * 0.5f, 22, String (d.name).toUpperCase().toRawUTF8(), 8);
        tint (w * 0.5f, 42, "NJOHRR", 5, 0xffff9a3d);

        const int cols = (int) (w - 36) / 96;
        const float cw = (w - 36) / (float) cols;
        auto colX = [cw] (int c) { return 18.0f + cw * ((float) c + 0.5f); };

        int nc = 0;
        for (auto& c : ctls)
            if (isChoice (c))
            {
                StringArray items;
                for (int i = 0; i < 48 && c.def->choices[i] != nullptr; ++i)
                    items.add (c.def->choices[i]);
                const float x = nc % 2 == 0 ? w * 0.26f : w * 0.74f, y = 82.0f + 42.0f * (float) (nc / 2);
                const String id = String (c.op ? "o" : "s") + String (c.def->index);
                c.param = addParam (ParamInfo::choice (id, label (c), items, (int) c.def->def));
                const int sw_ = D (w * 0.45f) / 2, sh = 14;
                a.add (Abs::K::Param, id, X (x) / 2 - sw_ / 2, X (y) / 2 - sh / 2, sw_, sh, 12, 0xffffc98a);
                text (x, y - 19, label (c).toUpperCase().toRawUTF8(), 4);
                ++nc;
            }

        int nk = 0;
        auto place = [&] (const String& id, const String& name, float lo, float hi, float value)
        {
            const float x = colX (nk % cols), y = 226.0f + 78.0f * (float) (nk / cols);
            const int i = knob (id.toRawUTF8(), name.toRawUTF8(), lo, hi, value, x, y, 42, nullptr, 0, kBlk, kWht);
            text (x, y + 35, name.toUpperCase().substring (0, 13).toRawUTF8(), 4);
            ++nk;
            return i;
        };
        iOct = place ("oct", "Octave", -4.0f, 4.0f, d.src == Src::Kick ? -2.0f : 0.0f);
        iFine = place ("fine", "Tune", -12.0f, 12.0f, 0.0f);
        iLevel = place ("level", "Level", 0.0f, 1.0f, 0.8f);
        for (auto& c : ctls)
            if (! isChoice (c))
            {
                c.param = place (String (c.op ? "o" : "s") + String (c.def->index), label (c), c.def->lo, c.def->hi, c.def->def);
                if (cvs < 2)
                {
                    cvTarget[cvs] = (int) (&c - ctls.data());
                    ++cvs;
                }
            }

        const float jx = (w - 20) / 4.0f;
        auto jackX = [jx] (int i) { return 10.0f + jx * ((float) i + 0.5f); };
        for (int j = 0; j < cvs; ++j)
            iCv[j] = ji (j == 0 ? "cv1" : "cv2", ("CV " + label (ctls[(size_t) cvTarget[j]])).toRawUTF8(), jackX (j), 652,
                         label (ctls[(size_t) cvTarget[j]]).toUpperCase().substring (0, 10).toRawUTF8(), -28);
        if (d.pm)
            iPm = ji ("pm", "Phase Mod", jackX (2), 652, "PM", -28);
        iVoct = ji ("voct", "V/Oct", jackX (0), 718, "V/OCT", -28);
        iGate = ji ("gate", "Gate", jackX (1), 718, "GATE", -28);
        oL = jo ("outl", "Out L", jackX (2), 718, "OUT L", -28);
        oR = jo ("outr", "Out R", jackX (3), 718, "OUT R", -28);
    }

    void prepare (double s) override
    {
        sampleRate = s;
        build();
    }

    void reset() override { build(); }

    void process (int n) override
    {
        auto& c = *core;
        for (int i = 0; i < (int) ctls.size(); ++i)
        {
            auto& t = ctls[(size_t) i];
            float v = p (t.param);
            for (int j = 0; j < cvs; ++j)
                if (cvTarget[j] == i && isConnected (iCv[j]))
                    v = juce::jlimit (t.def->lo, t.def->hi, v + in (iCv[j])[0] * (t.def->hi - t.def->lo));
            if (v != t.last)
            {
                t.last = v;
                apply (c, t, v);
            }
        }

        const float voct = in (iVoct)[0];
        auto& vc = c.voices.at (0);
        vc.noteNumber = juce::jlimit (0, 127, 60 + (int) std::lround (12.0f * voct));

        const float tune = p (iOct) + p (iFine) / 12.0f;
        const float level = p (iLevel) * 1.25f;
        const float nyq = (float) sampleRate * 0.45f;

        for (int i = 0; i < n; ++i)
        {
            const bool g = sig (iGate, i) > 0.5f;
            if (g && ! gateHigh)
            {
                noteOn (c);
                struck = true;
            }
            gateHigh = g;
            const bool held = g || ! isConnected (iGate);
            vc.stage = held ? 2 : 3;
            vc.env = held ? 1.0f : 0.0f;

            const float pitch = sig (iVoct, i) + tune;
            const float freq = juce::jlimit (1.0f, nyq, 261.6256f * std::exp2 (pitch));
            const float pm = iPm >= 0 ? sig (iPm, i) : 0.0f;
            F2 y;
            switch (def.src)
            {
                case Src::Terrain:
                    y = F2 (c.terStep (0, 0, freq / (float) sampleRate, pm, juce::jlimit (0, 35, (int) (c.op.at (24) + 0.5f)),
                                      c.op.at (25), c.op.at (26), c.op.at (27)));
                    break;
                case Src::Juno:     y = c.junoStep (0, 0, freq, pm); break;
                case Src::Kick:     y = c.kickStep (0, 0, freq, pm); break;
                case Src::Jp:       y = c.jpStep (0, 0, freq, pm); break;
                case Src::Additive: y = c.adStep (0, 0, freq); break;
                case Src::Swarm:    y = c.swStep (0, 0, freq); break;
                case Src::Bagpipe:  y = c.bpStep (0, 0, freq); break;
                case Src::Spectral: y = c.spStep (0, 0, freq); break;
            }
            const float gain = def.src != Src::Kick || struck ? level : 0.0f;   // die Trommel schweigt bis zum ersten Gate
            out (oL)[i] = sat (y[0] * gain);
            out (oR)[i] = sat (y[1] * gain);
        }
    }

private:
    const SrcDef& def;
    std::vector<Ctl> ctls;
    std::unique_ptr<njofx::NjoSrcCore> core;
    int iOct = 0, iFine = 0, iLevel = 0, iCv[2] { 0, 0 }, iPm = -1, iVoct = 0, iGate = 0, oL = 0, oR = 0;
    int cvTarget[2] { -1, -1 }, cvs = 0;
    bool gateHigh = false, struck = false;

    String label (const Ctl& c) const
    {
        String n (c.def->name);
        if (n == "Terrain A" || n == "Terrain B") return n;
        if (n.startsWith (def.prefix)) n = n.substring ((int) std::strlen (def.prefix));
        // kurz genug fuer die Beschriftung unter den Reglern
        return n.replace ("Orbit Center", "Center").replace ("Orbit Radius", "Radius").replace ("Orbit Rotatio", "Rotatio")
                .replace ("Velocity to Radius", "Vel > Radius").replace ("Super Saw", "Saw").replace ("Feedback Color", "FB Color")
                .replace ("Sub Oscillator", "Sub");
    }

    void apply (njofx::NjoSrcCore& c, const Ctl& t, float v)
    {
        const int i = t.def->index;
        if (t.op) { c.opSet (0, i, v); return; }
        switch (def.src)
        {
            case Src::Terrain:  c.terSet (0, i, v); break;
            case Src::Juno:     c.phySet (0, i, v); break;
            case Src::Jp:       c.jpSet (0, i, v); break;
            case Src::Additive: c.adSet (0, i, v); break;
            case Src::Spectral: c.spSet (0, i, v); break;
            case Src::Swarm:    c.swSet (0, i, v); break;
            case Src::Bagpipe:  c.bpSet (0, i, v); break;
            case Src::Kick:     c.kickSet (0, i, v); break;
        }
    }

    void noteOn (njofx::NjoSrcCore& c)
    {
        switch (def.src)
        {
            case Src::Terrain:  c.terNoteOn (0, 0); break;
            case Src::Juno:     c.resetWtUni (0, 0); break;
            case Src::Jp:       c.jpNoteOn (0, 0); break;
            case Src::Additive: c.adNoteOn (0, 0); break;
            case Src::Spectral: c.spNoteOn (0, 0); break;
            case Src::Swarm:    c.swNoteOn (0, 0); break;
            case Src::Bagpipe:  c.bpNoteOn (0, 0); break;
            case Src::Kick:     c.kickNoteOn (0, 0); break;
        }
    }

    int sourceType() const
    {
        switch (def.src)
        {
            case Src::Terrain:  return 2;
            case Src::Juno:     return 4;
            case Src::Kick:     return 5;
            case Src::Jp:       return 7;
            case Src::Additive: return 9;
            case Src::Spectral: return 11;
            case Src::Bagpipe:  return 13;
            case Src::Swarm:    return 14;
        }
        return 0;
    }

    /** Neuer Rechenkern; legt alle Speicher an, damit process() nichts mehr anfordern muss. */
    void build()
    {
        core.reset (new njofx::NjoSrcCore());
        auto& c = *core;
        c.sampleRate = sampleRate;
        c.period = 1.0 / sampleRate;
        c.srcInit();
        auto& vc = c.voices.at (0);
        vc.active = true;
        vc.noteNumber = 60;
        vc.velRaw = vc.velGain = 0.8f;
        vc.stage = 2;
        vc.env = 1.0f;
        c.op.at (0) = (float) sourceType();
        c.opSet (0, 12, 60.0f);
        c.opSet (0, 13, 1.0f);
        c.opSet (0, 14, 0.25f);
        c.opSet (0, 15, 1.0f);
        c.opSet (0, 16, 0.75f);
        if (def.src == Src::Spectral)
            c.spSet (0, 0, 1.0f);
        for (auto& t : ctls)
        {
            t.last = p (t.param);
            apply (c, t, t.last);
        }
        noteOn (c);
        const float f = def.src == Src::Kick ? 60.0f : 220.0f;
        for (int i = 0; i < 2048; ++i)
        {
            switch (def.src)
            {
                case Src::Terrain:  c.terStep (0, 0, f / (float) sampleRate, 0, 0, 0.5f, 0, 0); break;
                case Src::Juno:     c.junoStep (0, 0, f, 0); break;
                case Src::Kick:     c.kickStep (0, 0, f, 0); break;
                case Src::Jp:       c.jpStep (0, 0, f, 0); break;
                case Src::Additive: c.adStep (0, 0, f); break;
                case Src::Swarm:    c.swStep (0, 0, f); break;
                case Src::Bagpipe:  c.bpStep (0, 0, f); break;
                case Src::Spectral: c.spStep (0, 0, f); break;
            }
        }
        if (def.src != Src::Kick)
            noteOn (c);
        gateHigh = struck = false;
    }
};
} // namespace

void registerDeviceNjoOsc (std::vector<ModuleType>& list)
{
    for (const auto& d : kSources)
        list.push_back ({ d.id, d.name, "Njohrr Oszillatoren", [&d] { return std::unique_ptr<Module> (new NjoOsc (d)); } });
}
} // namespace mod
