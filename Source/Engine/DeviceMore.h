#pragma once
/* Gemeinsame Kleinteile der weiteren Tisch- und Eurorack-Geraete. */
#include "DeviceCommon.h"

namespace mod::more
{
using namespace dev;

constexpr uint32_t kBlk = 0xff121316, kWht = 0xfff2f2f4, kRd = 0xffe5332a, kBl = 0xff2f9bff, kGn = 0xff38d860,
                   kOr = 0xffff8a1e, kYl = 0xffffc42e, kSil = 0xffc4c6cc, kCrm = 0xffeee6cf;

inline float sat (float x)
{
    const float a = std::abs (x);
    return a <= 0.8f ? x : std::copysign (0.8f + 0.2f * std::tanh ((a - 0.8f) * 5.0f), x);
}
inline float decayCoef (float seconds, double sr) { return std::exp (-4.6f / (std::max (0.001f, seconds) * (float) sr)); }
inline float wrapPh (double& ph, double inc) { ph += inc; ph -= std::floor (ph); return (float) ph; }
inline float sine (float ph) { return std::sin (kTwoPi * ph); }

/** Bedienelement-Kurzformen auf Basis der Bildkoordinaten. */
struct Panel : public Dev
{
    using Dev::Dev;
    void face (uint32_t top, uint32_t bottom, bool lightInk)
    {
        panel.light = ! lightInk;
        panel.top = top; panel.bottom = bottom;
        panel.ink = lightInk ? 0xfff0ece2 : 0xff14141a;
    }
    int k (const char* id, const char* name, float def, float x, float y, float d, const char* label = nullptr, uint32_t cap = kBlk, uint32_t ptr = kWht)
    { return knob (id, name, 0.0f, 1.0f, def, x, y, d, label, -d * 0.5f - 6.0f, cap, ptr); }
    int sw (const char* id, const char* name, juce::StringArray items, int def, float x, float y, float half = 10.0f)
    { return lever (id, name, items, def, x, y, half); }
    int btn (const char* id, const char* name, float x, float y, float d, uint32_t cap, bool momentary = true)
    { return push (id, name, { "Off", "On" }, 0, x, y, d, cap, momentary ? 7 : 6); }
    int ji (const char* id, const char* name, float x, float y, const char* label = nullptr, float ly = -12.0f) { return jackIn (id, name, x, y, label, ly); }
    int jo (const char* id, const char* name, float x, float y, const char* label = nullptr, float ly = -12.0f) { return jackOut (id, name, x, y, label, ly); }
    bool on (int i) const { return sel (i) == 1; }
};

template <typename T>
void addType (std::vector<ModuleType>& list, const char* id, const char* name, const char* category)
{
    addDevice (list, id, name, category, [] { return std::unique_ptr<Module> (new T()); });
}
} // namespace mod::more

