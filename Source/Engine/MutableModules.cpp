/*
    Macro-Oszillatoren, Resonator, Texture-Synth, Modal-Synth und Meta-Modulator.

    Der DSP-Kern stammt unveraendert aus Emilie Gillets Eurorack-Firmware (MIT-Lizenz, siehe
    ThirdParty/mutable). Die Verkabelung zu den Parametern folgt dem Rack-Plugin "Audible Instruments"
    von VCV (GPL-3.0-or-later). Die Panels sind eigene Zeichnungen, keine uebernommene Grafik.
    Der Name "Mutable Instruments" ist eine Marke und darf auf Ableitungen nicht verwendet werden;
    deshalb tragen die Module generische Namen.

    Signalkonventionen: +-1 in diesem Projekt entspricht +-5 V im Rack, Gates sind 0/1.
*/

#include "ModuleFactory.h"
#include "Dsp.h"
#include "RateAdapter.h"

#include "plaits/dsp/voice.h"
#include "braids/macro_oscillator.h"
#include "braids/vco_jitter_source.h"
#include "rings/dsp/part.h"
#include "rings/dsp/strummer.h"
#include "rings/dsp/string_synth_part.h"
#include "clouds/dsp/granular_processor.h"
#include "elements/dsp/part.h"
#include "warps/dsp/modulator.h"

#include <algorithm>
#include <cstring>
#include <memory>

namespace mod
{
namespace
{
inline float chunkMean (const float* x, int n)
{
    float s = 0.0f;
    for (int i = 0; i < n; ++i) s += x[i];
    return s / (float) std::max (1, n);
}

inline float chunkMax (const float* x, int n)
{
    float m = x[0];
    for (int i = 1; i < n; ++i) m = std::max (m, x[i]);
    return m;
}

inline float quadBipolar (float x) { return x * std::abs (x); }
inline float quartBipolar (float x) { const float y = x * x * x * x; return x >= 0.0f ? y : -y; }

/** Gemeinsame Panel-Vorgaben: helles Panel mit dunklem Ausgangsblock. */
void lightTheme (PanelLayout& p, uint32_t accent)
{
    p.light = true;
    p.accent = accent;
    p.top = 0xfff2efe9;
    p.bottom = 0xffd8d3c8;
    p.ink = 0xff202226;
    p.inkDim = 0xff4d4f58;
    p.line = 0xff8f897e;
    p.plateTop = 0xff2c2d33;
    p.plateBottom = 0xff15161a;
    p.plateInk = 0xffe6e6ec;
    p.plateMain = accent;
}

/** Kleiner Helfer fuer Raster-Layouts: Reglerzellen 58 px, Buchsen im gleichen Raster. */
struct Grid
{
    PanelLayout& p;
    int x0, y0;
    using K = PanelLayout::Item::Kind;

    void knob (const char* id, int col, int row) { p.items.push_back ({ K::Param, id, x0 + col * 58, y0 + row * 58, 0 }); }
    void wide (const char* id, int px, int py, int w) { p.items.push_back ({ K::Param, id, px, py, w }); }
    void in (const char* id, int col, int py) { p.items.push_back ({ K::Input, id, x0 + col * 58 + 29, py, 0 }); }
    void outJack (const char* id, int px, int py) { p.items.push_back ({ K::Output, id, px, py, 0 }); }
};

// ---------------------------------------------------------------------------
// Macro-Oszillator (16 Engines)
// ---------------------------------------------------------------------------
class MacroOscModule : public Module
{
public:
    enum P { Model, Freq, Harmonics, Timbre, Morph, LpgColour, LpgDecay, TimbreCv, FreqCv, MorphCv };
    enum In { InModel, InTimbre, InFm, InMorph, InHarmonics, InTrig, InLevel, InPitch };

    MacroOscModule() : Module ("macroosc"), voice (new plaits::Voice()), shared (new char[16384]())
    {
        addInput ("model", "Model");
        addInput ("timbre", "Timbre");
        addInput ("fm", "FM");
        addInput ("morph", "Morph");
        addInput ("harmonics", "Harmonics");
        addInput ("trig", "Trigger");
        addInput ("level", "Level");
        addInput ("pitch", "V/Oct");
        addOutput ("out", "Out");
        addOutput ("aux", "Aux");

        addParam (ParamInfo::choice ("model", "Model",
            { "Classic Waves", "Waveshaping", "Two-Op FM", "Grain Formant", "Harmonic", "Wavetable", "Chords", "Speech",
              "Granular Cloud", "Filtered Noise", "Particle Noise", "Inharmonic String", "Modal Resonator",
              "Bass Drum", "Snare Drum", "Hi-Hat" }, 0));
        addParam (ParamInfo::knob ("freq", "Freq", -48.0f, 48.0f, 0.0f, "st"));
        addParam (ParamInfo::knob ("harmonics", "Harmonics", 0.0f, 1.0f, 0.5f));
        addParam (ParamInfo::knob ("timbre", "Timbre", 0.0f, 1.0f, 0.5f));
        addParam (ParamInfo::knob ("morph", "Morph", 0.0f, 1.0f, 0.5f));
        addParam (ParamInfo::knob ("lpgcolour", "LPG Colour", 0.0f, 1.0f, 0.5f));
        addParam (ParamInfo::knob ("lpgdecay", "LPG Decay", 0.0f, 1.0f, 0.5f));
        addParam (ParamInfo::knob ("timbrecv", "Timbre CV", -1.0f, 1.0f, 0.0f));
        addParam (ParamInfo::knob ("freqcv", "FM CV", -1.0f, 1.0f, 0.0f));
        addParam (ParamInfo::knob ("morphcv", "Morph CV", -1.0f, 1.0f, 0.0f));

        buildPanel();
        initVoice();
    }

    const PanelLayout* customPanel() const override { return &panel; }

    void prepare (double sr) override
    {
        Module::prepare (sr);
        adapter.prepare (sr, 48000.0, 0, 2, kBlockSize);
        reset();
    }

    void reset() override { adapter.reset(); trigPrev = false; initVoice(); }

