/* Taschen-Synthesizer und -Drummaschinen. Anordnung nach den Vorlagen, Grafik, Namen und DSP sind eigene
   Naeherungen nach veroeffentlichten Daten. */
#include "DevicePocket.h"
#include "ModuleFactory.h"

namespace mod
{
namespace
{
using namespace pocket;

// ================================================================ Kick
class Kick : public Pocket
{
public:
    Kick() : Pocket ("pk_kick", 0xff232326, 0xff121214, true, "VOLTA KICK", "ANALOG KICK GENERATOR", 1, true)
    {
        colour = k ("colour", "Pulse Colour", 0.5f, 102, 38, 17, "COLOUR", kWht, kBlk);
        click = k ("click", "Pulse Level", 0.4f, 134, 38, 17, "LEVEL", kWht, kBlk);
        att = k ("attack", "Amp Attack", 0.0f, 168, 38, 17, "ATTACK", kWht, kBlk);
        dec = k ("decay", "Amp Decay", 0.5f, 200, 38, 17, "DECAY", kWht, kBlk);
        drive = k ("drive", "Drive", 0.3f, 28, 90, 24, "DRIVE");
        tone = k ("tone", "Tone", 0.6f, 70, 90, 24, "TONE");
        pit = k ("pitch_knob", "Resonator Pitch", 0.35f, 122, 98, 40, "PITCH");
        bend = k ("bend", "Bend", 0.5f, 172, 92, 26, "BEND");
        time = k ("time", "Bend Time", 0.3f, 215, 92, 26, "TIME");
        accent = k ("accent", "Accent", 0.3f, 255, 92, 22, "ACCENT");
        swing = k ("swing", "Swing", 0.0f, 290, 92, 22, "SWING");
        vol = k ("volume", "Volume", 0.7f, 368, 92, 22, "VOLUME");
        reverse = sw ("bendrev", "Bend Reverse", { "Off", "On" }, 0, 255, 140);
        text (255, 160, "BEND REV", 4);
        sequencer (325, 92, 122, 145, { 0x1111 });
    }

private:
    void resetVoice() override { env.reset(); benv = 0.0f; ph = 0.0; lp = 0.0f; clickEnv = 0.0f; band.reset(); amp = 0.0f; }
    void trigger (int, float pitch) override
    {
        env.trigger(); benv = 1.0f; clickEnv = 1.0f; ph = 0.0; base = pitch;
        amp = 1.0f - p (accent) * 0.35f * (counter++ % 4 == 0 ? 0.0f : 1.0f);
    }
    float swingAmount() const override { return p (swing); }
    void render (int, bool, float pitch, float& l, float& r) override
    {
        const float e = env.next (0.001f + p (att) * 0.12f, expo (0.05f, 2.5f, p (dec)), sampleRate);
        benv *= decayCoef (expo (0.008f, 0.6f, p (time)), sampleRate);
        const float depth = (p (bend) - 0.5f) * 2.0f * 4.0f;                    // Oktaven
        const float sweep = on (reverse) ? depth * (1.0f - benv) : depth * benv;
        const float f = expo (25.0f, 160.0f, p (pit)) * std::exp2 (pitch * 0.999f + sweep);
        const float body = sine (wrapPh (ph, clampv (f, 10.0f, 8000.0f) / (float) sampleRate));
        clickEnv *= decayCoef (0.006f, sampleRate);
        band.process (noise.next() * clickEnv, expo (300.0f, 9000.0f, p (colour)), 0.5f, sampleRate);
        const float x = (body * e + band.bp * p (click) * 2.0f) * amp;
        const float g = 1.0f + p (drive) * 14.0f;
        const float y = std::tanh (x * g) / std::tanh (g * 0.6f + 0.4f);
        lp += (1.0f - std::exp (-kTwoPi * expo (150.0f, 12000.0f, p (tone)) / (float) sampleRate)) * (y - lp);
        l = r = lp * p (vol);
    }

    int colour, click, att, dec, drive, tone, pit, bend, time, accent, swing, vol, reverse, counter = 0;
    Ad env;
    Tvf band;
    Noise noise;
    double ph = 0.0;
    float benv = 0.0f, clickEnv = 0.0f, lp = 0.0f, base = 0.0f, amp = 1.0f;
};

// ================================================================ Roehren-Bass
class NuBass : public Pocket
{
public:
    NuBass() : Pocket ("pk_nubass", 0xff14367a, 0xff0a1c46, true, "VOLTA NUBASS", "ROEHREN-SYNTHESIZER", 1, true)
    {
        pit = k ("pitch_knob", "VCO Pitch", 0.5f, 28, 45, 22, "PITCH");
        satur = k ("saturation", "Tube Saturation", 0.5f, 64, 45, 22, "SATURATION");
        sub = k ("sublevel", "Sub Level", 0.4f, 98, 45, 22, "SUB");
        wave = sw ("wave", "VCO Wave", { "Saw", "Square" }, 0, 28, 100);
        text (28, 119, "SAW/SQR", 4);
        cut = k ("cutoff", "Cutoff", 0.45f, 136, 90, 38, "CUTOFF", kSil, kBlk);
        peak = k ("peak", "Peak", 0.6f, 182, 90, 24, "PEAK", kSil, kBlk);
        att = k ("attack", "EG Attack", 0.0f, 218, 56, 20, "ATTACK", kSil, kBlk);
        dec = k ("decay", "EG Decay", 0.4f, 254, 56, 20, "DECAY", kSil, kBlk);
        amount = k ("egint", "EG Int", 0.6f, 218, 100, 20, "EG INT", kSil, kBlk);
        rate = k ("lforate", "LFO Rate", 0.3f, 254, 100, 20, "LFO RATE", kSil, kBlk);
        lfo = k ("lfoint", "LFO Int", 0.0f, 254, 143, 20, "LFO INT", kSil, kBlk);
        target = sw ("lfotarget", "LFO Target", { "Cutoff", "Pitch" }, 0, 218, 140);
        text (218, 160, "LFO ZIEL", 4);
        drive = k ("drive", "Drive", 0.25f, 296, 56, 20, "DRIVE");
        tone = k ("tone", "Tone", 0.7f, 296, 100, 20, "TONE");
        vol = k ("volume", "Volume", 0.7f, 368, 56, 20, "VOLUME");
        slide = k ("slide", "Slide", 0.15f, 96, 143, 20, "SLIDE");
        sequencer (332, 56, 140, 143, { 0xB5AD });
    }

private:
    void resetVoice() override { env.reset(); ph = ph2 = lph = 0.0; filt.reset(); glide = 0.0f; amp = 0.0f; lp = 0.0f; }
    void trigger (int, float) override { env.trigger(); }
    void render (int, bool gate, float pitch, float& l, float& r) override
    {
        const float e = env.next (0.002f + p (att) * 0.4f, expo (0.05f, 3.0f, p (dec)), sampleRate);
        glide = slewStep (glide, pitch, p (slide) * p (slide) * 0.3f, sampleRate);
        const float m = sine (wrapPh (lph, expo (0.1f, 60.0f, p (rate)) / (float) sampleRate)) * p (lfo);
        const float f = 65.406f * std::exp2 ((p (pit) - 0.5f) * 2.0f + glide + (on (target) ? m * 0.5f : 0.0f));
        const float dt = clampv (f, 8.0f, 6000.0f) / (float) sampleRate;
        const float t = wrapPh (ph, dt), t2 = wrapPh (ph2, dt * 0.5f);
        const float osc = on (wave) ? (t < 0.5f ? 0.8f : -0.8f) : 2.0f * t - 1.0f;
        // Roehrenstufe: unsymmetrische Kennlinie
        const float g = 1.0f + p (satur) * 6.0f;
        const float tube = (std::tanh (g * osc + 0.35f) - 0.336f) / std::tanh (g);
        const float x = tube * 0.6f + (t2 < 0.5f ? 0.5f : -0.5f) * p (sub);
        const float fc = expo (30.0f, 9000.0f, p (cut)) * std::exp2 (p (amount) * e * 4.0f + (on (target) ? 0.0f : m * 2.5f));
        filt.process (x, fc, p (peak) * 0.95f, sampleRate);
        amp = slewStep (amp, gate ? 1.0f : 0.0f, 0.004f, sampleRate);
        const float dg = 1.0f + p (drive) * 10.0f;
        const float y = std::tanh (filt.y[4] * amp * dg) / std::sqrt (dg) * 1.4f;
        lp += (1.0f - std::exp (-kTwoPi * expo (400.0f, 14000.0f, p (tone)) / (float) sampleRate)) * (y - lp);
        l = r = lp * p (vol);
    }

