#pragma once

#include "Module.h"

#include <algorithm>
#include <cmath>

namespace mod
{
namespace panels
{
inline constexpr int kCell = 58;

/** Zeichnet Frontplatten-Elemente in ein PanelLayout. */
struct PanelBuilder
{
    PanelLayout& p;
    using K = PanelLayout::Item::Kind;

    static int secW (int cols) { return cols * kCell + 12; }

    void sec (int x, int y, int w, int h, const char* title) { p.sections.push_back ({ x, y, w, h, title }); }
    void knob (const char* id, int sx, int sy, int col, int row)
    {
        p.items.push_back ({ K::Param, id, sx + 6 + col * kCell, sy + 16 + row * kCell, 0 });
    }
    void wide (const char* id, int x, int y, int w) { p.items.push_back ({ K::Param, id, x, y, w }); }
    void jackIn (const char* id, int cx, int cy) { p.items.push_back ({ K::Input, id, cx, cy, 0 }); }
    void jackOut (const char* id, int cx, int cy) { p.items.push_back ({ K::Output, id, cx, cy, 0 }); }
};


/** Frontplatten-Farben (dunkles Panel mit Akzentfarbe). */
inline void darkTheme (PanelLayout& p, uint32_t accent, uint32_t top, uint32_t bottom)
{
    p.accent = accent;
    p.top = top;
    p.bottom = bottom;
    p.ink = 0xffe9e6e0;
    p.inkDim = 0xffb4b0a8;
    p.line = 0xff56534f;
    p.plateTop = 0xffd8d4cb;
    p.plateBottom = 0xffb5b0a4;
    p.plateInk = 0xff25231f;
    p.plateMain = accent;
}


/** Frontplatten-Look: 1 = graues Studio-Rack, 2 = Silber, 3 = Schwarz. */
inline void applyTheme (PanelLayout& p, int t)
{
    if (t == 1)
    {
        p.top = 0xffa6a7ab; p.bottom = 0xff86878c; p.ink = 0xff15151a; p.inkDim = 0xff2c2c32; p.line = 0xff5a5b60;
        p.plateTop = 0xffe6e6e8; p.plateBottom = 0xffcacace; p.plateInk = 0xff15151a; p.accent = 0xff15151a; p.light = true;
    }
    else if (t == 2)
    {
        p.top = 0xffe0e1e4; p.bottom = 0xffc4c5c9; p.ink = 0xff17171b; p.inkDim = 0xff34343a; p.line = 0xff7d7e83;
        p.plateTop = 0xfff2f2f4; p.plateBottom = 0xffd6d6da; p.plateInk = 0xff17171b; p.accent = 0xff23406e; p.light = true;
    }
    else if (t == 3)
    {
        p.top = 0xff29292c; p.bottom = 0xff151517; p.ink = 0xfff0eee9; p.inkDim = 0xffbab6ae; p.line = 0xff4a4a4e;
    }
}

/** Frontplatte mit festen Positionen. Koordinaten in halben Panel-Pixeln (Panelhoehe 760). */
struct Abs
{
    PanelLayout& p;
    using K = PanelLayout::Item::Kind;

    Abs (PanelLayout& layout, int hp, int theme) : p (layout)
    {
        p.widthHp = hp;
        p.values = false;
        p.autoLabels = false;
        darkTheme (p, 0xffe9e6e0, 0xff2b2c31, 0xff17181b);
        applyTheme (p, theme);
    }

    void add (K kind, const juce::String& id, int x, int y, int w, int h, int style, uint32_t cap = 0, uint32_t ptr = 0)
    {
        PanelLayout::Item it;
        it.kind = kind; it.id = id; it.x = x; it.y = y; it.w = w; it.h = h; it.style = style; it.cap = cap; it.pointer = ptr;
        p.items.push_back (it);
    }

    /** Drehregler mit Mittelpunkt X/Y und Durchmesser D. */
    void knob (const juce::String& id, int X, int Y, int D, uint32_t cap = 0, uint32_t ptr = 0)
    {
        const int d = D / 2 + 5;
        add (K::Param, id, X / 2 - d / 2, Y / 2 - d / 2, d, d, 8, cap, ptr);
    }
    void fader (const juce::String& id, int X, int Y0, int Y1, uint32_t cap = 0)
    {
        add (K::Param, id, X / 2 - 14, Y0 / 2 - 6, 28, (Y1 - Y0) / 2 + 12, 1, cap);
    }
    /** Waagerechter Fader von X0 bis X1. */
    void hfader (const juce::String& id, int X0, int X1, int Y, uint32_t cap = 0)
    {
        add (K::Param, id, X0 / 2 - 6, Y / 2 - 11, (X1 - X0) / 2 + 12, 22, 9, cap);
    }
    /** Senkrechter Hebel; bottomFirst: erste Stellung liegt unten. */
    void lever (const juce::String& id, int X, int Y0, int Y1, bool bottomFirst = false)
    {
        add (K::Param, id, X / 2 - 8, Y0 / 2, 16, (Y1 - Y0) / 2, bottomFirst ? 3 : 2);
    }
    void slide (const juce::String& id, int X0, int X1, int Y) { add (K::Param, id, X0 / 2, Y / 2 - 7, (X1 - X0) / 2, 14, 4); }
    void rotary (const juce::String& id, int X, int Y, int D, uint32_t cap = 0)
    {
        add (K::Param, id, X / 2 - D / 4 - 2, Y / 2 - D / 4 - 2, D / 2 + 4, D / 2 + 4, 5, cap);
    }
    void button (const juce::String& id, int X, int Y, int D, bool momentary, uint32_t cap = 0)
    {
        add (K::Param, id, X / 2 - D / 4 - 1, Y / 2 - D / 4 - 1, D / 2 + 2, D / 2 + 2, momentary ? 7 : 6, cap);
    }
    void in (const juce::String& id, int X, int Y) { add (K::Input, id, X / 2, Y / 2, 0, 0, 0); }
    void out (const juce::String& id, int X, int Y) { add (K::Output, id, X / 2, Y / 2, 0, 0, 0); }