    void process (int n) override
    {
        const float modelCv = chunkMean (in (InModel), n);
        const float tCv = chunkMean (in (InTimbre), n), fmCv = chunkMean (in (InFm), n);
        const float mCv = chunkMean (in (InMorph), n), hCv = chunkMean (in (InHarmonics), n);
        const float lvCv = chunkMean (in (InLevel), n), pitch = chunkMean (in (InPitch), n);
        const bool trigNow = chunkMax (in (InTrig), n) > 0.5f;

        plaits::Patch patch = {};
        patch.engine = juce::jlimit (0, 15, (int) p (Model));
        patch.note = 60.0f + p (Freq);
        patch.harmonics = p (Harmonics);
        patch.timbre = p (Timbre);
        patch.morph = p (Morph);
        patch.lpg_colour = p (LpgColour);
        patch.decay = p (LpgDecay);
        patch.frequency_modulation_amount = p (FreqCv);
        patch.timbre_modulation_amount = p (TimbreCv);
        patch.morph_modulation_amount = p (MorphCv);

        plaits::Modulations mods = {};
        mods.engine = modelCv * 5.0f / 5.0f;
        mods.note = pitch * 12.0f;
        mods.frequency = fmCv * 5.0f * 6.0f;
        mods.harmonics = hCv * 5.0f / 5.0f;
        mods.timbre = tCv * 5.0f / 8.0f;
        mods.morph = mCv * 5.0f / 8.0f;
        mods.trigger = trigNow ? 1.0f : 0.0f;
        mods.level = lvCv * 5.0f / 8.0f;
        mods.frequency_patched = isConnected (InFm);
        mods.timbre_patched = isConnected (InTimbre);
        mods.morph_patched = isConnected (InMorph);
        mods.trigger_patched = isConnected (InTrig);
        mods.level_patched = isConnected (InLevel);
        trigPrev = trigNow;

        float* outs[2] = { out (0), out (1) };
        adapter.run (n, nullptr, outs, [&] (float* const*, float* const* o)
        {
            plaits::Voice::Frame frames[kBlockSize];
            voice->Render (patch, mods, frames, kBlockSize);
            for (int i = 0; i < kBlockSize; ++i)
            {
                o[0][i] = (float) frames[i].out / 32768.0f;
                o[1][i] = (float) frames[i].aux / 32768.0f;
            }
        });
    }

private:
    static constexpr int kBlockSize = 12;

    void initVoice()
    {
        std::fill (shared.get(), shared.get() + 16384, (char) 0);
        stmlib::BufferAllocator allocator (shared.get(), 16384);
        voice->Init (&allocator);
    }

    void buildPanel()
    {
        panel.widthHp = 22;
        panel.title = "MACRO OSCILLATOR";
        panel.subtitle = "16 ENGINES";
        lightTheme (panel, 0xffe0572f);
        panel.sections.push_back ({ 8, 30, 314, 160, "VOICE" });
        panel.sections.push_back ({ 8, 194, 314, 98, "INPUTS" });
        panel.sections.push_back ({ 8, 296, 314, 70, "OUTPUTS" });
        Grid g { panel, 14, 72 };
        g.wide ("model", 14, 46, 302);
        g.knob ("freq", 0, 0); g.knob ("harmonics", 1, 0); g.knob ("timbre", 2, 0); g.knob ("morph", 3, 0); g.knob ("lpgcolour", 4, 0);
        g.knob ("lpgdecay", 0, 1); g.knob ("timbrecv", 1, 1); g.knob ("freqcv", 2, 1); g.knob ("morphcv", 3, 1);
        static const char* ins[] = { "pitch", "trig", "level", "model", "harmonics", "timbre", "fm", "morph" };
        for (int i = 0; i < 8; ++i)
            g.in (ins[i], i % 5, 236 + (i / 5) * 44);
        panel.plateX = 14; panel.plateY = 314; panel.plateW = 302; panel.plateH = 44;
        g.outJack ("out", 14 + 75, 314 + 29);
        g.outJack ("aux", 14 + 226, 314 + 29);
    }

    PanelLayout panel;
    std::unique_ptr<plaits::Voice> voice;
    std::unique_ptr<char[]> shared;
    RateAdapter adapter;
    bool trigPrev = false;
};

// ---------------------------------------------------------------------------
// Digitaler Oszillator (49 Algorithmen, 96 kHz Kern)
// ---------------------------------------------------------------------------
class DigitalOscModule : public Module
{
public:
    enum P { Shape, Coarse, Fine, Fm, Timbre, TimbreMod, Colour };
    enum In { InTrig, InPitch, InFm, InTimbre, InColour };

    DigitalOscModule() : Module ("digiosc"), osc (new braids::MacroOscillator()), jitter (new braids::VcoJitterSource())
    {
        addInput ("trig", "Trigger");
        addInput ("pitch", "V/Oct");
        addInput ("fm", "FM");
        addInput ("timbre", "Timbre");
        addInput ("colour", "Colour");
        addOutput ("out", "Out");

        addParam (ParamInfo::choice ("shape", "Model", {
        "Csaw",
        "Morph",
        "Saw Square",
        "Sine Triangle",
        "Buzz",
        "Square Sub",
        "Saw Sub",
        "Square Sync",
        "Saw Sync",
        "Triple Saw",
        "Triple Square",
        "Triple Triangle",
        "Triple Sine",
        "Triple Ring Mod",
        "Saw Swarm",
        "Saw Comb",
        "Toy",
        "Digital Filter Lp",
        "Digital Filter Pk",
        "Digital Filter Bp",
        "Digital Filter Hp",
        "Vosim",
        "Vowel",
        "Vowel Fof",
        "Harmonics",
        "Fm",
        "Feedback Fm",
        "Chaotic Feedback Fm",
        "Plucked",
        "Bowed",
        "Blown",
        "Fluted",
        "Struck Bell",
        "Struck Drum",
        "Kick",
        "Cymbal",
        "Snare",
        "Wavetables",
        "Wave Map",
        "Wave Line",
        "Wave Paraphonic",
        "Filtered Noise",
        "Twin Peaks Noise",
        "Clocked Noise",
        "Granular Cloud",
        "Particle Noise",
        "Digital Modulation",
        "Your Algo",
        "Digital Modulation"
        }, 0));
        addParam (ParamInfo::knob ("coarse", "Coarse", -5.0f, 3.0f, -1.0f, "oct", 0.0f, 1.0f));
        addParam (ParamInfo::knob ("fine", "Fine", -1.0f, 1.0f, 0.0f, "st"));
        addParam (ParamInfo::knob ("fm", "FM", -1.0f, 1.0f, 0.0f));
        addParam (ParamInfo::knob ("timbre", "Timbre", 0.0f, 1.0f, 0.5f));
        addParam (ParamInfo::knob ("timbremod", "Mod", -1.0f, 1.0f, 0.0f));
        addParam (ParamInfo::knob ("colour", "Colour", 0.0f, 1.0f, 0.5f));

        buildPanel();
        initOsc();
    }

