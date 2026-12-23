/*
    Sampler: nimmt ueber die Eingaenge auf oder spielt eine geladene Datei (Laden/Speichern uebernimmt der Editor).
    Das Sample wird mit dem Patch gespeichert.
*/
#include "ModuleFactory.h"
#include "PanelHelpers.h"
#include "PlayBlocks.h"

#include <array>

namespace mod
{
namespace
{
using namespace blocks;
using namespace panels;

class Sampler : public SamplerModule
{
public:
    enum P { RecLevel, RecThresh, Record, Octave, Fine, TuneAmt, Mode, LoFi, RateAmt, Rate, BitsAmt, Bits, StartAmt, Start,
             Root, View, Zoom, EndAmt, LoopAmt, End, Loop, Normalize, Crop, Snap, XFade, LoopOn, ForceLp, Volume };
    enum In { IPitch, IGate, IL, IR, IRecGate, ITune, IRate, IBits, IStart, IEnd, ILoop };

    Sampler() : SamplerModule ("x_sampler")
    {
        for (auto* i : { "pitch", "gate", "l", "r", "recgate", "tunecv", "ratecv", "bitscv", "startcv", "endcv", "loopcv" })
            addInput (i, juce::String (i).toUpperCase());
        addOutput ("outl", "Out L"); addOutput ("outr", "Out R");

        auto k = [this] (const char* id, const char* name, float lo, float hi, float def) { addParam (ParamInfo::knob (id, name, lo, hi, def)); };
        auto sw = [this] (const char* id, const char* name, juce::StringArray items, int def) { addParam (ParamInfo::choice (id, name, items, def)); };
        const juce::StringArray off { "Off", "On" };
        k ("reclevel", "Record Level", 0.0f, 2.0f, 1.0f); k ("recthresh", "Record Threshold", 0.0f, 0.5f, 0.0f); sw ("record", "Record", off, 0);
        sw ("oct", "Octave", { "-24", "-12", "0", "+12", "+24" }, 2); k ("fine", "Fine", -7.0f, 7.0f, 0.0f); k ("tuneamt", "Tune CV", -1.0f, 1.0f, 0.0f);
        sw ("mode", "Trigger Mode", { "Normal", "Gate", "Drone" }, 1);
        sw ("lofi", "Lo-Fi Mode", off, 0); k ("rateamt", "Rate CV", -1.0f, 1.0f, 0.0f); k ("rate", "Sample Rate", 100.0f, 48000.0f, 22050.0f);
        k ("bitsamt", "Bits CV", -1.0f, 1.0f, 0.0f); k ("bits", "Bit Depth", 2.0f, 32.0f, 12.0f);
        k ("startamt", "Start CV", -1.0f, 1.0f, 0.0f); k ("start", "Sample Start", 0.0f, 1.0f, 0.0f);
        sw ("root", "Sample Root", { "C1", "C2", "C3", "C4", "C5", "C6" }, 3);
        sw ("view", "Wave View", { "Stereo", "L/M", "R" }, 0); k ("zoom", "Zoom", 0.0f, 1.0f, 0.0f);
        k ("endamt", "End CV", -1.0f, 1.0f, 0.0f); k ("loopamt", "Loop CV", -1.0f, 1.0f, 0.0f);
        k ("end", "Sample End", 0.0f, 1.0f, 1.0f); k ("loop", "Loop Point", 0.0f, 1.0f, 0.0f);
        sw ("normalize", "Normalize", off, 0); sw ("crop", "Crop", off, 0); sw ("snap", "Snap to Transient", off, 0);
        k ("xfade", "Crossfade Length", 0.0f, 1.0f, 0.1f); sw ("loopon", "Loop Enable", off, 0); sw ("forcelp", "Force LP to Start", off, 0);
        k ("volume", "Master Volume", 0.0f, 1.5f, 0.8f);
        build();
    }

    void prepare (double sr) override
    {
        Module::prepare (sr);
        const juce::SpinLock::ScopedLockType sl (lock);
        for (auto* b : { &data, &rec })
            if (b->getNumSamples() < kMaxFrames) { b->setSize (2, kMaxFrames, true, true, false); }
    }

    void reset() override
    {
        midi.reset(); gateEdge = {}; recEdge = {}; normEdge = {}; cropEdge = {};
        playing = false; pos = 0.0; env = 0.0f; recording = armed = false; recFrames = 0; hold = 0.0; holdL = holdR = 0.0f;
    }

