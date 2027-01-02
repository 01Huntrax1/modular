/*
    32-Kanal-Konsole mit 8 Subgruppen (Inline-Pult), Frontplatte und DSP eigene Entwuerfe.
    Eckwerte nach Handbuch und Datenblatt klassischer 32x8-Pulte der 90er:
    HI 12 kHz / LO 80 Hz Kuhschwanz, HI MID 500 Hz-18 kHz mit 1/12-3 Oktaven, LO MID 45 Hz-3 kHz mit
    2 Oktaven, alle +-15 dB; Low Cut 75 Hz mit 18 dB/Oktave; 6 Aux-Wege (3/4 auf 5/6 umschaltbar),
    Mix-B je Kanal, Flip, 6 Stereo-Returns, Talkback, Control Room, Studio und Kopfhoerer.
*/
#include "DeviceMore.h"
#include "ModuleFactory.h"

#include <atomic>

namespace mod
{
namespace
{
using namespace more;

constexpr int kCh = 32, kSub = 8, kAux = 6;
constexpr float kCw = 120.0f;                          // Breite eines Kanalzugs
constexpr float kMx = kCw * (float) kCh;               // Beginn der Summensektion
constexpr float kWidth = kMx + 1350.0f;

inline float db2lin (float db) { return std::pow (10.0f, db / 20.0f); }
inline float headroom (float x) { return 4.0f * sat (x / 4.0f); }
/** 0,75 = 0 dB, ganz oben +10 dB, unten stumm. */
inline float faderGain (float x) { return x >= 0.75f ? db2lin ((x - 0.75f) * 40.0f) : std::pow (x / 0.75f, 3.0f); }
/** Sends und Returns: links zu, 0,7 = 0 dB, rechts +15 dB. */
inline float sendGain (float x) { return x >= 0.7f ? db2lin ((x - 0.7f) * 50.0f) : std::pow (x / 0.7f, 3.0f); }

/** 4-Band-EQ eines Kanalzugs mit Low Cut und den Kuhschwaenzen fuer den Mix-B-Weg. */
struct ChannelEq
{
    Bq hp2, hi, hm, lm, lo, bhi, blo;
    float hp1 = 0, hp1x = 0;
    std::array<float, 8> key { -1, -1, -1, -1, -1, -1, -1, -1 };

    void reset()
    {
        for (auto* q : { &hp2, &hi, &hm, &lm, &lo, &bhi, &blo }) q->reset();
        hp1 = hp1x = 0.0f;
        key.fill (-1.0f);
    }
    /** Regler 0..1; Filter nur neu berechnen, wenn sich einer bewegt hat. */
    void set (float hiG, float hmG, float hmF, float hmW, float lmG, float lmF, float loG, double sr)
    {
        const std::array<float, 8> now { hiG, hmG, hmF, hmW, lmG, lmF, loG, (float) sr };
        if (now == key) return;
        key = now;
        const auto db = [] (float v) { return (v - 0.5f) * 30.0f; };
        const auto q = [] (float octaves) { const float r = std::pow (2.0f, octaves); return std::sqrt (r) / (r - 1.0f); };
        const float w = kTwoPi * 75.0f / (float) sr, c = std::cos (w), al = std::sin (w) * 0.5f;
        hp2.set ((1 + c) * 0.5f, -(1 + c), (1 + c) * 0.5f, 1 + al, -2 * c, 1 - al);
        hi.shelf (12000.0f, db (hiG), true, sr);
        bhi.shelf (12000.0f, db (hiG), true, sr);
        hm.peak (500.0f * std::pow (36.0f, hmF), q (1.0f / 12.0f * std::pow (36.0f, hmW)), db (hmG), sr);
        lm.peak (45.0f * std::pow (3000.0f / 45.0f, lmF), q (2.0f), db (lmG), sr);
        lo.shelf (80.0f, db (loG), false, sr);
        blo.shelf (80.0f, db (loG), false, sr);
    }
    float lowCut (float x, double sr)
    {
        const float a = std::exp (-kTwoPi * 75.0f / (float) sr);
        x = hp2.process (x);
        const float y = a * (hp1 + x - hp1x);
        hp1x = x;
        return hp1 = y;
    }
    /** split: HI/LO bleiben aus dem Kanal heraus (sie liegen dann im Mix-B-Weg). */
    float channel (float x, bool split) { x = lm.process (hm.process (x)); return split ? x : lo.process (hi.process (x)); }
    float mixB (float x) { return blo.process (bhi.process (x)); }
};

/** Gemeinsame Bedienelemente und Anzeigen aller Pult-Module. */
class DeskPanel : public Panel
{
public:
    DeskPanel (const char* id, float width, int meters) : Panel (id, width, 760, 3), level ((size_t) meters), peak ((size_t) meters, 0.0f)
    {
        face (0xff3a3d42, 0xff24262a, true);
        panel.dials = 1;    // ohne Skalenpunkte: die Zuege sind zu eng dafuer
    }

    int panelState (const juce::String& key) const override
    {
        if (! key.startsWith ("@m")) return -1;
        const int idx = key.substring (2).getIntValue();
        const int step = key.fromFirstOccurrenceOf ("_", false, false).getIntValue();
        static const float limit[5] = { 0.01f, 0.06f, 0.25f, 0.5f, 1.0f };
        return juce::isPositiveAndBelow (idx, (int) level.size()) && level[(size_t) idx].load() > limit[step] ? 1 : 0;
    }

protected:
    void resetMeters()
    {
        std::fill (peak.begin(), peak.end(), 0.0f);
        for (auto& l : level) l.store (0.0f);
    }
    float fallPerSample() const { return std::exp (-1.0f / (0.3f * (float) sampleRate)); }
    float smoothPerSample() const { return 1.0f - std::exp (-1.0f / (0.005f * (float) sampleRate)); }
    void measure (int index, float x, float fall) { auto& v = peak[(size_t) index]; v = std::max (std::abs (x), v * fall); }
    void publishMeters() { for (size_t i = 0; i < peak.size(); ++i) level[i].store (peak[i]); }

    int small (const juce::String& id, const juce::String& name, const char* label, float def, float x, float y, uint32_t cap, float d = 26.0f)
    {
        const int i = k (id.toRawUTF8(), name.toRawUTF8(), def, x, y, d, nullptr, cap);
        text (x, y - d * 0.5f - 8.0f, label, 3);
        return i;
    }
    int key_ (const juce::String& id, const juce::String& name, const char* label, float x, float y, uint32_t cap, bool def = false)
    {
        const int i = push (id.toRawUTF8(), name.toRawUTF8(), { "Off", "On" }, def ? 1 : 0, x, y, 18.0f, cap, 6);
        text (x, y - 14.0f, label, 3);
        return i;
    }
    int jackI (const juce::String& id, const juce::String& name, const char* label, float x, float y)
    { return ji (id.toRawUTF8(), name.toRawUTF8(), x, y, label, -23.0f); }
    int jackO (const juce::String& id, const juce::String& name, const char* label, float x, float y)
    { return jo (id.toRawUTF8(), name.toRawUTF8(), x, y, label, -23.0f); }
    void meter (int index, float x, float yTop, float step)
    {
        static const uint32_t col[5] = { kGn, kGn, kGn, kYl, kRd };
        for (int l = 0; l < 5; ++l)
            led (x, yTop + step * (float) (4 - l), 8, col[l], ("@m" + juce::String (index) + "_" + juce::String (l)).toRawUTF8(), 1);
    }

private:
    std::vector<std::atomic<float>> level;
    std::vector<float> peak;
};

class Desk32 : public DeskPanel
{
public:
    Desk32() : DeskPanel ("x_desk32", kWidth, kMeters)
    {
        for (int c = 0; c < kCh; ++c) channelPanel (c);
        masterPanel();
    }

    int panelState (const juce::String& key) const override
    {
        if (key == "@solo") return soloLit.load() ? 1 : 0;
        return DeskPanel::panelState (key);
    }

    void prepare (double s) override { sampleRate = s; reset(); }
    void reset() override
    {
        for (auto& s : ch) { s.eq.reset(); s.g = 0.0f; }
        resetMeters();
    }