    const PanelLayout* customPanel() const override { return &panel; }

    void prepare (double sr) override
    {
        Module::prepare (sr);
        adapter.prepare (sr, 96000.0, 0, 1, kBlockSize);
        reset();
    }

    void reset() override { adapter.reset(); trigPrev = false; initOsc(); }

    void process (int n) override
    {
        const float fmIn = chunkMean (in (InFm), n) * 5.0f;
        const float timbreIn = chunkMean (in (InTimbre), n) * 5.0f;
        const float colourIn = chunkMean (in (InColour), n) * 5.0f;
        const float pitchIn = chunkMean (in (InPitch), n);

        // Trigger: steigende Flanke irgendwo im Chunk
        bool strike = false;
        for (int i = 0; i < n; ++i)
        {
            const bool now = trigPrev ? in (InTrig)[i] > 0.1f : in (InTrig)[i] > 0.2f;
            if (now && ! trigPrev) strike = true;
            trigPrev = now;
        }
        if (strike) osc->Strike();

        const float fm = p (Fm) * fmIn;
        const int shape = juce::jlimit (0, (int) braids::MACRO_OSC_SHAPE_LAST_ACCESSIBLE_FROM_META, (int) p (Shape));
        osc->set_shape ((braids::MacroOscillatorShape) shape);

        const float timbre = p (Timbre) + p (TimbreMod) * timbreIn / 5.0f;
        const float colour = p (Colour) + colourIn / 5.0f;
        osc->set_parameters ((int16_t) (juce::jlimit (0.0f, 1.0f, timbre) * 32767.0f),
                             (int16_t) (juce::jlimit (0.0f, 1.0f, colour) * 32767.0f));

        const float pitchV = pitchIn + p (Coarse) + p (Fine) / 12.0f + fm;
        int32_t pitch = (int32_t) ((pitchV * 12.0f + 60.0f) * 128.0f);
        pitch += jitter->Render (0);
        osc->set_pitch ((int16_t) juce::jlimit (0, 16383, (int) pitch));

        float* outs[1] = { out (0) };
        adapter.run (n, nullptr, outs, [&] (float* const*, float* const* o)
        {
            uint8_t sync[kBlockSize] = {};
            int16_t buf[kBlockSize];
            osc->Render (sync, buf, kBlockSize);
            for (int i = 0; i < kBlockSize; ++i) o[0][i] = (float) buf[i] / 32768.0f;
        });
    }

private:
    static constexpr int kBlockSize = 24;

    void initOsc()
    {
        std::memset (static_cast<void*> (osc.get()), 0, sizeof (braids::MacroOscillator));
        osc->Init();
        std::memset (static_cast<void*> (jitter.get()), 0, sizeof (braids::VcoJitterSource));
        jitter->Init();
    }

    void buildPanel()
    {
        panel.widthHp = 18;
        panel.title = "DIGITAL OSCILLATOR";
        panel.subtitle = "49 MODELS";
        lightTheme (panel, 0xff2a7fbf);
        panel.sections.push_back ({ 8, 30, 254, 198, "VOICE" });
        panel.sections.push_back ({ 8, 232, 254, 66, "INPUTS" });
        panel.sections.push_back ({ 8, 302, 254, 66, "OUTPUT" });
        Grid g { panel, 14, 76 };
        g.wide ("shape", 14, 50, 242);
        g.knob ("coarse", 0, 0); g.knob ("fine", 1, 0); g.knob ("fm", 2, 0); g.knob ("timbre", 3, 0);
        g.knob ("timbremod", 0, 1); g.knob ("colour", 1, 1);
        static const char* ins[] = { "pitch", "trig", "fm", "timbre", "colour" };
        for (int i = 0; i < 5; ++i)
            panel.items.push_back ({ PanelLayout::Item::Kind::Input, ins[i], 14 + 25 + i * 50, 278, 0 });
        panel.plateX = 14; panel.plateY = 322; panel.plateW = 242; panel.plateH = 40;
        g.outJack ("out", 14 + 121, 322 + 27);
    }

    PanelLayout panel;
    std::unique_ptr<braids::MacroOscillator> osc;
    std::unique_ptr<braids::VcoJitterSource> jitter;
    RateAdapter adapter;
    bool trigPrev = false;
};

// ---------------------------------------------------------------------------
// Resonator (Modal / Saiten, 48 kHz Kern, 1 bis 4 Stimmen)
// ---------------------------------------------------------------------------
class ResonatorModule : public Module
{
public:
    enum P { Polyphony, Model, Freq, Structure, Brightness, Damping, Position, BrightMod, FreqMod, DampMod, StructMod, PosMod };
    enum In { InBright, InFreq, InDamp, InStruct, InPos, InStrum, InPitch, InAudio };

    ResonatorModule() : Module ("resonator"), reverb (new uint16_t[32768]()), part (new rings::Part()),
                        stringSynth (new rings::StringSynthPart()), strummer (new rings::Strummer())
    {
        addInput ("bright", "Bright");
        addInput ("freq", "Freq");
        addInput ("damp", "Damping");
        addInput ("struct", "Struct");
        addInput ("pos", "Position");
        addInput ("strum", "Strum");
        addInput ("pitch", "V/Oct");
        addInput ("audio", "Audio");
        addOutput ("odd", "Odd");
        addOutput ("even", "Even");

        addParam (ParamInfo::choice ("poly", "Polyphony", { "1 voice", "2 voices", "4 voices" }, 0));
        addParam (ParamInfo::choice ("model", "Resonator", { "Modal", "Sympathetic", "Inharmonic String" }, 0));
        addParam (ParamInfo::knob ("freq", "Freq", 0.0f, 60.0f, 30.0f, "st"));
        addParam (ParamInfo::knob ("structure", "Structure", 0.0f, 1.0f, 0.5f));
        addParam (ParamInfo::knob ("brightness", "Bright", 0.0f, 1.0f, 0.5f));
        addParam (ParamInfo::knob ("damping", "Damping", 0.0f, 1.0f, 0.5f));
        addParam (ParamInfo::knob ("position", "Position", 0.0f, 1.0f, 0.5f));
        addParam (ParamInfo::knob ("brightmod", "Bright CV", -1.0f, 1.0f, 0.0f));
        addParam (ParamInfo::knob ("freqmod", "Freq CV", -1.0f, 1.0f, 0.0f));
        addParam (ParamInfo::knob ("dampmod", "Damp CV", -1.0f, 1.0f, 0.0f));
        addParam (ParamInfo::knob ("structmod", "Struct CV", -1.0f, 1.0f, 0.0f));
        addParam (ParamInfo::knob ("posmod", "Pos CV", -1.0f, 1.0f, 0.0f));

        buildPanel();
        initDsp();
    }

