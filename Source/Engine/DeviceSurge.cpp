/*
    Surge XT (GPL-3.0-or-later, (c) Surge Synth Team) als Rack-Module: die Original-Engine aus
    ThirdParty/surge, die Frontplatten sind eigene Zeichnungen. Aufbau der Anbindung wie in surge-rack.
    Pegel: 1.0 entspricht 5 V, Tonhoehe 1.0 = 1 Oktave (0 = C4). Surge rechnet in Bloecken zu 8 Samples.
*/
#include "DeviceMore.h"
#include "ModuleFactory.h"

#include "SurgeStorage.h"
#include "dsp/Effect.h"
#include "dsp/Oscillator.h"
#include <sst/filters/HalfRateFilter.h>

#include "SurgeWt.h"

namespace mod
{
namespace
{
using namespace more;

constexpr int kSB = BLOCK_SIZE;

std::unique_ptr<SurgeStorage> makeStorage (double sr)
{
    SurgeStorage::SurgeStorageConfig config;
    config.suppliedDataPath = SurgeStorage::skipPatchLoadDataPathSentinel;
    config.createUserDirectory = false;
    auto s = std::make_unique<SurgeStorage> (config);
    s->setSamplerate ((float) sr);
    s->getPatch().init_default_values();
    s->getPatch().copy_globaldata (s->getPatch().globaldata);
    s->getPatch().copy_scenedata (s->getPatch().scenedata[0], 0);
    s->getPatch().copy_scenedata (s->getPatch().scenedata[1], 1);
    return s;
}

/** Reglernamen und Vorgaben eines Surge-Typs; einmal ermittelt, danach nur noch gelesen. */
struct Meta
{
    std::vector<Parameter> params;
    std::vector<juce::String> names;
    std::vector<float> defs;
    std::vector<int> index;     // Platz in p[]
};

void addParamTo (Meta& m, Parameter& q, int i)
{
    if (q.ctrltype == ct_none) return;
    m.params.push_back (q);
    m.names.push_back (juce::String (q.get_name()).toUpperCase());
    m.defs.push_back (clampv (q.get_value_f01(), 0.0f, 1.0f));
    m.index.push_back (i);
}

SurgeStorage& infoStorage()
{
    static std::unique_ptr<SurgeStorage> s = makeStorage (48000.0);
    return *s;
}

const Meta& oscMeta (int type)
{
    static std::array<std::unique_ptr<Meta>, n_osc_types> cache;
    auto& slot = cache[(size_t) type];
    if (slot == nullptr)
    {
        auto& st = infoStorage();
        auto& os = st.getPatch().scene[0].osc[0];
        os.type.val.i = type;
        alignas (16) static unsigned char buffer[oscillator_buffer_size];
        auto* o = spawn_osc (type, &st, &os, st.getPatch().scenedata[0], buffer);
        o->init_ctrltypes (0, 0);
        o->init_default_values();
        slot = std::make_unique<Meta>();
        for (int i = 0; i < n_osc_params; ++i) addParamTo (*slot, os.p[i], i);
        o->~Oscillator();
    }
    return *slot;
}

const Meta& fxMeta (int type)
{
    static std::array<std::unique_ptr<Meta>, n_fx_types> cache;
    auto& slot = cache[(size_t) type];
    if (slot == nullptr)
    {
        auto& st = infoStorage();
        auto& fs = st.getPatch().fx[0];
        fs.type.val.i = type;
        std::unique_ptr<Effect> e (spawn_effect (type, &st, &fs, st.getPatch().globaldata));
        e->init_ctrltypes();
        e->init_default_values();
        slot = std::make_unique<Meta>();
        for (int i = 0; i < n_fx_params; ++i) addParamTo (*slot, fs.p[i], i);
    }
    return *slot;
}

/** Gemeinsame Frontplatte: bis zu 12 Regler mit CV-Buchse, rechts die Werte im Klartext. */
class SurgeModule : public Panel
{
public:
    SurgeModule (const char* id, const char* title, const Meta& m) : Panel (id, 760, 760, 0), meta (m)
    {
        face (0xff26344a, 0xff151c29, true);
        text (380, 36, title, 8);
        text (380, 742, "SURGE XT", 4);
        for (size_t i = 0; i < meta.params.size() && i < 12; ++i)
        {
            const float x = 80.0f + 140.0f * (float) (i % 4), y = 140.0f + 180.0f * (float) (i / 4);
            const juce::String pid = "p" + juce::String ((int) i + 1), cid = "cv" + juce::String ((int) i + 1);
            pk.push_back (knob (pid.toRawUTF8(), meta.names[i].toRawUTF8(), 0.0f, 1.0f, meta.defs[i], x, y, 62.0f,
                                meta.names[i].toRawUTF8(), -44.0f, kSil, kBlk));
            pcv.push_back (ji (cid.toRawUTF8(), (meta.names[i] + " CV").toRawUTF8(), x, y + 68.0f, nullptr));
        }
        a.display (X (570), X (70), X (750), X (640));
    }