    void process (int n) override
    {
        bool anySolo = false;
        for (auto& s : ch) { anySolo = anySolo || on (s.solo); update (s); }
        soloLit.store (anySolo);

        const float smooth = smoothPerSample(), fall = fallPerSample();
        const bool talk = on (pTalk);

        for (int i = 0; i < n; ++i)
        {
            float bus[kSub] {}, aux[kAux] {}, mixL = 0, mixR = 0, bL = 0, bR = 0, soloL = 0, soloR = 0;

            for (int c = 0; c < kCh; ++c)
            {
                auto& s = ch[c];
                const float mic = sig (s.in, i) * s.trimGain, tape = sig (s.tape, i);
                const bool flip = on (s.flip);
                const float pre = flip ? tape : mic, other = flip ? mic : tape;
                out (s.send)[i] = headroom (pre);
                float x = sig (s.ret, i, pre);

                const bool eqIn = on (s.eqIn), split = on (s.split);
                if (on (s.lowCut)) x = s.eq.lowCut (x, sampleRate);
                if (eqIn) x = s.eq.channel (x, split);

                const bool audible = ! on (s.mute);
                s.g += ((audible ? faderGain (p (s.fader)) : 0.0f) - s.g) * smooth;
                const float y = x * s.g;
                out (s.direct)[i] = headroom (y);

                // Mix-B: eigener Weg je Kanal, wahlweise mit den Kuhschwaenzen des EQ
                float b = on (s.bSource) ? x : other;
                if (eqIn && split) b = s.eq.mixB (b);
                const float bv = audible ? b * sendGain (p (s.bLevel)) : 0.0f;
                const float bp = p (s.bPan) * kPi * 0.5f;
                bL += bv * std::cos (bp);
                bR += bv * std::sin (bp);

                const float src = on (s.auxPre) ? x : y;
                aux[0] += src * sendGain (p (s.aux[0]));
                aux[1] += src * sendGain (p (s.aux[1]));
                const float src34 = on (s.auxSource) ? bv : src;
                const int first = on (s.shift) ? 4 : 2;
                aux[first] += src34 * sendGain (p (s.aux[2]));
                aux[first + 1] += src34 * sendGain (p (s.aux[3]));

                const float a = p (s.pan) * kPi * 0.5f, l = y * std::cos (a), r = y * std::sin (a);
                for (int g = 0; g < kSub / 2; ++g)
                    if (on (s.route[g])) { bus[2 * g] += l; bus[2 * g + 1] += r; }
                if (on (s.route[4])) { mixL += l; mixR += r; }
                if (on (s.solo)) { soloL += l; soloR += r; }

                measure (c, pre, fall);
            }

            const float tb = talk ? sig (iTalk, i) * sendGain (p (pTalkLvl)) : 0.0f;
            if (on (pTbSub)) for (auto& v : bus) v += tb;
            if (on (pTbMix)) { mixL += tb; mixR += tb; }
            if (on (pTbAux)) { aux[0] += tb; aux[1] += tb; }

            for (int k_ = 0; k_ < kAux; ++k_)
            {
                out (oAux[k_])[i] = headroom (aux[k_] * sendGain (p (pAux[k_])));
                const float rl = sig (iRetL[k_], i), rr = sig (iRetR[k_], i, rl), g = sendGain (p (pRet[k_]));
                if (on (pRetB[k_])) { bL += rl * g; bR += rr * g; }
                else                { mixL += rl * g; mixR += rr * g; }
            }

            for (int b = 0; b < kSub; ++b)
            {
                auto& s = sub[b];
                out (s.send)[i] = headroom (bus[b]);
                const float v = sig (s.ret, i, bus[b]) * faderGain (p (s.fader));
                out (s.out)[i] = headroom (v);
                if (on (s.assign))
                {
                    const float a = p (s.pan) * kPi * 0.5f;
                    mixL += v * std::cos (a);
                    mixR += v * std::sin (a);
                }
                measure (kCh + b, v, fall);
            }

            const float bg = faderGain (p (pMixB));
            bL *= bg; bR *= bg;
            out (oMixB[0])[i] = headroom (bL);
            out (oMixB[1])[i] = headroom (bR);
            if (on (pMixBToMain)) { mixL += bL; mixR += bR; }

            out (oIns[0])[i] = headroom (mixL);
            out (oIns[1])[i] = headroom (mixR);
            const float mg = faderGain (p (pMain));
            const float ml = sig (iIns[0], i, mixL) * mg, mr = sig (iIns[1], i, mixR) * mg;
            out (oMain[0])[i] = headroom (ml);
            out (oMain[1])[i] = headroom (mr);
            measure (kCh + kSub, ml, fall);
            measure (kCh + kSub + 1, mr, fall);

            // Abhoere: Quellen addieren sich; Solo ersetzt sie
            float cl = 0.0f, cr = 0.0f;
            if (on (pSrcMain)) { cl += ml; cr += mr; }
            if (on (pSrcB)) { cl += bL; cr += bR; }
            if (on (pSrcTape)) { const float t = sig (i2tr[0], i); cl += t; cr += sig (i2tr[1], i, t); }
            if (anySolo) { const float g = sendGain (p (pSoloLvl)); cl = soloL * g; cr = soloR * g; }
            if (on (pMono)) cl = cr = 0.5f * (cl + cr);
            const float duck = (on (pDim) || talk) ? 0.1f : 1.0f;
            const float room = sendGain (p (pRoom)) * duck, studio = sendGain (p (pStudio)) * duck, phones = sendGain (p (pPhones));
            out (oRoom[0])[i] = headroom (cl * room);
            out (oRoom[1])[i] = headroom (cr * room);
            out (oStudio[0])[i] = headroom (cl * studio);
            out (oStudio[1])[i] = headroom (cr * studio);
            out (oPhones[0])[i] = headroom (cl * phones);
            out (oPhones[1])[i] = headroom (cr * phones);
        }
        publishMeters();
    }

private:
    static constexpr int kMeters = kCh + kSub + 2;
    struct Strip
    {
        int in, tape, send, ret, direct, trim, flip, aux[4], auxPre, shift, auxSource, hiG, hmG, hmF, hmW, lmG, lmF, loG,
            lowCut, eqIn, split, bLevel, bPan, bSource, pan, mute, solo, route[5], fader;
        ChannelEq eq;
        float g = 0, trimGain = 1;
    };
    struct Sub { int send, ret, out, pan, assign, fader; };

    void update (Strip& s)
    {
        s.trimGain = db2lin (p (s.trim) * 60.0f - 20.0f);
        s.eq.set (p (s.hiG), p (s.hmG), p (s.hmF), p (s.hmW), p (s.lmG), p (s.lmF), p (s.loG), sampleRate);
    }

    // ------------------------------------------------------------------ Frontplatte
    void channelPanel (int c)
    {
        auto& s = ch[c];
        const float x = kCw * ((float) c + 0.5f), l = x - 28.0f, r = x + 28.0f;
        const juce::String num (c + 1), n = "Ch " + num + " ";
        const auto id = [&num] (const char* stem) { return juce::String (stem) + num; };
        line (x + kCw * 0.5f, 8, x + kCw * 0.5f, 752);
        tint (x, 12, ("CH " + num).toRawUTF8(), 5, c % 8 < 4 ? kOr : kBl);

        s.in = jackI (id ("in"), n + "Mic/Line In", "MIC/LINE", l, 46);
        s.tape = jackI (id ("tape"), n + "Tape In", "TAPE", r, 46);
        s.send = jackO (id ("send"), n + "Insert Send", "SEND", l, 92);
        s.ret = jackI (id ("ret"), n + "Insert Return", "RTN", r, 92);
        s.trim = small (id ("trim"), n + "Trim", "TRIM", 1.0f / 3.0f, l, 134, kRd, 28.0f);
        s.flip = key_ (id ("flip"), n + "Flip (Tape)", "FLIP", r, 134, kWht);
        s.aux[0] = small (id ("auxa"), n + "Aux 1", "AUX 1", 0.0f, l, 172, kBl);
        s.aux[1] = small (id ("auxb"), n + "Aux 2", "AUX 2", 0.0f, r, 172, kBl);
        s.aux[2] = small (id ("auxc"), n + "Aux 3/5", "AUX 3/5", 0.0f, l, 208, kGn);
        s.aux[3] = small (id ("auxd"), n + "Aux 4/6", "AUX 4/6", 0.0f, r, 208, kGn);
        s.auxPre = key_ (id ("pre"), n + "Aux Pre-Fader", "PRE", x - 36, 241, kWht);
        s.shift = key_ (id ("shift"), n + "Aux Shift 5/6", "SHIFT", x, 241, kWht);
        s.auxSource = key_ (id ("asrc"), n + "Aux 3-6 from Mix-B", "SRC B", x + 36, 241, kWht);
        s.hiG = small (id ("hi"), n + "EQ High 12k", "HI 12K", 0.5f, l, 274, kWht);
        s.lowCut = key_ (id ("lowcut"), n + "Low Cut 75 Hz", "CUT 75", r, 274, kOr);
        s.hmG = small (id ("hmg"), n + "EQ Hi Mid Gain", "HI MID", 0.5f, l, 310, kWht);
        s.hmF = small (id ("hmf"), n + "EQ Hi Mid Freq", "FREQ", 0.42f, r, 310, kSil);
        s.hmW = small (id ("hmw"), n + "EQ Hi Mid Bandwidth", "WIDTH", 0.7f, l, 346, kSil);
        s.lmG = small (id ("lmg"), n + "EQ Lo Mid Gain", "LO MID", 0.5f, r, 346, kWht);
        s.lmF = small (id ("lmf"), n + "EQ Lo Mid Freq", "FREQ", 0.5f, l, 382, kSil);
        s.loG = small (id ("lo"), n + "EQ Low 80 Hz", "LO 80", 0.5f, r, 382, kWht);
        s.eqIn = key_ (id ("eqin"), n + "EQ In", "EQ IN", x - 36, 417, kGn, true);
        s.split = key_ (id ("split"), n + "Split EQ (Hi/Lo to Mix-B)", "SPLIT", x, 417, kWht);
        s.bSource = key_ (id ("bsrc"), n + "Mix-B Source Channel", "B=CH", x + 36, 417, kWht);
        s.bLevel = small (id ("mixb"), n + "Mix-B Level", "MIX-B", 0.0f, l, 451, kRd);
        s.bPan = small (id ("mixbpan"), n + "Mix-B Pan", "B PAN", 0.5f, r, 451, kBlk);
        s.pan = small (id ("pan"), n + "Pan", "PAN", 0.5f, x, 488, kWht, 28.0f);
        s.mute = key_ (id ("mute"), n + "Mute", "MUTE", x - 30, 525, kRd);
        s.solo = key_ (id ("solo"), n + "Solo", "SOLO", x + 30, 525, kYl);
        s.fader = fader (id ("fader").toRawUTF8(), (n + "Fader").toRawUTF8(), 0.75f, x - 30, 556, 700, kWht);
        static const char* routeName[5] = { "1-2", "3-4", "5-6", "7-8", "L-R" };
        for (int g = 0; g < 5; ++g)
            s.route[g] = key_ (id (("to" + juce::String (g) + "_").toRawUTF8()), n + "Assign " + routeName[g], routeName[g],
                               x + 32, 566.0f + 30.0f * (float) g, g == 4 ? kRd : kSil, g == 4);
        meter (c, x + 2, 570, 22);
        s.direct = jackO (id ("direct"), n + "Direct Out", "DIRECT", x - 28, 736);
    }