    const PanelLayout* customPanel() const override { return &panel; }

    void prepare (double sr) override
    {
        Module::prepare (sr);
        adapter.prepare (sr, 48000.0, 1, 2, kBlockSize);
        reset();
    }

    void reset() override { adapter.reset(); strumPrev = false; strumPending = false; initDsp(); }

    void process (int n) override
    {
        const float* strumIn = in (InStrum);
        for (int i = 0; i < n; ++i)
        {
            const bool now = strumIn[i] > 0.1f;
            if (now && ! strumPrev) strumPending = true;
            strumPrev = now;
        }

        const int polyphony = 1 << juce::jlimit (0, 2, (int) p (Polyphony));
        if (part->polyphony() != polyphony) part->set_polyphony (polyphony);
        part->set_model ((rings::ResonatorModel) juce::jlimit (0, 2, (int) p (Model)));

        auto bind = [&] (int knob, int mod, int input, float hi)
        {
            return juce::jlimit (0.0f, hi, p (knob) + 3.3f * quadBipolar (p (mod)) * chunkMean (in (input), n));
        };

        rings::Patch patch;
        const float structure = p (Structure) + 3.3f * quadBipolar (p (StructMod)) * chunkMean (in (InStruct), n);
        patch.structure = juce::jlimit (0.0f, 0.9995f, structure);
        patch.brightness = bind (Brightness, BrightMod, InBright, 1.0f);
        patch.damping = bind (Damping, DampMod, InDamp, 0.9995f);
        patch.position = bind (Position, PosMod, InPos, 0.9995f);

        rings::PerformanceState perf;
        const bool pitchPatched = isConnected (InPitch);
        perf.note = pitchPatched ? 12.0f * chunkMean (in (InPitch), n) : 0.0f;
        float transpose = p (Freq);
        if (pitchPatched) transpose = std::round (transpose);
        perf.tonic = 12.0f + juce::jlimit (0.0f, 60.0f, transpose);
        const float freqCv = isConnected (InFreq) ? chunkMean (in (InFreq), n) : 0.2f;   // 1 V im Rack = 0.2 hier
        perf.fm = juce::jlimit (-48.0f, 48.0f, 48.0f * 3.3f * quartBipolar (p (FreqMod)) * freqCv * 5.0f / 5.0f);
        perf.internal_exciter = ! isConnected (InAudio);
        perf.internal_strum = ! isConnected (InStrum);
        perf.internal_note = ! pitchPatched;
        perf.strum = strumPending;
        strumPending = false;
        perf.chord = juce::jlimit (0, rings::kNumChords - 1, (int) std::lround (structure * (rings::kNumChords - 1)));

        const float* ins[1] = { in (InAudio) };
        float* outs[2] = { out (0), out (1) };
        adapter.run (n, ins, outs, [&] (float* const* i, float* const* o)
        {
            float audio[kBlockSize];
            for (int k = 0; k < kBlockSize; ++k) audio[k] = i[0][k];
            float odd[kBlockSize], even[kBlockSize];
            strummer->Process (audio, kBlockSize, &perf);
            part->Process (perf, patch, audio, odd, even, kBlockSize);
            perf.strum = false;
            for (int k = 0; k < kBlockSize; ++k) { o[0][k] = odd[k]; o[1][k] = even[k]; }
        });
    }

private:
    static constexpr int kBlockSize = 24;

    void initDsp()
    {
        std::fill (reverb.get(), reverb.get() + 32768, (uint16_t) 0);
        std::memset (static_cast<void*> (part.get()), 0, sizeof (rings::Part));
        std::memset (static_cast<void*> (stringSynth.get()), 0, sizeof (rings::StringSynthPart));
        std::memset (static_cast<void*> (strummer.get()), 0, sizeof (rings::Strummer));
        strummer->Init (0.01f, 48000.0f / 24.0f);
        part->Init (reverb.get());
        stringSynth->Init (reverb.get());
    }

    void buildPanel()
    {
        panel.widthHp = 22;
        panel.title = "RESONATOR";
        panel.subtitle = "MODAL / STRING";
        lightTheme (panel, 0xff1f9d6b);
        panel.sections.push_back ({ 8, 30, 314, 188, "VOICE" });
        panel.sections.push_back ({ 8, 222, 314, 96, "INPUTS" });
        panel.sections.push_back ({ 8, 322, 314, 54, "OUTPUTS" });
        Grid g { panel, 14, 0 };
        g.wide ("poly", 14, 46, 148);
        g.wide ("model", 168, 46, 148);
        g.y0 = 74;
        g.knob ("freq", 0, 0); g.knob ("structure", 1, 0); g.knob ("brightness", 2, 0); g.knob ("damping", 3, 0); g.knob ("position", 4, 0);
        g.knob ("freqmod", 0, 1); g.knob ("structmod", 1, 1); g.knob ("brightmod", 2, 1); g.knob ("dampmod", 3, 1); g.knob ("posmod", 4, 1);
        static const char* ins[] = { "pitch", "strum", "audio", "freq", "struct", "bright", "damp", "pos" };
        for (int i = 0; i < 8; ++i)
            g.in (ins[i], i % 5, 264 + (i / 5) * 40);
        panel.plateX = 14; panel.plateY = 334; panel.plateW = 302; panel.plateH = 40;
        g.outJack ("odd", 14 + 75, 334 + 27);
        g.outJack ("even", 14 + 226, 334 + 27);
    }

    PanelLayout panel;
    std::unique_ptr<uint16_t[]> reverb;
    std::unique_ptr<rings::Part> part;
    std::unique_ptr<rings::StringSynthPart> stringSynth;
    std::unique_ptr<rings::Strummer> strummer;
    RateAdapter adapter;
    bool strumPrev = false, strumPending = false;
};

// ---------------------------------------------------------------------------
// Texture-Synth (Granular / Stretch / Looping Delay / Spectral, 32 kHz Kern)
// ---------------------------------------------------------------------------
class TextureModule : public Module
{
public:
    enum P { Freeze, BlendTarget, Playback, Quality, Position, Size, Pitch, InGain, Density, Texture, Blend, Spread, Feedback, Reverb };
    enum In { InFreeze, InTrig, InPos, InSize, InPitch, InBlend, InL, InR, InDensity, InTexture };