    // ------------------------------------------------------------ Editor-Zugriff
    void setSample (const juce::AudioBuffer<float>& src, double rate) override
    {
        const int n = std::min (src.getNumSamples(), kMaxFrames);
        const juce::SpinLock::ScopedLockType sl (lock);
        if (data.getNumSamples() < kMaxFrames) data.setSize (2, kMaxFrames, false, true, false);
        for (int c = 0; c < 2; ++c)
            if (n > 0 && src.getNumChannels() > 0)
                data.copyFrom (c, 0, src, std::min (c, src.getNumChannels() - 1), 0, n);
        frames = n;
        dataRate = rate > 0.0 ? rate : 48000.0;
        playing = false;
        cacheValid = false; ++version;
    }

    bool copySample (juce::AudioBuffer<float>& dest, double& rate, bool regionOnly) const override
    {
        const juce::SpinLock::ScopedLockType sl (lock);
        if (frames <= 0) return false;
        int a = 0, b = frames;
        if (regionOnly)
        {
            a = (int) (getParam (Start) * (float) (frames - 1));
            b = std::max (a + 1, (int) (getParam (End) * (float) frames));
        }
        dest.setSize (2, b - a);
        for (int c = 0; c < 2; ++c)
            dest.copyFrom (c, 0, data, c, a, b - a);
        rate = dataRate;
        return true;
    }

    void getView (float* peaks, int num, float& start, float& end, float& loop, float& playPos, bool& isRecording) const override
    {
        const juce::SpinLock::ScopedLockType sl (lock);
        const int view = (int) std::lround (getParam (View));
        // Zoom: Ausschnitt um den Startpunkt
        const float span = 1.0f - getParam (Zoom) * 0.95f;
        const float left = clampv (getParam (Start) - span * 0.5f, 0.0f, 1.0f - span);
        for (int i = 0; i < num; ++i)
        {
            float peak = 0.0f;
            if (frames > 0)
            {
                const int a = (int) ((left + span * (float) i / (float) num) * (float) frames);
                const int b = std::min (frames, std::max (a + 1, (int) ((left + span * (float) (i + 1) / (float) num) * (float) frames)));
                const int step = std::max (1, (b - a) / 64);
                for (int s = a; s < b; s += step)
                    for (int c = (view == 2 ? 1 : 0); c <= (view == 1 ? 0 : 1); ++c)
                        peak = std::max (peak, std::abs (data.getSample (c, s)));
            }
            peaks[i] = peak;
        }
        auto map = [left, span] (float x) { return (x - left) / span; };
        start = map (getParam (Start)); end = map (getParam (End)); loop = map (getParam (ForceLp) > 0.5f ? getParam (Start) : getParam (Loop));
        playPos = playing && frames > 0 ? map ((float) (pos / (double) frames)) : -1.0f;
        isRecording = recording || armed;
    }

    // ------------------------------------------------------------ Zustand
    juce::String getExtraState() const override
    {
        const juce::SpinLock::ScopedLockType sl (lock);
        if (frames <= 0) return {};
        if (! cacheValid)
        {
            juce::MemoryBlock mb ((size_t) frames * 4);
            auto* d = static_cast<int16_t*> (mb.getData());
            for (int s = 0; s < frames; ++s)
                for (int c = 0; c < 2; ++c)
                    d[s * 2 + c] = (int16_t) std::lround (clampv (data.getSample (c, s), -1.0f, 1.0f) * 32767.0f);
            cache = juce::String (dataRate) + ";" + mb.toBase64Encoding();
            cacheValid = true;
        }
        return cache;
    }

    void setExtraState (const juce::String& state) override
    {
        if (state.isEmpty())
        {
            const juce::SpinLock::ScopedLockType sl (lock);
            frames = 0; playing = false; cache = {}; cacheValid = false; ++version;
            return;
        }
        const double rate = state.upToFirstOccurrenceOf (";", false, false).getDoubleValue();
        juce::MemoryBlock mb;
        if (! mb.fromBase64Encoding (state.fromFirstOccurrenceOf (";", false, false))) return;
        const int n = (int) std::min (mb.getSize() / 4, (size_t) kMaxFrames);
        juce::AudioBuffer<float> b (2, std::max (1, n));
        auto* d = static_cast<const int16_t*> (mb.getData());
        for (int s = 0; s < n; ++s)
            for (int c = 0; c < 2; ++c)
                b.setSample (c, s, (float) d[s * 2 + c] / 32767.0f);
        if (n > 0) setSample (b, rate);
    }

    int getStateVersion() const override { return version.load(); }

