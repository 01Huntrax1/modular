#pragma once
/*
    Gemeinsames Geruest der Module im Stil des Systems 100er-Reihe (Kategorie "Modular 100").
    Die Koordinaten sind direkt die Bildpunkte der Vorlagen-Uebersichten (Frontplattenhoehe 420),
    nur die Anordnung folgt den Vorbildern; Grafik und DSP sind eigene Naeherungen.
*/
#include "ModuleFactory.h"
#include "DspBlocks.h"
#include "PanelHelpers.h"

#include <array>
#include <vector>

namespace mod::a100
{
using namespace blocks;
using panels::Abs;

constexpr uint32_t kCap = 0xff8f96a0, kPtr = 0xff15151a, kRed = 0xffb03028, kBlack = 0xff1c1c20;

struct Unit : public Module
{
    PanelLayout panel;
    Abs a;
    float ox, oy, width;
    float sc;            // halbe Panel-Pixel je Bildpunkt der Vorlage
    float lab = 1.0f;    // Abstaende der Beschriftungen (bei 1U groessere Bildpunkt-Abstaende)

    Unit (const char* id, const char* title, float x0, float y0, float w, float scale = 1.8095f)
        : Module (id), a (panel, std::max (4, (int) std::lround (w * scale / 30.0f)), 2), ox (x0), oy (y0), width (w), sc (scale), lab (1.8095f / scale)
    {
        panel.dials = 2;
        // Breite auf ganze HP gerundet: Inhalt mittig setzen
        ox -= ((float) panel.widthHp * 30.0f / sc - w) * 0.5f;
        text (x0 + w * 0.5f, y0 + 17.0f * lab, title, panel.widthHp < 9 ? 6 : 8);
    }
    const PanelLayout* customPanel() const override { return &panel; }

    int X (float x) const { return (int) std::lround ((x - ox) * sc); }
    int Y (float y) const { return (int) std::lround ((y - oy) * sc); }

    void text (float x, float y, const char* t, int size = 6) { a.text (X (x), Y (y), t, size); }
    void line (float x0, float y0, float x1, float y1) { a.poly ({ X (x0), Y (y0), X (x1), Y (y1) }); }

    int place (const char* id, const char* name, float lo, float hi, float def, float x, float y, float d,
               const char* label, const char* unit = "", float skew = 0.0f)
    {
        const int i = addParam (ParamInfo::knob (id, name, lo, hi, def, unit, skew));
        a.knob (id, X (x), Y (y), (int) (d * sc), kCap, kPtr);
        if (label != nullptr) text (x, y + d * 0.5f + 7.0f * lab, label, 5);
        return i;
    }
    /** Regler 0..1 */
    int k (const char* id, const char* label, float def, float x, float y, float d = 40.0f)
    {
        return place (id, label, 0.0f, 1.0f, def, x, y, d, label);
    }
    /** Regler -1..1 */
    int b (const char* id, const char* label, float def, float x, float y, float d = 40.0f)
    {
        return place (id, label, -1.0f, 1.0f, def, x, y, d, label);
    }
    int lever (const char* id, const char* name, juce::StringArray items, int def, float x, float y, const char* label = nullptr)
    {
        const int i = addParam (ParamInfo::choice (id, name, items, def));
        a.lever (id, X (x), Y (y) - 20, Y (y) + 20, true);
        if (label != nullptr) text (x, y + 20.0f * lab, label, 5);
        return i;
    }
    int rot (const char* id, const char* name, juce::StringArray items, int def, float x, float y, float d, const char* label = nullptr)
    {
        const int i = addParam (ParamInfo::choice (id, name, items, def));
        a.rotary (id, X (x), Y (y), (int) (d * sc), kCap);
        if (label != nullptr) text (x, y + d * 0.5f + 8.0f * lab, label, 5);
        return i;
    }
    int button (const char* id, const char* name, float x, float y, const char* label = nullptr, bool momentary = false, int def = 0)
    {
        const int i = addParam (ParamInfo::choice (id, name, { "Off", "On" }, def));
        a.button (id, X (x), Y (y), 40, momentary, kBlack);
        if (label != nullptr) text (x, y + 18.0f * lab, label, 5);
        return i;
    }
    int in (const char* id, const char* label, float x, float y)
    {
        const int i = addInput (id, label[0] != 0 ? label : id);
        a.in (id, X (x), Y (y));
        if (label[0] != 0) text (x, y - 19.0f * lab, label, 5);
        return i;
    }
    int out (const char* id, const char* label, float x, float y)
    {
        const int i = addOutput (id, label[0] != 0 ? label : id);
        a.out (id, X (x), Y (y));
        if (label[0] != 0) text (x, y - 19.0f * lab, label, 5);
        return i;
    }
    void led (float x, float y, const char* param = "", int value = 0) { a.dot (X (x), Y (y), 16, kRed, param, value); }

