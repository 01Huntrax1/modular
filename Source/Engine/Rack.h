#pragma once

#include <algorithm>
#include <cmath>
#include <vector>

/*  Gehaeuse-Geometrie: Reihen mit 1U, 3U oder 5U Hoehe. Ein Modul passt nur in eine Reihe seiner Hoehe.
    Reihenart 4 ist der 500er-Rahmen fuer Kassetten.
    Alle Masse in Rack-Pixeln (3 Pixel je Millimeter, 1 HP = 15 px). */
namespace mod::rack
{
inline constexpr int railH = 16;
inline constexpr int k500 = 4;          // Reihenart "500er-Rahmen": so hoch wie 3U, feste Steckplaetze
inline constexpr int slot500 = 120;     // ein Steckplatz = 8 HP (38 mm)

inline int moduleHeight (int units) { return units <= 1 ? 127 : (units >= 5 ? 633 : 380); }
inline int pitch (int units) { return moduleHeight (units) + 2 * railH; }

struct Config
{
    int hp = 0;              // Breite in HP, 0 = automatisch
    std::vector<int> rows;   // Hoehe je Reihe in U; leer = noch nicht festgelegt

    bool operator== (const Config& o) const { return hp == o.hp && rows == o.rows; }
};

/** Oberkante der Reihe i (inklusive oberer Schiene). */
inline int rowTop (const std::vector<int>& rows, int i)
{
    int y = 0;
    for (int k = 0; k < i && k < (int) rows.size(); ++k)
        y += pitch (rows[(size_t) k]);
    return y;
}

/** y-Position eines Moduls in Reihe i. */
inline int moduleY (const std::vector<int>& rows, int i) { return rowTop (rows, i) + railH; }

/** Reihen mit passender Hoehe, naechstgelegene zuerst (bezogen auf die Modul-Oberkante y). */
inline std::vector<int> rowsNear (const std::vector<int>& rows, int units, float y)
{
    std::vector<int> result;
    for (int i = 0; i < (int) rows.size(); ++i)
        if (rows[(size_t) i] == units)
            result.push_back (i);
    std::stable_sort (result.begin(), result.end(), [&] (int a, int b)
    {
        return std::abs ((float) moduleY (rows, a) - y) < std::abs ((float) moduleY (rows, b) - y);
    });
    return result;
}

/** Legt Reihen fuer einen Patch ohne Gehaeuseangabe an (alte Patches, Presets: ein Raster mit 3U-Reihen).
    modules: (y, Hoehe in U). Ergebnis: Reihe je Modul; rows wird gefuellt und bekommt eine freie 3U-Reihe. */
inline std::vector<int> deriveRows (const std::vector<std::pair<float, int>>& modules, std::vector<int>& rows)
{
    std::vector<std::pair<int, int>> keys;   // (alte Reihe, Hoehe)
    for (auto& m : modules)
        keys.push_back ({ std::max (0, (int) std::lround ((m.first - (float) railH) / (float) pitch (3))), m.second });
    auto sorted = keys;
    std::sort (sorted.begin(), sorted.end(), [] (auto a, auto b)
    {
        return a.first != b.first ? a.first < b.first : (a.second == 3 ? 0 : a.second + 1) < (b.second == 3 ? 0 : b.second + 1);
    });
    sorted.erase (std::unique (sorted.begin(), sorted.end()), sorted.end());

    rows.clear();
    for (auto& k : sorted)
        rows.push_back (k.second);
    rows.push_back (3);

    std::vector<int> result;
    for (auto& k : keys)
        result.push_back ((int) (std::find (sorted.begin(), sorted.end(), k) - sorted.begin()));
    return result;
}
} // namespace mod::rack