    // ------------------------------------------------------------ Audio
    void process (int n) override
    {
        std::array<MidiEv, 64> events;
        const int numEv = collectMidi (ctx, n, events);
        int ev = 0;

        const juce::SpinLock::ScopedTryLockType sl (lock);
        if (! sl.isLocked() || data.getNumSamples() < kMaxFrames)
        {
            std::fill (out (0), out (0) + n, 0.0f);
            std::fill (out (1), out (1) + n, 0.0f);
            return;
        }

        if (normEdge.rising (p (Normalize))) normalize();
        if (cropEdge.rising (p (Crop))) crop();

        const int mode = (int) std::lround (p (Mode));
        const bool useMidi = ! isConnected (IGate);
        const float oct = (float) ((int) std::lround (p (Octave)) - 2) + p (Fine) / 12.0f - (float) ((int) std::lround (p (Root)) - 3);

        for (int i = 0; i < n; ++i)
        {
            bool newNote = false;
            while (ev < numEv && events[(size_t) ev].pos <= i)
            {
                const auto& e = events[(size_t) ev++];
                midi.handle (e);
                if ((e.status & 0xF0) == 0x90 && e.d2 > 0) newNote = true;
            }

            record (i);

            const bool gate = useMidi ? midi.gate : in (IGate)[i] > 0.5f;
            const bool trig = gateEdge.rising (gate ? 1.0f : 0.0f) || (useMidi && newNote);
            const float startP = clampv (p (Start) + in (IStart)[i] * p (StartAmt), 0.0f, 1.0f);
            const float endP = clampv (p (End) + in (IEnd)[i] * p (EndAmt), 0.0f, 1.0f);
            const float loopP = p (ForceLp) > 0.5f ? startP : clampv (p (Loop) + in (ILoop)[i] * p (LoopAmt), 0.0f, 1.0f);
            const double first = (double) startP * (double) std::max (0, frames - 1);
            const double last = std::max (first + 1.0, (double) endP * (double) frames);

            if (frames > 1 && ((trig && mode != 2) || (mode == 2 && ! playing)))
            {
                pos = p (Snap) > 0.5f ? (double) transient ((int) first) : first;
                playing = true;
            }

            const bool want = playing && (mode != 1 || gate);
            env = slewStep (env, want ? 1.0f : 0.0f, 0.002f, sampleRate);

            float l = 0.0f, r = 0.0f;
            if (playing && frames > 1 && env > 1.0e-4f)
            {
                read (pos, l, r);
                const bool looping = p (LoopOn) > 0.5f && (mode == 2 || gate);
                const double loopStart = std::min ((double) loopP * (double) frames, last - 2.0);
                const double fade = (double) p (XFade) * (last - loopStart) * 0.5;
                if (looping && fade > 1.0 && pos > last - fade && loopStart - fade >= 0.0)
                {
                    float l2, r2;
                    read (loopStart - (last - pos), l2, r2);
                    const float x = (float) ((pos - (last - fade)) / fade);
                    l += (l2 - l) * x; r += (r2 - r) * x;
                }
                const float o = oct + (useMidi ? (float) (midi.note - 60) / 12.0f + midi.bend / 6.0f : 0.0f)
                              + in (IPitch)[i] + in (ITune)[i] * p (TuneAmt);
                pos += std::exp2 ((double) o) * dataRate / sampleRate;
                if (pos >= last)
                {
                    if (looping) pos = loopStart + std::fmod (pos - last, std::max (1.0, last - loopStart));
                    else if (mode == 2) pos = first;
                    else playing = false;
                }
            }

            l *= env; r *= env;
            if (p (LoFi) > 0.5f)
            {
                const float rate = clampv (p (Rate) * std::exp2 (in (IRate)[i] * p (RateAmt) * 4.0f), 100.0f, (float) sampleRate);
                hold += (double) rate / sampleRate;
                if (hold >= 1.0)
                {
                    hold -= std::floor (hold);
                    const float bits = clampv (p (Bits) + in (IBits)[i] * p (BitsAmt) * 16.0f, 2.0f, 24.0f);
                    const float q = std::exp2 (bits - 1.0f);
                    holdL = std::round (l * q) / q;
                    holdR = std::round (r * q) / q;
                }
                l = holdL; r = holdR;
            }
            out (0)[i] = l * p (Volume);
            out (1)[i] = r * p (Volume);
        }
    }

private:
    void read (double at, float& l, float& r) const
    {
        const int a = juce::jlimit (0, frames - 1, (int) at);
        const int b = std::min (frames - 1, a + 1);
        const float t = (float) (at - (double) a);
        l = data.getSample (0, a) + (data.getSample (0, b) - data.getSample (0, a)) * t;
        r = data.getSample (1, a) + (data.getSample (1, b) - data.getSample (1, a)) * t;
    }

