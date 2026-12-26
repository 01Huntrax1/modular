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
#include "MidiUtil.h"
#include "PanelHelpers.h"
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
        mods.note = juce::jlimit (-60.0f, 60.0f, pitch * 12.0f);
        mods.frequency = juce::jlimit (-60.0f, 60.0f, fmCv * 5.0f * 6.0f);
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
        constexpr uint32_t white = 0xfff2f1ec, black = 0xff17171b, teal = 0xff12959c, red = 0xffb21e50, notch = 0xfffefefe;
        panels::Abs a (panel, 12, 2);
        panel.dials = 1;
        a.text (180, 30, "MACRO OSC", 16);
        // Wahlschalter fuer das Modell, die LED-Reihen zeigen es an
        a.rotary ("model", 180, 98, 46, black); a.label (132, 98, "MODEL", 6, black);
        for (int k = 0; k < 8; ++k)
        {
            const int y = 146 + k * 32;
            a.dot (154, y, 16, teal, "model", k); a.dot (180, y, 14, 0x33807a70); a.dot (206, y, 16, red, "model", k + 8);
        }
        a.knob ("freq", 76, 170, 106, white, notch); a.text (76, 250, "FREQUENCY", 7);
        a.knob ("harmonics", 286, 170, 106, white, notch); a.text (282, 250, "HARMONICS", 7);
        a.knob ("timbre", 72, 332, 82, white, notch); a.text (74, 399, "TIMBRE", 7);
        a.knob ("morph", 290, 332, 82, white, notch); a.text (287, 399, "MORPH", 7);
        a.knob ("lpgcolour", 122, 420, 30, black, white); a.text (122, 450, "COL", 6);
        a.knob ("lpgdecay", 238, 420, 30, black, white); a.text (238, 450, "DEC", 6);
        a.text (178, 432, "FM", 7);
        a.knob ("timbrecv", 66, 477, 42, black, white); a.knob ("freqcv", 178, 477, 42, black, white); a.knob ("morphcv", 292, 477, 42, black, white);
        a.poly ({ 66, 498, 66, 520, 110, 560 }); a.poly ({ 178, 498, 178, 550 }); a.poly ({ 292, 498, 292, 520, 243, 560 });
        a.text (45, 532, "MODEL", 7); a.text (312, 532, "HARMO", 7);
        a.in ("model", 42, 573); a.in ("timbre", 110, 573); a.in ("fm", 176, 573); a.in ("morph", 243, 573); a.in ("harmonics", 312, 573);
        a.plate (214, 604, 340, 692);
        a.text (44, 620, "TRIG", 7); a.text (110, 620, "LEVEL", 7); a.text (178, 620, "V/OCT", 7);
        a.label (245, 620, "OUT", 7, white); a.label (310, 620, "AUX", 7, white);
        a.in ("trig", 42, 659); a.in ("level", 110, 659); a.in ("pitch", 176, 659);
        a.out ("out", 245, 661); a.out ("aux", 310, 661);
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

    /** Vierstelliges Kuerzel des Modells fuer die Anzeige. */
    juce::String displayText() const override
    {
        static const char* code[] = { "CSAW", "MRPH", "S/SQ", "SINT", "BUZZ", "SQSB", "SWSB", "SQSY", "SWSY", "SAW3", "SQR3", "TRI3",
                                      "SIN3", "RING", "SWRM", "COMB", "TOY_", "FLTL", "FLTP", "FLTB", "FLTH", "VOSM", "VOWL", "VFOF",
                                      "HARM", "FM__", "FBFM", "WTFM", "PLUK", "BOWD", "BLOW", "FLUT", "BELL", "DRUM", "KICK", "CYMB",
                                      "SNAR", "WTBL", "WMAP", "WLIN", "PARA", "NOIS", "TWPK", "CLKN", "CLOU", "PRTC", "QPSK", "????", "QPSK" };
        const int n = (int) std::size (code);
        return code[juce::jlimit (0, n - 1, (int) getParam (Shape))];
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
        constexpr uint32_t white = 0xfff2f1ec, black = 0xff17171b, teal = 0xff12959c, red = 0xffb21e50, notch = 0xfffefefe;
        panels::Abs a (panel, 16, 2);
        panel.dials = 1;
        a.text (240, 30, "DIGITAL OSC", 16);
        a.display (30, 110, 320, 216);
        a.rotary ("shape", 394, 162, 92, black); a.text (394, 226, "EDIT", 7);
        a.hline (322, 348, 162);
        a.knob ("fine", 80, 325, 86, white, notch); a.text (80, 390, "FINE", 7);
        a.knob ("coarse", 237, 325, 86, white, notch); a.text (237, 390, "COARSE", 7);
        a.knob ("fm", 394, 325, 86, white, notch); a.text (394, 390, "FM", 7); a.text (394, 270, "-     +", 9);
        a.knob ("timbre", 81, 486, 92, teal, notch); a.pill (81, 549, "TIMBRE", teal);
        a.knob ("timbremod", 237, 486, 92, teal, notch); a.pill (237, 549, "MODULATION", teal); a.text (237, 428, "-     +", 9);
        a.knob ("colour", 394, 486, 92, red, notch); a.pill (394, 549, "COLOR", red);
        a.hline (14, 466, 582);
        a.text (42, 614, "TRIG", 7); a.text (116, 614, "V/OCT", 7); a.text (190, 614, "FM", 7);
        a.pill (264, 614, "TIMBRE", teal); a.pill (338, 614, "COLOR", red);
        const int x[5] = { 42, 116, 190, 264, 338 };
        const char* id[5] = { "trig", "pitch", "fm", "timbre", "colour" };
        for (int k = 0; k < 5; ++k) a.in (id[k], x[k], 658);
        a.plate (400, 596, 464, 692);
        a.label (432, 614, "OUT", 7, white); a.out ("out", 432, 658);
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
        perf.note = pitchPatched ? juce::jlimit (-48.0f, 60.0f, 12.0f * chunkMean (in (InPitch), n)) : 0.0f;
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
        constexpr uint32_t white = 0xfff2f1ec, black = 0xff17171b, teal = 0xff12959c, red = 0xffb21e50, notch = 0xfffefefe;
        panels::Abs a (panel, 14, 2);
        panel.dials = 1;
        a.text (210, 30, "RESONATOR", 16);
        a.add (PanelLayout::Item::Kind::Param, "poly", 12, 39, 18, 18, 10, black);
        a.add (PanelLayout::Item::Kind::Param, "model", 180, 39, 18, 18, 10, black);
        const uint32_t led[3] = { teal, 0xffd08a20, red };
        for (int k = 0; k < 3; ++k)
        {
            a.dot (106 + k * 24, 96, 16, led[k], "poly", k);
            a.dot (260 + k * 24, 96, 16, led[k], "model", k);
        }
        a.text (44, 128, "POLY", 6); a.text (376, 128, "MODE", 6);
        a.knob ("freq", 112, 197, 106, white, notch); a.text (110, 273, "FREQUENCY", 7);
        a.knob ("structure", 305, 197, 106, white, notch); a.text (305, 273, "STRUCTURE", 7);
        a.knob ("brightness", 68, 358, 80, white, notch); a.text (68, 422, "BRIGHTNESS", 6);
        a.knob ("damping", 208, 358, 80, white, notch); a.text (208, 422, "DAMPING", 6);
        a.knob ("position", 347, 358, 80, white, notch); a.text (347, 422, "POSITION", 6);
        const int x[5] = { 54, 130, 207, 283, 359 };
        const char* cv[5] = { "brightmod", "freqmod", "dampmod", "structmod", "posmod" };
        const char* j[5] = { "bright", "freq", "damp", "struct", "pos" };
        for (int k = 0; k < 5; ++k)
        {
            a.text (x[k], 450, "-   +", 7); a.knob (cv[k], x[k], 480, 40, black, white); a.in (j[k], x[k], 572);
            a.vline (x[k], 501, 550);
        }
        a.plate (250, 604, 394, 692); a.hline (296, 346, 660);
        a.text (54, 620, "STRUM", 7); a.text (130, 620, "V/OCT", 7); a.text (207, 620, "IN", 7);
        a.label (283, 620, "ODD", 7, white); a.label (359, 620, "EVEN", 7, white);
        a.in ("strum", 54, 660); a.in ("pitch", 130, 660); a.in ("audio", 207, 660);
        a.out ("odd", 283, 660); a.out ("even", 359, 660);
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
            // Die Tabellen enden bei 1.0; genau dort wuerde dahinter gelesen
            for (float* v : { &q->position, &q->size, &q->density, &q->texture, &q->dry_wet, &q->stereo_spread, &q->feedback, &q->reverb })
                *v = juce::jlimit (0.0f, 0.999f, *v);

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
        panels::Abs a (panel, 18, 2);
        panel.dials = 1;
        a.text (270, 30, "TEXTURE SYNTH", 16);
        a.button ("freeze", 50, 116, 50, false, 0xffb52250); a.text (50, 156, "FREEZE", 7);
        a.text (138, 78, "MODE", 6); a.rotary ("playback", 138, 116, 44, 0xff17171b);
        a.text (212, 78, "SPREAD", 6); a.knob ("spread", 212, 116, 40, 0xff17171b, 0xfff2f1ec);
        a.text (284, 78, "FEEDB", 6); a.knob ("feedback", 284, 116, 40, 0xff17171b, 0xfff2f1ec);
        a.text (356, 78, "REVERB", 6); a.knob ("reverb", 356, 116, 40, 0xff17171b, 0xfff2f1ec);
        a.text (428, 78, "QUALITY", 6); a.rotary ("quality", 428, 116, 40, 0xff17171b);
        a.text (498, 78, "CV DEST", 6); a.rotary ("blendtarget", 498, 116, 40, 0xff17171b);
        a.knob ("position", 102, 240, 108, 0xffb52250, 0xfff2f1ec); a.pill (102, 318, "POSITION");
        a.knob ("size", 266, 240, 108, 0xff1596a0, 0xfff2f1ec); a.pill (266, 318, "SIZE");
        a.knob ("pitch", 432, 240, 108, 0xfff2f1ec, 0xff17171b); a.text (432, 318, "PITCH", 7);
        a.knob ("ingain", 78, 408, 82, 0xffb52250, 0xfff2f1ec); a.pill (72, 468, "IN GAIN");
        a.knob ("density", 201, 408, 82, 0xffb52250, 0xfff2f1ec); a.pill (201, 468, "DENSITY");
        a.knob ("texture", 335, 408, 82, 0xff1596a0, 0xfff2f1ec); a.pill (335, 468, "TEXTURE");
        a.knob ("blend", 465, 408, 82, 0xfff2f1ec, 0xff17171b); a.text (465, 468, "BLEND", 7);
        a.hline (20, 520, 505);
        const int x[6] = { 50, 136, 222, 308, 398, 482 };
        const char* i1[6] = { "freeze", "trig", "pos", "size", "pitch", "blend" };
        const char* n1[6] = { "FREEZE", "TRIG", "POS", "SIZE", "V/OCT", "BLEND" };
        for (int k = 0; k < 6; ++k) { a.text (x[k], 531, n1[k], 7); a.in (i1[k], x[k], 571); }
        a.text (50, 618, "IN L", 7); a.text (136, 618, "IN R", 7); a.text (222, 618, "DENS", 7); a.text (308, 618, "TEXT", 7);
        a.in ("l", 50, 657); a.in ("r", 136, 657); a.in ("density", 222, 657); a.in ("texture", 308, 657);
        panel.plates.push_back ({ 182, 303, 80, 45, "" });
        a.text (396, 618, "OUT L", 7); a.text (482, 618, "OUT R", 7);
        a.out ("l", 396, 657); a.out ("r", 482, 657);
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
        perf.note = juce::jlimit (0.0f, 127.0f, 12.0f * chunkMean (in (InNote), n) + std::round (p (Coarse)) + p (Fine) + 69.0f);
        perf.modulation = juce::jlimit (-60.0f, 60.0f, 3.3f * quartBipolar (p (FmAtt)) * 49.5f * chunkMean (in (InFm), n));
        perf.gate = p (Play) > 0.5f || chunkMax (in (InGate), n) > 0.2f;
        perf.strength = juce::jlimit (0.0f, 1.0f, 1.0f - chunkMean (in (InStrength), n));

        const float* ins[2] = { in (InBlow), in (InStrike) };
        float* outs[2] = { out (0), out (1) };
        adapter.run (n, ins, outs, [&] (float* const* i, float* const* o)
        {
            float blow[kBlockSize], strike[kBlockSize], mainOut[kBlockSize], aux[kBlockSize];
            for (int k = 0; k < kBlockSize; ++k)
            {
                blow[k] = juce::jlimit (-1.0f, 1.0f, i[0][k]);        // dienen auch als FM, muessen begrenzt sein
                strike[k] = juce::jlimit (-1.0f, 1.0f, i[1][k]);
            }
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
                q->modulation_parameter = juce::jlimit (0.0f, 0.999f, p (Timbre) + tim);     // 1.0 liest hinter der Tabelle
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
        constexpr uint32_t white = 0xfff2f1ec, black = 0xff17171b, teal = 0xff12959c, red = 0xffb21e50, notch = 0xfffefefe;
        panels::Abs a (panel, 10, 2);
        panel.dials = 1;
        a.text (150, 30, "META MOD", 16);
        a.knob ("algorithm", 150, 194, 164, white, notch); a.text (150, 323, "ALGORITHM", 7);
        const int ax[9] = { 92, 40, 40, 82, 150, 218, 258, 254, 206 };
        const int ay[9] = { 298, 242, 170, 106, 84, 106, 168, 242, 298 };
        for (int k = 0; k < 9; ++k) { a.dot (ax[k], ay[k], 20, 0xff3a3a40); a.dot (ax[k], ay[k], 7, 0xfff2f1ec); }
        a.add (PanelLayout::Item::Kind::Param, "carrier", 13, 180, 20, 20, 10, black);
        a.pill (112, 381, "INT. OSC", red);
        const uint32_t led[4] = { 0xff808088, teal, 0xffd08a20, red };
        for (int k = 0; k < 4; ++k) a.dot (22 + k * 18, 414, 11, led[k], "carrier", k);
        a.knob ("timbre", 228, 386, 82, white, notch); a.text (228, 449, "TIMBRE", 7);
        a.knob ("level1", 49, 450, 48, black, red); a.knob ("level2", 126, 450, 48, black, teal);
        a.hline (14, 286, 492);
        a.pill (43, 529, "LEVEL", red); a.pill (112, 529, "LEVEL", teal); a.text (184, 529, "ALGO", 7); a.text (254, 529, "TIMBRE", 6);
        a.in ("level1", 43, 571); a.in ("level2", 112, 571); a.in ("algorithm", 184, 571); a.in ("timbre", 256, 571);
        a.pill (43, 620, "1", red); a.pill (112, 620, "2", teal);
        a.in ("carrier", 43, 657); a.in ("modulator", 112, 657);
        a.plate (154, 604, 286, 692);
        a.label (187, 620, "OUT", 7, white); a.label (256, 620, "AUX", 7, white);
        a.out ("out", 187, 659); a.out ("aux", 256, 659);
    }

    PanelLayout panel;
    std::unique_ptr<warps::Modulator> mod;
    warps::ShortFrame inFrames[kFrames] = {}, outFrames[kFrames] = {};
    int frame = 0;
};
// ---------------------------------------------------------------------------
// MIDI-Interface mit vier CV/Gate-Paaren, Schrittfolge und Arpeggiator
// ---------------------------------------------------------------------------
class PolyMidiModule : public Module
{
public:
    enum P { Layout, Rec, Play, Tap, Tempo };
    static constexpr int kMaxSteps = 64, kRest = -1, kTie = -2;

    PolyMidiModule() : Module ("polymidi")
    {
        for (int k = 1; k <= 4; ++k) addOutput ("cv" + juce::String (k), "CV " + juce::String (k));
        for (int k = 1; k <= 4; ++k) addOutput ("gate" + juce::String (k), "Gate " + juce::String (k));
        addParam (ParamInfo::choice ("layout", "Layout", { "1M", "2P", "4P", "4M", "4T" }, 0));
        addParam (ParamInfo::choice ("rec", "Record", { "Off", "On" }, 0));
        addParam (ParamInfo::choice ("play", "Start/Stop (Tie)", { "Off", "On" }, 0));
        addParam (ParamInfo::choice ("tap", "Tap (Rest)", { "Off", "On" }, 0));
        addParam (ParamInfo::knob ("tempo", "Tempo", 40.0f, 240.0f, 120.0f, "bpm"));
        buildPanel();
    }

    const PanelLayout* customPanel() const override { return &panel; }

    juce::String displayText() const override
    {
        const int show = shown.load (std::memory_order_relaxed);
        if ((int) getParam (Rec) > 0) return juce::String (length.load()).paddedLeft ('0', 2);
        if (show > 0) return juce::String (show);
        return paramInfo (Layout).choices[juce::jlimit (0, 4, (int) getParam (Layout))];
    }

    juce::String getExtraState() const override
    {
        juce::StringArray s;
        for (int k = 0; k < length.load(); ++k) s.add (juce::String (steps[(size_t) k].load()));
        return s.joinIntoString (",");
    }
    void setExtraState (const juce::String& state) override
    {
        const auto s = juce::StringArray::fromTokens (state, ",", "");
        const int count = juce::jmin (s.size(), kMaxSteps);
        for (int k = 0; k < count; ++k) steps[(size_t) k] = juce::jlimit (kTie, 127, s[k].getIntValue());
        length = count;
        ++version;
    }
    int getStateVersion() const override { return version.load(); }

    void reset() override
    {
        voices = {}; held = {}; heldCount = 0; mod = bend = pressure = 0.0f; age = 0;
        phase = 0.0; step = -1; running = false; seqGate = false; wasRec = wasPlay = wasTap = false;
        sinceTap = -1; showSamples = 0; shown = 0; clockPulse = 0; ticks = 0;
    }

    void process (int n) override
    {
        const int layout = (int) p (Layout);
        const bool rec = (int) p (Rec) > 0, play = (int) p (Play) > 0, tap = (int) p (Tap) > 0;
        if (rec && ! wasRec) { length = 0; running = false; ++version; }
        if (play && ! wasPlay)
        {
            if (rec) push (kTie);
            else { running = ! running; restart(); }
        }
        if (tap && ! wasTap)
        {
            if (rec) push (kRest);
            else tapTempo();
        }
        wasRec = rec; wasPlay = play; wasTap = tap;

        std::array<MidiEv, 64> ev;
        const int count = collectMidi (ctx, n, ev);
        int next = 0;
        const double bpm = ctx != nullptr && ctx->hostPlaying ? ctx->bpm : (double) p (Tempo);
        const double perSample = bpm / 60.0 * 4.0 / sampleRate;   // Sechzehntel

        for (int i = 0; i < n; ++i)
        {
            while (next < count && ev[(size_t) next].pos <= i) handle (ev[(size_t) next++], layout, rec);

            if (running)
            {
                phase += perSample;
                if (phase >= 1.0) { phase -= 1.0; advance(); }
            }
            if (sinceTap >= 0 && sinceTap < 1 << 29) ++sinceTap;
            if (showSamples > 0 && --showSamples == 0) shown = 0;
            if (clockPulse > 0) --clockPulse;

            float cv[4] {}, gate[4] {};
            for (auto& v : voices) if (v.trig > 0) --v.trig;
            const float wheel = mod, b = bend / 6.0f;
            if (layout == 0)
            {
                const auto& v = voices[0];
                const bool seq = running;
                cv[0] = ((float) (seq ? seqNote : v.note) - 60.0f) / 12.0f + b;
                gate[0] = (seq ? seqGate && (tie || phase < 0.5) : v.gate) ? 1.0f : 0.0f;
                cv[1] = v.velocity; gate[1] = v.trig > 0 ? 1.0f : 0.0f;
                cv[2] = wheel;      gate[2] = clockPulse > 0 ? 1.0f : 0.0f;
                cv[3] = pressure;   gate[3] = running ? 1.0f : 0.0f;
            }
            else if (layout == 1)
            {
                for (int k = 0; k < 2; ++k)
                {
                    cv[k] = ((float) voices[(size_t) k].note - 60.0f) / 12.0f + b;
                    gate[k] = voices[(size_t) k].gate ? 1.0f : 0.0f;
                }
                cv[2] = juce::jmax (voices[0].velocity, voices[1].velocity); cv[3] = wheel;
                gate[2] = voices[0].trig > 0 || voices[1].trig > 0 ? 1.0f : 0.0f;
                gate[3] = clockPulse > 0 ? 1.0f : 0.0f;
            }
            else
            {
                for (int k = 0; k < 4; ++k)
                {
                    const auto& v = voices[(size_t) k];
                    cv[k] = layout == 4 ? v.velocity : ((float) v.note - 60.0f) / 12.0f + b;
                    gate[k] = (layout == 4 ? v.trig > 0 : v.gate) ? 1.0f : 0.0f;
                }
            }
            for (int k = 0; k < 4; ++k) { out (k)[i] = cv[k]; out (4 + k)[i] = gate[k]; }
        }
    }

private:
    struct Voice { int note = 60; float velocity = 0.0f; bool gate = false; int trig = 0; uint32_t age = 0; };

    void push (int value)
    {
        const int len = length.load();
        if (len >= kMaxSteps) return;
        steps[(size_t) len] = value;
        length = len + 1;
        ++version;
    }

    void restart() { phase = 1.0; step = -1; seqGate = false; tie = false; }

    void advance()
    {
        clockPulse = (int) (0.002 * sampleRate);
        const int len = length.load();
        if (len > 0)
        {
            step = (step + 1) % len;
            const int s = steps[(size_t) step].load();
            if (s == kRest) seqGate = false;
            else if (s != kTie)
            {
                seqGate = true;
                seqNote = s + (heldCount > 0 ? held[(size_t) heldCount - 1] - 60 : 0);   // gehaltene Taste transponiert
            }
            tie = steps[(size_t) ((step + 1) % len)].load() == kTie;
        }
        else if (heldCount > 0)
        {
            // ohne Schrittfolge: gehaltene Toene aufwaerts
            std::array<int, 16> sorted = held;
            std::sort (sorted.begin(), sorted.begin() + heldCount);
            step = (step + 1) % heldCount;
            seqNote = sorted[(size_t) step];
            seqGate = true; tie = false;
        }
        else seqGate = false;
    }

    void tapTempo()
    {
        if (sinceTap > 0)
        {
            const double seconds = sinceTap / sampleRate;
            if (seconds > 0.25 && seconds < 1.5)
            {
                setParamNow (Tempo, (float) (60.0 / seconds));
                shown = juce::roundToInt (getParam (Tempo));
                showSamples = (int) sampleRate;
            }
        }
        sinceTap = 0;
    }

    void start (Voice& v, int note, float velocity)
    {
        v.note = note; v.velocity = velocity; v.gate = true; v.trig = (int) (0.01 * sampleRate); v.age = ++age;
    }

    void release (int note)
    {
        for (int k = 0; k < heldCount; ++k)
            if (held[(size_t) k] == note)
            {
                for (int j = k; j + 1 < heldCount; ++j) held[(size_t) j] = held[(size_t) j + 1];
                --heldCount;
                break;
            }
    }

    void handle (const MidiEv& e, int layout, bool rec)
    {
        if (e.status == 0xFA) { running = true; restart(); return; }
        if (e.status == 0xFC) { running = false; return; }
        const int type = e.status & 0xF0, channel = e.status & 0x0F, note = e.d1;
        if (type == 0x90 && e.d2 > 0)
        {
            const float velocity = (float) e.d2 / 127.0f;
            release (note);
            if (heldCount == (int) held.size()) release (held[0]);
            held[(size_t) heldCount++] = note;
            if (rec) push (note);
            if (layout == 0) start (voices[0], note, velocity);
            else if (layout == 1 || layout == 2)
            {
                const int size = layout == 1 ? 2 : 4;
                int pick = 0;   // freie Stimme, sonst die aelteste
                for (int k = 1; k < size; ++k)
                {
                    const auto &a = voices[(size_t) k], &b = voices[(size_t) pick];
                    if ((! a.gate && b.gate) || (a.gate == b.gate && a.age < b.age)) pick = k;
                }
                start (voices[(size_t) pick], note, velocity);
            }
            else if (layout == 3) { if (channel < 4) start (voices[(size_t) channel], note, velocity); }
            else if (note >= 36 && note < 40) start (voices[(size_t) (note - 36)], note, velocity);
        }
        else if (type == 0x80 || type == 0x90)
        {
            release (note);
            for (int k = 0; k < 4; ++k)
                if (voices[(size_t) k].note == note && (layout != 3 || k == channel)) voices[(size_t) k].gate = false;
            if (layout == 0 && heldCount > 0) { voices[0].note = held[(size_t) heldCount - 1]; voices[0].gate = true; }
        }
        else if (type == 0xB0)
        {
            if (e.d1 == 1) mod = (float) e.d2 / 127.0f;
            if (e.d1 == 120 || e.d1 == 123) { heldCount = 0; for (auto& v : voices) v.gate = false; }
        }
        else if (type == 0xD0) pressure = (float) e.d1 / 127.0f;
        else if (type == 0xE0) bend = (float) (((e.d2 << 7) | e.d1) - 8192) / 8192.0f;
    }

    void buildPanel()
    {
        constexpr uint32_t white = 0xfff2f1ec, black = 0xff17171b, red = 0xffa81e48;
        panels::Abs a (panel, 12, 2);
        panel.dials = 1;
        a.text (180, 30, "MIDI INTERFACE", 14);
        a.display (26, 108, 178, 216);
        a.rotary ("layout", 276, 163, 92, black); a.text (272, 99, "EDIT", 7);
        a.hline (14, 346, 240);
        a.label (176, 261, "TIE", 7, red); a.label (298, 261, "REST", 7, red);
        a.poly ({ 58, 272, 58, 261, 158, 261 }); a.hline (196, 276, 261);
        a.pill (58, 351, "REC", red);
        a.dot (58, 307, 76, red); a.button ("rec", 58, 307, 50, false, 0xffc9c8c4); a.button ("play", 178, 307, 54, true, black); a.button ("tap", 298, 307, 54, true, black);
        a.text (178, 351, "START/STOP", 7); a.text (298, 351, "TAP", 7);
        a.hline (14, 346, 384);
        a.text (84, 405, "MIDI", 7); a.text (234, 402, "CV", 7); a.text (306, 402, "GATE/TRIG", 7);
        for (const int y : { 478, 620 })   // DIN-Buchsen (nur Zierde, MIDI kommt vom Host)
        {
            a.dot (84, y, 100, 0xff55555c); a.dot (84, y, 88, black);
            const int px[5] = { -28, -20, 0, 20, 28 }, py[5] = { 0, 20, 28, 20, 0 };
            for (int k = 0; k < 5; ++k) a.dot (84 + px[k], y + py[k], 11, 0xff77777f);
        }
        a.text (84, 546, "IN", 7); a.text (84, 688, "OUT", 7);
        for (int k = 0; k < 4; ++k)
        {
            const int y = 442 + k * 72;
            a.out ("cv" + juce::String (k + 1), 234, y); a.out ("gate" + juce::String (k + 1), 306, y);
        }
    }

    PanelLayout panel;
    std::array<Voice, 4> voices {};
    std::array<int, 16> held {};
    std::array<std::atomic<int>, kMaxSteps> steps {};
    std::atomic<int> length { 0 }, version { 0 }, shown { 0 };
    float mod = 0.0f, bend = 0.0f, pressure = 0.0f;
    double phase = 0.0;
    uint32_t age = 0;
    int heldCount = 0, step = -1, seqNote = 60, sinceTap = -1, showSamples = 0, clockPulse = 0, ticks = 0;
    bool running = false, seqGate = false, tie = false, wasRec = false, wasPlay = false, wasTap = false;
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
    add ("polymidi", "Poly MIDI Interface", "Host", [] { return new PolyMidiModule(); });
}
} // namespace mod