    int pit, satur, sub, wave, cut, peak, att, dec, amount, rate, lfo, target, drive, tone, vol, slide;
    Ad env;
    Pole4 filt;
    double ph = 0.0, ph2 = 0.0, lph = 0.0;
    float glide = 0.0f, amp = 0.0f, lp = 0.0f;
};

// ================================================================ Kleines Modularsystem
class MicroModular : public Pocket
{
public:
    MicroModular() : Pocket ("pk_modular", 0xffeceef2, 0xffd4d7de, false, "VOLTA MODULAR", "MIKRO-MODULARSYNTH", 1, true)
    {
        ratio = k ("ratio", "Ratio", 0.25f, 40, 78, 24, "RATIO", kRd);
        mod = k ("mod", "Mod", 0.2f, 80, 78, 24, "MOD", kRd);
        fold = k ("fold", "Fold", 0.2f, 58, 122, 24, "FOLD", kRd);
        att = k ("attack", "Attack", 0.02f, 128, 82, 22, "ATTACK", kRd);
        shape = k ("shape", "Shape", 0.3f, 170, 82, 22, "SHAPE", kRd);
        rel = k ("release", "Release", 0.35f, 128, 126, 22, "RELEASE", kRd);
        time = k ("time", "Mod Time", 0.35f, 170, 126, 22, "TIME", kRd);
        woggle = k ("woggle", "Woggle", 0.0f, 134, 36, 18, "WOGGLE", kRd);
        cut1 = k ("cutoff1", "LPG 1 Cutoff", 0.55f, 214, 78, 22, "CUTOFF", kRd);
        cut2 = k ("cutoff2", "LPG 2 Cutoff", 0.45f, 252, 78, 22, "CUTOFF", kRd);
        space = k ("space", "Space Out", 0.3f, 300, 80, 24, "AMOUNT", kRd);
        vol = k ("volume", "Volume", 0.7f, 345, 80, 22, "VOLUME", kBlk);
        split = sw ("split", "Split", { "Off", "On" }, 0, 230, 130);
        text (230, 150, "SPLIT", 4);
        iFm = ji ("fm", "FM In", 290, 135, "FM", -13);
        iCut = ji ("cutcv", "Cutoff CV", 330, 135, "CUT", -13);
        oEnv = jo ("env", "Envelope", 368, 135, "ENV", -13);
        sequencer (46, 36, 312, 36, { 0x9249 });
    }

private:
    void prepareVoice() override { dl.prepare ((size_t) (0.5 * sampleRate) + 8); dr.prepare ((size_t) (0.5 * sampleRate) + 8); }
    void resetVoice() override
    {
        eg1.reset(); eg2.reset(); c = m = 0.0; dl.clear(); dr.clear(); f1.reset(); f2.reset(); rnd = 0.0f; vac1 = vac2 = 0.0f;
    }
    void trigger (int, float) override { eg1.trigger(); eg2.trigger(); rnd = noise.next(); }
    void render (int i, bool, float pitch, float& l, float& r) override
    {
        const float e1 = eg1.next (0.001f + p (att) * 1.0f, expo (0.03f, 4.0f, p (rel)), sampleRate);
        const float e2 = eg2.next (0.001f + p (shape) * 0.5f, expo (0.02f, 3.0f, p (time)), sampleRate);
        const float f = 130.81f * std::exp2 (pitch + rnd * p (woggle));
        const float rat = expo (0.25f, 8.0f, p (ratio));
        const float modSig = sine (wrapPh (m, clampv (f * rat, 1.0f, 12000.0f) / (float) sampleRate));
        const float fm = (modSig * p (mod) * e2 + sig (iFm, i)) * 2.0f;
        const float ph = wrapPh (c, clampv (f * (1.0f + fm), -12000.0f, 12000.0f) / (float) sampleRate);
        const float tri = 4.0f * std::abs (ph - 0.5f) - 1.0f;
        const float drive = 1.0f + p (fold) * 5.0f * (0.4f + 0.6f * e2);
        const float x = std::sin (tri * drive * 1.5707963f);
        // Zwei Lowpass-Gates mit traeger Vactrol-Antwort
        vac1 += (e1 > vac1 ? 0.02f : 0.0015f) * (e1 - vac1);
        vac2 += (e2 > vac2 ? 0.02f : 0.0015f) * (e2 - vac2);
        const float cv = sig (iCut, i) * 3.0f;
        f1.process (x, expo (40.0f, 12000.0f, p (cut1)) * std::exp2 ((vac1 - 0.5f) * 6.0f + cv), 0.1f, sampleRate);
        f2.process (x, expo (40.0f, 12000.0f, p (cut2)) * std::exp2 ((vac2 - 0.5f) * 6.0f + cv), 0.1f, sampleRate);
        const float left = f1.lp * vac1, right = on (split) ? f2.lp * vac2 : f2.lp * vac1;
        const float mix = on (split) ? 0.0f : 0.5f;
        const float dryL = left * (1.0f - mix) + right * mix, dryR = right * (1.0f - mix) + left * mix;
        const float amt = p (space);
        const float wl = dl.read (0.137f * (float) sampleRate), wr = dr.read (0.211f * (float) sampleRate);
        dl.write (dryL + wr * 0.65f * amt);
        dr.write (dryR + wl * 0.65f * amt);
        l = (dryL + wl * amt) * p (vol);
        r = (dryR + wr * amt) * p (vol);
        out (oEnv)[i] = e1;
    }

