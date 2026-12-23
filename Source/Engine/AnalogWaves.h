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
// ---------------- Moog (System 55): nach einer Aufnahme (Dreieck, Saegezahn, Rechteck bei 62 Hz)
// Jede Welle = bandbegrenzte Grundform (mit den Spruengen) + glatter Rest, je 128 Punkte pro Periode.
constexpr float kMoogSawRest[128] = {
    0.1363f, 0.1164f, 0.0964f, 0.0458f, 0.0004f, -0.0403f, -0.0767f, -0.1096f,
    -0.1387f, -0.1650f, -0.1883f, -0.2090f, -0.2273f, -0.2435f, -0.2576f, -0.2699f,
    -0.2805f, -0.2895f, -0.2970f, -0.3032f, -0.3079f, -0.3115f, -0.3140f, -0.3154f,
    -0.3157f, -0.3151f, -0.3137f, -0.3114f, -0.3083f, -0.3045f, -0.3000f, -0.2949f,
    -0.2891f, -0.2828f, -0.2760f, -0.2687f, -0.2610f, -0.2528f, -0.2443f, -0.2354f,
    -0.2262f, -0.2167f, -0.2070f, -0.1969f, -0.1868f, -0.1765f, -0.1660f, -0.1553f,
    -0.1446f, -0.1338f, -0.1230f, -0.1121f, -0.1011f, -0.0903f, -0.0794f, -0.0686f,
    -0.0579f, -0.0472f, -0.0366f, -0.0261f, -0.0157f, -0.0055f, 0.0046f, 0.0145f,
    0.0242f, 0.0338f, 0.0432f, 0.0523f, 0.0614f, 0.0701f, 0.0787f, 0.0870f,
    0.0951f, 0.1029f, 0.1107f, 0.1180f, 0.1252f, 0.1321f, 0.1387f, 0.1450f,
    0.1513f, 0.1571f, 0.1628f, 0.1682f, 0.1733f, 0.1781f, 0.1828f, 0.1871f,
    0.1912f, 0.1951f, 0.1987f, 0.2021f, 0.2051f, 0.2080f, 0.2105f, 0.2129f,
    0.2149f, 0.2169f, 0.2184f, 0.2198f, 0.2209f, 0.2218f, 0.2224f, 0.2229f,
    0.2230f, 0.2231f, 0.2228f, 0.2224f, 0.2216f, 0.2208f, 0.2197f, 0.2184f,
    0.2169f, 0.2152f, 0.2132f, 0.2112f, 0.2089f, 0.2064f, 0.2038f, 0.2009f,
    0.1979f, 0.1947f, 0.1913f, 0.1878f, 0.1842f, 0.1802f, 0.1763f, 0.1563f };
constexpr float kMoogPulseRest[128] = {
    -0.0976f, -0.0694f, -0.0413f, 0.0132f, 0.0618f, 0.1055f, 0.1443f, 0.1789f,
    0.2097f, 0.2370f, 0.2612f, 0.2827f, 0.3015f, 0.3181f, 0.3327f, 0.3454f,
    0.3563f, 0.3657f, 0.3737f, 0.3804f, 0.3859f, 0.3903f, 0.3937f, 0.3962f,
    0.3977f, 0.3985f, 0.3985f, 0.3978f, 0.3965f, 0.3946f, 0.3920f, 0.3890f,
    0.3854f, 0.3813f, 0.3769f, 0.3720f, 0.3667f, 0.3611f, 0.3551f, 0.3488f,
    0.3422f, 0.3353f, 0.3281f, 0.3207f, 0.3130f, 0.3051f, 0.2970f, 0.2886f,
    0.2801f, 0.2714f, 0.2624f, 0.2534f, 0.2441f, 0.2347f, 0.2252f, 0.2156f,
    0.2057f, 0.1958f, 0.1859f, 0.1757f, 0.1655f, 0.1552f, 0.1448f, 0.1234f,
    0.1021f, 0.0808f, 0.0594f, 0.0036f, -0.0464f, -0.0912f, -0.1312f, -0.1668f,
    -0.1987f, -0.2269f, -0.2520f, -0.2743f, -0.2940f, -0.3114f, -0.3266f, -0.3399f,
    -0.3515f, -0.3616f, -0.3701f, -0.3773f, -0.3833f, -0.3882f, -0.3920f, -0.3949f,
    -0.3969f, -0.3981f, -0.3985f, -0.3982f, -0.3973f, -0.3957f, -0.3935f, -0.3908f,
    -0.3876f, -0.3839f, -0.3798f, -0.3753f, -0.3703f, -0.3650f, -0.3592f, -0.3532f,
    -0.3469f, -0.3402f, -0.3333f, -0.3261f, -0.3186f, -0.3109f, -0.3030f, -0.2948f,
    -0.2865f, -0.2780f, -0.2692f, -0.2603f, -0.2513f, -0.2421f, -0.2328f, -0.2233f,
    -0.2137f, -0.2040f, -0.1942f, -0.1842f, -0.1742f, -0.1641f, -0.1539f, -0.1257f };