    void masterPanel()
    {
        // Subgruppen
        tint (kMx + 320, 12, "SUBGRUPPEN", 6, kWht);
        for (int b = 0; b < kSub; ++b)
        {
            auto& s = sub[b];
            const float x = kMx + 40.0f + 80.0f * (float) b;
            const juce::String num (b + 1), n = "Sub " + num + " ";
            tint (x, 34, ("SUB " + num).toRawUTF8(), 4, kGn);
            s.send = jackO ("sub_send" + num, n + "Insert Send", "SEND", x, 72);
            s.ret = jackI ("sub_ret" + num, n + "Insert Return", "RTN", x, 122);
            s.pan = small ("sub_pan" + num, n + "Pan", "PAN", b % 2 == 0 ? 0.0f : 1.0f, x, 330, kBlk, 32.0f);
            s.assign = key_ ("sub_lr" + num, n + "to L-R", "L-R", x, 376, kRd, true);
            s.fader = fader (("sub_fader" + num).toRawUTF8(), (n + "Fader").toRawUTF8(), 0.75f, x - 14, 420, 690, kGn);
            meter (kCh + b, x + 22, 470, 30);
            s.out = jackO ("sub_out" + num, n + "Out", "OUT", x, 736);
        }
        line (kMx + 648, 8, kMx + 648, 752);

        // Aux-Summen und Stereo-Returns
        const float ax = kMx + 660.0f;
        tint (ax + 190, 12, "AUX SEND / RETURN", 6, kWht);
        for (int a_ = 0; a_ < kAux; ++a_)
        {
            const float y = 62.0f + 112.0f * (float) a_;
            const juce::String num (a_ + 1);
            pAux[a_] = small ("auxm" + num, "Aux " + num + " Master", ("AUX " + num).toRawUTF8(), 0.7f, ax + 30, y, kBl, 40.0f);
            oAux[a_] = jackO ("aux" + num + "send", "Aux " + num + " Send", "SEND", ax + 90, y);
            iRetL[a_] = jackI ("ret" + num + "l", "Return " + num + " L", "RET L", ax + 150, y);
            iRetR[a_] = jackI ("ret" + num + "r", "Return " + num + " R", "RET R", ax + 210, y);
            pRet[a_] = small ("ret" + num + "lvl", "Return " + num + " Level", "RETURN", 0.7f, ax + 280, y, kWht, 40.0f);
            pRetB[a_] = key_ ("ret" + num + "b", "Return " + num + " to Mix-B", "MIX-B", ax + 340, y, kRd);
        }
        line (kMx + 1040, 8, kMx + 1040, 752);

        // Mix-B, Talkback, Abhoere, Summe
        const float m = kMx + 1080.0f;
        tint (m + 120, 12, "MASTER", 6, kWht);
        oMixB[0] = jackO ("mixbl", "Mix-B Out L", "MIX-B L", m, 52);
        oMixB[1] = jackO ("mixbr", "Mix-B Out R", "R", m + 60, 52);
        pMixB = small ("mixbmaster", "Mix-B Master", "MIX-B", 0.75f, m + 130, 52, kRd, 40.0f);
        pMixBToMain = key_ ("mixbtomain", "Mix-B to L-R", "TO L-R", m + 200, 52, kRd);

        iTalk = jackI ("talk", "Talkback Mic", "TB MIC", m, 108);
        pTalkLvl = small ("talklvl", "Talkback Level", "TB LEVEL", 0.7f, m + 60, 108, kBlk, 36.0f);
        pTalk = key_ ("talkon", "Talkback", "TALK", m + 115, 108, kYl);
        pTbSub = key_ ("tbsub", "Talkback to Subs", "SUBS", m + 160, 108, kSil);
        pTbMix = key_ ("tbmix", "Talkback to L-R", "L-R", m + 200, 108, kSil);
        pTbAux = key_ ("tbaux", "Talkback to Aux 1-2", "AUX 1-2", m + 240, 108, kSil);

        i2tr[0] = jackI ("tapel", "2-Track L", "2TR L", m, 166);
        i2tr[1] = jackI ("taper", "2-Track R", "R", m + 60, 166);
        pSrcMain = key_ ("src_main", "Monitor L-R", "L-R", m + 120, 166, kSil, true);
        pSrcB = key_ ("src_mixb", "Monitor Mix-B", "MIX-B", m + 170, 166, kSil);
        pSrcTape = key_ ("src_2tr", "Monitor 2-Track", "2TR", m + 220, 166, kSil);

        pRoom = small ("room", "Control Room Level", "CONTROL R", 0.7f, m + 20, 232, kBlk, 46.0f);
        pStudio = small ("studio", "Studio Level", "STUDIO", 0.5f, m + 90, 232, kBlk, 46.0f);
        pPhones = small ("phones", "Phones Level", "PHONES", 0.5f, m + 160, 232, kBlk, 46.0f);
        pSoloLvl = small ("sololvl", "Solo Level", "SOLO LVL", 0.7f, m + 230, 232, kYl, 40.0f);
        pMono = key_ ("mono", "Mono", "MONO", m + 20, 286, kWht);
        pDim = key_ ("dim", "Dim", "DIM", m + 90, 286, kOr);
        led (m + 230, 286, 22, kRd, "@solo", 1); text (m + 230, 308, "RUDE SOLO", 3);

        oRoom[0] = jackO ("monl", "Control Room L", "CR L", m, 344);
        oRoom[1] = jackO ("monr", "Control Room R", "R", m + 50, 344);
        oStudio[0] = jackO ("studiol", "Studio L", "STUDIO L", m + 110, 344);
        oStudio[1] = jackO ("studior", "Studio R", "R", m + 160, 344);
        oPhones[0] = jackO ("phonesl", "Phones L", "PH L", m + 210, 344);
        oPhones[1] = jackO ("phonesr", "Phones R", "R", m + 250, 344);

        pMain = fader ("main", "Main Fader", 0.75f, m + 40, 420, 690, kRd); text (m + 40, 708, "L-R MASTER", 4);
        meter (kCh + kSub, m + 100, 470, 30); meter (kCh + kSub + 1, m + 130, 470, 30);
        text (m + 100, 615, "L", 3); text (m + 130, 615, "R", 3);
        oIns[0] = jackO ("mixsendl", "Mix Insert Send L", "SND L", m + 180, 440);
        oIns[1] = jackO ("mixsendr", "Mix Insert Send R", "SND R", m + 240, 440);
        iIns[0] = jackI ("mixretl", "Mix Insert Return L", "RTN L", m + 180, 500);
        iIns[1] = jackI ("mixretr", "Mix Insert Return R", "RTN R", m + 240, 500);
        oMain[0] = jackO ("outl", "Main Out L", "OUT L", m + 180, 720);
        oMain[1] = jackO ("outr", "Main Out R", "OUT R", m + 240, 720);
    }

    Strip ch[kCh];
    Sub sub[kSub];
    int oAux[kAux], pAux[kAux], iRetL[kAux], iRetR[kAux], pRet[kAux], pRetB[kAux];
    int oMixB[2], pMixB, pMixBToMain, iTalk, pTalkLvl, pTalk, pTbSub, pTbMix, pTbAux, i2tr[2], pSrcMain, pSrcB, pSrcTape;
    int pRoom, pStudio, pPhones, pSoloLvl, pMono, pDim, oRoom[2], oStudio[2], oPhones[2], pMain, oIns[2], iIns[2], oMain[2];
    std::atomic<bool> soloLit { false };
};

// ================================================================ Das Pult in Einzelteilen
/*  Kanalzug, Subgruppen, Aux-Sektion und Master lassen sich als Kette stecken: die Summen
    jedes Moduls (L-R, Mix-B, Solo, Aux, Busse) gehen in die Ketten-Eingaenge des naechsten. */
struct ChainPort { const char* id; const char* label; };
const ChainPort kPorts[13] = {
    { "l", "L" }, { "r", "R" }, { "sl", "SOLO L" }, { "sr", "SOLO R" }, { "sg", "SOLO ON" }, { "bl", "B L" }, { "br", "B R" },
    { "a1", "AUX 1" }, { "a2", "AUX 2" }, { "a3", "AUX 3" }, { "a4", "AUX 4" }, { "a5", "AUX 5" }, { "a6", "AUX 6" } };
constexpr int kBusPorts = 21;   // L, R, Solo L/R/aktiv, Mix-B L/R, Aux 1-6, Bus 1-8
enum { cL = 0, cR, cSL, cSR, cSG, cBL, cBR, cA1, cG1 = cA1 + kAux };

inline juce::String portId (int i) { return i < cG1 ? juce::String (kPorts[i].id) : "g" + juce::String (i - cG1 + 1); }
inline juce::String portName (int i) { return i < cG1 ? juce::String (kPorts[i].label) : "BUS " + juce::String (i - cG1 + 1); }

/** Kompletter Kanalzug mit Ketten-Ein- und -Ausgaengen. */
class DeskStrip : public DeskPanel
{
public:
    DeskStrip() : DeskPanel ("x_ds_strip", 420, 1)
    {
        tint (60, 12, "KETTE IN", 5, kSil);
        tint (360, 12, "KETTE OUT", 5, kSil);
        line (120, 8, 120, 752);
        line (300, 8, 300, 752);
        for (int i = 0; i < kBusPorts; ++i)
        {
            const float x = 32.0f + 56.0f * (float) (i / 11), y = 52.0f + 66.0f * (float) (i % 11);
            in_[i] = jackI ("c_" + portId (i), "Chain In " + portName (i), portName (i).toRawUTF8(), x, y);
            out_[i] = jackO (portId (i), "Chain Out " + portName (i), portName (i).toRawUTF8(), x + 300.0f, y);
        }
        const float x = 210, l = x - 30, r = x + 30;
        tint (x, 12, "KANAL", 5, kOr);
        iIn = jackI ("in", "Mic/Line In", "MIC/LINE", l, 46);
        iTape = jackI ("tape", "Tape In", "TAPE", r, 46);
        oSend = jackO ("send", "Insert Send", "SEND", l, 92);
        iRet = jackI ("ret", "Insert Return", "RTN", r, 92);
        trim = small ("trim", "Trim", "TRIM", 1.0f / 3.0f, l, 134, kRd, 28.0f);
        flip = key_ ("flip", "Flip (Tape)", "FLIP", r, 134, kWht);
        aux[0] = small ("auxa", "Aux 1", "AUX 1", 0.0f, l, 172, kBl);
        aux[1] = small ("auxb", "Aux 2", "AUX 2", 0.0f, r, 172, kBl);
        aux[2] = small ("auxc", "Aux 3/5", "AUX 3/5", 0.0f, l, 208, kGn);
        aux[3] = small ("auxd", "Aux 4/6", "AUX 4/6", 0.0f, r, 208, kGn);
        auxPre = key_ ("pre", "Aux Pre-Fader", "PRE", x - 36, 241, kWht);
        shift = key_ ("shift", "Aux Shift 5/6", "SHIFT", x, 241, kWht);
        auxSource = key_ ("asrc", "Aux 3-6 from Mix-B", "SRC B", x + 36, 241, kWht);
        hiG = small ("hi", "EQ High 12k", "HI 12K", 0.5f, l, 274, kWht);
        lowCut = key_ ("lowcut", "Low Cut 75 Hz", "CUT 75", r, 274, kOr);
        hmG = small ("hmg", "EQ Hi Mid Gain", "HI MID", 0.5f, l, 310, kWht);
        hmF = small ("hmf", "EQ Hi Mid Freq", "FREQ", 0.42f, r, 310, kSil);
        hmW = small ("hmw", "EQ Hi Mid Bandwidth", "WIDTH", 0.7f, l, 346, kSil);
        lmG = small ("lmg", "EQ Lo Mid Gain", "LO MID", 0.5f, r, 346, kWht);
        lmF = small ("lmf", "EQ Lo Mid Freq", "FREQ", 0.5f, l, 382, kSil);
        loG = small ("lo", "EQ Low 80 Hz", "LO 80", 0.5f, r, 382, kWht);
        eqIn = key_ ("eqin", "EQ In", "EQ IN", x - 36, 417, kGn, true);
        split = key_ ("split", "Split EQ (Hi/Lo to Mix-B)", "SPLIT", x, 417, kWht);
        bSource = key_ ("bsrc", "Mix-B Source Channel", "B=CH", x + 36, 417, kWht);
        bLevel = small ("mixb", "Mix-B Level", "MIX-B", 0.0f, l, 451, kRd);
        bPan = small ("mixbpan", "Mix-B Pan", "B PAN", 0.5f, r, 451, kBlk);
        pan = small ("pan", "Pan", "PAN", 0.5f, x, 488, kWht, 28.0f);
        mute = key_ ("mute", "Mute", "MUTE", l, 525, kRd);
        solo = key_ ("solo", "Solo", "SOLO", r, 525, kYl);
        level_ = fader ("fader", "Fader", 0.75f, x - 30, 556, 700, kWht);
        static const char* routeName[5] = { "1-2", "3-4", "5-6", "7-8", "L-R" };
        for (int g = 0; g < 5; ++g)
            route[g] = key_ ("to" + juce::String (g), "Assign " + juce::String (routeName[g]), routeName[g],
                             x + 32, 566.0f + 30.0f * (float) g, g == 4 ? kRd : kSil, g == 4);
        meter (0, x + 2, 570, 22);
        oDirect = jackO ("direct", "Direct Out", "DIRECT", x - 28, 736);
    }