    int ratio, mod, fold, att, shape, rel, time, woggle, cut1, cut2, space, vol, split, iFm, iCut, oEnv;
    Ad eg1, eg2;
    Tvf f1, f2;
    Line dl, dr;
    Noise noise;
    double c = 0.0, m = 0.0;
    float rnd = 0.0f, vac1 = 0.0f, vac2 = 0.0f;
};

// ================================================================ Drei-Stimmen-Loop-Synth
class Keys : public Pocket
{
public:
    Keys() : Pocket ("pk_keys", 0xffa8968a, 0xff857469, false, "VOLTA KEYS", "ANALOG LOOP SYNTH", 1, true)
    {
        octave = rot ("octave", "Octave", { "32'", "16'", "8'", "4'", "2'" }, 2, 28, 100, 26, kBlk);
        text (28, 124, "OCTAVE", 4);
        voice = rot ("voice", "Voicing", { "Poly", "Unison", "Octave", "Fifth", "Uni Ring", "Poly Ring" }, 1, 28, 45, 26, kBlk);
        text (28, 68, "VOICE", 4);
        const float x0 = 76, x1 = 112, x2 = 148, x3 = 184;
        detune = k ("detune", "Detune", 0.2f, x0, 44, 16, "DETUNE", kSil, kBlk);
        porta = k ("portamento", "Portamento", 0.0f, x0, 80, 16, "PORTA", kSil, kBlk);
        egi = k ("egint", "VCF EG Int", 0.5f, x1, 116, 16, "EG INT", kSil, kBlk);
        cut = k ("cutoff", "Cutoff", 0.45f, x1, 44, 16, "CUTOFF", kSil, kBlk);
        peak = k ("peak", "Peak", 0.4f, x1, 80, 16, "PEAK", kSil, kBlk);
        rate = k ("lforate", "LFO Rate", 0.35f, x2, 44, 16, "RATE", kSil, kBlk);
        pint = k ("pitchint", "LFO Pitch Int", 0.0f, x2, 80, 16, "PITCH INT", kSil, kBlk);
        cint = k ("cutint", "LFO Cutoff Int", 0.0f, x2, 116, 16, "CUT INT", kSil, kBlk);
        att = k ("attack", "Attack", 0.0f, x3, 44, 16, "ATTACK", kSil, kBlk);
        dec = k ("decrel", "Decay/Release", 0.35f, x3, 80, 16, "DEC/REL", kSil, kBlk);
        sus = k ("sustain", "Sustain", 0.6f, x3, 116, 16, "SUSTAIN", kSil, kBlk);
        dtime = k ("dtime", "Delay Time", 0.45f, 252, 90, 18, "TIME", kSil, kBlk);
        dfb = k ("dfeedback", "Delay Feedback", 0.35f, 290, 90, 18, "FEEDBACK", kSil, kBlk);
        vol = k ("volume", "Volume", 0.7f, 368, 90, 18, "VOLUME", kSil, kBlk);
        sequencer (328, 90, 300, 140, { 0x5555 });
    }

private:
    void prepareVoice() override { delay.prepare ((size_t) (1.0 * sampleRate) + 8); }
    void resetVoice() override
    {
        ph = {}; glide = {}; filt.reset(); delay.clear(); env = 0.0f; stage = 0; dsm = 0.3f; lph = 0.0;
    }
    void trigger (int, float) override { stage = 1; }
    void render (int, bool gate, float pitch, float& l, float& r) override
    {
        if (! gate) stage = 0;
        if (stage == 1) { env += 1.0f / ((0.002f + p (att) * 2.0f) * (float) sampleRate); if (env >= 1.0f) { env = 1.0f; stage = 2; } }
        else env = slewStep (env, stage == 2 ? p (sus) : 0.0f, expo (0.02f, 2.0f, p (dec)) * 0.4f, sampleRate);

        const int v = sel (voice);
        float tones[3] = { pitch, pitch, pitch };
        if ((v == 0 || v == 5) && ! midi.stack.empty())    // die letzten drei gehaltenen Tasten
            for (int k = 0; k < 3; ++k)
                tones[k] = (float) (midi.stack[midi.stack.size() - 1 - std::min ((size_t) k, midi.stack.size() - 1)] - 60) / 12.0f;
        if (v == 2) { tones[1] = pitch + 1.0f; tones[2] = pitch - 1.0f; }
        if (v == 3) { tones[1] = pitch + 7.0f / 12.0f; }

        const float m = 1.0f - 4.0f * std::abs (wrapPh (lph, expo (0.1f, 30.0f, p (rate)) / (float) sampleRate) - 0.5f);
        const float det = p (detune) * p (detune) * 0.5f / 12.0f;
        float osc[3];
        for (int k = 0; k < 3; ++k)
        {
            glide[(size_t) k] = slewStep (glide[(size_t) k], tones[k], p (porta) * p (porta) * 0.5f, sampleRate);
            const float o = glide[(size_t) k] + (float) (sel (octave) - 2) + (float) (k - 1) * det + m * p (pint) * 0.25f;
            const float dt = clampv (261.63f * std::exp2 (o), 5.0f, 9000.0f) / (float) sampleRate;
            const float t = wrapPh (ph[(size_t) k], dt);
            osc[k] = v >= 4 ? (t < 0.5f ? 1.0f : -1.0f) : 2.0f * t - 1.0f;
        }
        const float x = v >= 4 ? osc[0] * osc[1] * 0.6f + osc[2] * 0.25f : (osc[0] + osc[1] + osc[2]) * 0.28f;
        const float fc = expo (40.0f, 12000.0f, p (cut)) * std::exp2 (p (egi) * env * 4.0f + m * p (cint) * 2.0f);
        filt.process (x, fc, p (peak) * 0.92f, sampleRate);
        const float dry = filt.lp * env;
        dsm = slewStep (dsm, expo (0.03f, 0.9f, p (dtime)), 0.08f, sampleRate);   // wie beim Band
        const float wet = delay.read (dsm * (float) sampleRate);
        delay.write (dry + std::tanh (wet * p (dfb) * 1.05f));
        l = r = (dry + wet * p (dfb)) * p (vol);
    }

    int octave, voice, detune, porta, egi, cut, peak, rate, pint, cint, att, dec, sus, dtime, dfb, vol, stage = 0;
    std::array<double, 3> ph {};
    std::array<float, 3> glide {};
    Tvf filt;
    Line delay;
    double lph = 0.0;
    float env = 0.0f, dsm = 0.3f;
};

// ================================================================ Analog-Bass
class Bass : public Pocket
{
public:
    Bass() : Pocket ("pk_bass", 0xffd9dade, 0xffb8bac0, false, "VOLTA BASS", "ANALOG LOOP SYNTH", 1, true)
    {
        octave = rot ("octave", "Octave", { "1", "2", "3", "4", "5", "6" }, 1, 30, 90, 26, kSil);
        text (30, 114, "OCTAVE", 4);
        peak = k ("peak", "Peak", 0.55f, 70, 90, 24, "PEAK", kSil, kBlk);
        cut = k ("cutoff", "Cutoff", 0.4f, 115, 94, 38, "CUTOFF", kSil, kBlk);
        rate = k ("lforate", "LFO Rate", 0.3f, 162, 90, 22, "RATE", kSil, kBlk);
        lint = k ("lfoint", "LFO Int", 0.0f, 196, 90, 22, "INT", kSil, kBlk);
        for (int v = 0; v < 3; ++v)
        {
            const float x = 234.0f + 34.0f * (float) v;
            pit[(size_t) v] = k (("pitch" + String (v + 1)).toRawUTF8(), ("VCO " + String (v + 1) + " Pitch").toRawUTF8(), 0.5f, x, 90, 20,
                                 ("PITCH " + String (v + 1)).toRawUTF8(), kSil, kBlk);
            mute[(size_t) v] = sw (("vco" + String (v + 1)).toRawUTF8(), ("VCO " + String (v + 1)).toRawUTF8(), { "Off", "On" }, 1, x, 140);
            text (x, 160, ("VCO" + String (v + 1)).toRawUTF8(), 4);
        }
        att = k ("attack", "EG Attack", 0.0f, 136, 40, 20, "ATTACK", kSil, kBlk);
        dec = k ("decrel", "Decay/Release", 0.35f, 174, 40, 20, "DECAY", kSil, kBlk);
        egi = k ("egint", "Cutoff EG Int", 0.55f, 212, 40, 20, "CUT EG INT", kSil, kBlk);
        wave = sw ("wave", "VCO Wave", { "Saw", "Square" }, 0, 70, 140);
        text (70, 160, "SAW/SQR", 4);
        vol = k ("volume", "Volume", 0.7f, 368, 90, 22, "VOLUME", kSil, kBlk);
        sequencer (100, 40, 122, 143, { 0x6DB7 });
    }

private:
    void resetVoice() override { ph = {}; filt.reset(); env.reset(); lph = 0.0; amp = 0.0f; }
    void trigger (int, float) override { env.trigger(); }
    void render (int, bool gate, float pitch, float& l, float& r) override
    {
        const float e = env.next (0.002f + p (att) * 1.0f, expo (0.04f, 3.0f, p (dec)), sampleRate);
        const float m = 1.0f - 4.0f * std::abs (wrapPh (lph, expo (0.1f, 40.0f, p (rate)) / (float) sampleRate) - 0.5f);
        float x = 0.0f;
        for (int v = 0; v < 3; ++v)
        {
            const float o = pitch + (float) (sel (octave) - 2) + (p (pit[(size_t) v]) - 0.5f) * 2.0f;   // +-1 Oktave
            const float t = wrapPh (ph[(size_t) v], clampv (130.81f * std::exp2 (o), 5.0f, 9000.0f) / (float) sampleRate);
            if (on (mute[(size_t) v]))
                x += (on (wave) ? (t < 0.5f ? 1.0f : -1.0f) : 2.0f * t - 1.0f) * 0.3f;
        }
        const float fc = expo (30.0f, 10000.0f, p (cut)) * std::exp2 (p (egi) * e * 4.0f + m * p (lint) * 2.0f);
        filt.process (x, fc, p (peak) * 0.93f, sampleRate);
        amp = slewStep (amp, gate ? 1.0f : 0.0f, expo (0.004f, 0.4f, p (dec) * p (dec)), sampleRate);
        l = r = std::tanh (filt.lp * amp * 1.3f) * p (vol);
    }