constexpr float kMoogTriRest[128] = {
    0.1242f, 0.1008f, 0.0796f, 0.0601f, 0.0423f, 0.0261f, 0.0115f, -0.0017f,
    -0.0131f, -0.0232f, -0.0320f, -0.0393f, -0.0453f, -0.0501f, -0.0536f, -0.0559f,
    -0.0573f, -0.0574f, -0.0569f, -0.0552f, -0.0529f, -0.0498f, -0.0460f, -0.0414f,
    -0.0368f, -0.0313f, -0.0258f, -0.0198f, -0.0138f, -0.0076f, -0.0015f, 0.0049f,
    0.0107f, 0.0168f, 0.0223f, 0.0276f, 0.0324f, 0.0369f, 0.0408f, 0.0444f,
    0.0472f, 0.0494f, 0.0510f, 0.0519f, 0.0520f, 0.0515f, 0.0501f, 0.0480f,
    0.0453f, 0.0414f, 0.0370f, 0.0316f, 0.0255f, 0.0185f, 0.0109f, 0.0022f,
    -0.0069f, -0.0172f, -0.0279f, -0.0396f, -0.0520f, -0.0651f, -0.0788f, -0.0935f,
    -0.1133f, -0.0901f, -0.0693f, -0.0502f, -0.0328f, -0.0171f, -0.0032f, 0.0095f,
    0.0204f, 0.0299f, 0.0382f, 0.0450f, 0.0505f, 0.0548f, 0.0577f, 0.0596f,
    0.0605f, 0.0602f, 0.0591f, 0.0571f, 0.0543f, 0.0508f, 0.0466f, 0.0416f,
    0.0366f, 0.0307f, 0.0248f, 0.0185f, 0.0122f, 0.0055f, -0.0008f, -0.0075f,
    -0.0136f, -0.0198f, -0.0256f, -0.0311f, -0.0361f, -0.0408f, -0.0447f, -0.0485f,
    -0.0514f, -0.0537f, -0.0553f, -0.0562f, -0.0563f, -0.0558f, -0.0544f, -0.0523f,
    -0.0495f, -0.0456f, -0.0411f, -0.0357f, -0.0295f, -0.0224f, -0.0146f, -0.0059f,
    0.0033f, 0.0136f, 0.0244f, 0.0362f, 0.0486f, 0.0618f, 0.0756f, 0.0904f };

inline float restAt (const float (&table)[128], float t)
{
    const float x = t * 128.0f;
    const int i = (int) x;
    const float a = table[i & 127], b = table[(i + 1) & 127];
    return a + (x - (float) i) * (b - a);
}

/** Stark gewoelbter, steigender Saegezahn. */
inline float moogSaw (float saw, float t)   { return 0.631f * saw + restAt (kMoogSawRest, t); }

/** Fast gerades Dreieck mit leicht gebogenen Flanken. */
inline float moogTriangle (float tri, float t)   { return 1.115f * tri + restAt (kMoogTriRest, t); }

/** Rechteck mit gewoelbtem Dach; bei anderer Pulsbreite wird die Woelbung mitgestreckt. */
inline float moogPulse (float pulse, float t, float pw)
{
    pw = clampv (pw, 0.05f, 0.95f);
    const float u = t < pw ? 0.5f * t / pw : 0.5f + 0.5f * (t - pw) / (1.0f - pw);
    return 0.651f * pulse + restAt (kMoogPulseRest, u);
}

/** Unsauberer Sinus (nicht in der Aufnahme): leicht unsymmetrisch, Phase wie das Dreieck. */
inline float moogSine (float t)
{
    const float s = -std::cos (kTwoPi * t);
    return s + 0.05f * (1.0f - 2.0f * s * s);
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

// ---------------- Roland (System 100): nach einer Aufnahme (Saegezahn, Rechteck, Dreieck bei 65 Hz)
// Die Aufnahme laesst sich als gerade Grundformen hinter einem Hochpass erklaeren (angepasst je Wellenform).
constexpr float kRolandSaw = 0.8f, kRolandPulse = 0.74f, kRolandTri = 0.88f;       // Pegelverhaeltnis der Aufnahme
constexpr float kRolandSawHz = 43.0f, kRolandPulseHz = 38.0f, kRolandTriHz = 48.0f;  // Grenzfrequenzen

/** Kondensatorkopplung am Ausgang. Unterhalb von 65 Hz wandert die Grenze mit,
    damit die Form wie in der Aufnahme bleibt und tiefe Toene nicht verschwinden. */
struct RolandCoupling
{
    float x1 = 0.0f, y1 = 0.0f;

    void reset() { x1 = y1 = 0.0f; }
    float process (float x, float corner, float freq, double sampleRate)
    {
        const float fc = std::min (corner, corner / 65.4f * std::max (0.0f, freq));
        const float a = std::exp (-kTwoPi * fc / (float) sampleRate);
        y1 = a * (y1 + x - x1);
        x1 = x;
        return y1;
    }
};
} // namespace mod::waves