    juce::String displayText() const override
    {
        juce::String s;
        for (size_t i = 0; i < 12; ++i)
        {
            if (i < pk.size())
                s << meta.names[i] << "\n" << juce::String (meta.params[i].get_display (true, getParam (pk[i])));
            else if (i == pk.size())
                s << extraInfo();
            else
                s << "\n";
            if (i < 11) s << "\n";
        }
        return s;
    }

protected:
    virtual juce::String extraInfo() const { return "\n"; }
    float value (size_t i, int s) const { return clampv (p (pk[i]) + sig (pcv[i], s) * 0.5f, 0.0f, 1.0f); }

    const Meta& meta;
    std::vector<int> pk, pcv;
};

// ------------------------------------------------------------------ Oszillatoren
class SurgeOsc : public SurgeModule
{
public:
    SurgeOsc (const char* id, const char* title, int oscType) : SurgeModule (id, title, oscMeta (oscType)), type (oscType)
    {
        iPitch = ji ("voct", "V/Oct", 50, 690, "V/OCT", -34);
        iGate = ji ("gate", "Gate / Trigger", 120, 690, "GATE", -34);
        kPitch = knob ("pitch", "Pitch (Halbtoene)", -24.0f, 24.0f, 0.0f, 210, 690, 54.0f, "PITCH", -39.0f, kBlk, kWht);
        kOct = knob ("octave", "Octave", -4.0f, 4.0f, 0.0f, 300, 690, 54.0f, "OCTAVE", -39.0f, kBlk, kWht);
        if (usesTable())
        {
            juce::StringArray items;
            for (int i = 0; i < SurgeWt::namedResourceListSize; ++i)
                items.add (juce::String (SurgeWt::originalFilenames[i]).upToLastOccurrenceOf (".", false, false));
            kTable = rot ("table", "Wavetable", items, juce::jmax (0, items.indexOf ("Sine To Sawtooth")), 390, 690, 54.0f, kYl);
            text (390, 654, "TABLE", 4);
        }
        oL = jo ("out", "Out L", 480, 690, "OUT L", -34);
        oR = jo ("out_r", "Out R", 550, 690, "OUT R", -34);
    }
    ~SurgeOsc() override { destroy(); }

    void prepare (double s) override
    {
        sampleRate = s;
        destroy();
        storage = makeStorage (s);
        os = &storage->getPatch().scene[0].osc[0];
        os->type.val.i = type;
        table = -1;
        loadTable();
        spawn();
    }
    void reset() override { if (storage != nullptr) spawn(); }