    void text (int X, int Y, const juce::String& t, int size = 8) { p.texts.push_back ({ X / 2, Y / 2, t, size, false }); }
    void pill (int X, int Y, const juce::String& t, uint32_t colour = 0) { p.texts.push_back ({ X / 2, Y / 2, t, 8, true, colour }); }
    void label (int X, int Y, const juce::String& t, int size, uint32_t colour) { p.texts.push_back ({ X / 2, Y / 2, t, size, false, colour }); }
    void dot (int X, int Y, int D, uint32_t colour, const juce::String& param = {}, int value = 0)
    {
        p.dots.push_back ({ (float) X * 0.5f, (float) Y * 0.5f, (float) D * 0.25f, colour, param, value });
    }
    void display (int X0, int Y0, int X1, int Y1) { p.displays.push_back ({ X0 / 2, Y0 / 2, (X1 - X0) / 2, (Y1 - Y0) / 2, {} }); }
    /** Dunkles Feld hinter Ausgaengen. */
    void plate (int X0, int Y0, int X1, int Y1)
    {
        p.plates.push_back ({ X0 / 2, Y0 / 2, (X1 - X0) / 2, (Y1 - Y0) / 2, {} });
        p.plateTop = p.plateBottom = 0xff5a5d6b;
        p.plateInk = 0xfff2f2f4;
    }
    void poly (std::initializer_list<int> pts)
    {
        std::vector<float> v;
        for (int c : pts) v.push_back ((float) c * 0.5f);
        p.strokes.push_back (std::move (v));
    }
    void frame (int X0, int Y0, int X1, int Y1) { poly ({ X0, Y0, X1, Y0, X1, Y1, X0, Y1, X0, Y0 }); }
    void hline (int X0, int X1, int Y) { p.lines.push_back ({ X0 / 2, Y / 2, (X1 - X0) / 2, 1, {} }); }
    void vline (int X, int Y0, int Y1) { p.lines.push_back ({ X / 2, Y0 / 2, 1, (Y1 - Y0) / 2, {} }); }
};

/** Mittelpunkt-y einer Buchsenreihe r, wenn der Bereich bei y beginnt (Beschriftung darueber). */
inline int jy (int y, int r) { return y + 25 + 32 * r; }

/** Raster fuer dichte Eurorack-Frontplatten (Breite in HP, Reglerzelle ca. 44 px). */
struct Pn
{
    PanelLayout& p;
    int W = 0, cell = 44, cols = 1;
    float colw = 44.0f;

    Pn (PanelLayout& layout, int hp, const char* title, uint32_t accent, int cellPx = 44, int forceCols = 0) : p (layout)
    {
        W = hp * 15;
        cell = cellPx;
        cols = forceCols > 0 ? forceCols : std::max (1, (W - 8) / cellPx);
        colw = (float) (W - 8) / (float) cols;
        p.widthHp = hp;
        p.cell = cellPx;
        p.values = false;
        p.title = title;
        darkTheme (p, accent, 0xff3a3a3d, 0xff1d1d20);
    }

    int cx (float col) const { return (int) std::lround (4.0f + colw * (col + 0.5f)); }
    void sec (int y, int h, const char* title) { p.sections.push_back ({ 3, y, W - 6, h, title }); }
    void theme (int t) { applyTheme (p, t); }
    void fader (const char* id, float col, int y, int h)
    {
        PanelLayout::Item it { PanelLayout::Item::Kind::Param, id, cx (col) - cell / 2, y, 0 };
        it.h = h; it.style = 1;
        p.items.push_back (it);
    }
    void knob (const char* id, float col, int y) { p.items.push_back ({ PanelLayout::Item::Kind::Param, id, cx (col) - cell / 2, y, 0 }); }
    void combo (const char* id, int x, int y, int w) { p.items.push_back ({ PanelLayout::Item::Kind::Param, id, x, y, w }); }
    /** Auswahlliste ueber n Spalten ab Spalte col. */
    void comboCols (const char* id, float col, float n, int y)
    {
        combo (id, (int) std::lround (4.0f + colw * col + 2.0f), y, (int) std::lround (colw * n - 4.0f));
    }
    void in (const char* id, float col, int y) { p.items.push_back ({ PanelLayout::Item::Kind::Input, id, cx (col), y, 0 }); }
    void out (const char* id, float col, int y) { p.items.push_back ({ PanelLayout::Item::Kind::Output, id, cx (col), y, 0 }); }
    /** Heller Block fuer Ausgaenge (Zeilen ab y, Hoehe h). */
    void plate (int y, int h) { p.plates.push_back ({ 5, y, W - 10, h, "" }); }
    /** Heller Block ueber die Spalten c0..c1. */
    void plateCols (float c0, float c1, int y, int h)
    {
        p.plates.push_back ({ (int) std::lround (4.0f + colw * c0 + 1.0f), y, (int) std::lround (colw * (c1 - c0) - 2.0f), h, "" });
    }
};
} // namespace panels
} // namespace mod