    TextureModule() : Module ("texture"), memMain (new uint8_t[118784]()), memCcm (new uint8_t[65536 - 128]()),
                      proc (new clouds::GranularProcessor())
    {
        addInput ("freeze", "Freeze");
        addInput ("trig", "Trigger");
        addInput ("pos", "Position");
        addInput ("size", "Size");
        addInput ("pitch", "Pitch");
        addInput ("blend", "Blend");
        addInput ("l", "In L");
        addInput ("r", "In R");
        addInput ("density", "Density");
        addInput ("texture", "Texture");
        addOutput ("l", "Out L");
        addOutput ("r", "Out R");

        addParam (ParamInfo::toggle ("freeze", "Freeze", false));
        addParam (ParamInfo::choice ("blendtarget", "Blend CV", { "Dry/Wet", "Spread", "Feedback", "Reverb" }, 0));
        addParam (ParamInfo::choice ("playback", "Mode", { "Granular", "Pitch Shifter", "Looping Delay", "Spectral" }, 0));
        addParam (ParamInfo::choice ("quality", "Quality", { "16 bit stereo", "16 bit mono", "8 bit stereo", "8 bit mono" }, 0));
        addParam (ParamInfo::knob ("position", "Position", 0.0f, 1.0f, 0.5f));
        addParam (ParamInfo::knob ("size", "Size", 0.0f, 1.0f, 0.5f));
        addParam (ParamInfo::knob ("pitch", "Pitch", -2.0f, 2.0f, 0.0f, "oct"));
        addParam (ParamInfo::knob ("ingain", "In Gain", 0.0f, 1.0f, 0.5f));
        addParam (ParamInfo::knob ("density", "Density", 0.0f, 1.0f, 0.5f));
        addParam (ParamInfo::knob ("texture", "Texture", 0.0f, 1.0f, 0.5f));
        addParam (ParamInfo::knob ("blend", "Dry/Wet", 0.0f, 1.0f, 0.5f));
        addParam (ParamInfo::knob ("spread", "Spread", 0.0f, 1.0f, 0.0f));
        addParam (ParamInfo::knob ("feedback", "Feedback", 0.0f, 1.0f, 0.0f));
        addParam (ParamInfo::knob ("reverb", "Reverb", 0.0f, 1.0f, 0.0f));

        buildPanel();
        initDsp();
    }

    const PanelLayout* customPanel() const override { return &panel; }

    void prepare (double sr) override
    {
        Module::prepare (sr);
        adapter.prepare (sr, 32000.0, 2, 2, kBlockSize);
        reset();
    }

    void reset() override { adapter.reset(); trigPending = false; trigPrev = false; initDsp(); }

    void process (int n) override
    {
        const bool trigNow = chunkMax (in (InTrig), n) > 0.2f;
        if (trigNow && ! trigPrev) trigPending = true;
        trigPrev = trigNow;

        const float gain = p (InGain);
        const bool rConnected = isConnected (InR);
        scratchL.resize ((size_t) n);
        scratchR.resize ((size_t) n);
        for (int i = 0; i < n; ++i)
        {
            scratchL[(size_t) i] = in (InL)[i] * gain;
            scratchR[(size_t) i] = rConnected ? in (InR)[i] * gain : scratchL[(size_t) i];
        }
        const float* ins[2] = { scratchL.data(), scratchR.data() };
        float* outs[2] = { out (0), out (1) };

        proc->set_playback_mode ((clouds::PlaybackMode) juce::jlimit (0, 3, (int) p (Playback)));
        proc->set_quality (juce::jlimit (0, 3, (int) p (Quality)));

        const bool freeze = p (Freeze) > 0.5f || chunkMax (in (InFreeze), n) > 0.2f;
        const float pos = juce::jlimit (0.0f, 1.0f, p (Position) + chunkMean (in (InPos), n));
        const float size = juce::jlimit (0.0f, 1.0f, p (Size) + chunkMean (in (InSize), n));
        const float pitch = juce::jlimit (-48.0f, 48.0f, (p (Pitch) + chunkMean (in (InPitch), n)) * 12.0f);
        const float density = juce::jlimit (0.0f, 1.0f, p (Density) + chunkMean (in (InDensity), n));
        const float texture = juce::jlimit (0.0f, 1.0f, p (Texture) + chunkMean (in (InTexture), n));
        const float blendCv = chunkMean (in (InBlend), n);
        const int target = (int) p (BlendTarget);
        const bool trig = trigPending;
        trigPending = false;

        adapter.run (n, ins, outs, [&] (float* const* i, float* const* o)
        {
            clouds::ShortFrame input[kBlockSize], output[kBlockSize];
            for (int k = 0; k < kBlockSize; ++k)
            {
                input[k].l = (int16_t) juce::jlimit (-32768.0f, 32767.0f, i[0][k] * 32767.0f);
                input[k].r = (int16_t) juce::jlimit (-32768.0f, 32767.0f, i[1][k] * 32767.0f);
            }
            proc->Prepare();
            clouds::Parameters* q = proc->mutable_parameters();
            q->trigger = trig;
            q->gate = trig;
            q->freeze = freeze;
            q->position = pos;
            q->size = size;
            q->pitch = pitch;
            q->density = density;
            q->texture = texture;
            q->dry_wet = p (Blend);
            q->stereo_spread = p (Spread);
            q->feedback = p (Feedback);
            q->reverb = p (Reverb);
            float* tgt[4] = { &q->dry_wet, &q->stereo_spread, &q->feedback, &q->reverb };
            *tgt[juce::jlimit (0, 3, target)] = juce::jlimit (0.0f, 1.0f, *tgt[juce::jlimit (0, 3, target)] + blendCv * 5.0f / 5.0f);

            proc->Process (input, output, kBlockSize);
            for (int k = 0; k < kBlockSize; ++k)
            {
                o[0][k] = (float) output[k].l / 32768.0f;
                o[1][k] = (float) output[k].r / 32768.0f;
            }
        });
    }

private:
    static constexpr int kBlockSize = 32;