    /** Aufnahme: Taster oder Gate; mit Schwelle wartet er auf das erste laute Signal. */
    void record (int i)
    {
        const bool want = p (Record) > 0.5f || in (IRecGate)[i] > 0.5f;
        const float l = in (IL)[i] * p (RecLevel);
        const float r = isConnected (IR) ? in (IR)[i] * p (RecLevel) : l;

        if (recEdge.rising (want ? 1.0f : 0.0f)) { armed = true; recFrames = 0; }
        if (armed && std::max (std::abs (l), std::abs (r)) >= p (RecThresh)) { armed = false; recording = true; }
        if (! want) armed = false;

        if (recording)
        {
            if (want && recFrames < kMaxFrames)
            {
                rec.setSample (0, recFrames, l);
                rec.setSample (1, recFrames, r);
                ++recFrames;
            }
            else
            {
                recording = false;
                if (recFrames > 1)
                {
                    std::swap (data, rec);   // tauscht nur Zeiger, keine Allokation
                    frames = recFrames;
                    dataRate = sampleRate;
                    playing = false;
                    cacheValid = false; ++version;
                }
            }
        }
    }

    void normalize()
    {
        if (frames <= 0) return;
        const float peak = std::max (data.getMagnitude (0, 0, frames), data.getMagnitude (1, 0, frames));
        if (peak > 1.0e-4f) data.applyGain (0, frames, 0.98f / peak);
        cacheValid = false; ++version;
    }

    void crop()
    {
        if (frames <= 1) return;
        const int a = (int) (getParam (Start) * (float) (frames - 1));
        const int b = std::max (a + 1, (int) (getParam (End) * (float) frames));
        for (int c = 0; c < 2; ++c)
        {
            auto* d = data.getWritePointer (c);
            std::memmove (d, d + a, (size_t) (b - a) * sizeof (float));
        }
        frames = b - a;
        setParamNow (Start, 0.0f); setParamNow (End, 1.0f); setParamNow (Loop, 0.0f);
        playing = false;
        cacheValid = false; ++version;
    }

    /** Erster deutlicher Pegelsprung ab dem Startpunkt (hoechstens 4096 Samples weiter). */
    int transient (int from) const
    {
        float before = 0.001f;
        for (int s = from; s < std::min (frames, from + 4096); ++s)
        {
            const float v = std::abs (data.getSample (0, s));
            if (v > before * 4.0f && v > 0.05f) return s;
            before = before * 0.99f + v * 0.01f;
        }
        return from;
    }