    int octave, peak, cut, rate, lint, att, dec, egi, wave, vol;
    std::array<int, 3> pit {}, mute {};
    std::array<double, 3> ph {};
    Tvf filt;
    Ad env;
    double lph = 0.0;
    float amp = 0.0f;
};

// ================================================================ FM
class Fm : public Pocket
{
public:
    Fm() : Pocket ("pk_fm", 0xff3a2c30, 0xff201719, true, "VOLTA FM", "DIGITALER FM-SYNTHESIZER", 1, true)
    {
        transpose = fader ("transpose", "Transpose", 0.5f, 26, 42, 112, kSil);
        velocity = fader ("velocity", "Velocity", 0.8f, 56, 42, 112, kSil);
        text (26, 124, "TRANSP", 4); text (56, 124, "VELOCITY", 4);
        matt = k ("modatt", "Modulator Attack", 0.0f, 94, 52, 18, "MOD ATT", kCrm, kBlk);
        mdec = k ("moddec", "Modulator Decay", 0.4f, 94, 94, 18, "MOD DEC", kCrm, kBlk);
        catt = k ("caratt", "Carrier Attack", 0.0f, 134, 52, 18, "CAR ATT", kCrm, kBlk);
        cdec = k ("cardec", "Carrier Decay", 0.55f, 134, 94, 18, "CAR DEC", kCrm, kBlk);
        rate = k ("lforate", "LFO Rate", 0.35f, 174, 52, 18, "LFO RATE", kCrm, kBlk);
        depth = k ("lfopitch", "LFO Pitch Depth", 0.0f, 174, 94, 18, "PITCH D", kCrm, kBlk);
        program = rot ("program", "Program", { "E-Piano", "Bass", "Brass", "Bell", "Organ", "Pluck", "Pad", "Perc" }, 0, 218, 52, 22, kBlk);
        text (218, 72, "PROGRAM", 4);
        algo = rot ("algorithm", "Algorithm", { "1", "2", "3", "4", "5", "6", "7", "8" }, 0, 218, 94, 22, kBlk);
        text (218, 114, "ALGRTHM", 4);
        amount = k ("modlevel", "Modulation Level", 0.45f, 262, 94, 20, "MOD LVL", kCrm, kBlk);
        fb = k ("feedback", "Feedback", 0.2f, 298, 94, 20, "FEEDBACK", kCrm, kBlk);
        vol = k ("volume", "Volume", 0.7f, 368, 94, 20, "VOLUME", kCrm, kBlk);
        sequencer (334, 94, 218, 143, { 0x5A5A });
    }

private:
    void resetVoice() override { ph = {}; menv.reset(); cenv.reset(); lph = 0.0; last = 0.0f; amp = 0.0f; }
    void trigger (int, float) override { menv.trigger(); cenv.trigger(); }
    void render (int, bool gate, float pitch, float& l, float& r) override
    {
        // Operator-Verhaeltnisse je Programm
        static const float ratios[8][6] = { { 1, 1, 1, 14, 1, 1 }, { 1, 1, 0.5f, 1, 2, 3 }, { 1, 1, 1, 1, 2, 2 }, { 1, 3.5f, 2, 7.07f, 4, 9 },
                                            { 0.5f, 1, 2, 3, 4, 6 },  { 1, 2, 1, 3, 1, 5 },   { 1, 1.005f, 2, 2.01f, 1, 3 }, { 1, 1.41f, 2.23f, 3.16f, 4.3f, 5.8f } };
        // Algorithmen: Ziel jedes Operators (-1 = Traeger)
        static const int route[8][6] = { { -1, 0, -1, 2, 3, 4 }, { -1, 0, 1, -1, 3, 4 }, { -1, 0, -1, 2, -1, 4 }, { -1, 0, 0, -1, 3, 3 },
                                         { -1, 0, 1, 2, 3, 4 },  { -1, -1, -1, 2, 2, 2 }, { -1, 0, -1, -1, -1, -1 }, { -1, -1, -1, -1, -1, -1 } };
        const int prog = juce::jlimit (0, 7, sel (program)), al = juce::jlimit (0, 7, sel (algo));
        const float me = menv.next (0.001f + p (matt) * 1.5f, expo (0.03f, 5.0f, p (mdec)), sampleRate);
        const float ce = cenv.next (0.001f + p (catt) * 1.5f, expo (0.05f, 6.0f, p (cdec)), sampleRate);
        const float vib = sine (wrapPh (lph, expo (0.2f, 25.0f, p (rate)) / (float) sampleRate)) * p (depth) * 0.1f;
        const float f = 261.63f * std::exp2 (pitch + std::round ((p (transpose) - 0.5f) * 24.0f) / 12.0f + vib);
        const float index = p (amount) * (0.25f + 0.75f * p (velocity)) * me * 0.9f;

        std::array<float, 6> mod {};
        float sum = 0.0f;
        int carriers = 0;
        for (int op = 5; op >= 0; --op)          // Modulatoren haben hoehere Nummern als ihr Ziel
        {
            const float t = wrapPh (ph[(size_t) op], clampv (f * ratios[prog][op], 1.0f, 14000.0f) / (float) sampleRate);
            const float y = std::sin (kTwoPi * (t + mod[(size_t) op] + (op == 5 ? last * p (fb) * 0.4f : 0.0f)));
            if (op == 5) last = y;
            const int to = route[al][op];
            if (to < 0) { sum += y; ++carriers; }
            else mod[(size_t) to] += y * index;
        }
        amp = slewStep (amp, gate ? 1.0f : 0.0f, 0.01f, sampleRate);
        l = r = sum / std::sqrt ((float) std::max (1, carriers)) * ce * amp * (0.3f + 0.6f * p (velocity)) * p (vol);
    }

    int transpose, velocity, matt, mdec, catt, cdec, rate, depth, program, algo, amount, fb, vol;
    std::array<double, 6> ph {};
    Ad menv, cenv;
    double lph = 0.0;
    float last = 0.0f, amp = 0.0f;
};

// ================================================================ Analog/PCM-Drums
class Beats : public Pocket
{
public:
    Beats() : Pocket ("pk_beats", 0xff26221c, 0xff141210, true, "VOLTA BEATS", "ANALOG-RHYTHMUSMASCHINE", 10, false)
    {
        stime = k ("stuttertime", "Stutter Time", 0.4f, 25, 90, 22, "TIME", kSil, kBlk);
        sdepth = k ("stutterdepth", "Stutter Depth", 0.0f, 58, 90, 22, "DEPTH", kSil, kBlk);
        text (42, 68, "STUTTER", 4);
        const float x[4] = { 104, 137, 170, 203 };
        const char* head[4] = { "KICK", "SNARE", "TOM", "HAT" };
        const char* ids[4][3] = { { "kclick", "kpitch", "kdecay" }, { "snappy", "spitch", "sdecay" },
                                  { "hitom", "lotom", "tomdecay" }, { "chdecay", "ohdecay", "grain" } };
        const char* names[4][3] = { { "Kick Click", "Kick Pitch", "Kick Decay" }, { "Snappy", "Snare Pitch", "Snare Decay" },
                                    { "Hi Tom Pitch", "Lo Tom Pitch", "Tom Decay" }, { "Closed Decay", "Open Decay", "Grain" } };
        const char* lab[4][3] = { { "CLICK", "PITCH", "DECAY" }, { "SNAPPY", "PITCH", "DECAY" },
                                  { "HI PITCH", "LO PITCH", "DECAY" }, { "CL DECAY", "OP DECAY", "GRAIN" } };
        for (int c = 0; c < 4; ++c)
        {
            for (int row = 0; row < 3; ++row)
                kn[(size_t) (c * 3 + row)] = k (ids[c][row], names[c][row], 0.45f, x[c], 45.0f + 37.0f * (float) row, 17, lab[c][row]);
            text (x[c], 143, head[c], 5);
        }
        pcm = k ("pcmspeed", "PCM Speed", 0.5f, 250, 45, 17, "PCM SPEED");
        level = k ("partlevel", "Part Level", 0.8f, 325, 45, 17, "PART LEVEL");
        vol = k ("volume", "Volume", 0.7f, 362, 45, 17, "VOLUME");
        partSel = rot ("part", "Part", { "Kick", "Snare", "Lo Tom", "Hi Tom", "Cl Hat", "Op Hat", "Clap", "Claves", "Agogo", "Crash" }, 0, 262, 118, 30, kSil);
        text (262, 143, "PART", 4);
        partSelector (partSel);
        stored (level);
        sequencer (287, 45, 340, 118,
                   { 0x1111, 0x1010, 0, 0x8000, 0x5555, 0x0004, 0, 0, 0, 0x0001 });
    }

private:
    void resetVoice() override
    {
        v = {}; ph = {}; clapN = 0; metal = {}; hp.reset(); cl.reset(); sn.reset(); rep = 0; repLeft = 0; counter = 0;
    }
    void trigger (int pt, float) override
    {
        start (pt);
        if (p (sdepth) > 0.01f) { rep = (int) std::round (p (sdepth) * 6.0f); repPart = pt; repLeft = repLen(); }
    }
    int repLen() const { return (int) (expo (0.015f, 0.25f, p (stime)) * sampleRate); }
    void start (int pt)
    {
        v[(size_t) pt] = 1.0f;
        ph[(size_t) pt] = 0.0;
        if (pt == 0) click = 1.0f;
        if (pt == 4) v[5] = 0.0f;            // geschlossene HH stoppt die offene
        if (pt == 6) { clapN = 3; counter = 0; }
    }
    float dec (int pt, float seconds) { const float e = v[(size_t) pt]; v[(size_t) pt] *= decayCoef (seconds, sampleRate); return e; }
    float tone (int pt, float hz) { return sine (wrapPh (ph[(size_t) pt], hz / (float) sampleRate)); }
    float lv (int pt) const { return partValue (pt, level); }
    float K (int c, int row) const { return p (kn[(size_t) (c * 3 + row)]); }