    void prepare (double s) override { sampleRate = s; reset(); }
    void reset() override { eq.reset(); g = 0.0f; resetMeters(); }

    void process (int n) override
    {
        const float trimGain = db2lin (p (trim) * 60.0f - 20.0f);
        eq.set (p (hiG), p (hmG), p (hmF), p (hmW), p (lmG), p (lmF), p (loG), sampleRate);
        const float smooth = smoothPerSample(), fall = fallPerSample();
        const bool soloOn = on (solo);
        for (int i = 0; i < n; ++i)
        {
            float bus[kBusPorts];
            for (int b = 0; b < kBusPorts; ++b) bus[b] = sig (in_[b], i);

            const float mic = sig (iIn, i) * trimGain, tape = sig (iTape, i);
            const bool flipped = on (flip);
            const float pre = flipped ? tape : mic, other = flipped ? mic : tape;
            out (oSend)[i] = headroom (pre);
            float x = sig (iRet, i, pre);
            if (on (lowCut)) x = eq.lowCut (x, sampleRate);
            if (on (eqIn)) x = eq.channel (x, on (split));

            const bool audible = ! on (mute);
            g += ((audible ? faderGain (p (level_)) : 0.0f) - g) * smooth;
            const float y = x * g;
            out (oDirect)[i] = headroom (y);

            float b = on (bSource) ? x : other;
            if (on (eqIn) && on (split)) b = eq.mixB (b);
            const float bv = audible ? b * sendGain (p (bLevel)) : 0.0f;
            const float bp = p (bPan) * kPi * 0.5f;
            bus[cBL] += bv * std::cos (bp);
            bus[cBR] += bv * std::sin (bp);

            const float src = on (auxPre) ? x : y;
            bus[cA1] += src * sendGain (p (aux[0]));
            bus[cA1 + 1] += src * sendGain (p (aux[1]));
            const float src34 = on (auxSource) ? bv : src;
            const int first = cA1 + (on (shift) ? 4 : 2);
            bus[first] += src34 * sendGain (p (aux[2]));
            bus[first + 1] += src34 * sendGain (p (aux[3]));

            const float a = p (pan) * kPi * 0.5f, l = y * std::cos (a), r = y * std::sin (a);
            for (int k_ = 0; k_ < kSub / 2; ++k_)
                if (on (route[k_])) { bus[cG1 + 2 * k_] += l; bus[cG1 + 2 * k_ + 1] += r; }
            if (on (route[4])) { bus[cL] += l; bus[cR] += r; }
            if (soloOn) { bus[cSL] += l; bus[cSR] += r; bus[cSG] = 1.0f; }

            for (int k_ = 0; k_ < kBusPorts; ++k_) out (out_[k_])[i] = headroom (bus[k_]);
            measure (0, pre, fall);
        }
        publishMeters();
    }

private:
    ChannelEq eq;
    float g = 0.0f;
    int in_[kBusPorts], out_[kBusPorts];
    int iIn, iTape, oSend, iRet, oDirect, trim, flip, aux[4], auxPre, shift, auxSource, hiG, hmG, hmF, hmW, lmG, lmF, loG,
        lowCut, eqIn, split, bLevel, bPan, bSource, pan, mute, solo, route[5], level_;
};

/** Die 8 Subgruppen. */
class DeskSubs : public DeskPanel
{
public:
    DeskSubs() : DeskPanel ("x_ds_subs", 760, kSub)
    {
        tint (340, 12, "SUBGRUPPEN", 6, kWht);
        for (int b = 0; b < kSub; ++b)
        {
            auto& s = sub[b];
            const float x = 40.0f + 80.0f * (float) b;
            const juce::String num (b + 1), n = "Sub " + num + " ";
            tint (x, 34, ("SUB " + num).toRawUTF8(), 4, kGn);
            s.in = jackI ("bus" + num, n + "Bus In", "BUS IN", x, 74);
            s.send = jackO ("send" + num, n + "Insert Send", "SEND", x, 130);
            s.ret = jackI ("ret" + num, n + "Insert Return", "RTN", x, 186);
            s.pan = small ("pan" + num, n + "Pan", "PAN", b % 2 == 0 ? 0.0f : 1.0f, x, 330, kBlk, 32.0f);
            s.assign = key_ ("lr" + num, n + "to L-R", "L-R", x, 376, kRd, true);
            s.fader = fader (("fader" + num).toRawUTF8(), (n + "Fader").toRawUTF8(), 0.75f, x - 14, 420, 690, kGn);
            meter (b, x + 22, 470, 30);
            s.out = jackO ("out" + num, n + "Out", "OUT", x, 736);
        }
        line (652, 8, 652, 752);
        iL = jackI ("l", "Chain In L", "IN L", 706, 90);
        iR = jackI ("r", "Chain In R", "IN R", 706, 160);
        oL = jackO ("outl", "Out L", "OUT L", 706, 660);
        oR = jackO ("outr", "Out R", "OUT R", 706, 730);
    }

    void prepare (double s) override { sampleRate = s; reset(); }
    void reset() override { resetMeters(); }

    void process (int n) override
    {
        const float fall = fallPerSample();
        for (int i = 0; i < n; ++i)
        {
            float l = sig (iL, i), r = sig (iR, i);
            for (int b = 0; b < kSub; ++b)
            {
                auto& s = sub[b];
                const float bus = sig (s.in, i);
                out (s.send)[i] = headroom (bus);
                const float v = sig (s.ret, i, bus) * faderGain (p (s.fader));
                out (s.out)[i] = headroom (v);
                if (on (s.assign))
                {
                    const float a = p (s.pan) * kPi * 0.5f;
                    l += v * std::cos (a);
                    r += v * std::sin (a);
                }
                measure (b, v, fall);
            }
            out (oL)[i] = headroom (l);
            out (oR)[i] = headroom (r);
        }
        publishMeters();
    }

private:
    struct Sub { int in, send, ret, out, pan, assign, fader; } sub[kSub];
    int iL, iR, oL, oR;
};

/** Aux-Summen und 6 Stereo-Returns. */
class DeskAux : public DeskPanel
{
public:
    DeskAux() : DeskPanel ("x_ds_aux", 520, 1)
    {
        tint (200, 12, "AUX SEND / RETURN", 6, kWht);
        for (int a_ = 0; a_ < kAux; ++a_)
        {
            const float y = 62.0f + 100.0f * (float) a_;
            const juce::String num (a_ + 1);
            iAux[a_] = jackI ("aux" + num, "Aux " + num + " In", ("BUS " + num).toRawUTF8(), 30, y);
            master[a_] = small ("auxm" + num, "Aux " + num + " Master", ("AUX " + num).toRawUTF8(), 0.7f, 90, y, kBl, 40.0f);
            oAux[a_] = jackO ("send" + num, "Aux " + num + " Send", "SEND", 150, y);
            retL[a_] = jackI ("ret" + num + "l", "Return " + num + " L", "RET L", 220, y);
            retR[a_] = jackI ("ret" + num + "r", "Return " + num + " R", "RET R", 280, y);
            ret[a_] = small ("ret" + num + "lvl", "Return " + num + " Level", "RETURN", 0.7f, 350, y, kWht, 40.0f);
            toB[a_] = key_ ("ret" + num + "b", "Return " + num + " to Mix-B", "MIX-B", 410, y, kRd);
        }
        line (445, 8, 445, 752);
        iL = jackI ("l", "Chain In L", "IN L", 482, 62);
        iR = jackI ("r", "Chain In R", "IN R", 482, 132);
        iBL = jackI ("bl", "Chain In Mix-B L", "B IN L", 482, 202);
        iBR = jackI ("br", "Chain In Mix-B R", "B IN R", 482, 272);
        oL = jackO ("outl", "Out L", "OUT L", 482, 520);
        oR = jackO ("outr", "Out R", "OUT R", 482, 590);
        oBL = jackO ("outbl", "Out Mix-B L", "B OUT L", 482, 660);
        oBR = jackO ("outbr", "Out Mix-B R", "B OUT R", 482, 730);
    }