    void initDsp()
    {
        std::fill (memMain.get(), memMain.get() + 118784, (uint8_t) 0);
        std::fill (memCcm.get(), memCcm.get() + (65536 - 128), (uint8_t) 0);
        std::memset (static_cast<void*> (proc.get()), 0, sizeof (clouds::GranularProcessor));
        proc->Init (memMain.get(), 118784, memCcm.get(), 65536 - 128);
    }

    void buildPanel()
    {
        panel.widthHp = 26;
        panel.title = "TEXTURE SYNTH";
        panel.subtitle = "GRANULAR / STRETCH / DELAY / SPECTRAL";
        lightTheme (panel, 0xff8e5fc7);
        panel.sections.push_back ({ 8, 30, 374, 232, "GRAINS" });
        panel.sections.push_back ({ 8, 266, 374, 100, "INPUTS / OUTPUTS" });
        Grid g { panel, 14, 0 };
        g.wide ("playback", 14, 46, 178);
        g.wide ("quality", 198, 46, 178);
        g.wide ("blendtarget", 14, 72, 178);
        g.wide ("freeze", 198, 72, 178);
        g.y0 = 100;
        g.knob ("position", 0, 0); g.knob ("size", 1, 0); g.knob ("pitch", 2, 0); g.knob ("density", 3, 0); g.knob ("texture", 4, 0); g.knob ("ingain", 5, 0);
        g.knob ("blend", 0, 1); g.knob ("spread", 1, 1); g.knob ("feedback", 2, 1); g.knob ("reverb", 3, 1);
        static const char* ins[] = { "freeze", "trig", "pos", "size", "pitch", "blend", "l", "r", "density", "texture" };
        for (int i = 0; i < 10; ++i)
            g.in (ins[i], i % 6, i < 6 ? 304 : 354);
        panel.plateX = 14 + 4 * 58; panel.plateY = 322; panel.plateW = 116; panel.plateH = 46;
        g.outJack ("l", 14 + 4 * 58 + 29, 354);
        g.outJack ("r", 14 + 5 * 58 + 29, 354);
    }

    PanelLayout panel;
    std::unique_ptr<uint8_t[]> memMain, memCcm;
    std::unique_ptr<clouds::GranularProcessor> proc;
    RateAdapter adapter;
    std::vector<float> scratchL, scratchR;
    bool trigPending = false, trigPrev = false;
};

// ---------------------------------------------------------------------------
// Modal-Synth (Exciter + Resonator + Reverb, 32 kHz Kern)
// ---------------------------------------------------------------------------
class ModalSynthModule : public Module
{
public:
    enum P { Contour, Bow, Blow, Strike, Coarse, Fine, FmAtt, Flow, Mallet, Geometry, Brightness, BowTimbre, BlowTimbre, StrikeTimbre,
             Damping, Position, Space, BowTimbreMod, FlowMod, BlowTimbreMod, MalletMod, StrikeTimbreMod, DampingMod, GeometryMod,
             PositionMod, BrightnessMod, SpaceMod, Play, Model };
    enum In { InNote, InFm, InGate, InStrength, InBlow, InStrike, InBowTimbre, InFlow, InBlowTimbre, InMallet, InStrikeTimbre,
              InDamping, InGeometry, InPosition, InBrightness, InSpace };

    ModalSynthModule() : Module ("modal"), reverb (new uint16_t[32768]()), part (new elements::Part())
    {
        addInput ("pitch", "V/Oct");
        addInput ("fm", "FM");
        addInput ("gate", "Gate");
        addInput ("strength", "Strength");
        addInput ("blow", "Blow In");
        addInput ("strike", "Strike In");
        addInput ("bowtimbre", "Bow Timb");
        addInput ("flow", "Flow");
        addInput ("blowtimbre", "Blow Timb");
        addInput ("mallet", "Mallet");
        addInput ("striketimbre", "Strike Timb");
        addInput ("damping", "Damping");
        addInput ("geometry", "Geometry");
        addInput ("position", "Position");
        addInput ("brightness", "Bright");
        addInput ("space", "Space");
        addOutput ("left", "Left");
        addOutput ("right", "Right");

        addParam (ParamInfo::knob ("contour", "Contour", 0.0f, 1.0f, 1.0f));
        addParam (ParamInfo::knob ("bow", "Bow", 0.0f, 1.0f, 0.0f));
        addParam (ParamInfo::knob ("blow", "Blow", 0.0f, 1.0f, 0.0f));
        addParam (ParamInfo::knob ("strike", "Strike", 0.0f, 1.0f, 0.5f));
        addParam (ParamInfo::knob ("coarse", "Coarse", -30.0f, 30.0f, 0.0f, "st", 0.0f, 1.0f));
        addParam (ParamInfo::knob ("fine", "Fine", -2.0f, 2.0f, 0.0f, "st"));
        addParam (ParamInfo::knob ("fmatt", "FM", -1.0f, 1.0f, 0.0f));
        addParam (ParamInfo::knob ("flow", "Flow", 0.0f, 1.0f, 0.5f));
        addParam (ParamInfo::knob ("mallet", "Mallet", 0.0f, 1.0f, 0.5f));
        addParam (ParamInfo::knob ("geometry", "Geometry", 0.0f, 1.0f, 0.5f));
        addParam (ParamInfo::knob ("brightness", "Bright", 0.0f, 1.0f, 0.5f));
        addParam (ParamInfo::knob ("bowtimbre", "Bow Timb", 0.0f, 1.0f, 0.5f));
        addParam (ParamInfo::knob ("blowtimbre", "Blow Timb", 0.0f, 1.0f, 0.5f));
        addParam (ParamInfo::knob ("striketimbre", "Strike Timb", 0.0f, 1.0f, 0.5f));
        addParam (ParamInfo::knob ("damping", "Damping", 0.0f, 1.0f, 0.5f));
        addParam (ParamInfo::knob ("position", "Position", 0.0f, 1.0f, 0.5f));
        addParam (ParamInfo::knob ("space", "Space", 0.0f, 2.0f, 0.0f));
        addParam (ParamInfo::knob ("bowtimbremod", "Bow T CV", -1.0f, 1.0f, 0.0f));
        addParam (ParamInfo::knob ("flowmod", "Flow CV", -1.0f, 1.0f, 0.0f));
        addParam (ParamInfo::knob ("blowtimbremod", "Blow T CV", -1.0f, 1.0f, 0.0f));
        addParam (ParamInfo::knob ("malletmod", "Mallet CV", -1.0f, 1.0f, 0.0f));
        addParam (ParamInfo::knob ("striketimbremod", "Strike T CV", -1.0f, 1.0f, 0.0f));
        addParam (ParamInfo::knob ("dampingmod", "Damp CV", -1.0f, 1.0f, 0.0f));
        addParam (ParamInfo::knob ("geometrymod", "Geom CV", -1.0f, 1.0f, 0.0f));
        addParam (ParamInfo::knob ("positionmod", "Pos CV", -1.0f, 1.0f, 0.0f));
        addParam (ParamInfo::knob ("brightnessmod", "Bright CV", -1.0f, 1.0f, 0.0f));
        addParam (ParamInfo::knob ("spacemod", "Space CV", -2.0f, 2.0f, 0.0f));
        addParam (ParamInfo::toggle ("play", "Play", false));
        addParam (ParamInfo::choice ("model", "Resonator", { "Modal", "String", "Strings", "Ominous Voice" }, 0));

        buildPanel();
        initDsp();
    }