    void render (int, bool, float, float& l, float& r) override
    {
        if (rep > 0 && --repLeft <= 0) { start (repPart); --rep; repLeft = repLen(); }
        const float speed = expo (0.5f, 2.0f, p (pcm));
        const float n = noise.next();
        if (--holdLeft <= 0) { holdLeft = 1 + (int) (K (3, 2) * 6.0f); grainN = n; }

        const float ek = dec (0, expo (0.06f, 1.2f, K (0, 2)));
        click *= decayCoef (0.004f, sampleRate);
        float x = tone (0, expo (32.0f, 90.0f, K (0, 1)) * (1.0f + 3.0f * std::pow (ek, 8.0f))) * ek * lv (0)
                + click * n * K (0, 0) * lv (0);

        const float es = dec (1, expo (0.05f, 0.7f, K (1, 2)));
        sn.process (n * es, 3500.0f, 0.2f, sampleRate);
        x += (tone (1, expo (140.0f, 320.0f, K (1, 1))) * es * es * 0.6f + sn.bp * K (1, 0)) * lv (1);
        x += tone (2, expo (60.0f, 180.0f, K (2, 1))) * dec (2, expo (0.08f, 1.0f, K (2, 2))) * 0.7f * lv (2);
        x += tone (3, expo (120.0f, 360.0f, K (2, 0))) * dec (3, expo (0.08f, 0.8f, K (2, 2))) * 0.7f * lv (3);

        // Metallklang aus sechs Rechtecken
        static const float hz[6] = { 205.3f, 304.4f, 369.6f, 522.7f, 540.0f, 800.0f };
        float m = 0.0f;
        for (int i = 0; i < 6; ++i) m += wrapPh (metal[(size_t) i], hz[i] * 1.4f / (float) sampleRate) < 0.5f ? 1.0f : -1.0f;
        const float ec = dec (4, expo (0.02f, 0.25f, K (3, 0))), eo = dec (5, expo (0.08f, 1.5f, K (3, 1)));
        const float crash = dec (9, 1.6f / speed);
        hp.process (m / 6.0f + grainN * 0.3f, 7000.0f, 0.3f, sampleRate);
        x += hp.hp * (ec * lv (4) + eo * lv (5)) * 0.9f + (hp.hp + n * 0.3f) * crash * 0.6f * lv (9);

        float clapEnv = dec (6, 0.25f / speed);
        if (clapN > 0 && ++counter > (int) (0.011 * sampleRate)) { v[6] = 1.0f; --clapN; counter = 0; }
        cl.process (n * clapEnv, 1200.0f * speed, 0.7f, sampleRate);
        x += cl.bp * 1.4f * lv (6);
        x += tone (7, 2500.0f * speed) * dec (7, 0.05f / speed) * 0.7f * lv (7);
        const float ag = dec (8, 0.3f / speed);
        x += (tone (8, 900.0f * speed) + (wrapPh (agogo, 1340.0f * speed / (float) sampleRate) < 0.5f ? 0.3f : -0.3f)) * ag * 0.5f * lv (8);

        l = r = x * p (vol);
    }

    int stime, sdepth, pcm, level, vol, partSel, clapN = 0, rep = 0, repPart = 0, repLeft = 0, counter = 0, holdLeft = 0;
    std::array<int, 12> kn {};
    std::array<float, 10> v {};
    std::array<double, 10> ph {};
    std::array<double, 6> metal {};
    double agogo = 0.0;
    float click = 0.0f, grainN = 0.0f;
    Tvf hp, cl, sn;
    Noise noise;
};

// ================================================================ DSP-Percussion
class Drum : public Pocket
{
public:
    Drum() : Pocket ("pk_drum", 0xffc9b99a, 0xffa8987a, false, "VOLTA DRUM", "DIGITALER PERCUSSION-SYNTH", 6, false)
    {
        partSel = rot ("part", "Part", { "1", "2", "3", "4", "5", "6" }, 0, 195, 45, 28, kBlk);
        text (195, 68, "PART", 4);
        partSelector (partSel);
        auto par = [this] (const char* id, const char* name, float def, float x, float y, const char* lab)
        {
            const int i = k (id, name, def, x, y, 17, lab, kRd);
            stored (i);
            return i;
        };
        level = par ("level", "Level", 0.8f, 26, 55, "LEVEL");
        amount = par ("amount", "Mod Amount", 0.5f, 64, 55, "AMOUNT");
        rate = par ("rate", "Mod Rate", 0.4f, 102, 55, "RATE");
        source = par ("source", "Source", 0.1f, 140, 55, "SOURCE");
        pit = par ("pitch_knob", "Pitch", 0.35f, 26, 100, "PITCH");
        att = par ("attack", "Attack", 0.0f, 64, 100, "ATTACK");
        rel = par ("release", "Release", 0.3f, 102, 100, "RELEASE");
        send = par ("send", "Waveguide Send", 0.1f, 140, 100, "SEND");
        nz = par ("noise", "Noise Layer", 0.0f, 195, 108, "NOISE");
        wdec = k ("wgdecay", "Waveguide Decay", 0.5f, 252, 55, 17, "DECAY");
        wbody = k ("wgbody", "Waveguide Body", 0.4f, 290, 55, 17, "BODY");
        wtone = k ("wgtone", "Waveguide Tone", 0.6f, 271, 95, 17, "TONE");
        swing = k ("swing", "Swing", 0.0f, 325, 45, 18, "SWING");
        vol = k ("volume", "Volume", 0.7f, 368, 45, 18, "VOLUME");
        sequencer (347, 90, 325, 143, { 0x1111, 0x1010, 0x5555, 0x8080, 0x0420, 0x4000 });
        // Grundklaenge der sechs Parts
        const float init[6][4] = { { 0.18f, 0.35f, 0.05f, 0.5f }, { 0.42f, 0.25f, 0.45f, 0.3f }, { 0.85f, 0.1f, 0.9f, 0.1f },
                                   { 0.55f, 0.45f, 0.2f, 0.6f }, { 0.3f, 0.4f, 0.1f, 0.5f },  { 0.7f, 0.6f, 0.6f, 0.8f } };
        for (int pt = 0; pt < 6; ++pt)
        {
            setStored (pt, pit, init[pt][0]); setStored (pt, rel, init[pt][1]); setStored (pt, source, init[pt][2]); setStored (pt, amount, init[pt][3]);
        }
    }

private:
    void prepareVoice() override { wg.prepare ((size_t) (0.1 * sampleRate) + 8); }
    void resetVoice() override { v = {}; wg.clear(); wlp = 0.0f; }
    void trigger (int pt, float pitch) override
    {
        auto& s = v[(size_t) pt];
        s.env.trigger(); s.mod = 1.0f; s.ph = 0.0; s.lfo = 0.0; s.note = pitch; s.rnd = noise.next();
    }
    float swingAmount() const override { return p (swing); }
    void render (int, bool, float, float& l, float& r) override
    {
        float mix = 0.0f, toWg = 0.0f;
        for (int pt = 0; pt < 6; ++pt)
        {
            auto& s = v[(size_t) pt];
            if (s.env.v < 1.0e-4f && ! s.env.rising) continue;
            const float e = s.env.next (0.0005f + partValue (pt, att) * 0.5f, expo (0.02f, 3.0f, partValue (pt, rel)), sampleRate);
            const float rt = partValue (pt, rate), am = (partValue (pt, amount) - 0.5f) * 2.0f;
            // Modulation: links abklingend, rechts schwingend
            s.mod *= decayCoef (expo (0.5f, 0.005f, rt), sampleRate);
            const float m = am < 0.0f ? s.mod * -am : sine (wrapPh (s.lfo, expo (2.0f, 2000.0f, rt) / (float) sampleRate)) * am;
            const float f = expo (30.0f, 8000.0f, partValue (pt, pit)) * std::exp2 (s.note + (am < 0.0f ? m * 4.0f : m * 2.0f));
            const float t = wrapPh (s.ph, clampv (f, 5.0f, 15000.0f) / (float) sampleRate);
            const float src = partValue (pt, source);
            const float osc = src < 0.33f ? sine (t) : (src < 0.66f ? 2.0f * t - 1.0f : noise.next());
            const float y = (osc + noise.next() * partValue (pt, nz)) * e * partValue (pt, level) * 0.6f;
            mix += y;
            toWg += y * partValue (pt, send);
        }
        const float len = expo (0.0007f, 0.03f, 1.0f - p (wbody)) * (float) sampleRate;
        const float back = wg.read (len);
        wlp += (0.05f + 0.9f * p (wtone)) * (back - wlp);
        wg.write (std::tanh (toWg + wlp * (0.6f + 0.395f * p (wdec))));
        const float x = (mix + back * 0.5f) * p (vol);
        l = r = x;
    }

