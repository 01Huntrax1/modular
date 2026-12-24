#pragma once

#include "Module.h"
#include "PanelHelpers.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace mod
{
namespace panels
{
/** Frontplatte nach Bildvorlage: Positionen in Bildpunkten, Bildhoehe = Modulhoehe.
    Alle Zeichen und Verzierungen sind selbst gezeichnet. */
struct Face
{
    Abs a;
    PanelLayout& p;
    float k;

    static constexpr uint32_t black = 0xff141416, silver = 0xffcfd0d4, cream = 0xffe9e2bd, sage = 0xffd9dfa6;

    Face (PanelLayout& layout, int hp, int theme, float imageW, float imageH)
        : a (layout, hp, theme), p (layout), k (std::min ((float) hp * 30.0f / imageW, 760.0f / imageH))
    {
        p.dials = 1;   // keine automatischen Skalen
    }

    void creamTheme()
    {
        p.top = 0xffece5c4; p.bottom = 0xffdfd5ab; p.ink = black; p.inkDim = 0xff33312a; p.line = 0xff8d8766;
        p.plateTop = p.plateBottom = black; p.plateInk = cream; p.plateMain = cream; p.light = true;
    }
    void blackTheme()
    {
        p.top = 0xff1b1b1c; p.bottom = 0xff111112; p.ink = sage; p.inkDim = 0xffb9be90; p.line = 0xff44443e;
        p.plateTop = p.plateBottom = sage; p.plateInk = black; p.plateMain = black; p.light = false;
    }

    int u (float v) const { return (int) std::lround (v * k); }

    void text (float x, float y, const juce::String& t, int size = 7) { a.text (u (x), u (y), t, size); }
    void label (float x, float y, const juce::String& t, int size, uint32_t colour) { a.label (u (x), u (y), t, size, colour); }
    void disc (float x, float y, float d, uint32_t colour) { a.dot (u (x), u (y), u (d), colour); }
    void led (float x, float y, const juce::String& param = {}, int value = 0, uint32_t colour = 0xffff3b30) { a.dot (u (x), u (y), u (20), colour, param, value); }

    /** Regler mit schwarzem Kranz (Durchmesser d) und silberner Kappe. */
    void knob (const juce::String& id, float x, float y, float d)
    {
        disc (x, y, d, black);
        a.knob (id, u (x), u (y), u (d * 0.70f), silver, black);
    }
    /** Schlichter Drehknopf in einer Farbe. */
    void cap (const juce::String& id, float x, float y, float d, uint32_t colour = black, uint32_t pointer = 0xfff2f2f2)
    {
        a.knob (id, u (x), u (y), u (d), colour, pointer);
    }
    void lever (const juce::String& id, float x, float y0, float y1, bool bottomFirst = false) { a.lever (id, u (x), u (y0), u (y1), bottomFirst); }
    void button (const juce::String& id, float x, float y, float d, bool momentary, uint32_t colour = black) { a.button (id, u (x), u (y), u (d), momentary, colour); }
    /** Taste, die bei jedem Klick eine Stellung weiterschaltet. */
    void cycle (const juce::String& id, float x, float y, float d, uint32_t colour = black)
    {
        a.button (id, u (x), u (y), u (d), true, colour);
        p.items.back().style = 10;
    }
    void in (const juce::String& id, float x, float y) { a.in (id, u (x), u (y)); }
    void out (const juce::String& id, float x, float y) { a.out (id, u (x), u (y)); }

    void line (const std::vector<float>& pts)
    {
        std::vector<float> v;
        for (float c : pts) v.push_back ((float) u (c) * 0.5f);
        p.strokes.push_back (std::move (v));
    }
    /** Breiter Bogen (Winkel in Grad, 0 = oben, im Uhrzeigersinn). */
    void arc (float cx, float cy, float r, float from, float to, float width, uint32_t colour)
    {
        const int n = std::max (2, (int) (std::abs (to - from) * r / (width * 14.0f)));
        for (int i = 0; i <= n; ++i)
        {
            const float ang = (from + (to - from) * (float) i / (float) n) * 0.01745329f;
            disc (cx + std::sin (ang) * r, cy - std::cos (ang) * r, width, colour);
        }
    }
    /** Strichskala um einen Regler. */
    void ticks (float cx, float cy, float r0, float r1, int count, float from = -140.0f, float to = 140.0f)
    {
        for (int i = 0; i < count; ++i)
        {
            const float ang = (from + (to - from) * (float) i / (float) (count - 1)) * 0.01745329f;
            line ({ cx + std::sin (ang) * r0, cy - std::cos (ang) * r0, cx + std::sin (ang) * r1, cy - std::cos (ang) * r1 });
        }
    }
    /** Gefuelltes Rechteck (liegt unter Linien, Punkten und Schrift). */
    void box (float x0, float y0, float x1, float y1) { a.p.plates.push_back ({ u (x0) / 2, u (y0) / 2, (u (x1) - u (x0)) / 2, (u (y1) - u (y0)) / 2, {} }); }
};
} // namespace panels
} // namespace mod