    void build()
    {
        Abs a (panel, 38, 2);
        panel.dials = 1;
        auto X = [] (float x) { return (int) std::lround ((x - 14.0f) * 2.111f); };
        auto Y = [] (float y) { return (int) std::lround (y * 2.111f); };
        auto t = [&] (float x, float y, const char* s, int size = 6) { a.text (X (x), Y (y), s, size); };
        auto kn = [&] (const char* id, float x, float y, int d) { a.knob (id, X (x), Y (y), Y ((float) d), 0xff1c1c20, 0xfff2f2f4); };
        auto in = [&] (const char* id, float x, float y) { a.in (id, X (x), Y (y)); };
        auto out = [&] (const char* id, float x, float y) { a.out (id, X (x), Y (y)); };
        auto box = [&] (float x0, float x1, float y0, float y1)
        {
            a.hline (X (x0), X (x1), Y (y0)); a.hline (X (x0), X (x1), Y (y1));
            a.vline (X (x0), Y (y0), Y (y1)); a.vline (X (x1), Y (y0), Y (y1));
        };
        auto btn = [&] (const char* id, float x, float y, const char* label, bool momentary = false)
        {
            a.button (id, X (x), Y (y), Y (18.0f), momentary, 0xffd8303c);
            t (x, y + 20, label, 5);
        };

        t (75, 30, "SAMPLER", 18);
        in ("pitch", 183, 30); in ("gate", 226, 30); t (183, 51, "PITCH CV"); t (226, 51, "GATE");
        box (23, 140, 57, 178); box (23, 140, 182, 296); box (144, 265, 57, 112); box (144, 265, 116, 170);
        box (144, 265, 174, 296); box (269, 540, 14, 296);
        t (60, 65, "SAMPLE RECORD", 7); kn ("reclevel", 56, 89, 20); kn ("recthresh", 88, 89, 20); btn ("record", 121, 89, "RECORD");
        t (56, 108, "REC LEVEL", 5); t (90, 108, "THRESH", 5);
        in ("l", 43, 137); in ("r", 80, 137); in ("recgate", 117, 137); t (43, 161, "L/M"); t (80, 161, "R"); t (117, 161, "REC GATE");
        t (40, 190, "TUNE", 7); a.rotary ("oct", X (55), Y (222), Y (28.0f), 0xff1c1c20); t (55, 198, "-24 -12 0 +12 +24", 5); t (55, 243, "OCTAVE");
        kn ("fine", 112, 222, 24); t (112, 243, "FINE");
        kn ("tuneamt", 41, 272, 18); in ("tunecv", 73, 272); t (41, 291, "TUNE CV", 5);
        t (162, 65, "FILE", 7); t (165, 106, "LOAD", 5); t (201, 106, "SAVE", 5); t (240, 106, "EXPORT", 5);
        t (180, 124, "TRIGGER MODE", 7); a.slide ("mode", X (158), X (250), Y (147)); t (204, 162, "NORMAL    GATE    DRONE", 5);
        t (188, 183, "SAMPLE RATE/BITS", 7); btn ("lofi", 214, 196, "LO-FI MODE");
        kn ("rateamt", 162, 233, 18); in ("ratecv", 194, 233); t (162, 252, "RATE CV", 5);
        kn ("rate", 240, 224, 24); t (240, 244, "RATE", 5);
        kn ("bitsamt", 162, 271, 18); in ("bitscv", 194, 271); t (162, 289, "BITS CV", 5);
        kn ("bits", 240, 270, 24); t (240, 290, "BIT DEPTH", 5);

        t (300, 21, "SAMPLE EDIT", 7);
        kn ("startamt", 291, 47, 18); in ("startcv", 326, 47); t (297, 66, "START CV", 5);
        a.hfader ("start", X (352), X (532), Y (45)); t (378, 65, "SAMPLE START", 5);
        a.rotary ("root", X (297), Y (86), Y (22.0f), 0xff1c1c20); t (303, 102, "SAMPLE ROOT", 5);
        a.lever ("view", X (282), Y (112), Y (150)); t (282, 160, "ST/L/R", 5);
        kn ("zoom", 313, 130, 22); t (313, 150, "ZOOM", 5);
        kn ("endamt", 291, 188, 18); in ("endcv", 326, 188); t (297, 207, "END CV", 5);
        kn ("loopamt", 291, 231, 18); in ("loopcv", 326, 231); t (297, 250, "LOOP CV", 5);
        a.hfader ("end", X (352), X (532), Y (188)); t (376, 205, "SAMPLE END", 5);
        a.hfader ("loop", X (352), X (532), Y (219)); t (376, 236, "LOOP POINT", 5);
        btn ("normalize", 295, 261, "NORMALIZE", true); btn ("crop", 336, 261, "CROP", true); btn ("snap", 375, 261, "SNAP");
        kn ("xfade", 426, 257, 22); t (426, 280, "CROSSFADE", 5);
        btn ("loopon", 476, 261, "LOOP ENABLE"); btn ("forcelp", 515, 261, "LP=START");
        kn ("volume", 436, 319, 24); t (436, 341, "MAST VOLUME", 5);
        out ("outl", 480, 319); out ("outr", 518, 319); t (480, 341, "L"); t (518, 341, "R  OUT");
    }

    PanelLayout panel;
    const PanelLayout* customPanel() const override { return &panel; }

    mutable juce::SpinLock lock;
    juce::AudioBuffer<float> data, rec;
    int frames = 0, recFrames = 0;
    double dataRate = 48000.0, pos = 0.0, hold = 0.0;
    float env = 0.0f, holdL = 0.0f, holdR = 0.0f;
    bool playing = false, recording = false, armed = false;
    mutable juce::String cache;
    mutable bool cacheValid = false;
    std::atomic<int> version { 0 };
    MonoMidi midi;
    EdgeDetector gateEdge, recEdge, normEdge, cropEdge;
};
} // namespace

void registerSampler (std::vector<ModuleType>& list)
{
    list.push_back ({ "x_sampler", "Sampler", "Sources", []() { return std::unique_ptr<Module> (std::make_unique<Sampler>()); } });
}
} // namespace mod