    int sel (int i) const { return (int) std::lround (p (i)); }
    float cv (int i, int s) const { return in (i)[s]; }
    float cv (int i, int s, float normal) const { return isConnected (i) ? in (i)[s] : normal; }
    using Module::in;
    using Module::out;
};

/** 20 Hz .. 20 kHz fuer einen Regler 0..1 plus Modulation in Oktaven. */
inline float hz20 (float knob, float modOct = 0.0f) { return 20.0f * std::exp2 (clampv (knob * 10.0f + modOct, -2.0f, 10.0f)); }

/** Traegheit eines Vactrols: schnell auf, langsam ab. */
struct Vactrol
{
    float v = 0.0f;
    float process (float x, double sr)
    {
        const float t = x > v ? 0.008f : 0.09f;
        v += (x - v) * (1.0f - std::exp (-1.0f / (t * (float) sr)));
        return v;
    }
};

/** Vier einpolige Stufen (TPT) mit Gegenkopplung; y[0] ist der Eingang nach der Rueckfuehrung. */
struct Pole4
{
    float z[4] = { 0, 0, 0, 0 };
    float y[5] = { 0, 0, 0, 0, 0 };
    void reset() { *this = {}; }
    void process (float x, float fc, float res, double sr)
    {
        fc = clampv (fc, 5.0f, 0.4f * (float) sr);
        const float g = std::tan (kPi * fc / (float) sr);
        const float G = g / (1.0f + g);
        const float S = (z[0] * G * G * G + z[1] * G * G + z[2] * G + z[3]) / (1.0f + g);
        const float kf = 4.2f * res;
        float u = std::tanh ((x * (1.0f + 0.4f * res) - kf * S) / (1.0f + kf * G * G * G * G));
        y[0] = u;
        for (int i = 0; i < 4; ++i)
        {
            const float v = (u - z[i]) * G;
            u = v + z[i];
            z[i] = u + v;
            y[i + 1] = u;
        }
    }
};

struct Allpass1
{
    float x1 = 0.0f, y1 = 0.0f;
    float process (float x, float fc, double sr)
    {
        const float t = std::tan (kPi * clampv (fc, 5.0f, 0.45f * (float) sr) / (float) sr);
        const float c = (t - 1.0f) / (t + 1.0f);
        const float y = c * x + x1 - c * y1;
        x1 = x; y1 = y;
        return y;
    }
};

/** Verzoegerung mit linearer Interpolation. */
struct Line
{
    std::vector<float> d;
    int w = 0;
    void prepare (size_t n) { d.assign (n, 0.0f); w = 0; }
    void clear() { std::fill (d.begin(), d.end(), 0.0f); w = 0; }
    float read (float samples) const
    {
        const int n = (int) d.size();
        float pos = (float) w - clampv (samples, 1.0f, (float) (n - 2));
        if (pos < 0.0f) pos += (float) n;
        const int i = (int) pos % n;
        const float f = pos - std::floor (pos);
        return d[(size_t) i] + f * (d[(size_t) ((i + 1) % n)] - d[(size_t) i]);
    }
    void write (float x) { d[(size_t) w] = x; w = (w + 1) % (int) d.size(); }
};

inline void addUnit (std::vector<ModuleType>& list, const char* id, const char* name, std::function<std::unique_ptr<Module>()> f)
{
    list.push_back ({ id, name, "Modular 100", std::move (f) });
}

/** Flache 1U-Module (Kategorie bestimmt die Bauhoehe). */
inline void addTile (std::vector<ModuleType>& list, const char* id, const char* name, std::function<std::unique_ptr<Module>()> f)
{
    list.push_back ({ id, name, "1U Tiles", std::move (f) });
}
} // namespace mod::a100