    void process (int n) override
    {
        if (osc == nullptr) return;
        for (int i = 0; i < n; ++i)
        {
            const bool g = sig (iGate, i) > 0.5f;
            const bool rise = g && ! gate;
            gate = g;
            if (rise) pendingTrigger = true;
            if (pos >= kSB) render (i);
            out (oL)[i] = bufL[pos];
            out (oR)[i] = bufR[pos];
            ++pos;
        }
    }

private:
    juce::String extraInfo() const override
    {
        if (! usesTable()) return "\n";
        const int i = clampv ((int) std::lround (getParam (kTable)), 0, SurgeWt::namedResourceListSize - 1);
        return "TABLE\n" + juce::String (SurgeWt::originalFilenames[i]).upToLastOccurrenceOf (".", false, false);
    }
    bool usesTable() const { return type == ot_wavetable || type == ot_window; }

    void loadTable()
    {
        if (! usesTable()) return;
        const int want = clampv (sel (kTable), 0, SurgeWt::namedResourceListSize - 1);
        if (want == table) return;
        table = want;
        int size = 0;
        const char* data = SurgeWt::getNamedResource (SurgeWt::namedResourceList[want], size);
        storage->load_wt_wt_mem (data, (size_t) size, &os->wt);
    }
    void destroy()
    {
        if (osc != nullptr) osc->~Oscillator();
        osc = nullptr;
    }
    void copyParams()
    {
        const int start = storage->getPatch().scene_start[0];
        for (int i = 0; i < n_osc_params; ++i)
            storage->getPatch().scenedata[0][os->p[i].id - start].i = os->p[i].val.i;
    }
    float pitchAt (int s) const
    {
        return clampv (60.0f + p (kPitch) + 12.0f * (std::round (p (kOct)) + sig (iPitch, s)), 0.0f, 136.0f);
    }
    void spawn()
    {
        destroy();
        osc = spawn_osc (type, storage.get(), os, storage->getPatch().scenedata[0], memory);
        osc->init_ctrltypes (0, 0);
        osc->init_default_values();
        for (size_t i = 0; i < pk.size(); ++i) os->p[meta.index[i]].set_value_f01 (getParam (pk[i]));
        copyParams();
        osc->init_extra_config();
        osc->init (60.0f + getParam (kPitch));
        half = std::make_unique<sst::filters::HalfRate::HalfRateFilter> (6, true);
        pos = kSB;
        gate = pendingTrigger = false;
    }
    void render (int s)
    {
        loadTable();
        for (size_t i = 0; i < pk.size(); ++i) os->p[meta.index[i]].set_value_f01 (value (i, s));
        copyParams();
        const float pitch = pitchAt (s);
        if (pendingTrigger && type == ot_string) osc->init (pitch);
        pendingTrigger = false;
        osc->setGate (gate || ! isConnected (iGate));
        osc->process_block (pitch, 0.0f, true);
        alignas (16) float l[BLOCK_SIZE_OS], r[BLOCK_SIZE_OS];
        std::copy (osc->output, osc->output + BLOCK_SIZE_OS, l);
        std::copy (osc->outputR, osc->outputR + BLOCK_SIZE_OS, r);
        half->process_block_D2 (l, r, BLOCK_SIZE_OS);
        std::copy (l, l + kSB, bufL);
        std::copy (r, r + kSB, bufR);
        pos = 0;
    }

    const int type;
    std::unique_ptr<SurgeStorage> storage;
    OscillatorStorage* os = nullptr;
    Oscillator* osc = nullptr;
    std::unique_ptr<sst::filters::HalfRate::HalfRateFilter> half;
    alignas (16) unsigned char memory[oscillator_buffer_size] {};
    float bufL[kSB] {}, bufR[kSB] {};
    int pos = kSB, table = -1;
    bool gate = false, pendingTrigger = false;
    int iPitch, iGate, kPitch, kOct, kTable = -1, oL, oR;
};

// ------------------------------------------------------------------ Effekte
class SurgeFx : public SurgeModule
{
public:
    SurgeFx (const char* id, const char* title, int fxType) : SurgeModule (id, title, fxMeta (fxType)), type (fxType)
    {
        iL = ji ("in", "In L", 60, 690, "IN L", -34);
        iR = ji ("in_r", "In R", 130, 690, "IN R", -34);
        if (type == fxt_vocoder)
        {
            iModL = ji ("mod", "Modulator L", 220, 690, "MOD L", -34);
            iModR = ji ("mod_r", "Modulator R", 290, 690, "MOD R", -34);
        }
        oL = jo ("out", "Out L", 480, 690, "OUT L", -34);
        oR = jo ("out_r", "Out R", 550, 690, "OUT R", -34);
    }