    struct Voice { Ad env; double ph = 0.0, lfo = 0.0; float mod = 0.0f, note = 0.0f, rnd = 0.0f; };
    std::array<Voice, 6> v {};
    int partSel, level, amount, rate, source, pit, att, rel, send, nz, wdec, wbody, wtone, swing, vol;
    Line wg;
    Noise noise;
    float wlp = 0.0f;
};

// ================================================================ Sample-Sequencer
class Sampled : public Pocket, public SampleTarget
{
public:
    static constexpr int kParts = 10, kMax = 4 * 48000;

    Sampled() : Pocket ("pk_sample", 0xfff2f2f4, 0xffd9dadd, false, "VOLTA SAMPLE", "DIGITALER SAMPLE-SEQUENCER", kParts, false)
    {
        bass = k ("bass", "Isolator Bass", 0.5f, 27, 72, 18, "BASS", kSil, kBlk);
        treble = k ("treble", "Isolator Treble", 0.5f, 62, 72, 18, "TREBLE", kSil, kBlk);
        a.display (X (8), X (92), X (84), X (132));
        auto par = [this] (const char* id, const char* name, float def, float x, float y, const char* lab)
        {
            const int i = k (id, name, def, x, y, 15, lab, kRd);
            stored (i);
            return i;
        };
        speed = par ("speed", "Speed", 0.5f, 102, 80, "SPEED");
        start = par ("start", "Start Point", 0.0f, 136, 45, "START");
        length = par ("length", "Length", 1.0f, 170, 45, "LENGTH");
        hicut = par ("hicut", "Hi Cut", 1.0f, 204, 45, "HI CUT");
        egint = par ("egint", "Pitch EG Int", 0.5f, 136, 80, "EG INT");
        patt = par ("pattack", "Pitch Attack", 0.0f, 170, 80, "P ATT");
        pdec = par ("pdecay", "Pitch Decay", 0.3f, 204, 80, "P DEC");
        level = par ("level", "Level", 0.8f, 102, 118, "LEVEL");
        pan = par ("pan", "Pan", 0.5f, 136, 118, "PAN");
        aatt = par ("aattack", "Amp Attack", 0.0f, 170, 118, "A ATT");
        adec = par ("adecay", "Amp Decay", 1.0f, 204, 118, "A DEC");
        reverse = sw ("reverse", "Reverse", { "Off", "On" }, 0, 240, 120);
        stored (reverse);
        text (240, 141, "REVERSE", 4);
        send = par ("reverb", "Reverb Send", 0.0f, 240, 80, "REVERB");
        partSel = rot ("part", "Part", { "1", "2", "3", "4", "5", "6", "7", "8", "9", "10" }, 0, 45, 148, 26, kSil);
        text (45, 171, "PART", 4);
        partSelector (partSel);
        swing = k ("swing", "Swing", 0.0f, 300, 45, 18, "SWING", kSil, kBlk);
        rmix = k ("revmix", "Reverb Mix", 0.3f, 334, 45, 18, "REV MIX", kSil, kBlk);
        vol = k ("volume", "Volume", 0.7f, 368, 45, 18, "VOLUME", kSil, kBlk);
        text (318, 120, "WAV-DATEI HIERHER ZIEHEN", 4);
        text (318, 132, "(MEHRERE: AB GEWAEHLTEM PART)", 4);
        sequencer (268, 45, 100, 150, { 0x1111, 0x1010, 0x5555, 0x4000, 0, 0x0040, 0, 0, 0, 0 });
        factory();
    }

    void dropSample (const juce::AudioBuffer<float>& src, double rate, int index) override
    {
        const int pt = part() + index;
        if (pt >= kParts || src.getNumSamples() <= 0 || src.getNumChannels() <= 0) return;
        const int n = std::min (src.getNumSamples(), kMax);
        std::vector<float> mono ((size_t) n);
        for (int i = 0; i < n; ++i)
            mono[(size_t) i] = src.getNumChannels() > 1 ? 0.5f * (src.getSample (0, i) + src.getSample (1, i)) : src.getSample (0, i);
        put (pt, std::move (mono), rate, true);
    }

    String displayText() const override
    {
        const int pt = part();
        const juce::SpinLock::ScopedLockType sl (lock);
        const auto& s = samples[(size_t) pt];
        return "P" + String (pt + 1) + (s.user ? " USER" : " WERK") + "\n" + String ((double) s.data.size() / s.rate, 2) + "s";
    }

    int getStateVersion() const override { return version.load(); }

private:
    struct Sample { std::vector<float> data; double rate = 32000.0; bool user = false; };
    struct Voice { double pos = -1.0; Ad amp, pitch; float lp = 0.0f, note = 0.0f; bool on = false; };

    void put (int pt, std::vector<float> data, double rate, bool user)
    {
        const juce::SpinLock::ScopedLockType sl (lock);
        samples[(size_t) pt].data.swap (data);
        samples[(size_t) pt].rate = rate > 0.0 ? rate : 48000.0;
        samples[(size_t) pt].user = user;
        cacheValid = false;
        ++version;
    }

    /** Selbst erzeugte Werksklaenge, damit sofort etwas zu hoeren ist. */
    void factory()
    {
        constexpr float sr = 32000.0f;
        const float seconds[kParts] = { 0.5f, 0.35f, 0.08f, 0.45f, 0.3f, 0.45f, 0.12f, 0.35f, 0.7f, 0.9f };
        for (int pt = 0; pt < kParts; ++pt)
        {
            Noise noise;
            noise.r += (uint32_t) pt * 7919u;
            std::vector<float> d ((size_t) (seconds[pt] * sr));
            float prev = 0.0f;
            double ph = 0.0;
            for (size_t i = 0; i < d.size(); ++i)
            {
                const float t = (float) i / sr, left = 1.0f - (float) i / (float) d.size();
                const float n = noise.next(), high = (n - prev) * 0.5f;
                prev = n;
                auto osc = [t] (float hz) { return std::sin (kTwoPi * hz * t); };
                float y = 0.0f;
                switch (pt)
                {
                    case 0: ph += (50.0 + 160.0 * std::exp (-t * 40.0f)) / sr; y = std::sin (kTwoPi * (float) ph) * std::exp (-t * 8.0f); break;
                    case 1: y = (osc (190.0f) * 0.5f + high) * std::exp (-t * 14.0f); break;
                    case 2: y = high * std::exp (-t * 60.0f); break;
                    case 3: y = high * std::exp (-t * 9.0f); break;
                    case 4: y = n * std::exp (-std::fmod (std::min (t, 0.035f), 0.012f) * 200.0f) * std::exp (-t * 10.0f) * 0.8f; break;
                    case 5: y = osc (110.0f - 30.0f * t) * std::exp (-t * 7.0f); break;
                    case 6: y = osc (1700.0f) * std::exp (-t * 50.0f); break;
                    case 7: y = (osc (540.0f) + osc (800.0f)) * 0.45f * std::exp (-t * 12.0f); break;
                    case 8: y = (std::fmod (t * 65.41f, 1.0f) * 2.0f - 1.0f) * std::exp (-t * 4.0f) * 0.7f; break;
                    default: y = (osc (261.63f) + osc (311.13f) + osc (392.0f)) * 0.3f * std::exp (-t * 3.0f); break;
                }
                d[i] = y * std::min (1.0f, left * 20.0f);
            }
            put (pt, std::move (d), sr, false);
        }
    }

