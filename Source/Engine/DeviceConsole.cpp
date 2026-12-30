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

class Desk32 : public Panel
{
public:
    Desk32() : Panel ("x_desk32", kWidth, 760, 3)
    {
        face (0xff3a3d42, 0xff24262a, true);
        panel.dials = 1;    // ohne Skalenpunkte: die Zuege sind zu eng dafuer
        for (int c = 0; c < kCh; ++c) channelPanel (c);
        masterPanel();
    }

    int panelState (const juce::String& key) const override
    {
        if (key == "@solo") return soloLit.load() ? 1 : 0;
        if (! key.startsWith ("@m")) return -1;
        const int idx = key.substring (2).getIntValue();
        const int step = key.fromFirstOccurrenceOf ("_", false, false).getIntValue();
        static const float limit[5] = { 0.01f, 0.06f, 0.25f, 0.5f, 1.0f };
        return juce::isPositiveAndBelow (idx, kMeters) && level[(size_t) idx].load() > limit[step] ? 1 : 0;
    }

    void prepare (double s) override { sampleRate = s; reset(); }
    void reset() override
    {
        for (auto& s : ch)
        {
            for (auto* q : { &s.hp2, &s.hi, &s.hm, &s.lm, &s.lo, &s.bhi, &s.blo }) q->reset();
            s.hp1 = s.hp1x = s.g = 0.0f;
            s.key.fill (-1.0f);
        }
        peak = {};
        for (auto& l : level) l.store (0.0f);
    }

    void process (int n) override
    {
        bool anySolo = false;
        for (auto& s : ch) { anySolo = anySolo || on (s.solo); update (s); }
        soloLit.store (anySolo);

        const float smooth = 1.0f - std::exp (-1.0f / (0.005f * (float) sampleRate));
        const float fall = std::exp (-1.0f / (0.3f * (float) sampleRate));
        const float hpA = std::exp (-kTwoPi * 75.0f / (float) sampleRate);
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
                if (on (s.lowCut))
                {
                    x = s.hp2.process (x);
                    const float y = hpA * (s.hp1 + x - s.hp1x);
                    s.hp1x = x; s.hp1 = y; x = y;
                }
                if (eqIn)
                {
                    x = s.lm.process (s.hm.process (x));
                    if (! split) x = s.lo.process (s.hi.process (x));
                }

                const bool audible = ! on (s.mute);
                s.g += ((audible ? faderGain (p (s.fader)) : 0.0f) - s.g) * smooth;
                const float y = x * s.g;
                out (s.direct)[i] = headroom (y);

                // Mix-B: eigener Weg je Kanal, wahlweise mit den Kuhschwaenzen des EQ
                float b = on (s.bSource) ? x : other;
                if (eqIn && split) b = s.blo.process (s.bhi.process (b));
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

                peak[(size_t) c] = std::max (std::abs (pre), peak[(size_t) c] * fall);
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
                peak[(size_t) (kCh + b)] = std::max (std::abs (v), peak[(size_t) (kCh + b)] * fall);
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
            peak[kCh + kSub] = std::max (std::abs (ml), peak[kCh + kSub] * fall);
            peak[kCh + kSub + 1] = std::max (std::abs (mr), peak[kCh + kSub + 1] * fall);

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
        for (size_t c = 0; c < peak.size(); ++c) level[c].store (peak[c]);
    }

private:
    static constexpr int kMeters = kCh + kSub + 2;
    struct Strip
    {
        int in, tape, send, ret, direct, trim, flip, aux[4], auxPre, shift, auxSource, hiG, hmG, hmF, hmW, lmG, lmF, loG,
            lowCut, eqIn, split, bLevel, bPan, bSource, pan, mute, solo, route[5], fader;
        Bq hp2, hi, hm, lm, lo, bhi, blo;
        float hp1 = 0, hp1x = 0, g = 0, trimGain = 1;
        std::array<float, 8> key {};
    };
    struct Sub { int send, ret, out, pan, assign, fader; };

    /** Filter nur neu berechnen, wenn sich ein Regler bewegt hat. */
    void update (Strip& s)
    {
        s.trimGain = db2lin (p (s.trim) * 60.0f - 20.0f);
        const std::array<float, 8> now { p (s.hiG), p (s.hmG), p (s.hmF), p (s.hmW), p (s.lmG), p (s.lmF), p (s.loG), (float) sampleRate };
        if (now == s.key) return;
        s.key = now;
        const auto db = [] (float v) { return (v - 0.5f) * 30.0f; };
        const auto q = [] (float octaves) { const float r = std::pow (2.0f, octaves); return std::sqrt (r) / (r - 1.0f); };
        const float w = kTwoPi * 75.0f / (float) sampleRate, c = std::cos (w), al = std::sin (w) * 0.5f;
        s.hp2.set ((1 + c) * 0.5f, -(1 + c), (1 + c) * 0.5f, 1 + al, -2 * c, 1 - al);
        s.hi.shelf (12000.0f, db (now[0]), true, sampleRate);
        s.bhi.shelf (12000.0f, db (now[0]), true, sampleRate);
        s.hm.peak (500.0f * std::pow (36.0f, now[2]), q (1.0f / 12.0f * std::pow (36.0f, now[3])), db (now[1]), sampleRate);
        s.lm.peak (45.0f * std::pow (3000.0f / 45.0f, now[5]), q (2.0f), db (now[4]), sampleRate);
        s.lo.shelf (80.0f, db (now[6]), false, sampleRate);
        s.blo.shelf (80.0f, db (now[6]), false, sampleRate);
    }

    // ------------------------------------------------------------------ Frontplatte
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
    std::array<float, kMeters> peak {};
    std::array<std::atomic<float>, kMeters> level {};
    std::atomic<bool> soloLit { false };
};
} // namespace

void registerDeviceConsole (std::vector<ModuleType>& list)
{
    more::addType<Desk32> (list, "x_desk32", "Mischpult 32x8 Bus", "Mischpult");
}
} // namespace mod
