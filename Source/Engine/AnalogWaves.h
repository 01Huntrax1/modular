#pragma once

#include "Dsp.h"

#include <cmath>

/*
    Wellenformen nach den Vorbildern. Es sind Naeherungen nach Beschreibungen (Handbuecher, Werkstatt-
    und Forenberichte), keine vermessenen Originale.

    Alle Funktionen bekommen die ideale, bandbegrenzte Welle und die Phase t (0..1, Saegezahn springt bei 0).
*/
namespace mod::waves
{
/** Runder Hoecker um den Phasensprung, mindestens 3 Samples breit (bleibt so bandarm). */
inline float bump (float t, float dt, float width)
{
    const float w = std::max (width, 3.0f * dt);
    const float d = std::min (t, 1.0f - t);
    return d < w ? 0.5f + 0.5f * std::cos (kPi * d / w) : 0.0f;
}

// ---------------- Moog (901/921): Saegezahnkern, Dreieck und Sinus daraus geformt
/** Gewoelbter, steigender Saegezahn mit kleiner Spitze vor dem Ruecksprung. */
inline float moogSaw (float saw, float t, float dt)
{
    const float spikeW = std::max (0.02f, 3.0f * dt);
    const float spike = t > 1.0f - spikeW ? 0.5f - 0.5f * std::cos (2.0f * kPi * (t - (1.0f - spikeW)) / spikeW) : 0.0f;
    return saw + 0.14f * (1.0f - saw * saw - 2.0f / 3.0f) + 0.08f * spike;
}

/** Dreieck mit der Zacke, die vom Ruecksprung des Saegezahns uebrig bleibt. */
inline float moogTriangle (float tri, float t, float dt)
{
    return tri + 0.22f * bump (t, dt, 0.018f);
}

/** Unsauberer Sinus: leicht unsymmetrisch, mit derselben Zacke (Phase wie das Dreieck). */
inline float moogSine (float t, float dt)
{
    const float s = -std::cos (kTwoPi * t);
    return s + 0.05f * (1.0f - 2.0f * s * s) + 0.10f * bump (t, dt, 0.018f);
}

// ---------------- ARP (2500): eigener Dreieckskern, Sinus daraus
/** Leichte Kondensator-Kruemmung. */
inline float arpSaw (float saw)
{
    return saw + 0.07f * (1.0f - saw * saw - 2.0f / 3.0f);
}

/** Sinus mit Dreiecks-Rest, vor allem an den Spitzen zu hoeren. */
inline float arpSine (float tri, float t)
{
    return 0.82f * -std::cos (kTwoPi * t) + 0.18f * tri;
}

// ---------------- Roland (System-100M): fallender Saegezahn, saubere Dreiecke und Rechtecke
inline float rolandSaw (float saw) { return -saw; }
} // namespace mod::waves