    String extraData() const override
    {
        const juce::SpinLock::ScopedLockType sl (lock);
        if (! cacheValid)
        {
            cache = {};
            for (int pt = 0; pt < kParts; ++pt)
            {
                const auto& s = samples[(size_t) pt];
                if (! s.user) continue;
                juce::MemoryBlock mb (s.data.size() * 2);
                auto* d = static_cast<int16_t*> (mb.getData());
                for (size_t i = 0; i < s.data.size(); ++i)
                    d[i] = (int16_t) std::lround (clampv (s.data[i], -1.0f, 1.0f) * 32767.0f);
                cache << pt << ":" << s.rate << ":" << mb.toBase64Encoding() << ";";
            }
            cacheValid = true;
        }
        return cache;
    }

    void setExtraData (const String& state) override
    {
        for (const auto& entry : StringArray::fromTokens (state, ";", ""))
        {
            const int pt = entry.upToFirstOccurrenceOf (":", false, false).getIntValue();
            const auto rest = entry.fromFirstOccurrenceOf (":", false, false);
            juce::MemoryBlock mb;
            if (pt < 0 || pt >= kParts || ! mb.fromBase64Encoding (rest.fromFirstOccurrenceOf (":", false, false))) continue;
            std::vector<float> data (std::min (mb.getSize() / 2, (size_t) kMax));
            auto* d = static_cast<const int16_t*> (mb.getData());
            for (size_t i = 0; i < data.size(); ++i) data[i] = (float) d[i] / 32767.0f;
            put (pt, std::move (data), rest.upToFirstOccurrenceOf (":", false, false).getDoubleValue(), true);
        }
    }

    void prepareVoice() override { verb.prepare (sampleRate); }
    void resetVoice() override { for (auto& v : voices) v = {}; verb.clear(); lowL.reset(); lowR.reset(); hiL.reset(); hiR.reset(); }
    float swingAmount() const override { return p (swing); }
    void beginBlock() override
    {
        const float lo = (p (bass) - 0.5f) * 24.0f, hi = (p (treble) - 0.5f) * 24.0f;
        lowL.shelf (200.0f, lo, false, sampleRate); lowR.shelf (200.0f, lo, false, sampleRate);
        hiL.shelf (3000.0f, hi, true, sampleRate); hiR.shelf (3000.0f, hi, true, sampleRate);
    }
    void trigger (int pt, float pitch) override
    {
        auto& v = voices[(size_t) pt];
        v.on = true; v.pos = -1.0; v.note = pitch; v.amp.reset(); v.amp.trigger(); v.pitch.reset(); v.pitch.trigger();
    }
    void render (int, bool, float, float& l, float& r) override
    {
        float wet = 0.0f;
        const juce::SpinLock::ScopedTryLockType sl (lock);
        if (sl.isLocked())
            for (int pt = 0; pt < kParts; ++pt)
            {
                auto& v = voices[(size_t) pt];
                const auto& s = samples[(size_t) pt];
                const int frames = (int) s.data.size();
                if (! v.on || frames < 2) continue;

                const double first = (double) partValue (pt, start) * (frames - 1);
                const double last = std::min ((double) (frames - 1), first + std::max (2.0, (double) partValue (pt, length) * frames));
                const bool back = partValue (pt, reverse) > 0.5f;
                if (v.pos < 0.0) v.pos = back ? last : first;
                if (v.pos > last || v.pos < first) { v.on = false; continue; }

                const int i0 = (int) v.pos, i1 = std::min (frames - 1, i0 + 1);
                float x = s.data[(size_t) i0] + (s.data[(size_t) i1] - s.data[(size_t) i0]) * (float) (v.pos - i0);

                const float dv = partValue (pt, adec);
                const float amp = v.amp.next (0.0005f + partValue (pt, aatt) * 1.0f, dv > 0.99f ? 60.0f : expo (0.02f, 4.0f, dv), sampleRate);
                const float pe = v.pitch.next (0.0005f + partValue (pt, patt) * 1.0f, expo (0.02f, 3.0f, partValue (pt, pdec)), sampleRate);
                const float o = (partValue (pt, speed) - 0.5f) * 4.0f + v.note + (partValue (pt, egint) - 0.5f) * 4.0f * pe;
                v.pos += (back ? -1.0 : 1.0) * std::exp2 ((double) o) * s.rate / sampleRate;

                const float hc = partValue (pt, hicut);
                v.lp += (hc > 0.99f ? 1.0f : 1.0f - std::exp (-kTwoPi * expo (200.0f, 16000.0f, hc) / (float) sampleRate)) * (x - v.lp);
                x = v.lp * amp * partValue (pt, level) * 0.7f;

                const float pn = partValue (pt, pan);
                l += x * std::min (1.0f, 2.0f * (1.0f - pn));
                r += x * std::min (1.0f, 2.0f * pn);
                wet += x * partValue (pt, send);
            }
        float wl = 0.0f, wr = 0.0f;
        verb.process (wet, wet, 0.5f, 1.6f, 0.3f, 0.4f, 0.2f, false, wl, wr);
        l = hiL.process (lowL.process (l + wl * p (rmix))) * p (vol);
        r = hiR.process (lowR.process (r + wr * p (rmix))) * p (vol);
    }

    int bass, treble, speed, start, length, hicut, egint, patt, pdec, level, pan, aatt, adec, reverse, send, partSel, swing, rmix, vol;
    mutable juce::SpinLock lock;
    mutable String cache;
    mutable bool cacheValid = false;
    std::atomic<int> version { 0 };
    std::array<Sample, kParts> samples;
    std::array<Voice, kParts> voices;
    Fdn verb;
    Bq lowL, lowR, hiL, hiR;
};
// ================================================================ Doppelfilterbank
class FilterTwin : public Panel
{
public:
    FilterTwin() : Panel ("fx_filterbank", 660.0f, 240.0f, 3)
    {
        face (0xffd9dadd, 0xffbcbec4, false);
        auto kb = [this] (const char* id, const char* name, float def, float x, float y, float d, const char* lab)
        { return k (id, name, def, x, y, d, lab, kBlk, kWht); };

        iPedal = ji ("pedal", "Pedal", 25, 40, "PEDAL", -15);
        iIn = ji ("in", "Signal In", 70, 40, "SIGNAL", -15);
        iFm = ji ("fm", "FM In", 115, 40, "FM IN", -15);
        iTrig = ji ("trig", "Trigger ADSR", 160, 40, "TRIG", -15);
        iLink = ji ("linkin", "Link In", 205, 40, "LINK IN", -15);
        oLink = jo ("linkout", "Link Out", 250, 40, "LINK OUT", -15);
        oAdsr = jo ("adsr", "ADSR Out", 295, 40, "ADSR", -15);
        iAm = ji ("am", "AM In", 465, 40, "AM IN", -15);
        iAr = ji ("artrig", "Trigger AR", 510, 40, "TRIG AR", -15);
        o1 = jo ("out1", "Out 1", 560, 40, "OUT 1", -15);
        oMain = jo ("out", "Main Out", 605, 40, "MAIN", -15);

        level = kb ("input", "Input", 0.4f, 80, 105, 26, "INPUT");
        boost = sw ("hiboost", "Hi Boost/Cut", { "Cut", "Flat", "Boost" }, 1, 28, 90);
        text (28, 110, "HI", 4);
        fm = kb ("fmamt", "FM", 0.0f, 122, 105, 26, "FM");
        att = kb ("attack", "ADSR Attack", 0.05f, 164, 105, 24, "A");
        dec = kb ("decay", "ADSR Decay", 0.3f, 204, 105, 24, "D");
        sus = kb ("sustain", "ADSR Sustain", 0.6f, 244, 105, 24, "S");
        sens = kb ("sens", "Sensitivity", 0.5f, 290, 105, 24, "SENS");
        rel = kb ("release", "ADSR Release", 0.3f, 328, 105, 24, "R");
        speed = kb ("speed", "LFO Speed", 0.3f, 374, 100, 28, "SPEED");
        depth = kb ("depth", "LFO Depth", 0.0f, 425, 100, 28, "DEPTH");
        am = kb ("amamt", "AM", 0.0f, 468, 105, 24, "AM");
        arA = kb ("ar_attack", "AR Attack", 0.05f, 510, 128, 22, "A");
        arR = kb ("ar_release", "AR Release", 0.4f, 548, 128, 22, "R");
        arOn = sw ("ar", "AR Envelope", { "Off", "On" }, 0, 528, 90);
        text (528, 110, "AR", 4);
        par = kb ("parser", "Parallel/Series", 0.0f, 590, 105, 24, "PAR-SER");
        eff = kb ("effect", "Bypass/Effect", 1.0f, 632, 105, 24, "BYP-EFF");

        freq1 = kb ("freq1", "Freq 1", 0.55f, 80, 175, 34, "FREQ 1");
        env1 = kb ("env1", "Env Mod 1", 0.5f, 134, 175, 30, "ENV");
        res1 = kb ("reso1", "Reso 1", 0.3f, 188, 175, 30, "RESO 1");
        mode1 = kb ("mode1", "Mode 1 (LP-BP-HP)", 0.0f, 242, 175, 30, "LP-BP-HP");
        harm = rot ("harmonics", "Harmonics", { "Free", "1/4", "1/2", "1", "3/2", "2", "3", "4" }, 0, 310, 175, 34, kBl);
        text (310, 148, "HARMONICS", 4);
        freq2 = kb ("freq2", "Freq 2", 0.45f, 376, 175, 34, "FREQ 2");
        env2 = kb ("env2", "Env Mod 2", 0.5f, 430, 175, 30, "ENV");
        res2 = kb ("reso2", "Reso 2", 0.3f, 484, 175, 30, "RESO 2");
        mode2 = kb ("mode2", "Mode 2 (LP-BP-HP)", 0.0f, 538, 175, 30, "LP-BP-HP");
        track = sw ("track", "Pitch Tracking", { "Off", "On" }, 0, 25, 175);
        text (25, 195, "TRACK", 4);
        led (600, 175, 7, kGn, "@eff", 1);
        text (600, 190, "EFF ON", 4);
    }