    void process (int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            float l = sig (iL, i), r = sig (iR, i), bl = sig (iBL, i), br = sig (iBR, i);
            for (int k_ = 0; k_ < kAux; ++k_)
            {
                out (oAux[k_])[i] = headroom (sig (iAux[k_], i) * sendGain (p (master[k_])));
                const float a = sig (retL[k_], i), b = sig (retR[k_], i, a), g = sendGain (p (ret[k_]));
                if (on (toB[k_])) { bl += a * g; br += b * g; }
                else              { l += a * g;  r += b * g; }
            }
            out (oL)[i] = headroom (l);
            out (oR)[i] = headroom (r);
            out (oBL)[i] = headroom (bl);
            out (oBR)[i] = headroom (br);
        }
    }

private:
    int iAux[kAux], oAux[kAux], master[kAux], retL[kAux], retR[kAux], ret[kAux], toB[kAux];
    int iL, iR, iBL, iBR, oL, oR, oBL, oBR;
};

/** Summe, Mix-B-Master, Talkback und Abhoere. */
class DeskMaster : public DeskPanel
{
public:
    DeskMaster() : DeskPanel ("x_ds_master", 400, 2)
    {
        tint (230, 12, "MASTER", 6, kWht);
        line (62, 8, 62, 752);
        static const ChainPort ins[7] = { { "l", "IN L" }, { "r", "IN R" }, { "bl", "B IN L" }, { "br", "B IN R" },
                                          { "sl", "SOLO L" }, { "sr", "SOLO R" }, { "sg", "SOLO ON" } };
        for (int c = 0; c < 7; ++c)
            chain[c] = jackI (ins[c].id, "Chain In " + juce::String (ins[c].label), ins[c].label, 30, 62.0f + 70.0f * (float) c);

        const float m = 100.0f;
        oB[0] = jackO ("mixbl", "Mix-B Out L", "MIX-B L", m, 52);
        oB[1] = jackO ("mixbr", "Mix-B Out R", "R", m + 60, 52);
        pB = small ("mixbmaster", "Mix-B Master", "MIX-B", 0.75f, m + 130, 52, kRd, 40.0f);
        pBToMain = key_ ("mixbtomain", "Mix-B to L-R", "TO L-R", m + 200, 52, kRd);
        iTalk = jackI ("talk", "Talkback Mic", "TB MIC", m, 108);
        pTalkLvl = small ("talklvl", "Talkback Level", "TB LEVEL", 0.7f, m + 60, 108, kBlk, 36.0f);
        pTalk = key_ ("talkon", "Talkback", "TALK", m + 120, 108, kYl);
        i2tr[0] = jackI ("tapel", "2-Track L", "2TR L", m, 166);
        i2tr[1] = jackI ("taper", "2-Track R", "R", m + 60, 166);
        pSrc[0] = key_ ("src_main", "Monitor L-R", "L-R", m + 120, 166, kSil, true);
        pSrc[1] = key_ ("src_mixb", "Monitor Mix-B", "MIX-B", m + 170, 166, kSil);
        pSrc[2] = key_ ("src_2tr", "Monitor 2-Track", "2TR", m + 220, 166, kSil);
        pRoom = small ("room", "Control Room Level", "CONTROL R", 0.7f, m + 20, 232, kBlk, 46.0f);
        pStudio = small ("studio", "Studio Level", "STUDIO", 0.5f, m + 90, 232, kBlk, 46.0f);
        pPhones = small ("phones", "Phones Level", "PHONES", 0.5f, m + 160, 232, kBlk, 46.0f);
        pSolo = small ("sololvl", "Solo Level", "SOLO LVL", 0.7f, m + 230, 232, kYl, 40.0f);
        pMono = key_ ("mono", "Mono", "MONO", m + 20, 286, kWht);
        pDim = key_ ("dim", "Dim", "DIM", m + 90, 286, kOr);
        oRoom[0] = jackO ("monl", "Control Room L", "CR L", m, 344);
        oRoom[1] = jackO ("monr", "Control Room R", "R", m + 50, 344);
        oStudio[0] = jackO ("studiol", "Studio L", "STUDIO L", m + 110, 344);
        oStudio[1] = jackO ("studior", "Studio R", "R", m + 160, 344);
        oPhones[0] = jackO ("phonesl", "Phones L", "PH L", m + 210, 344);
        oPhones[1] = jackO ("phonesr", "Phones R", "R", m + 260, 344);
        pMain = fader ("main", "Main Fader", 0.75f, m + 40, 420, 690, kRd); text (m + 40, 708, "L-R MASTER", 4);
        meter (0, m + 100, 470, 30); meter (1, m + 130, 470, 30);
        oIns[0] = jackO ("mixsendl", "Mix Insert Send L", "SND L", m + 180, 440);
        oIns[1] = jackO ("mixsendr", "Mix Insert Send R", "SND R", m + 240, 440);
        iIns[0] = jackI ("mixretl", "Mix Insert Return L", "RTN L", m + 180, 500);
        iIns[1] = jackI ("mixretr", "Mix Insert Return R", "RTN R", m + 240, 500);
        oMain[0] = jackO ("outl", "Main Out L", "OUT L", m + 180, 720);
        oMain[1] = jackO ("outr", "Main Out R", "OUT R", m + 240, 720);
    }

    void prepare (double s) override { sampleRate = s; reset(); }
    void reset() override { resetMeters(); }

    void process (int n) override
    {
        const float fall = fallPerSample();
        const bool talk = on (pTalk);
        for (int i = 0; i < n; ++i)
        {
            const float bg = faderGain (p (pB));
            const float bl = sig (chain[2], i) * bg, br = sig (chain[3], i) * bg;
            out (oB[0])[i] = headroom (bl);
            out (oB[1])[i] = headroom (br);
            float l = sig (chain[0], i), r = sig (chain[1], i);
            if (on (pBToMain)) { l += bl; r += br; }
            const float tb = talk ? sig (iTalk, i) * sendGain (p (pTalkLvl)) : 0.0f;
            l += tb; r += tb;
            out (oIns[0])[i] = headroom (l);
            out (oIns[1])[i] = headroom (r);
            const float mg = faderGain (p (pMain));
            const float ml = sig (iIns[0], i, l) * mg, mr = sig (iIns[1], i, r) * mg;
            out (oMain[0])[i] = headroom (ml);
            out (oMain[1])[i] = headroom (mr);
            measure (0, ml, fall);
            measure (1, mr, fall);

            float cl = 0.0f, cr = 0.0f;
            if (on (pSrc[0])) { cl += ml; cr += mr; }
            if (on (pSrc[1])) { cl += bl; cr += br; }
            if (on (pSrc[2])) { const float t = sig (i2tr[0], i); cl += t; cr += sig (i2tr[1], i, t); }
            if (sig (chain[6], i) > 0.5f)
            {
                const float g = sendGain (p (pSolo));
                cl = sig (chain[4], i) * g;
                cr = sig (chain[5], i) * g;
            }
            if (on (pMono)) cl = cr = 0.5f * (cl + cr);
            const float duck = (on (pDim) || talk) ? 0.1f : 1.0f;
            const float room = sendGain (p (pRoom)) * duck, studio = sendGain (p (pStudio)) * duck, phones = sendGain (p (pPhones));
            out (oRoom[0])[i] = headroom (cl * room);
            out (oRoom[1])[i] = headroom (cr * room);
            out (oStudio[0])[i] = headroom (cl * studio);
            out (oStudio[1])[i] = headroom (cr * studio);
            out (oPhones[0])[i] = headroom (cl * phones);
            out (oPhones[1])[i] = headroom (cr * phones);
        }
        publishMeters();
    }

private:
    int chain[7], oB[2], pB, pBToMain, iTalk, pTalkLvl, pTalk, i2tr[2], pSrc[3], pRoom, pStudio, pPhones, pSolo, pMono, pDim,
        oRoom[2], oStudio[2], oPhones[2], pMain, oIns[2], iIns[2], oMain[2];
};

// ================================================================ Bausteine eines Kanalzugs (3U)
class DeskPre : public DeskPanel
{
public:
    DeskPre() : DeskPanel ("x_ds_pre", 180, 1)
    {
        tint (90, 24, "PREAMP", 6, kRd);
        iIn = jackI ("in", "Mic/Line In", "MIC/LINE", 50, 90);
        iTape = jackI ("tape", "Tape In", "TAPE", 130, 90);
        trim = small ("trim", "Trim", "TRIM -20..+40 dB", 1.0f / 3.0f, 90, 200, kRd, 84.0f);
        flip = key_ ("flip", "Flip (Tape)", "FLIP", 90, 300, kWht);
        cut = key_ ("lowcut", "Low Cut 75 Hz", "LOW CUT 75", 90, 360, kOr);
        meter (0, 90, 420, 30);
        oSend = jackO ("send", "Insert Send", "SEND", 50, 620);
        iRet = jackI ("ret", "Insert Return", "RTN", 130, 620);
        oOut = jackO ("out", "Out", "OUT", 50, 710);
        oOther = jackO ("other", "Flip Out (other source)", "B OUT", 130, 710);
    }
    void prepare (double s) override { sampleRate = s; reset(); }
    void reset() override { eq.reset(); resetMeters(); }
    void process (int n) override
    {
        const float gain = db2lin (p (trim) * 60.0f - 20.0f), fall = fallPerSample();
        eq.set (0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, sampleRate);
        for (int i = 0; i < n; ++i)
        {
            const float mic = sig (iIn, i) * gain, tape = sig (iTape, i);
            const float pre = on (flip) ? tape : mic;
            out (oOther)[i] = headroom (on (flip) ? mic : tape);
            out (oSend)[i] = headroom (pre);
            float x = sig (iRet, i, pre);
            if (on (cut)) x = eq.lowCut (x, sampleRate);
            out (oOut)[i] = headroom (x);
            measure (0, pre, fall);
        }
        publishMeters();
    }

private:
    ChannelEq eq;
    int iIn, iTape, trim, flip, cut, oSend, iRet, oOut, oOther;
};

class DeskEq : public DeskPanel
{
public:
    DeskEq() : DeskPanel ("x_ds_eq", 180, 1)
    {
        tint (90, 24, "4-BAND EQ", 6, kWht);
        hiG = small ("hi", "EQ High 12k", "HI 12K", 0.5f, 90, 90, kWht, 56.0f);
        hmG = small ("hmg", "EQ Hi Mid Gain", "HI MID", 0.5f, 50, 190, kWht, 56.0f);
        hmF = small ("hmf", "EQ Hi Mid Freq", "500-18K", 0.42f, 130, 190, kSil, 50.0f);
        hmW = small ("hmw", "EQ Hi Mid Bandwidth", "WIDTH", 0.7f, 130, 280, kSil, 50.0f);
        lmG = small ("lmg", "EQ Lo Mid Gain", "LO MID", 0.5f, 50, 370, kWht, 56.0f);
        lmF = small ("lmf", "EQ Lo Mid Freq", "45-3K", 0.5f, 130, 370, kSil, 50.0f);
        loG = small ("lo", "EQ Low 80 Hz", "LO 80", 0.5f, 90, 470, kWht, 56.0f);
        cut = key_ ("lowcut", "Low Cut 75 Hz", "CUT 75", 50, 560, kOr);
        eqIn = key_ ("eqin", "EQ In", "EQ IN", 130, 560, kGn, true);
        iIn = jackI ("in", "In", "IN", 50, 710);
        oOut = jackO ("out", "Out", "OUT", 130, 710);
    }
    void prepare (double s) override { sampleRate = s; reset(); }
    void reset() override { eq.reset(); }
    void process (int n) override
    {
        eq.set (p (hiG), p (hmG), p (hmF), p (hmW), p (lmG), p (lmF), p (loG), sampleRate);
        for (int i = 0; i < n; ++i)
        {
            float x = sig (iIn, i);
            if (on (cut)) x = eq.lowCut (x, sampleRate);
            if (on (eqIn)) x = eq.channel (x, false);
            out (oOut)[i] = headroom (x);
        }
    }

private:
    ChannelEq eq;
    int hiG, hmG, hmF, hmW, lmG, lmF, loG, cut, eqIn, iIn, oOut;
};

class DeskSends : public DeskPanel
{
public:
    DeskSends() : DeskPanel ("x_ds_sends", 240, 1)
    {
        tint (120, 24, "AUX SENDS", 6, kBl);
        static const char* name[4] = { "AUX 1", "AUX 2", "AUX 3/5", "AUX 4/6" };
        for (int a_ = 0; a_ < 4; ++a_)
            aux[a_] = small ("aux" + juce::String (a_ + 1), name[a_], name[a_], 0.0f, 70, 90.0f + 90.0f * (float) a_, a_ < 2 ? kBl : kGn, 56.0f);
        pre = key_ ("pre", "Aux Pre-Fader", "PRE", 30, 450, kWht);
        shift = key_ ("shift", "Aux Shift 5/6", "SHIFT", 70, 450, kWht);
        src = key_ ("asrc", "Aux 3-6 from Mix-B", "SRC B", 110, 450, kWht);
        iPre = jackI ("pre_in", "Pre-Fader In", "PRE IN", 40, 530);
        iPost = jackI ("post_in", "Post-Fader In", "POST IN", 100, 530);
        iB = jackI ("b_in", "Mix-B In", "B IN", 70, 610);
        for (int k_ = 0; k_ < kAux; ++k_)
        {
            const juce::String num (k_ + 1);
            const float y = 74.0f + 72.0f * (float) k_;
            chainIn[k_] = jackI ("c_a" + num, "Chain In Aux " + num, ("IN " + num).toRawUTF8(), 160, y);
            chainOut[k_] = jackO ("a" + num, "Aux " + num, ("AUX " + num).toRawUTF8(), 212, y);
        }
    }
    void process (int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            float bus[kAux];
            for (int k_ = 0; k_ < kAux; ++k_) bus[k_] = sig (chainIn[k_], i);
            const float a = sig (iPre, i), post = sig (iPost, i, a);
            const float s12 = on (pre) ? a : post;
            bus[0] += s12 * sendGain (p (aux[0]));
            bus[1] += s12 * sendGain (p (aux[1]));
            const float s34 = on (src) ? sig (iB, i) : s12;
            const int first = on (shift) ? 4 : 2;
            bus[first] += s34 * sendGain (p (aux[2]));
            bus[first + 1] += s34 * sendGain (p (aux[3]));
            for (int k_ = 0; k_ < kAux; ++k_) out (chainOut[k_])[i] = headroom (bus[k_]);
        }
    }

private:
    int aux[4], pre, shift, src, iPre, iPost, iB, chainIn[kAux], chainOut[kAux];
};