    void prepare (double s) override
    {
        sampleRate = s;
        fx.reset();
        storage = makeStorage (s);
        fs = &storage->getPatch().fx[0];
        fs->type.val.i = type;
        spawn();
    }
    void reset() override { if (storage != nullptr) spawn(); }

    // 8 Samples Latenz: ein Block wird gesammelt, waehrend der vorige ausgegeben wird.
    void process (int n) override
    {
        if (fx == nullptr) return;
        for (int i = 0; i < n; ++i)
        {
            const float l = sig (iL, i);
            inBuf[0][pos] = l;
            inBuf[1][pos] = sig (iR, i, l);
            if (iModL >= 0)
            {
                const float m = sig (iModL, i);
                modBuf[0][pos] = m;
                modBuf[1][pos] = sig (iModR, i, m);
            }
            out (oL)[i] = outBuf_[0][pos];
            out (oR)[i] = outBuf_[1][pos];
            if (++pos >= kSB) { render (i); pos = 0; }
        }
    }

private:
    void copyParams()
    {
        for (int i = 0; i < n_fx_params; ++i)
            storage->getPatch().globaldata[fs->p[i].id].i = fs->p[i].val.i;
    }
    void spawn()
    {
        fx.reset (spawn_effect (type, storage.get(), fs, storage->getPatch().globaldata));
        fx->init_ctrltypes();
        fx->init_default_values();
        if (type == fxt_rotaryspeaker) fs->p[4].deactivated = fs->p[5].deactivated = false;    // Drive-Stufe ist sonst abgeschaltet
        for (size_t i = 0; i < pk.size(); ++i) fs->p[meta.index[i]].set_value_f01 (getParam (pk[i]));
        copyParams();
        fx->init();
        std::fill (&inBuf[0][0], &inBuf[0][0] + 2 * kSB, 0.0f);
        std::fill (&outBuf_[0][0], &outBuf_[0][0] + 2 * kSB, 0.0f);
        pos = 0;
    }
    void render (int s)
    {
        for (size_t i = 0; i < pk.size(); ++i) fs->p[meta.index[i]].set_value_f01 (value (i, s));
        copyParams();
        if (iModL >= 0)
            for (int c = 0; c < 2; ++c) std::copy (modBuf[c], modBuf[c] + kSB, storage->audio_in_nonOS[c]);
        alignas (16) float l[kSB], r[kSB];
        // Surges Effekte vertragen weder NaN noch beliebig hohe Pegel (BBD-Modelle stuerzen ab).
        const auto safe = [] (float v) { return std::isfinite (v) ? clampv (v, -4.0f, 4.0f) : 0.0f; };
        std::transform (inBuf[0], inBuf[0] + kSB, l, safe);
        std::transform (inBuf[1], inBuf[1] + kSB, r, safe);
        fx->process_ringout (l, r, true);
        std::copy (l, l + kSB, outBuf_[0]);
        std::copy (r, r + kSB, outBuf_[1]);
    }