    const PanelLayout* customPanel() const override { return &panel; }

    void prepare (double sr) override
    {
        Module::prepare (sr);
        adapter.prepare (sr, 32000.0, 2, 2, kBlockSize);
        reset();
    }

    void reset() override { adapter.reset(); initDsp(); }

    void process (int n) override
    {
        const int model = juce::jlimit (0, 3, (int) p (Model));
        part->set_easter_egg (model == 3);
        if (model < 3) part->set_resonator_model ((elements::ResonatorModel) model);

        elements::Patch* pt = part->mutable_patch();
        pt->exciter_envelope_shape = p (Contour);
        pt->exciter_bow_level = p (Bow);
        pt->exciter_blow_level = p (Blow);
        pt->exciter_strike_level = p (Strike);

        auto bind = [&] (int knob, int mod, int input)
        {
            return juce::jlimit (0.0f, 0.9995f, p (knob) + 3.3f * quadBipolar (p (mod)) * chunkMean (in (input), n));
        };
        pt->exciter_bow_timbre = bind (BowTimbre, BowTimbreMod, InBowTimbre);
        pt->exciter_blow_meta = bind (Flow, FlowMod, InFlow);
        pt->exciter_blow_timbre = bind (BlowTimbre, BlowTimbreMod, InBlowTimbre);
        pt->exciter_strike_meta = bind (Mallet, MalletMod, InMallet);
        pt->exciter_strike_timbre = bind (StrikeTimbre, StrikeTimbreMod, InStrikeTimbre);
        pt->resonator_geometry = bind (Geometry, GeometryMod, InGeometry);
        pt->resonator_brightness = bind (Brightness, BrightnessMod, InBrightness);
        pt->resonator_damping = bind (Damping, DampingMod, InDamping);
        pt->resonator_position = bind (Position, PositionMod, InPosition);
        pt->space = juce::jlimit (0.0f, 2.0f, p (Space) + p (SpaceMod) * chunkMean (in (InSpace), n));

        elements::PerformanceState perf;
        perf.note = 12.0f * chunkMean (in (InNote), n) + std::round (p (Coarse)) + p (Fine) + 69.0f;
        perf.modulation = 3.3f * quartBipolar (p (FmAtt)) * 49.5f * chunkMean (in (InFm), n);
        perf.gate = p (Play) > 0.5f || chunkMax (in (InGate), n) > 0.2f;
        perf.strength = juce::jlimit (0.0f, 1.0f, 1.0f - chunkMean (in (InStrength), n));

        const float* ins[2] = { in (InBlow), in (InStrike) };
        float* outs[2] = { out (0), out (1) };
        adapter.run (n, ins, outs, [&] (float* const* i, float* const* o)
        {
            float blow[kBlockSize], strike[kBlockSize], mainOut[kBlockSize], aux[kBlockSize];
            for (int k = 0; k < kBlockSize; ++k) { blow[k] = i[0][k]; strike[k] = i[1][k]; }
            part->Process (perf, blow, strike, mainOut, aux, kBlockSize);
            for (int k = 0; k < kBlockSize; ++k) { o[0][k] = mainOut[k]; o[1][k] = aux[k]; }
        });
    }

private:
    static constexpr int kBlockSize = 16;

    void initDsp()
    {
        std::fill (reverb.get(), reverb.get() + 32768, (uint16_t) 0);
        std::memset (static_cast<void*> (part.get()), 0, sizeof (elements::Part));
        part->Init (reverb.get());
        uint32_t seed[3] = { 1, 2, 3 };
        part->Seed (seed, 3);
    }

    void buildPanel()
    {
        panel.widthHp = 41;
        panel.title = "MODAL SYNTH";
        panel.subtitle = "EXCITER / RESONATOR / SPACE";
        lightTheme (panel, 0xffc9a227);
        panel.sections.push_back ({ 8, 30, 600, 212, "CONTROLS" });
        panel.sections.push_back ({ 8, 246, 600, 126, "INPUTS / OUTPUTS" });
        Grid g { panel, 14, 62 };
        g.wide ("model", 14, 36, 180);
        g.wide ("play", 200, 34, 90);
        static const char* r1[] = { "contour", "bow", "blow", "strike", "flow", "mallet", "bowtimbre", "blowtimbre", "striketimbre", "coarse" };
        static const char* r2[] = { "fine", "fmatt", "geometry", "brightness", "damping", "position", "space" };
        static const char* r3[] = { "bowtimbremod", "flowmod", "blowtimbremod", "malletmod", "striketimbremod", "dampingmod",
                                    "geometrymod", "positionmod", "brightnessmod", "spacemod" };
        for (int i = 0; i < 10; ++i) g.knob (r1[i], i, 0);
        for (int i = 0; i < 7; ++i) g.knob (r2[i], i, 1);
        for (int i = 0; i < 10; ++i) g.knob (r3[i], i, 2);
        static const char* ins[] = { "pitch", "fm", "gate", "strength", "blow", "strike", "bowtimbre", "flow", "blowtimbre", "mallet",
                                     "striketimbre", "damping", "geometry", "position", "brightness", "space" };
        for (int i = 0; i < 16; ++i)
            g.in (ins[i], i % 10, i < 10 ? 288 : 336);
        panel.plateX = 14 + 8 * 58; panel.plateY = 310; panel.plateW = 116; panel.plateH = 48;
        g.outJack ("left", 14 + 8 * 58 + 29, 338);
        g.outJack ("right", 14 + 9 * 58 + 29, 338);
    }