class DeskMixB : public DeskPanel
{
public:
    DeskMixB() : DeskPanel ("x_ds_mixb", 150, 1)
    {
        tint (75, 24, "MIX-B", 6, kRd);
        lvl = small ("mixb", "Mix-B Level", "LEVEL", 0.7f, 75, 110, kRd, 70.0f);
        pan = small ("mixbpan", "Mix-B Pan", "PAN", 0.5f, 75, 240, kBlk, 60.0f);
        mute = key_ ("mute", "Mute", "MUTE", 75, 330, kRd);
        iIn = jackI ("in", "In", "IN", 75, 440);
        iL = jackI ("c_l", "Chain In L", "IN L", 45, 610);
        iR = jackI ("c_r", "Chain In R", "IN R", 105, 610);
        oL = jackO ("l", "Out L", "OUT L", 45, 710);
        oR = jackO ("r", "Out R", "OUT R", 105, 710);
    }
    void process (int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            const float v = on (mute) ? 0.0f : sig (iIn, i) * sendGain (p (lvl)), a = p (pan) * kPi * 0.5f;
            out (oL)[i] = headroom (sig (iL, i) + v * std::cos (a));
            out (oR)[i] = headroom (sig (iR, i) + v * std::sin (a));
        }
    }

private:
    int lvl, pan, mute, iIn, iL, iR, oL, oR;
};

class DeskFader : public DeskPanel
{
public:
    DeskFader() : DeskPanel ("x_ds_fader", 240, 1)
    {
        tint (70, 24, "FADER", 6, kSil);
        pan = small ("pan", "Pan", "PAN", 0.5f, 70, 90, kWht, 56.0f);
        mute = key_ ("mute", "Mute", "MUTE", 70, 160, kRd);
        level_ = fader ("fader", "Fader", 0.75f, 46, 210, 600, kWht);
        static const char* routeName[5] = { "1-2", "3-4", "5-6", "7-8", "L-R" };
        for (int g_ = 0; g_ < 5; ++g_)
            route[g_] = key_ ("to" + juce::String (g_), "Assign " + juce::String (routeName[g_]), routeName[g_],
                              108, 230.0f + 56.0f * (float) g_, g_ == 4 ? kRd : kSil, g_ == 4);
        meter (0, 80, 280, 36);
        iIn = jackI ("in", "In", "IN", 40, 680);
        oDirect = jackO ("direct", "Direct Out", "DIRECT", 100, 680);
        static const char* port[10] = { "L", "R", "BUS 1", "BUS 2", "BUS 3", "BUS 4", "BUS 5", "BUS 6", "BUS 7", "BUS 8" };
        static const char* pid[10] = { "l", "r", "g1", "g2", "g3", "g4", "g5", "g6", "g7", "g8" };
        for (int k_ = 0; k_ < 10; ++k_)
        {
            const float y = 62.0f + 74.0f * (float) k_;
            chainIn[k_] = jackI (juce::String ("c_") + pid[k_], juce::String ("Chain In ") + port[k_], port[k_], 160, y);
            chainOut[k_] = jackO (pid[k_], port[k_], port[k_], 212, y);
        }
    }
    void prepare (double s) override { sampleRate = s; reset(); }
    void reset() override { g = 0.0f; resetMeters(); }
    void process (int n) override
    {
        const float smooth = smoothPerSample(), fall = fallPerSample();
        for (int i = 0; i < n; ++i)
        {
            float bus[10];
            for (int k_ = 0; k_ < 10; ++k_) bus[k_] = sig (chainIn[k_], i);
            g += ((on (mute) ? 0.0f : faderGain (p (level_))) - g) * smooth;
            const float y = sig (iIn, i) * g, a = p (pan) * kPi * 0.5f, l = y * std::cos (a), r = y * std::sin (a);
            out (oDirect)[i] = headroom (y);
            if (on (route[4])) { bus[0] += l; bus[1] += r; }
            for (int k_ = 0; k_ < 4; ++k_)
                if (on (route[k_])) { bus[2 + 2 * k_] += l; bus[3 + 2 * k_] += r; }
            for (int k_ = 0; k_ < 10; ++k_) out (chainOut[k_])[i] = headroom (bus[k_]);
            measure (0, y, fall);
        }
        publishMeters();
    }

private:
    float g = 0.0f;
    int pan, mute, level_, route[5], iIn, oDirect, chainIn[10], chainOut[10];
};

// ================================================================ Das Pult als 500er-Kassetten
// Die Busse werden ohne Kette verdrahtet: mehrere Kabel in eine Buchse werden addiert.
class Pult500 : public DeskPanel
{
public:
    Pult500 (const char* id, const char* title, int meters) : DeskPanel (id, 240, meters) { tint (120, 22, title, 5, kOr); }
};

class Pult500Pre : public Pult500
{
public:
    Pult500Pre() : Pult500 ("x500_dspre", "PULT PREAMP", 1)
    {
        trim = small ("trim", "Trim", "TRIM -20..+40 dB", 1.0f / 3.0f, 120, 150, kRd, 90.0f);
        flip = key_ ("flip", "Flip (Tape)", "FLIP", 70, 270, kWht);
        cut = key_ ("lowcut", "Low Cut 75 Hz", "LOW CUT 75", 170, 270, kOr);
        meter (0, 120, 320, 32);
        iIn = jackI ("in", "Mic/Line In", "MIC/LINE", 60, 548);
        iTape = jackI ("tape", "Tape In", "TAPE", 180, 548);
        oSend = jackO ("send", "Insert Send", "SEND", 60, 632);
        iRet = jackI ("ret", "Insert Return", "RTN", 180, 632);
        oOut = jackO ("out", "Out", "OUT", 60, 716);
        oOther = jackO ("other", "Flip Out (other source)", "B OUT", 180, 716);
    }
    void prepare (double s) override { sampleRate = s; reset(); }
    void reset() override { eq.reset(); resetMeters(); }
    void process (int n) override
    {
        const float gain = db2lin (p (trim) * 60.0f - 20.0f), fall = fallPerSample();
        const bool flipped = on (flip), lc = on (cut);
        for (int i = 0; i < n; ++i)
        {
            const float mic = sig (iIn, i) * gain, tape = sig (iTape, i);
            const float pre = flipped ? tape : mic;
            out (oOther)[i] = headroom (flipped ? mic : tape);
            out (oSend)[i] = headroom (pre);
            float x = sig (iRet, i, pre);
            if (lc) x = eq.lowCut (x, sampleRate);
            out (oOut)[i] = headroom (x);
            measure (0, pre, fall);
        }
        publishMeters();
    }

private:
    ChannelEq eq;
    int iIn, iTape, trim, flip, cut, oSend, iRet, oOut, oOther;
};

class Pult500Eq : public Pult500
{
public:
    Pult500Eq() : Pult500 ("x500_dseq", "PULT 4-BAND EQ", 0)
    {
        hiG = small ("hi", "EQ High 12k", "HI 12K", 0.5f, 70, 96, kWht, 56.0f);
        loG = small ("lo", "EQ Low 80 Hz", "LO 80", 0.5f, 170, 96, kWht, 56.0f);
        hmG = small ("hmg", "EQ Hi Mid Gain", "HI MID", 0.5f, 70, 196, kWht, 56.0f);
        hmF = small ("hmf", "EQ Hi Mid Freq", "500-18K", 0.42f, 170, 196, kSil, 50.0f);
        hmW = small ("hmw", "EQ Hi Mid Bandwidth", "WIDTH", 0.7f, 120, 284, kSil, 46.0f);
        lmG = small ("lmg", "EQ Lo Mid Gain", "LO MID", 0.5f, 70, 380, kWht, 56.0f);
        lmF = small ("lmf", "EQ Lo Mid Freq", "45-3K", 0.5f, 170, 380, kSil, 50.0f);
        cut = key_ ("lowcut", "Low Cut 75 Hz", "CUT 75", 55, 470, kOr);
        eqIn = key_ ("eqin", "EQ In", "EQ IN", 120, 470, kGn, true);
        split = key_ ("split", "Split EQ (Hi/Lo to Mix-B)", "SPLIT", 185, 470, kWht);
        iIn = jackI ("in", "In", "IN", 60, 580);
        oOut = jackO ("out", "Out", "OUT", 180, 580);
        iB = jackI ("b_in", "Mix-B In", "B IN", 60, 690);
        oB = jackO ("b_out", "Mix-B Out", "B OUT", 180, 690);
    }
    void prepare (double s) override { sampleRate = s; reset(); }
    void reset() override { eq.reset(); }
    void process (int n) override
    {
        eq.set (p (hiG), p (hmG), p (hmF), p (hmW), p (lmG), p (lmF), p (loG), sampleRate);
        const bool lc = on (cut), in = on (eqIn), sp = on (split);
        for (int i = 0; i < n; ++i)
        {
            float x = sig (iIn, i), b = sig (iB, i);
            if (lc) x = eq.lowCut (x, sampleRate);
            if (in) x = eq.channel (x, sp);
            if (in && sp) b = eq.mixB (b);
            out (oOut)[i] = headroom (x);
            out (oB)[i] = headroom (b);
        }
    }

private:
    ChannelEq eq;
    int hiG, hmG, hmF, hmW, lmG, lmF, loG, cut, eqIn, split, iIn, oOut, iB, oB;
};

