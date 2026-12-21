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