    PanelLayout panel;
    std::unique_ptr<uint16_t[]> reverb;
    std::unique_ptr<elements::Part> part;
    RateAdapter adapter;
};

// ---------------------------------------------------------------------------
// Meta-Modulator (laeuft mit Host-Samplerate, Bloecke zu 60 Samples wie im Rack-Plugin)
// ---------------------------------------------------------------------------
class MetaModulator : public Module
{
public:
    enum P { Algorithm, Timbre, Level1, Level2, Carrier };
    enum In { InLevel1, InLevel2, InAlgorithm, InTimbre, InCarrier, InModulator };

    MetaModulator() : Module ("metamod"), mod (new warps::Modulator())
    {
        addInput ("level1", "Level 1");
        addInput ("level2", "Level 2");
        addInput ("algorithm", "Algorithm");
        addInput ("timbre", "Timbre");
        addInput ("carrier", "Carrier");
        addInput ("modulator", "Modulator");
        addOutput ("out", "Out");
        addOutput ("aux", "Aux");

        addParam (ParamInfo::knob ("algorithm", "Algorithm", 0.0f, 8.0f, 0.0f));
        addParam (ParamInfo::knob ("timbre", "Timbre", 0.0f, 1.0f, 0.5f));
        addParam (ParamInfo::knob ("level1", "Level 1", 0.0f, 1.0f, 1.0f));
        addParam (ParamInfo::knob ("level2", "Level 2", 0.0f, 1.0f, 1.0f));
        addParam (ParamInfo::choice ("carrier", "Carrier", { "External", "Sine", "Triangle", "Saw" }, 0));

        buildPanel();
        initDsp();
    }

    const PanelLayout* customPanel() const override { return &panel; }

    void prepare (double sr) override { Module::prepare (sr); reset(); }

    void reset() override { initDsp(); }

    void process (int n) override
    {
        warps::Parameters* q = mod->mutable_parameters();
        q->carrier_shape = juce::jlimit (0, 3, (int) p (Carrier));

        for (int i = 0; i < n; ++i)
        {
            if (++frame >= kFrames)
            {
                frame = 0;
                const float l1 = in (InLevel1)[i], l2 = in (InLevel2)[i], alg = in (InAlgorithm)[i], tim = in (InTimbre)[i];
                q->channel_drive[0] = juce::jlimit (0.0f, 1.0f, p (Level1) + l1);
                q->channel_drive[1] = juce::jlimit (0.0f, 1.0f, p (Level2) + l2);
                q->modulation_algorithm = juce::jlimit (0.0f, 1.0f, p (Algorithm) / 8.0f + alg);
                q->modulation_parameter = juce::jlimit (0.0f, 1.0f, p (Timbre) + tim);
                q->frequency_shift_pot = p (Algorithm) / 8.0f;
                q->frequency_shift_cv = juce::jlimit (-1.0f, 1.0f, alg);
                q->phase_shift = q->modulation_algorithm;
                const float l1Volts = isConnected (InLevel1) ? l1 * 5.0f : 2.0f;
                q->note = 60.0f * p (Level1) + 12.0f * l1Volts + 12.0f;
                q->note += std::log2 (96000.0f / (float) sampleRate) * 12.0f;
                mod->Process (inFrames, outFrames, kFrames);
            }
            inFrames[frame].l = (int16_t) juce::jlimit (-32768.0f, 32767.0f, in (InCarrier)[i] * 10240.0f);
            inFrames[frame].r = (int16_t) juce::jlimit (-32768.0f, 32767.0f, in (InModulator)[i] * 10240.0f);
            out (0)[i] = (float) outFrames[frame].l / 32768.0f;
            out (1)[i] = (float) outFrames[frame].r / 32768.0f;
        }
    }

private:
    static constexpr int kFrames = 60;

    void initDsp()
    {
        std::memset (static_cast<void*> (mod.get()), 0, sizeof (warps::Modulator));
        mod->Init (96000.0f);
        std::memset (inFrames, 0, sizeof (inFrames));
        std::memset (outFrames, 0, sizeof (outFrames));
        frame = 0;
    }

    void buildPanel()
    {
        panel.widthHp = 18;
        panel.title = "META MODULATOR";
        panel.subtitle = "CROSS MODULATION";
        lightTheme (panel, 0xffd24a6b);
        panel.sections.push_back ({ 8, 30, 254, 138, "CONTROLS" });
        panel.sections.push_back ({ 8, 172, 254, 106, "INPUTS" });
        panel.sections.push_back ({ 8, 282, 254, 90, "OUTPUTS" });
        Grid g { panel, 14, 76 };
        g.wide ("carrier", 14, 50, 242);
        g.knob ("algorithm", 0, 0); g.knob ("timbre", 1, 0); g.knob ("level1", 2, 0); g.knob ("level2", 3, 0);
        static const char* ins[] = { "carrier", "modulator", "algorithm", "timbre", "level1", "level2" };
        for (int i = 0; i < 6; ++i)
            g.in (ins[i], i % 4, i < 4 ? 214 : 258);
        panel.plateX = 14; panel.plateY = 312; panel.plateW = 242; panel.plateH = 48;
        g.outJack ("out", 14 + 60, 312 + 30);
        g.outJack ("aux", 14 + 182, 312 + 30);
    }

    PanelLayout panel;
    std::unique_ptr<warps::Modulator> mod;
    warps::ShortFrame inFrames[kFrames] = {}, outFrames[kFrames] = {};
    int frame = 0;
};
} // namespace

void registerMutableModules (std::vector<ModuleType>& list)
{
    auto add = [&list] (const char* id, const char* name, const char* cat, auto factory)
    {
        list.push_back ({ id, name, cat, [factory]() { return std::unique_ptr<Module> (factory()); } });
    };

    add ("macroosc", "Macro Oscillator", "Sources", [] { return new MacroOscModule(); });
    add ("digiosc", "Digital Oscillator", "Sources", [] { return new DigitalOscModule(); });
    add ("resonator", "Resonator", "Sources", [] { return new ResonatorModule(); });
    add ("modal", "Modal Synth", "Sources", [] { return new ModalSynthModule(); });
    add ("texture", "Texture Synth", "Effects", [] { return new TextureModule(); });
    add ("metamod", "Meta Modulator", "Modulation", [] { return new MetaModulator(); });
}
} // namespace mod