class Pult500Sends : public Pult500
{
public:
    Pult500Sends() : Pult500 ("x500_dssends", "PULT AUX SENDS", 0)
    {
        static const char* name[4] = { "AUX 1", "AUX 2", "AUX 3/5", "AUX 4/6" };
        for (int a_ = 0; a_ < 4; ++a_)
            aux[a_] = small ("aux" + juce::String (a_ + 1), name[a_], name[a_], 0.0f, a_ % 2 == 0 ? 70.0f : 170.0f,
                             a_ < 2 ? 100.0f : 210.0f, a_ < 2 ? kBl : kGn, 60.0f);
        pre = key_ ("pre", "Aux Pre-Fader", "PRE", 55, 310, kWht);
        shift = key_ ("shift", "Aux Shift 5/6", "SHIFT", 120, 310, kWht);
        src = key_ ("asrc", "Aux 3-6 from Mix-B", "SRC B", 185, 310, kWht);
        iPre = jackI ("pre_in", "Pre-Fader In", "PRE IN", 50, 440);
        iPost = jackI ("post_in", "Post-Fader In", "POST IN", 120, 440);
        iB = jackI ("b_in", "Mix-B In", "B IN", 190, 440);
        for (int k_ = 0; k_ < kAux; ++k_)
        {
            const juce::String num (k_ + 1);
            bus[k_] = jackO ("a" + num, "Aux " + num, ("A " + num).toRawUTF8(), 50.0f + 70.0f * (float) (k_ % 3), k_ < 3 ? 596.0f : 690.0f);
        }
    }
    void process (int n) override
    {
        const bool usePre = on (pre), useB = on (src);
        const int first = on (shift) ? 4 : 2;
        const float g[4] = { sendGain (p (aux[0])), sendGain (p (aux[1])), sendGain (p (aux[2])), sendGain (p (aux[3])) };
        for (int i = 0; i < n; ++i)
        {
            const float a = sig (iPre, i), post = sig (iPost, i, a);
            const float s12 = usePre ? a : post;
            const float s34 = useB ? sig (iB, i) : s12;
            float v[kAux] {};
            v[0] = s12 * g[0];
            v[1] = s12 * g[1];
            v[first] = s34 * g[2];
            v[first + 1] = s34 * g[3];
            for (int k_ = 0; k_ < kAux; ++k_) out (bus[k_])[i] = headroom (v[k_]);
        }
    }

private:
    int aux[4], pre, shift, src, iPre, iPost, iB, bus[kAux];
};

class Pult500Fader : public Pult500
{
public:
    Pult500Fader() : Pult500 ("x500_dsfader", "PULT FADER + ROUTING", 1)
    {
        pan = small ("pan", "Pan", "PAN", 0.5f, 50, 92, kWht, 46.0f);
        bLevel = small ("mixb", "Mix-B Level", "MIX-B", 0.0f, 120, 92, kRd, 46.0f);
        bPan = small ("mixbpan", "Mix-B Pan", "B PAN", 0.5f, 190, 92, kBlk, 46.0f);
        mute = key_ ("mute", "Mute", "MUTE", 50, 160, kRd);
        solo = key_ ("solo", "Solo", "SOLO", 120, 160, kYl);
        level_ = fader ("fader", "Fader", 0.75f, 50, 192, 500, kWht);
        static const char* routeName[5] = { "1-2", "3-4", "5-6", "7-8", "L-R" };
        for (int g_ = 0; g_ < 5; ++g_)
            route[g_] = key_ ("to" + juce::String (g_), "Assign " + juce::String (routeName[g_]), routeName[g_],
                              135, 215.0f + 62.0f * (float) g_, g_ == 4 ? kRd : kSil, g_ == 4);
        meter (0, 200, 240, 52);
        const auto cx = [] (int c) { return 28.0f + 46.0f * (float) c; };
        iIn = jackI ("in", "In", "IN", cx (0), 548);
        iB = jackI ("b_in", "Mix-B In", "B IN", cx (1), 548);
        oDirect = jackO ("direct", "Direct Out", "DIR", cx (2), 548);
        oL = jackO ("l", "Out L", "L", cx (3), 548);
        oR = jackO ("r", "Out R", "R", cx (4), 548);
        for (int g_ = 0; g_ < kSub; ++g_)
        {
            const juce::String num (g_ + 1);
            oBus[g_] = jackO ("g" + num, "Bus " + num, num.toRawUTF8(), cx (g_ % 4), g_ < 4 ? 604.0f : 660.0f);
        }
        oBL = jackO ("bl", "Mix-B L", "B L", cx (4), 604);
        oBR = jackO ("br", "Mix-B R", "B R", cx (4), 660);
        oSL = jackO ("sl", "Solo L", "SL", cx (1), 716);
        oSR = jackO ("sr", "Solo R", "SR", cx (2), 716);
        oSG = jackO ("sg", "Solo On", "S ON", cx (3), 716);
    }
    void prepare (double s) override { sampleRate = s; reset(); }
    void reset() override { g = 0.0f; resetMeters(); }
    void process (int n) override
    {
        const float smooth = smoothPerSample(), fall = fallPerSample();
        const bool muted = on (mute), soloOn = on (solo);
        const float target = muted ? 0.0f : faderGain (p (level_));
        const float a = p (pan) * kPi * 0.5f, ba = p (bPan) * kPi * 0.5f, bg = muted ? 0.0f : sendGain (p (bLevel));
        const float cl = std::cos (a), cr = std::sin (a), bcl = std::cos (ba), bcr = std::sin (ba);
        for (int i = 0; i < n; ++i)
        {
            const float x = sig (iIn, i);
            g += (target - g) * smooth;
            const float y = x * g, l = y * cl, r = y * cr, b = sig (iB, i, x) * bg;
            out (oDirect)[i] = headroom (y);
            out (oL)[i] = on (route[4]) ? headroom (l) : 0.0f;
            out (oR)[i] = on (route[4]) ? headroom (r) : 0.0f;
            for (int k_ = 0; k_ < 4; ++k_)
            {
                const bool to = on (route[k_]);
                out (oBus[2 * k_])[i] = to ? headroom (l) : 0.0f;
                out (oBus[2 * k_ + 1])[i] = to ? headroom (r) : 0.0f;
            }
            out (oBL)[i] = headroom (b * bcl);
            out (oBR)[i] = headroom (b * bcr);
            out (oSL)[i] = soloOn ? headroom (l) : 0.0f;
            out (oSR)[i] = soloOn ? headroom (r) : 0.0f;
            out (oSG)[i] = soloOn ? 1.0f : 0.0f;
            measure (0, y, fall);
        }
        publishMeters();
    }

private:
    float g = 0.0f;
    int pan, bLevel, bPan, mute, solo, level_, route[5], iIn, iB, oDirect, oL, oR, oBus[kSub], oBL, oBR, oSL, oSR, oSG;
};

class Pult500Subs : public Pult500
{
public:
    Pult500Subs() : Pult500 ("x500_dssubs", "PULT SUBGRUPPEN", 2)
    {
        for (int b = 0; b < 2; ++b)
        {
            auto& s = sub[b];
            const float x = b == 0 ? 60.0f : 180.0f;
            const juce::String c (b == 0 ? "a" : "b"), n = "Sub " + c.toUpperCase() + " ";
            tint (x, 40, b == 0 ? "SUB A" : "SUB B", 4, kGn);
            s.in = jackI ("bus" + c, n + "Bus In", "BUS IN", x, 80);
            s.send = jackO ("send" + c, n + "Insert Send", "SEND", x, 134);
            s.ret = jackI ("ret" + c, n + "Insert Return", "RTN", x, 188);
            s.pan = small ("pan" + c, n + "Pan", "PAN", b == 0 ? 0.0f : 1.0f, x, 260, kBlk, 46.0f);
            s.assign = key_ ("lr" + c, n + "to L-R", "L-R", x, 322, kRd, true);
            s.fader = fader (("fader" + c).toRawUTF8(), (n + "Fader").toRawUTF8(), 0.75f, x - 16, 356, 590, kGn);
            meter (b, x + 28, 400, 34);
            s.out = jackO ("out" + c, n + "Out", "OUT", x, 640);
        }
        oL = jackO ("l", "Out L", "OUT L", 60, 716);
        oR = jackO ("r", "Out R", "OUT R", 180, 716);
    }
    void prepare (double s) override { sampleRate = s; reset(); }
    void reset() override { resetMeters(); }
    void process (int n) override
    {
        const float fall = fallPerSample();
        for (int i = 0; i < n; ++i)
        {
            float l = 0.0f, r = 0.0f;
            for (int b = 0; b < 2; ++b)
            {
                auto& s = sub[b];
                const float bus = sig (s.in, i);
                out (s.send)[i] = headroom (bus);
                const float v = sig (s.ret, i, bus) * faderGain (p (s.fader));
                out (s.out)[i] = headroom (v);
                if (on (s.assign))
                {
                    const float a = p (s.pan) * kPi * 0.5f;
                    l += v * std::cos (a);
                    r += v * std::sin (a);
                }
                measure (b, v, fall);
            }
            out (oL)[i] = headroom (l);
            out (oR)[i] = headroom (r);
        }
        publishMeters();
    }

private:
    struct Sub { int in, send, ret, out, pan, assign, fader; } sub[2];
    int oL, oR;
};