    int panelState (const juce::String& key) const override { return key == "@eff" ? (getParam (eff) > 0.02f ? 1 : 0) : -1; }
    void prepare (double s) override { sampleRate = s; reset(); }
    void reset() override
    {
        fa.reset(); fbq.reset(); follow = envv = arv = 0.0f; stage = 0; gate = false; lph = 0.0;
        trigEdge = {}; boostF.reset(); since = 0; period = 0.0f; last = 0.0f; trackHz = 110.0f;
    }
    void process (int n) override
    {
        const int bs = sel (boost);
        boostF.shelf (3000.0f, (float) (bs - 1) * 9.0f, true, sampleRate);
        static const float ratio[8] = { 0, 0.25f, 0.5f, 1.0f, 1.5f, 2.0f, 3.0f, 4.0f };
        const int h = juce::jlimit (0, 7, sel (harm));
        const float drive = expo (0.5f, 30.0f, p (level));

        for (int i = 0; i < n; ++i)
        {
            const float raw = sig (iIn, i) + sig (iLink, i);
            // Roehrenartige Uebersteuerung am Eingang
            const float x = std::tanh (boostF.process (raw) * drive + 0.15f) - 0.149f;
            follow += (std::abs (raw * drive) > follow ? 0.02f : 0.001f) * (std::abs (raw * drive) - follow);

            const bool g = isConnected (iTrig) ? trigEdge.high || in (iTrig)[i] > 0.6f : follow > (1.05f - p (sens)) * 0.8f;
            if (isConnected (iTrig)) trigEdge.rising (in (iTrig)[i]);
            if (g && ! gate) stage = 1;
            if (! g) stage = 0;
            gate = g;
            if (stage == 1) { envv += 1.0f / ((0.001f + p (att) * p (att) * 3.0f) * (float) sampleRate); if (envv >= 1.0f) { envv = 1.0f; stage = 2; } }
            else envv = slewStep (envv, stage == 2 ? p (sus) : 0.0f, expo (0.005f, 2.0f, stage == 2 ? p (dec) : p (rel)), sampleRate);

            const float arGate = isConnected (iAr) ? (in (iAr)[i] > 0.5f ? 1.0f : 0.0f) : (g ? 1.0f : 0.0f);
            arv = slewStep (arv, arGate, expo (0.003f, 1.5f, arGate > arv ? p (arA) : p (arR)), sampleRate);

            // Tonhoehe aus Nulldurchgaengen
            ++since;
            if (last <= 0.0f && raw > 0.0f && since > (int) (sampleRate / 2000.0))
            {
                if (since < (int) (sampleRate / 30.0)) trackHz = slewStep (trackHz, (float) sampleRate / (float) since, 0.001f, sampleRate);
                since = 0;
            }
            last = raw;

            const float lfo = sine (wrapPh (lph, expo (0.05f, 800.0f, p (speed)) / (float) sampleRate)) * p (depth) * 3.0f;
            const float mod = lfo + (sig (iFm, i) + (isConnected (iFm) ? 0.0f : x)) * p (fm) * 4.0f + sig (iPedal, i) * 3.0f;
            float f1 = expo (20.0f, 16000.0f, p (freq1)), f2 = expo (20.0f, 16000.0f, p (freq2));
            if (on (track)) f2 = trackHz * expo (0.25f, 8.0f, p (freq2));
            if (h > 0) { if (on (track)) f1 = f2 / ratio[h]; else f2 = f1 * ratio[h]; }
            f1 *= std::exp2 (mod + (p (env1) - 0.5f) * 10.0f * envv);
            f2 *= std::exp2 (mod + (p (env2) - 0.5f) * 10.0f * envv);

            fa.process (x, f1, p (res1), sampleRate);
            const float y1 = morph (fa, p (mode1));
            fbq.process (x + (y1 - x) * p (par), f2, p (res2), sampleRate);
            const float y2 = morph (fbq, p (mode2));
            float y = (y1 + y2) * 0.6f * (1.0f - p (par)) + y2 * p (par);

            const float amMod = isConnected (iAm) ? in (iAm)[i] : x;
            y *= 1.0f + (amMod - 1.0f) * p (am);
            if (on (arOn)) y *= arv;

            out (oMain)[i] = sat (raw + (y - raw) * p (eff));
            out (o1)[i] = sat (y1);
            out (oLink)[i] = raw;
            out (oAdsr)[i] = envv;
        }
    }
private:
    static float morph (const Tvf& f, float m) { return m < 0.5f ? f.lp + (f.bp - f.lp) * m * 2.0f : f.bp + (f.hp - f.bp) * (m - 0.5f) * 2.0f; }

    int iPedal, iIn, iFm, iTrig, iLink, oLink, oAdsr, iAm, iAr, o1, oMain;
    int level, boost, fm, att, dec, sus, sens, rel, speed, depth, am, arA, arR, arOn, par, eff;
    int freq1, env1, res1, mode1, harm, freq2, env2, res2, mode2, track, stage = 0, since = 0;
    Tvf fa, fbq;
    Bq boostF;
    EdgeDetector trigEdge;
    bool gate = false;
    double lph = 0.0;
    float follow = 0.0f, envv = 0.0f, arv = 0.0f, period = 0.0f, last = 0.0f, trackHz = 110.0f;
};
} // namespace

void registerDevicePocket (std::vector<ModuleType>& list)
{
    const char* cat = "Taschen-Synths";
    more::addType<Kick> (list, "pk_kick", "Volta Kick (Kick-Generator)", cat);
    more::addType<NuBass> (list, "pk_nubass", "Volta Nubass (Roehren-Bass)", cat);
    more::addType<MicroModular> (list, "pk_modular", "Volta Modular (Mikro-Modular)", cat);
    more::addType<Keys> (list, "pk_keys", "Volta Keys (Loop-Synth)", cat);
    more::addType<Bass> (list, "pk_bass", "Volta Bass (3-VCO-Bass)", cat);
    more::addType<Fm> (list, "pk_fm", "Volta FM (FM-Synth)", cat);
    more::addType<Beats> (list, "pk_beats", "Volta Beats (Rhythmus)", cat);
    more::addType<Drum> (list, "pk_drum", "Volta Drum (Percussion-Synth)", cat);
    more::addType<Sampled> (list, "pk_sample", "Volta Sample (Sample-Sequencer)", cat);
    more::addType<FilterTwin> (list, "fx_filterbank", "Doppel-Filterbank 2", "Filters");
}
} // namespace mod
