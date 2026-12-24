/*  Flache 1U-Module: Multiple, Abschwaecher, Rauschen/S&H und Mischer. */
#include "ModuleFactory.h"
#include "Dsp.h"
#include "PanelHelpers.h"

namespace mod
{
namespace
{
using namespace panels;

struct Tile : public Module
{
    using Module::Module;
    const PanelLayout* customPanel() const override { return &panel; }
    PanelLayout panel;
    static void knob (Abs& a, const juce::String& id, int x, int y) { a.knob (id, x, y, 56, 0, 0xfff4f4f8); }
};

class TileMult : public Tile
{
public:
    TileMult() : Tile ("u1_mult")
    {
        addInput ("a", "In A"); addInput ("b", "In B");
        for (auto* o : { "a1", "a2", "a3", "b1", "b2", "b3" }) addOutput (o, o);
        Abs g (panel, 8, 3);
        g.text (120, 20, "MULT", 8);
        for (int r = 0; r < 2; ++r)
        {
            const int y = 100 + r * 90;
            const juce::String s (r == 0 ? "a" : "b");
            g.text (30, y - 34, r == 0 ? "A" : "B", 7);
            g.in (s, 30, y);
            for (int k = 0; k < 3; ++k) g.out (s + juce::String (k + 1), 90 + k * 56, y);
        }
    }

    void process (int n) override
    {
        const float* a = in (0);
        const float* b = isConnected (1) ? in (1) : in (0);   // B folgt A, solange B frei ist
        for (int i = 0; i < n; ++i)
            for (int k = 0; k < 3; ++k) { out (k)[i] = a[i]; out (3 + k)[i] = b[i]; }
    }
};

class TileAtten : public Tile
{
public:
    TileAtten() : Tile ("u1_atten")
    {
        addInput ("in1", "In 1", 1.0f); addInput ("in2", "In 2", 1.0f);
        addOutput ("out1", "Out 1"); addOutput ("out2", "Out 2");
        Abs g (panel, 8, 3);
        g.text (120, 20, "ATTENUVERTER", 7);
        for (int c = 0; c < 2; ++c)
        {
            const juce::String s (c + 1);
            addParam (ParamInfo::knob ("amt" + s, "Amount " + s, -1.0f, 1.0f, 0.5f));
            const int x = 60 + c * 120;
            g.in ("in" + s, x, 70);
            knob (g, "amt" + s, x, 140);
            g.out ("out" + s, x, 210);
        }
    }

    void process (int n) override
    {
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < n; ++i) out (c)[i] = in (c)[i] * p (c);   // ohne Kabel: feste Spannung
    }
};

class TileNoise : public Tile
{
public:
    TileNoise() : Tile ("u1_noise")
    {
        addInput ("trig", "Trig");
        addOutput ("white", "White"); addOutput ("low", "Low"); addOutput ("sh", "S&H");
        addParam (ParamInfo::knob ("rate", "Rate", 0.1f, 40.0f, 4.0f, "Hz", 4.0f));
        Abs g (panel, 8, 3);
        g.text (120, 20, "NOISE / S&H", 7);
        g.text (50, 50, "TRIG", 6); g.in ("trig", 50, 90);
        g.text (170, 40, "RATE", 6); knob (g, "rate", 170, 90);
        g.text (50, 150, "WHITE", 6); g.out ("white", 50, 190);
        g.text (120, 150, "LOW", 6); g.out ("low", 120, 190);
        g.text (190, 150, "S&H", 6); g.out ("sh", 190, 190);
    }

    void reset() override { z = held = 0.0f; ph = 1.0; high = false; }

    void process (int n) override
    {
        const bool ext = isConnected (0);
        const float k = 1.0f - std::exp (-kTwoPi * 300.0f / (float) sampleRate);
        for (int i = 0; i < n; ++i)
        {
            const float w = rng.white();
            z += k * (w - z);
            bool fire = false;
            if (ext) { const bool now = in (0)[i] > 0.5f; fire = now && ! high; high = now; }
            else { ph += (double) p (0) / sampleRate; if (ph >= 1.0) { ph -= std::floor (ph); fire = true; } }
            if (fire) held = w;
            out (0)[i] = w;
            out (1)[i] = clampv (z * 5.0f, -1.0f, 1.0f);
            out (2)[i] = held;
        }
    }

private:
    Rng rng;
    float z = 0.0f, held = 0.0f;
    double ph = 1.0;
    bool high = false;
};

class TileMix : public Tile
{
public:
    TileMix() : Tile ("u1_mix")
    {
        addOutput ("out", "Out");
        Abs g (panel, 14, 3);
        g.text (210, 20, "MIXER", 8);
        for (int c = 0; c < 4; ++c)
        {
            const juce::String s (c + 1);
            addInput ("in" + s, "In " + s);
            addParam (ParamInfo::knob ("lvl" + s, "Level " + s, 0.0f, 1.0f, 0.7f));
            const int x = 50 + c * 90;
            g.in ("in" + s, x, 70);
            knob (g, "lvl" + s, x, 140);
        }
        g.text (330, 210, "OUT", 7); g.out ("out", 380, 210);
    }

    void process (int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            float sum = 0.0f;
            for (int c = 0; c < 4; ++c) sum += in (c)[i] * p (c);
            out (0)[i] = clampv (sum, -2.0f, 2.0f);
        }
    }
};
} // namespace

void registerTileModules (std::vector<ModuleType>& list)
{
    auto add = [&list] (const char* id, const char* name, auto factory)
    {
        list.push_back ({ id, name, "1U Tiles", [factory]() { return std::unique_ptr<Module> (factory()); } });
    };
    add ("u1_mult", "1U Multiple", [] { return new TileMult(); });
    add ("u1_atten", "1U Attenuverter", [] { return new TileAtten(); });
    add ("u1_noise", "1U Noise / S&H", [] { return new TileNoise(); });
    add ("u1_mix", "1U Mixer", [] { return new TileMix(); });
}
} // namespace mod