class Pult500Aux : public Pult500
{
public:
    Pult500Aux() : Pult500 ("x500_dsaux", "PULT AUX MASTER", 0)
    {
        for (int a_ = 0; a_ < kAux; ++a_)
        {
            const float y = 88.0f + 124.0f * (float) a_;
            const juce::String num (a_ + 1);
            in_[a_] = jackI ("aux" + num, "Aux " + num + " In", ("BUS " + num).toRawUTF8(), 40, y);
            master[a_] = small ("auxm" + num, "Aux " + num + " Master", ("AUX " + num).toRawUTF8(), 0.7f, 120, y, kBl, 56.0f);
            out_[a_] = jackO ("send" + num, "Aux " + num + " Send", "SEND", 200, y);
        }
    }
    void process (int n) override
    {
        for (int k_ = 0; k_ < kAux; ++k_)
        {
            const float g = sendGain (p (master[k_]));
            for (int i = 0; i < n; ++i) out (out_[k_])[i] = headroom (sig (in_[k_], i) * g);
        }
    }

private:
    int in_[kAux], out_[kAux], master[kAux];
};

class Pult500Returns : public Pult500
{
public:
    Pult500Returns() : Pult500 ("x500_dsret", "PULT STEREO RETURNS", 0)
    {
        for (int r_ = 0; r_ < 3; ++r_)
        {
            const float y = 100.0f + 150.0f * (float) r_;
            const juce::String num (r_ + 1);
            retL[r_] = jackI ("ret" + num + "l", "Return " + num + " L", "L", 34, y);
            retR[r_] = jackI ("ret" + num + "r", "Return " + num + " R", "R", 82, y);
            lvl[r_] = small ("ret" + num + "lvl", "Return " + num + " Level", ("RETURN " + num).toRawUTF8(), 0.7f, 146, y, kWht, 56.0f);
            toB[r_] = key_ ("ret" + num + "b", "Return " + num + " to Mix-B", "MIX-B", 208, y, kRd);
        }
        oL = jackO ("l", "Out L", "OUT L", 60, 610);
        oR = jackO ("r", "Out R", "OUT R", 180, 610);
        oBL = jackO ("bl", "Mix-B L", "B L", 60, 710);
        oBR = jackO ("br", "Mix-B R", "B R", 180, 710);
    }
    void process (int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            float l = 0, r = 0, bl = 0, br = 0;
            for (int k_ = 0; k_ < 3; ++k_)
            {
                const float a = sig (retL[k_], i), b = sig (retR[k_], i, a), g = sendGain (p (lvl[k_]));
                if (on (toB[k_])) { bl += a * g; br += b * g; }
                else              { l += a * g;  r += b * g; }
            }
            out (oL)[i] = headroom (l);
            out (oR)[i] = headroom (r);
            out (oBL)[i] = headroom (bl);
            out (oBR)[i] = headroom (br);
        }
    }

private:
    int retL[3], retR[3], lvl[3], toB[3], oL, oR, oBL, oBR;
};

class Pult500Master : public Pult500
{
public:
    Pult500Master() : Pult500 ("x500_dsmst", "PULT MASTER", 2)
    {
        pB = small ("mixbmaster", "Mix-B Master", "MIX-B", 0.75f, 50, 88, kRd, 46.0f);
        pRoom = small ("room", "Control Room Level", "CTRL ROOM", 0.7f, 120, 88, kBlk, 46.0f);
        pPhones = small ("phones", "Phones Level", "PHONES", 0.5f, 190, 88, kBlk, 46.0f);
        pSolo = small ("sololvl", "Solo Level", "SOLO LVL", 0.7f, 50, 166, kYl, 40.0f);
        pTalkLvl = small ("talklvl", "Talkback Level", "TB LEVEL", 0.7f, 120, 166, kBlk, 40.0f);
        pBToMain = key_ ("mixbtomain", "Mix-B to L-R", "B TO L-R", 190, 172, kRd);
        pTalk = key_ ("talkon", "Talkback", "TALK", 50, 232, kYl);
        pMono = key_ ("mono", "Mono", "MONO", 120, 232, kWht);
        pDim = key_ ("dim", "Dim", "DIM", 190, 232, kOr);
        pSrc[0] = key_ ("src_main", "Monitor L-R", "MON L-R", 50, 284, kSil, true);
        pSrc[1] = key_ ("src_mixb", "Monitor Mix-B", "MON B", 120, 284, kSil);
        pSrc[2] = key_ ("src_2tr", "Monitor 2-Track", "MON 2TR", 190, 284, kSil);
        pMain = fader ("main", "Main Fader", 0.75f, 70, 316, 500, kRd);
        meter (0, 150, 340, 36); meter (1, 185, 340, 36);
        const auto cx = [] (int c) { return 28.0f + 46.0f * (float) c; };
        iL = jackI ("l", "Bus L", "IN L", cx (0), 548);
        iR = jackI ("r", "Bus R", "IN R", cx (1), 548);
        iBL = jackI ("bl", "Mix-B Bus L", "B L", cx (2), 548);
        iBR = jackI ("br", "Mix-B Bus R", "B R", cx (3), 548);
        iTalk = jackI ("talk", "Talkback Mic", "TB MIC", cx (4), 548);
        iSL = jackI ("sl", "Solo L", "SOLO L", cx (0), 604);
        iSR = jackI ("sr", "Solo R", "SOLO R", cx (1), 604);
        iSG = jackI ("sg", "Solo On", "S ON", cx (2), 604);
        iTwo[0] = jackI ("tapel", "2-Track L", "2TR L", cx (3), 604);
        iTwo[1] = jackI ("taper", "2-Track R", "2TR R", cx (4), 604);
        oMain[0] = jackO ("outl", "Main Out L", "OUT L", 40, 660);
        oMain[1] = jackO ("outr", "Main Out R", "OUT R", 93, 660);
        oRoom[0] = jackO ("monl", "Control Room L", "CR L", 147, 660);
        oRoom[1] = jackO ("monr", "Control Room R", "CR R", 200, 660);
        oPhones[0] = jackO ("phonesl", "Phones L", "PH L", 40, 716);
        oPhones[1] = jackO ("phonesr", "Phones R", "PH R", 93, 716);
        oB[0] = jackO ("mixbl", "Mix-B Out L", "MB L", 147, 716);
        oB[1] = jackO ("mixbr", "Mix-B Out R", "MB R", 200, 716);
    }
    void prepare (double s) override { sampleRate = s; reset(); }
    void reset() override { resetMeters(); }
    void process (int n) override
    {
        const float fall = fallPerSample();
        const bool talk = on (pTalk);
        const float bg = faderGain (p (pB)), mg = faderGain (p (pMain));
        const float duck = (on (pDim) || talk) ? 0.1f : 1.0f;
        const float room = sendGain (p (pRoom)) * duck, phones = sendGain (p (pPhones)), soloG = sendGain (p (pSolo));
        for (int i = 0; i < n; ++i)
        {
            const float bl = sig (iBL, i) * bg, br = sig (iBR, i) * bg;
            out (oB[0])[i] = headroom (bl);
            out (oB[1])[i] = headroom (br);
            float l = sig (iL, i), r = sig (iR, i);
            if (on (pBToMain)) { l += bl; r += br; }
            const float tb = talk ? sig (iTalk, i) * sendGain (p (pTalkLvl)) : 0.0f;
            const float ml = (l + tb) * mg, mr = (r + tb) * mg;
            out (oMain[0])[i] = headroom (ml);
            out (oMain[1])[i] = headroom (mr);
            measure (0, ml, fall);
            measure (1, mr, fall);
            float cl = 0.0f, cr = 0.0f;
            if (on (pSrc[0])) { cl += ml; cr += mr; }
            if (on (pSrc[1])) { cl += bl; cr += br; }
            if (on (pSrc[2])) { const float t = sig (iTwo[0], i); cl += t; cr += sig (iTwo[1], i, t); }
            if (sig (iSG, i) > 0.5f) { cl = sig (iSL, i) * soloG; cr = sig (iSR, i) * soloG; }
            if (on (pMono)) cl = cr = 0.5f * (cl + cr);
            out (oRoom[0])[i] = headroom (cl * room);
            out (oRoom[1])[i] = headroom (cr * room);
            out (oPhones[0])[i] = headroom (cl * phones);
            out (oPhones[1])[i] = headroom (cr * phones);
        }
        publishMeters();
    }

private:
    int pB, pRoom, pPhones, pSolo, pTalkLvl, pBToMain, pTalk, pMono, pDim, pSrc[3], pMain;
    int iL, iR, iBL, iBR, iTalk, iSL, iSR, iSG, iTwo[2], oMain[2], oRoom[2], oPhones[2], oB[2];
};
} // namespace

void registerDeviceConsole (std::vector<ModuleType>& list)
{
    more::addType<Desk32> (list, "x_desk32", "Mischpult 32x8 Bus", "Mischpult");
    more::addType<DeskStrip> (list, "x_ds_strip", "Pult Kanalzug", "Mischpult");
    more::addType<DeskSubs> (list, "x_ds_subs", "Pult Subgruppen", "Mischpult");
    more::addType<DeskAux> (list, "x_ds_aux", "Pult Aux-Sektion", "Mischpult");
    more::addType<DeskMaster> (list, "x_ds_master", "Pult Master", "Mischpult");
    more::addType<DeskPre> (list, "x_ds_pre", "Pult Preamp", "Pult-Bausteine");
    more::addType<DeskEq> (list, "x_ds_eq", "Pult EQ", "Pult-Bausteine");
    more::addType<DeskSends> (list, "x_ds_sends", "Pult Aux-Sends", "Pult-Bausteine");
    more::addType<DeskMixB> (list, "x_ds_mixb", "Pult Mix-B", "Pult-Bausteine");
    more::addType<DeskFader> (list, "x_ds_fader", "Pult Fader und Routing", "Pult-Bausteine");
    more::addType<Pult500Pre> (list, "x500_dspre", "500 Pult Preamp", "500er Pult 32x8");
    more::addType<Pult500Eq> (list, "x500_dseq", "500 Pult EQ", "500er Pult 32x8");
    more::addType<Pult500Sends> (list, "x500_dssends", "500 Pult Aux-Sends", "500er Pult 32x8");
    more::addType<Pult500Fader> (list, "x500_dsfader", "500 Pult Fader und Routing", "500er Pult 32x8");
    more::addType<Pult500Subs> (list, "x500_dssubs", "500 Pult Subgruppen", "500er Pult 32x8");
    more::addType<Pult500Aux> (list, "x500_dsaux", "500 Pult Aux-Master", "500er Pult 32x8");
    more::addType<Pult500Returns> (list, "x500_dsret", "500 Pult Returns", "500er Pult 32x8");
    more::addType<Pult500Master> (list, "x500_dsmst", "500 Pult Master", "500er Pult 32x8");
}
} // namespace mod