    const int type;
    std::unique_ptr<SurgeStorage> storage;
    FxStorage* fs = nullptr;
    std::unique_ptr<Effect> fx;
    float inBuf[2][kSB] {}, outBuf_[2][kSB] {}, modBuf[2][kSB] {};
    int pos = 0;
    int iL, iR, iModL = -1, iModR = -1, oL, oR;
};

void addOsc (std::vector<ModuleType>& list, const char* id, const char* name, const char* title, int type)
{
    addDevice (list, id, name, "Surge XT", [=] { return std::unique_ptr<Module> (new SurgeOsc (id, title, type)); });
}
void addFx (std::vector<ModuleType>& list, const char* id, const char* name, const char* title, int type)
{
    addDevice (list, id, name, "Surge XT", [=] { return std::unique_ptr<Module> (new SurgeFx (id, title, type)); });
}
} // namespace

void registerDeviceSurge (std::vector<ModuleType>& list)
{
    addOsc (list, "s_osc_modern", "Surge Modern VCO", "MODERN", ot_modern);
    addOsc (list, "s_osc_classic", "Surge Classic VCO", "CLASSIC", ot_classic);
    addOsc (list, "s_osc_wavetable", "Surge Wavetable VCO", "WAVETABLE", ot_wavetable);
    addOsc (list, "s_osc_window", "Surge Window VCO", "WINDOW", ot_window);
    addOsc (list, "s_osc_sine", "Surge Sine VCO", "SINE", ot_sine);
    addOsc (list, "s_osc_fm2", "Surge FM2 VCO", "FM2", ot_FM2);
    addOsc (list, "s_osc_fm3", "Surge FM3 VCO", "FM3", ot_FM3);
    addOsc (list, "s_osc_shnoise", "Surge S&H Noise", "S&H NOISE", ot_shnoise);
    addOsc (list, "s_osc_alias", "Surge Alias VCO", "ALIAS", ot_alias);
    addOsc (list, "s_osc_string", "Surge String", "STRING", ot_string);
    addOsc (list, "s_osc_twist", "Surge Twist", "TWIST", ot_twist);

    addFx (list, "s_fx_reverb", "Surge Reverb", "REVERB", fxt_reverb);
    addFx (list, "s_fx_reverb2", "Surge Reverb 2", "REVERB 2", fxt_reverb2);
    addFx (list, "s_fx_spring", "Surge Spring Reverb", "SPRING REVERB", fxt_spring_reverb);
    addFx (list, "s_fx_delay", "Surge FX Delay", "DELAY", fxt_delay);
    addFx (list, "s_fx_phaser", "Surge Phaser", "PHASER", fxt_phaser);
    addFx (list, "s_fx_rotary", "Surge Rotary Speaker", "ROTARY SPEAKER", fxt_rotaryspeaker);
    addFx (list, "s_fx_distortion", "Surge Distortion", "DISTORTION", fxt_distortion);
    addFx (list, "s_fx_freqshift", "Surge Freq Shifter", "FREQUENCY SHIFTER", fxt_freqshift);
    addFx (list, "s_fx_chorus", "Surge Chorus", "CHORUS", fxt_chorus4);
    addFx (list, "s_fx_vocoder", "Surge Vocoder", "VOCODER", fxt_vocoder);
    addFx (list, "s_fx_flanger", "Surge Flanger", "FLANGER", fxt_flanger);
    addFx (list, "s_fx_ringmod", "Surge Ring Mod", "RING MODULATOR", fxt_ringmod);
    addFx (list, "s_fx_neuron", "Surge Neuron", "NEURON", fxt_neuron);
    addFx (list, "s_fx_resonator", "Surge Resonator", "RESONATOR", fxt_resonator);
    addFx (list, "s_fx_chow", "Surge CHOW", "CHOW", fxt_chow);
    addFx (list, "s_fx_exciter", "Surge Exciter", "EXCITER", fxt_exciter);
    addFx (list, "s_fx_ensemble", "Surge Ensemble", "ENSEMBLE", fxt_ensemble);
    addFx (list, "s_fx_combulator", "Surge Combulator", "COMBULATOR", fxt_combulator);
    addFx (list, "s_fx_treemonster", "Surge Treemonster", "TREEMONSTER", fxt_treemonster);
    addFx (list, "s_fx_bonsai", "Surge Bonsai", "BONSAI", fxt_bonsai);
    addFx (list, "s_fx_nimbus", "Surge Nimbus", "NIMBUS", fxt_nimbus);
}
} // namespace mod
