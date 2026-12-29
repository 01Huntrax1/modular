/* Zwei kleine Tisch-Synthesizer mit Tastenreihe (Filter / Faltung) und eine kompakte Mono-Stimme (eigene Naeherungen). */
#include "DeviceMore.h"
#include "ModuleFactory.h"

#include <atomic>

namespace mod
{
namespace
{
using namespace more;
using blocks::Adsr;
using blocks::Ladder;
using blocks::Svf;
using blocks::Vco;

// ================================================================ Gemeinsames: Tasten, Arpeggiator, 32 Schritte
class Critter : public Panel
{
public:
    static constexpr int kSteps = 32;
    using Panel::Panel;

    juce::String getExtraState() const override
    {
        juce::StringArray s;
        for (int i = 0; i < std::min (len.load(), kSteps); ++i) s.add (juce::String (steps[(size_t) i].load()));
        return s.joinIntoString (",");
    }
    void setExtraState (const juce::String& text_) override
    {
        const auto s = juce::StringArray::fromTokens (text_, ",", "");
        const int n = std::min (s.size(), kSteps);
        for (int i = 0; i < n; ++i) steps[(size_t) i].store (juce::jlimit (-1, 127, s[i].getIntValue()));
        len.store (n);
        ++version;
    }
    int getStateVersion() const override { return version.load(); }

    int panelState (const juce::String& key) const override
    {
        if (key == "@clk") return shownClk.load();
        if (key == "@hold") return shownHold.load();
        if (key == "@rnd") return shownRnd.load();
        if (key == "@arp") return shownArp.load();
        if (key == "@lfo") return shownLfo.load();
        if (key == "@wave") return shownWave.load();
        if (key == "@type") return shownType.load();
        return -1;
    }

protected:
    Noise noise;
    float pitchKey = 0.0f;
    bool gate = false, trigger = false, clockNow = false;
    std::atomic<int> shownClk { 0 }, shownHold { 0 }, shownRnd { 0 }, shownArp { 0 }, shownLfo { 0 }, shownWave { 0 }, shownType { 0 };
    int waveSel = 0, typeSel = 0, lfoRange = 1;

    int kn (const char* id, const char* name, float def, float x, float y, float d, const char* label, uint32_t cap, uint32_t ptr = kBlk)
    {
        const int i = k (id, name, def, x, y, d, nullptr, cap, ptr);
        if (label != nullptr) text (x, y + d * 0.5f + 20.0f, label, 4);
        return i;
    }
    int in_ (const char* id, const char* name, float x, float y, const char* label) { return ji (id, name, x, y, label, 46); }
    int out_ (const char* id, const char* name, float x, float y, const char* label) { return jo (id, name, x, y, label, 46); }

    /** Tastenfeld wie beim Vorbild: acht weisse, fuenf schwarze, Okt+/-, Takt und Edit. */
    void keyboard (float yTop, float yBot, const char* const* fn)
    {
        static const float wx[8] = { 482, 608, 733, 860, 987, 1112, 1238, 1362 };
        static const float bx[5] = { 545, 668, 925, 1048, 1172 };
        static const int white[8] = { 0, 2, 4, 5, 7, 9, 11, 12 }, black[5] = { 1, 3, 6, 8, 10 };
        for (int i = 0; i < 8; ++i)
        {
            const int n = white[i];
            key[(size_t) n] = btn (("key" + juce::String (n)).toRawUTF8(), ("Key " + juce::String (n + 1)).toRawUTF8(), wx[i], yBot, 92, kWht);
        }
        for (int i = 0; i < 5; ++i)
        {
            const int n = black[i];
            key[(size_t) n] = btn (("key" + juce::String (n)).toRawUTF8(), ("Key " + juce::String (n + 1)).toRawUTF8(), bx[i], yTop, 86, 0xff050506);
        }
        for (int i = 0; i < 8; ++i) text (wx[i], yBot + 70, fn[white[i]], 3);
        for (int i = 0; i < 5; ++i) text (bx[i], yTop + 68, fn[black[i]], 3);
        bClock = btn ("tap", "Tap Clock", 135, yTop, 92, kWht); text (135, yTop + 68, "TAP CLOCK", 3);
        bOctUp = btn ("octup", "Octave +", 308, yTop, 92, kWht); text (308, yTop + 68, "OCT +", 3);
        bEdit = btn ("edit", "Edit (Shift)", 135, yBot, 92, kWht, false); text (135, yBot + 70, "EDIT", 3);
        bOctDn = btn ("octdown", "Octave -", 308, yBot, 92, kWht); text (308, yBot + 70, "OCT -", 3);
    }

    void resetKeys()
    {
        keyDown = {}; held = {}; midiVel = 1.0f;
        count = 0; gate = trigger = clockNow = false; idx = 0; dir = 1; phase = 1.0; note = 48; oct = 0; bend = 0.0f;
        tapSince = 1 << 30; period = 0.125; tapE = {}; upE = {}; dnE = {}; extE = {}; recording = false; holding = false; arpMode = 0; arpOct = 1; transpose = 0; glideZ = 0.0f;
    }

    void midi (const MidiEv& e)
    {
        const int type = e.status & 0xF0;
        if (type == 0x90 && e.d2 > 0) press (e.d1);
        else if (type == 0x80 || type == 0x90) release (e.d1);
        else if (type == 0xE0) bend = ((float) (e.d1 | (e.d2 << 7)) - 8192.0f) / 8192.0f;
        else if (type == 0xB0 && (e.d1 == 123 || e.d1 == 120)) count = 0;
    }

    /** Einmal je Block: Tasten auswerten; mit Edit sind sie Funktionstasten. */
    void scanKeys (int waves, int types)
    {
        const bool shift = on (bEdit);
        for (int n = 0; n < 13; ++n)
        {
            const bool down = on (key[(size_t) n]);
            if (down == keyDown[(size_t) n]) continue;
            keyDown[(size_t) n] = down;
            if (! shift) { if (down) press (48 + oct * 12 + n); else release (48 + playedOct[(size_t) n] * 12 + n); if (down) playedOct[(size_t) n] = oct; continue; }
            if (! down) continue;
            switch (n)
            {
                case 0:  waveSel = (waveSel + 1) % waves; break;
                case 1:  typeSel = (typeSel + 1) % types; break;
                case 2:  holding = ! holding; if (! holding) count = 0; break;
                case 3:  lfoRange = (lfoRange + 1) % 3; break;
                case 4:  arpMode = (arpMode + 1) % 4; idx = 0; break;              // aus, hoch, pendelnd, zufaellig
                case 5:  idx = 0; dir = 1; break;                                  // Neustart
                case 6:  recording = ! recording; if (recording) len.store (0); ++version; break;
                case 7:  transpose = transpose >= 7 ? -5 : transpose + 1; break;
                case 8:  if (recording) record (-1); break;                        // Pause
                case 9:  arpOct = arpOct % 3 + 1; break;
                case 10: seqPlay = ! seqPlay; idx = 0; break;
                case 11: randomPattern(); break;
                default: len.store (0); count = 0; holding = false; recording = false; seqPlay = false; arpMode = 0; transpose = 0; ++version; break;
            }
        }
    }

    /** Je Sample: Takt, Arpeggiator oder Sequenz, Gate und Tonhoehe. */
    void run (const float* clockIn, int i, bool clockPatched, float glide)
    {
        const float sr = (float) sampleRate;
        if (tapSince < (1 << 30)) ++tapSince;
        if (tapE.rising (on (bClock) ? 1.0f : 0.0f))
        {
            if (tapSince < (int) (sr * 2.0f) && tapSince > (int) (sr * 0.05f)) period = (double) tapSince / sampleRate * 0.5;
            tapSince = 0;
        }
        if (upE.rising (on (bOctUp) ? 1.0f : 0.0f)) oct = std::min (3, oct + 1);
        if (dnE.rising (on (bOctDn) ? 1.0f : 0.0f)) oct = std::max (-3, oct - 1);

        clockNow = false;
        if (clockPatched)
            clockNow = extE.rising (clockIn[i]);
        else
        {
            phase += 1.0 / (period * sampleRate);
            if (phase >= 1.0) { phase -= std::floor (phase); clockNow = true; }
        }

        trigger = false;
        const bool stepping = seqPlay ? len.load() > 0 : arpMode > 0;
        if (stepping)
        {
            if (clockNow) advance();
            gate = stepGate && (clockPatched ? clockIn[i] > 0.3f : phase < 0.6);
        }
        else
        {
            const bool want = count > 0;
            if (want)
            {
                if (note != held[(size_t) (count - 1)] || ! gate) trigger = true;
                note = held[(size_t) (count - 1)];
            }
            gate = want;
        }

        const float target = (float) (note - 60 + transpose) / 12.0f + bend / 6.0f;
        const float c = 1.0f - std::exp (-1.0f / ((0.001f + glide * glide * 0.6f) * sr));
        glideZ += (target - glideZ) * c;
        pitchKey = glideZ;
    }

    void showStates()
    {
        shownClk.store (phase < 0.3); shownHold.store (holding); shownRnd.store (recording);
        shownArp.store (arpMode > 0 || seqPlay); shownWave.store (waveSel); shownType.store (typeSel);
    }

private:
    std::array<int, 13> key {}, playedOct {};
    std::array<bool, 13> keyDown {};
    std::array<int, 32> held {};
    std::array<std::atomic<int>, kSteps> steps {};
    std::atomic<int> len { 0 }, version { 0 };
    int bClock = 0, bOctUp = 0, bOctDn = 0, bEdit = 0, count = 0, note = 48, oct = 0, idx = 0, dir = 1, arpMode = 0, arpOct = 1, transpose = 0, tapSince = 1 << 30;
    bool recording = false, holding = false, seqPlay = false, stepGate = false;
    double phase = 1.0, period = 0.125;
    float bend = 0.0f, glideZ = 0.0f, midiVel = 1.0f;
    EdgeDetector tapE, upE, dnE, extE;

    void press (int n)
    {
        if (holding && physical == 0) count = 0;
        ++physical;
        drop (n);
        if (count < 32) held[(size_t) count++] = n;
        if (recording) record (n);
    }
    void release (int n)
    {
        physical = std::max (0, physical - 1);
        if (! holding) drop (n);
    }
    void drop (int n)
    {
        int w = 0;
        for (int i = 0; i < count; ++i) if (held[(size_t) i] != n) held[(size_t) w++] = held[(size_t) i];
        count = w;
    }
    void record (int n)
    {
        const int l = len.load();
        if (l >= kSteps) return;
        steps[(size_t) l].store (n);
        len.store (l + 1);
        ++version;
    }
    void randomPattern()
    {
        static const int scale[8] = { 0, 3, 5, 7, 10, 12, 15, 7 };
        for (int i = 0; i < 16; ++i)
        {
            const float r = noise.next();
            steps[(size_t) i].store (r > 0.7f ? -1 : 36 + scale[(int) (std::abs (noise.next()) * 7.99f) & 7]);
        }
        len.store (16);
        seqPlay = true;
        ++version;
    }
    void advance()
    {
        if (seqPlay)
        {
            const int l = len.load();
            idx %= std::max (1, l);
            const int v = steps[(size_t) idx].load();
            stepGate = v >= 0;
            if (stepGate) { note = v + (count > 0 ? held[(size_t) (count - 1)] - 48 : 0); trigger = true; }
            idx = (idx + 1) % std::max (1, l);
            return;
        }
        stepGate = count > 0;
        if (! stepGate) return;
        std::array<int, 32> sorted = held;
        std::sort (sorted.begin(), sorted.begin() + count);
        const int total = count * arpOct;
        int pos;
        if (arpMode == 1) { pos = idx % total; idx = (pos + 1) % total; }
        else if (arpMode == 2)
        {
            pos = clampv (idx, 0, total - 1);
            if (pos >= total - 1) dir = -1; else if (pos <= 0) dir = 1;
            idx = pos + (total > 1 ? dir : 0);
        }
        else pos = (int) (std::abs (noise.next()) * 0.999f * (float) total);
        note = sorted[(size_t) (pos % count)] + 12 * (pos / count);
        trigger = true;
    }
    int physical = 0;

protected:
    void resetAll() { resetKeys(); physical = 0; seqPlay = false; stepGate = false; playedOct = {}; }
};

// ================================================================ Ostkueste: VCO, Mehrfachfilter, ADSR
class OstBiest : public Critter
{
public:
    OstBiest() : Critter ("x_eastbiest_synth", 1500, 956, 3)
    {
        face (0xff14171a, 0xff0b0d0f, true);
        box (20, 92, 330, 605); box (325, 92, 645, 605); box (628, 92, 940, 502); box (955, 108, 1100, 330); box (955, 385, 1100, 605);
        tint (1270, 55, "OST-BIEST", 14, kWht);
        constexpr uint32_t kB = 0xff2f6fd0, kG = 0xff2f9a6a;

        pFine = kn ("fine", "Fine", 0.5f, 67, 160, 66, "FINE", kB); pGlide = kn ("glide", "Glide", 0.0f, 222, 160, 66, "GLIDE", kB);
        tint (172, 298, "OSCILLATOR", 6, kWht);
        pFm = kn ("fm", "FM Amount", 0.0f, 67, 383, 74, "FM", kB); pWidth = kn ("width", "Width", 0.0f, 222, 383, 74, "WIDTH", kB);
        const char* wn[4] = { "SIN", "TRI", "SAW", "SQR" };
        for (int i = 0; i < 4; ++i) { led (67.0f + 74.0f * (float) i, 527, 14, kYl, "@wave", i); text (67.0f + 74.0f * (float) i, 566, wn[i], 3); }

        pCut = kn ("cutoff", "Cutoff", 0.6f, 470, 213, 168, nullptr, kG); tint (485, 348, "FILTER", 6, kWht);
        const char* tn[3] = { "LP", "BP", "HP" };
        for (int i = 0; i < 3; ++i) { led (410.0f + 75.0f * (float) i, 378, 14, kYl, "@type", i); text (410.0f + 75.0f * (float) i, 415, tn[i], 3); }
        pCutMod = kn ("cutmod", "Cut Mod", 0.6f, 393, 502, 76, "CUT MOD", kG); pRes = kn ("resonance", "Resonance", 0.2f, 545, 502, 76, "RESONANCE", kG);

        pA = kn ("attack", "Attack", 0.05f, 712, 160, 78, "ATTACK", kB); pD = kn ("decay", "Decay", 0.4f, 868, 160, 78, "DECAY", kB);
        tint (792, 283, "ENVELOPE", 6, kWht);
        pS = kn ("sustain", "Sustain", 0.6f, 712, 383, 78, "SUSTAIN", kB); pR = kn ("release", "Release", 0.3f, 868, 383, 78, "RELEASE", kB);
        tint (1027, 150, "VOL", 5, kWht); pVol = kn ("volume", "Volume", 0.7f, 1035, 225, 70, nullptr, kG);
        pLfo = kn ("lforate", "LFO Rate", 0.4f, 1035, 503, 70, nullptr, kG); tint (1027, 578, "LFO", 5, kWht); led (1027, 412, 14, kRd, "@lfo", 1);
        const char* sl[4] = { "CLOCK", "HOLD", "REC", "ARP" };
        const char* sk[4] = { "@clk", "@hold", "@rnd", "@arp" };
        for (int i = 0; i < 4; ++i) { led (684.0f + 74.0f * (float) i, 543, 14, kYl, sk[i], 1); text (684.0f + 74.0f * (float) i, 578, sl[i], 3); }

        const float x[4] = { 1155, 1243, 1333, 1421 }, y[5] = { 152, 248, 345, 442, 538 };
        iPitch = in_ ("pitch", "Osc Pitch In", x[0], y[0], "O.PITCH"); oVca = out_ ("vcaout", "VCA Out", x[3], y[0], "V.OUT");
        oGate = out_ ("mgate0", "Keyboard Gate", x[1], y[0], "KB.G"); oKb = out_ ("kbcv", "Keyboard CV", x[2], y[0], "KB.CV");
        iFm = in_ ("fmin", "Osc FM In", x[0], y[1], "O.FM"); iClk = in_ ("clkin", "Clock In", x[1], y[1], "CLK IN");
        oClk = out_ ("clkout", "Clock Out", x[2], y[1], "CLK"); oOsc = out_ ("oscout", "Osc Out", x[3], y[1], "O.OUT");
        iPw = in_ ("pwin", "Pulse Width In", x[0], y[2], "O.PW"); iEnv = in_ ("envin", "Env Gate In", x[1], y[2], "E.IN"); oFlt = out_ ("filtout", "Filter Out", x[3], y[2], "F.OUT");
        iCut = in_ ("cutin", "Cutoff In", x[0], y[3], "F.CUT"); iVcaIn = in_ ("vcain", "VCA In", x[1], y[3], "V.IN"); oEnv = out_ ("envout", "Env Out", x[3], y[3], "E.OUT");
        iFin = in_ ("filtin", "Filter In", x[0], y[4], "F.IN"); iVcaMod = in_ ("vcamod", "VCA Mod In", x[1], y[4], "V.MOD"); oLfo = out_ ("lfoout", "LFO Out", x[3], y[4], "L.OUT");

        static const char* fn[13] = { "WAVE", "FILT TYPE", "HOLD", "LFO RANGE", "ARP MODE", "RESET", "RECORD", "TRANSPOSE", "REST", "ARP RANGE", "SEQ PLAY", "RANDOM", "CLEAR" };
        keyboard (680, 825, fn);
    }

    void prepare (double s) override { sampleRate = s; reset(); }
    void reset() override { resetAll(); waveSel = 2; typeSel = 0; lfoRange = 1; osc.reset(); env.reset(); flt.reset(); lfoPh = 0.0; }

    void process (int n) override
    {
        std::array<MidiEv, 64> events;
        const int numEv = collectMidi (ctx, n, events);
        int ev = 0;
        scanKeys (4, 6);
        const float sr = (float) sampleRate;
        for (int i = 0; i < n; ++i)
        {
            while (ev < numEv && events[(size_t) ev].pos <= i) midi (events[(size_t) ev++]);
            run (in (iClk), i, isConnected (iClk), p (pGlide));
            out (oKb)[i] = pitchKey;
            out (oGate)[i] = gate ? 1.0f : 0.0f;
            out (oClk)[i] = clockNow ? 1.0f : 0.0f;

            const float base = lfoRange == 0 ? 0.03f : (lfoRange == 1 ? 0.4f : 8.0f);
            lfoPh += std::min (base * std::pow (60.0f, p (pLfo)), 0.4f * sr) / sr;
            lfoPh -= std::floor (lfoPh);
            const float lfo = 1.0f - 4.0f * std::abs ((float) lfoPh - 0.5f);
            out (oLfo)[i] = lfo;

            if (trigger && env.gate && ! isConnected (iEnv)) env.gate = false;
            const float eg = sig (iEnv, i, gate ? 1.0f : 0.0f);
            const float e = env.process (eg, 0.001f + std::pow (p (pA), 3.0f) * 6.0f, 0.003f + std::pow (p (pD), 3.0f) * 8.0f, p (pS),
                                         0.003f + std::pow (p (pR), 3.0f) * 8.0f, 0.0f, sampleRate);
            out (oEnv)[i] = e;

            const float pitch = sig (iPitch, i, pitchKey) + (p (pFine) - 0.5f) / 6.0f + sig (iFm, i, lfo) * p (pFm) * p (pFm) * 2.0f;
            float s, t, saw, pulse;
            osc.tick ((double) kC4Hz * std::exp2 (clampv (pitch, -8.0f, 7.0f)), sampleRate, clampv (0.5f - 0.45f * p (pWidth) + 0.4f * sig (iPw, i), 0.05f, 0.95f), false, s, t, saw, pulse);
            const float v = waveSel == 0 ? s : (waveSel == 1 ? t : (waveSel == 2 ? saw : pulse));
            out (oOsc)[i] = v;

            const float fc = 20.0f * std::exp2 (p (pCut) * 10.0f + sig (iCut, i, e) * (p (pCutMod) - 0.5f) * 10.0f);
            float lp, bp, hp;
            flt.process (sig (iFin, i, v), clampv (fc, 10.0f, 20000.0f), 0.6f + p (pRes) * p (pRes) * 16.0f, sampleRate, lp, bp, hp);
            // LP, BP, HP und die Mischungen daraus
            const float f = typeSel == 0 ? lp : typeSel == 1 ? bp : typeSel == 2 ? hp : typeSel == 3 ? 0.7f * (lp + bp) : typeSel == 4 ? 0.7f * (bp + hp) : 0.7f * (lp + hp);
            out (oFlt)[i] = sat (f);

            const float amp = clampv (sig (iVcaMod, i, e), 0.0f, 1.3f);
            out (oVca)[i] = sat (sig (iVcaIn, i, sat (f)) * amp * p (pVol) * 1.3f);
        }
        showStates();
        shownLfo.store (lfoPh < 0.5);
    }

private:
    int pFine, pGlide, pFm, pWidth, pCut, pCutMod, pRes, pA, pD, pS, pR, pVol, pLfo, iPitch, oVca, oGate, oKb, iFm, iClk, oClk, oOsc,
        iPw, iEnv, oFlt, iCut, iVcaIn, oEnv, iFin, iVcaMod, oLfo;
    Vco osc;
    Adsr env;
    Svf flt;
    double lfoPh = 0.0;
};

// ================================================================ Westkueste: VCO, Wellenfalter, Dynamik-Gatter
class WestPlage : public Critter
{
public:
    WestPlage() : Critter ("x_westplage_synth", 1500, 950, 3)
    {
        face (0xff121212, 0xff090909, true);
        constexpr uint32_t kY = 0xffd4e23a;
        box (25, 95, 215, 590); box (655, 95, 1105, 385);
        tint (148, 72, "OSCILLATOR", 6, kWht); tint (470, 72, "WAVE CONTOUR", 6, kWht); tint (895, 72, "DYNAMICS", 6, kWht);
        tint (1265, 65, "WEST-PLAGE", 12, kY);

        pFine = kn ("fine", "Fine", 0.5f, 92, 170, 72, "FINE", kY); pFm = kn ("fm", "FM Amount", 0.0f, 92, 497, 72, "FM", kY);
        const char* wn[3] = { "SIN", "TRI", "SAW" };
        for (int i = 0; i < 3; ++i) { led (108, 305.0f + 45.0f * (float) i, 14, kY, "@wave", i); text (68, 305.0f + 45.0f * (float) i, wn[i], 3); }
        pFold = kn ("fold", "Fold", 0.25f, 345, 285, 170, "FOLD", kWht);
        pRes = kn ("resonance", "Resonance", 0.1f, 547, 172, 68, "RESONANCE", kY); pFoldMod = kn ("foldmod", "Fold Mod", 0.5f, 547, 387, 68, "FOLD MOD", kY);
        pSus = kn ("sustain", "Sustain", 0.7f, 720, 172, 76, "SUSTAIN", kY); pRel = kn ("release", "Release", 0.35f, 868, 235, 76, "RELEASE", kY);
        pRelMod = kn ("releasemod", "Release Mod", 0.5f, 1027, 172, 76, "REL MOD", kY);
        pLfo = kn ("lforate", "LFO Rate", 0.4f, 720, 502, 72, "LFO", kY); pGlide = kn ("glide", "Glide", 0.0f, 868, 502, 72, "GLIDE", kY);
        pVol = kn ("volume", "Volume", 0.7f, 1025, 502, 72, "VOLUME", kY); led (718, 408, 14, kOr, "@lfo", 1);
        const char* sl[4] = { "CLOCK", "HOLD", "REC", "SEQ" };
        const char* sk[4] = { "@clk", "@hold", "@rnd", "@arp" };
        for (int i = 0; i < 4; ++i) { led (253.0f + 109.0f * (float) i, 537, 16, kY, sk[i], 1); text (253.0f + 109.0f * (float) i, 575, sl[i], 3); }

        const float x[4] = { 1148, 1237, 1325, 1411 }, y[5] = { 150, 246, 342, 438, 533 };
        iPitch = in_ ("pitch", "Pitch In", x[0], y[0], "PITCH"); oOut = out_ ("output", "Output", x[3], y[0], "OUTPUT");
        oEnv = out_ ("envout", "Dynamics Env Out", x[1], y[0], "ENV"); oKb = out_ ("kbcv", "Keyboard CV", x[2], y[0], "KB.CV");
        iSync = in_ ("syncin", "Sync In", x[0], y[1], "SYNC"); iClk = in_ ("clkin", "Clock In", x[1], y[1], "CLK IN");
        oClk = out_ ("clkout", "Clock Out", x[2], y[1], "CLK OUT"); oFold = out_ ("foldout", "Fold Out", x[3], y[1], "FOLD OUT");
        iFm = in_ ("fmin", "FM In", x[0], y[2], "FM"); iDyn = in_ ("dynin", "Dynamics In", x[1], y[2], "DYN IN");
        oPit = out_ ("mpitch", "Sequence Pitch Out", x[2], y[2], "PITCH"); oOsc = out_ ("oscout", "Osc Out", x[3], y[2], "OSC OUT");
        iFin = in_ ("foldin", "Fold In", x[0], y[3], "FOLD IN"); iDynMod = in_ ("dynmod", "Dynamics Mod In", x[1], y[3], "DYN MOD");
        oGate = out_ ("mgate", "Sequence Gate Out", x[2], y[3], "GATE"); oSqr = out_ ("lfosqr", "LFO Square Out", x[3], y[3], "LFO SQR");
        iFmod = in_ ("foldmodin", "Fold Mod In", x[0], y[4], "FOLD MOD"); iDynG = in_ ("dyngate", "Dynamics Gate In", x[1], y[4], "DYN GATE");
        oMulti = out_ ("multi", "Multi Out (Random)", x[2], y[4], "MULTI"); oTri = out_ ("lfotri", "LFO Triangle Out", x[3], y[4], "LFO TRI");

        static const char* fn[13] = { "OSC WAVE", "GATE MODE", "HOLD", "LFO RANGE", "ARP MODE", "RESET", "RECORD", "TRANSPOSE", "REST", "OCTAVES", "SEQ PLAY", "GENERATE", "CLEAR" };
        keyboard (675, 818, fn);
    }

    void prepare (double s) override { sampleRate = s; reset(); }
    void reset() override { resetAll(); waveSel = 0; typeSel = 0; lfoRange = 1; osc.reset(); lpg.reset(); lfoPh = 0.0; level = 0.0f; fbZ = 0.0f; rnd = 0.0f; syncE = {}; }

    void process (int n) override
    {
        std::array<MidiEv, 64> events;
        const int numEv = collectMidi (ctx, n, events);
        int ev = 0;
        scanKeys (3, 2);   // Gattermodus: Tiefpassgatter oder reiner Verstaerker
        const float sr = (float) sampleRate;
        for (int i = 0; i < n; ++i)
        {
            while (ev < numEv && events[(size_t) ev].pos <= i) midi (events[(size_t) ev++]);
            run (in (iClk), i, isConnected (iClk), p (pGlide));
            out (oKb)[i] = pitchKey;
            out (oPit)[i] = pitchKey;
            out (oGate)[i] = gate ? 1.0f : 0.0f;
            out (oClk)[i] = clockNow ? 1.0f : 0.0f;
            if (clockNow) rnd = noise.next();
            out (oMulti)[i] = rnd;

            const float base = lfoRange == 0 ? 0.03f : (lfoRange == 1 ? 0.4f : 8.0f);
            lfoPh += std::min (base * std::pow (60.0f, p (pLfo)), 0.4f * sr) / sr;
            lfoPh -= std::floor (lfoPh);
            const float lfo = 1.0f - 4.0f * std::abs ((float) lfoPh - 0.5f);
            out (oTri)[i] = lfo;
            out (oSqr)[i] = lfoPh < 0.5 ? 1.0f : 0.0f;

            const float pitch = sig (iPitch, i, pitchKey) + (p (pFine) - 0.5f) / 6.0f + sig (iFm, i, lfo) * p (pFm) * p (pFm) * 2.0f;
            float s, t, saw, pulse;
            osc.tick ((double) kC4Hz * std::exp2 (clampv (pitch, -8.0f, 7.0f)), sampleRate, 0.5f, syncE.rising (sig (iSync, i)), s, t, saw, pulse);
            const float v = waveSel == 0 ? s : (waveSel == 1 ? t : saw);
            out (oOsc)[i] = v;

            const float fm = clampv (p (pFold) + sig (iFmod, i, lfo) * (p (pFoldMod) - 0.5f) * 1.6f, 0.0f, 1.0f);
            const float drive = sig (iFin, i, v) * (1.0f + fm * 7.0f) + fbZ * p (pRes) * 2.2f;
            const float folded = std::sin (drive * kPi * 0.5f);
            fbZ += 0.35f * (folded - fbZ);
            out (oFold)[i] = folded;

            const float eg = sig (iDynG, i, gate ? 1.0f : 0.0f);
            const float relKnob = clampv (p (pRel) + sig (iDynMod, i, lfo) * (p (pRelMod) - 0.5f) * 0.8f, 0.0f, 1.0f);
            const float rel = 0.004f + relKnob * relKnob * relKnob * 6.0f;
            if (eg > 0.5f)
            {
                if (trigger) level = 1.0f;
                const float target = std::max (p (pSus), trigger ? 1.0f : 0.0f);
                level += (target - level) * (1.0f - std::exp (-1.0f / ((target > level ? 0.002f : 0.12f) * sr)));
            }
            else
                level *= decayCoef (rel, sampleRate);
            out (oEnv)[i] = level;

            float lp, bp, hp;
            lpg.process (sig (iDyn, i, folded), 30.0f * std::exp2 (level * 9.3f), 0.8f, sampleRate, lp, bp, hp);
            const float y = typeSel == 0 ? lp * std::min (1.0f, level * 1.5f) : sig (iDyn, i, folded) * level;
            out (oOut)[i] = sat (y * p (pVol) * 1.2f);
        }
        showStates();
        shownLfo.store (lfoPh < 0.5);
    }

private:
    int pFine, pFm, pFold, pRes, pFoldMod, pSus, pRel, pRelMod, pLfo, pGlide, pVol, iPitch, oOut, oEnv, oKb, iSync, iClk, oClk, oFold, iFm, iDyn,
        oPit, oOsc, iFin, iDynMod, oGate, oSqr, iFmod, iDynG, oMulti, oTri;
    Vco osc;
    Svf lpg;
    EdgeDetector syncE;
    double lfoPh = 0.0;
    float level = 0.0f, fbZ = 0.0f, rnd = 0.0f;
};

// ================================================================ Ein VCO mit Sub, 18-dB-Filter, zwei LFOs
class AUno : public Panel
{
public:
    AUno() : Panel ("x_auno_synth", 1500, 1167, 3)
    {
        face (0xff1b1b1f, 0xff101013, true);
        box (48, 62, 434, 500); box (446, 62, 888, 290); box (896, 62, 1456, 280); box (1098, 292, 1456, 500); box (48, 512, 434, 736);
        box (48, 746, 434, 972); box (446, 512, 1456, 972); box (48, 984, 1456, 1108);
        tint (750, 1135, "A-UNO", 9, kWht);
        tint (240, 85, "MIDI INTERFACE", 4, kWht); tint (704, 85, "VCO", 6, kWht); tint (1213, 312, "VCA", 5, kWht);
        tint (268, 532, "LFO 1 - S&H", 4, kWht); tint (262, 766, "LFO 2", 4, kWht); tint (1226, 532, "18 DB VCF", 4, kWht); tint (950, 738, "ENVELOPE GENERATOR", 4, kWht);

        pMidi = sw ("midicv", "MIDI to CV", { "Off", "On" }, 1, 142, 215, 30); text (142, 144, "MIDI TO CV", 3);
        pVel = sw ("keyvel", "Key Vel FEG", { "Off", "On" }, 0, 338, 215, 30); text (338, 144, "KEY VEL FEG", 3);
        led (240, 198, 30, kOr, "@act", 1); text (240, 268, "ACT", 3);
        pGlide = kn ("glide", "Glide", 0.0f, 142, 420, "GLIDE"); pBend = kn ("bend", "Bend Amount", 0.17f, 335, 420, "BEND AMT");

        pTune = kn ("tune", "Tune", 0.5f, 540, 200, "TUNE");
        pOct = sw ("octave", "Octave", { "16'", "8'", "4'" }, 1, 704, 188, 34); text (704, 270, "OCTAVE", 3);
        pWave = sw ("wave", "Wave", { "Saw", "Tri", "Sqr" }, 0, 832, 185, 34); text (832, 128, "SQR", 3); text (832, 252, "SAW", 3);
        pPwm = kn ("pwm", "PWM", 0.0f, 540, 420, "PWM");
        pPwmSrc = sw ("pwmsrc", "PWM Source", { "Man", "LFO 1" }, 0, 704, 415, 30); text (704, 353, "LFO 1", 3); text (704, 478, "MAN", 3);
        pFmSrc = sw ("fmsrc", "FM Source", { "LFO 2", "EG", "LFO 1" }, 0, 834, 415, 34); text (834, 353, "LFO 1", 3); text (834, 478, "LFO 2", 3);
        pFm = kn ("fmamt", "FM Amount", 0.0f, 992, 420, "FM AMT");

        pLvco = kn ("vcolevel", "VCO Level", 0.8f, 995, 195, "VCO LEVEL"); pLsub = kn ("sublevel", "Sub Level", 0.4f, 1175, 195, "SUB LEVEL");
        pLnoise = kn ("noiselevel", "Noise Level", 0.0f, 1360, 195, "NOISE LEVEL");
        pVca = sw ("vcasrc", "VCA Source", { "Filter EG", "Hold", "Gate+Rel" }, 0, 1185, 405, 34); text (1185, 350, "GATE+REL", 3); text (1185, 462, "FILTER EG", 3);
        pMain = kn ("main", "Main Out", 0.7f, 1362, 415, "MAIN OUT");

        const juce::StringArray ranges { "Slow", "Mid", "Fast" };
        pR1 = kn ("lfo1rate", "LFO 1 Rate", 0.5f, 142, 640, "RATE"); pG1 = sw ("lfo1range", "LFO 1 Range", ranges, 1, 268, 630, 34);
        pS1 = k ("lfo1shape", "LFO 1 Shape", 0.5f, 382, 582, 58, nullptr, kBlk, kWht);
        pW1 = sw ("lfo1wave", "LFO 1 Wave", { "Pulse", "Random", "Triangle" }, 2, 380, 682, 30); led (80, 543, 20, kRd, "@lfo1", 1);
        pR2 = kn ("lfo2rate", "LFO 2 Rate", 0.55f, 142, 875, "RATE"); pG2 = sw ("lfo2range", "LFO 2 Range", ranges, 1, 268, 868, 34);
        pS2 = k ("lfo2shape", "LFO 2 Shape", 0.5f, 382, 818, 58, nullptr, kBlk, kWht);
        pW2 = sw ("lfo2wave", "LFO 2 Wave", { "Pulse", "Triangle" }, 1, 380, 918, 26); led (80, 785, 20, kRd, "@lfo2", 1);

        pCut = kn ("frequency", "Frequency", 0.55f, 540, 635, "FREQUENCY"); pRes = kn ("resonance", "Resonance", 0.3f, 727, 635, "RESONANCE");
        pDist = kn ("dist", "Distortion", 0.1f, 912, 635, "DIST"); pTrk = kn ("tracking", "Tracking", 0.5f, 1097, 635, "TRK");
        pFsrc = sw ("vcffmsrc", "VCF FM Source", { "LFO 2", "LFO 1" }, 1, 1226, 632, 30); text (1226, 574, "LFO 1", 3); text (1226, 694, "LFO 2", 3);
        pFfm = kn ("vcffm", "VCF FM", 0.0f, 1362, 635, "FM");
        pA = kn ("attack", "Attack", 0.05f, 540, 872, "ATTACK"); pD = kn ("decay", "Decay", 0.35f, 727, 872, "DECAY");
        pS = kn ("sustain", "Sustain", 0.5f, 912, 872, "SUSTAIN"); pR = kn ("release", "Release", 0.3f, 1097, 872, "RELEASE");
        pRange = sw ("egrange", "EG Range", ranges, 0, 1227, 870, 34); text (1227, 812, "MID", 3); text (1227, 928, "SLOW", 3);
        pEg = kn ("egamt", "EG Amount", 0.5f, 1362, 872, "EG AMT");

        const float jy = 1040;
        iVoct = ji ("voct", "1V/Oct In", 107, jy, "1V/OCT", 46); iGate = ji ("gatein", "Gate In", 210, jy, "GATE", 46);
        iPwmCv = ji ("pwmcv", "PWM CV In", 315, jy, "PWM", 46); iFlt = ji ("fltcv", "Filter CV In", 420, jy, "FLT", 46);
        iVcaCv = ji ("vcacv", "VCA CV In", 528, jy, "VCA", 46); iExt = ji ("extin", "External In", 635, jy, "EXT IN", 46);
        oVco = jo ("vcoout", "VCO Out", 755, jy, "VCO", 46); oVcf = jo ("vcfout", "VCF Out", 862, jy, "VCF", 46);
        oEg = jo ("egout", "EG Out", 970, jy, "EG", 46); oL1 = jo ("lfo1out", "LFO 1 Out", 1078, jy, "LFO 1", 46);
        oL2 = jo ("lfo2out", "LFO 2 Out", 1185, jy, "LFO 2", 46); oPh = jo ("phones", "Phones", 1292, jy, "PHONES", 46); oMain = jo ("mainout", "Main Out", 1398, jy, "MAIN", 46);
    }

    void prepare (double s) override { sampleRate = s; reset(); }
    void reset() override { mono.reset(); osc.reset(); env.reset(); ladder.reset(); ph1 = ph2 = 0.0; sh = 0.0f; glideZ = 0.0f; vel = 1.0f; rel = 0.0f; sub = 1.0f; }
    int panelState (const juce::String& key) const override
    {
        if (key == "@act") return shownAct.load();
        if (key == "@lfo1") return shown1.load();
        if (key == "@lfo2") return shown2.load();
        return -1;
    }

    void process (int n) override
    {
        std::array<MidiEv, 64> events;
        const int numEv = collectMidi (ctx, n, events);
        int ev = 0;
        const float sr = (float) sampleRate;
        const bool useMidi = sel (pMidi) == 1;
        for (int i = 0; i < n; ++i)
        {
            while (ev < numEv && events[(size_t) ev].pos <= i)
            {
                const auto& e = events[(size_t) ev++];
                if (! useMidi) continue;
                if ((e.status & 0xF0) == 0x90 && e.d2 > 0) vel = (float) e.d2 / 127.0f;
                mono.handle (e);
            }
            const float key = (float) (mono.note - 60) / 12.0f + mono.bend * p (pBend);
            glideZ += (key - glideZ) * (1.0f - std::exp (-1.0f / ((0.001f + p (pGlide) * p (pGlide) * 0.4f) * sr)));
            const float gate = useMidi && mono.gate ? 1.0f : 0.0f;

            const float l1 = lfo (ph1, p (pR1), sel (pG1), p (pS1), sel (pW1) == 0 ? 0 : (sel (pW1) == 1 ? 1 : 2), sr, true);
            const float l2 = lfo (ph2, p (pR2), sel (pG2), p (pS2), sel (pW2) == 0 ? 0 : 2, sr, false);
            out (oL1)[i] = l1;
            out (oL2)[i] = l2;

            static const float aMax[3] = { 8.0f, 2.5f, 1.0f }, dMax[3] = { 40.0f, 15.0f, 3.0f };
            const int rg = sel (pRange);                                   // Slow, Mid, Fast
            const float g = sig (iGate, i, gate);
            const float release = 0.002f + std::pow (p (pR), 3.0f) * dMax[rg];
            const float e = env.process (g, 0.001f + std::pow (p (pA), 3.0f) * aMax[rg], 0.003f + std::pow (p (pD), 3.0f) * dMax[rg], p (pS), release, 0.0f, sampleRate);
            out (oEg)[i] = e;

            const int fsrc = sel (pFmSrc);
            const float mod = fsrc == 0 ? l2 : (fsrc == 1 ? e : l1);
            const float pitch = sig (iVoct, i, glideZ) + (float) (sel (pOct) - 1) + (p (pTune) - 0.5f) * 2.0f + mod * p (pFm) * p (pFm) * 2.0f;
            const float width = sel (pPwmSrc) == 0 ? 0.5f - 0.47f * p (pPwm) : 0.5f - 0.45f * p (pPwm) * l1;
            float s, t, saw, pulse;
            osc.tick ((double) kC4Hz * std::exp2 (clampv (pitch, -8.0f, 7.0f)), sampleRate, clampv (width + 0.45f * sig (iPwmCv, i), 0.03f, 0.97f), false, s, t, saw, pulse);
            if (osc.wrapped) sub = -sub;
            const int w = sel (pWave);
            const float v = w == 0 ? saw : (w == 1 ? t : pulse);
            out (oVco)[i] = v;

            const float mix = 0.6f * (v * p (pLvco) + sub * p (pLsub) + noise.next() * p (pLnoise)) + sig (iExt, i);
            const float x = std::tanh (mix * (1.0f + p (pDist) * 6.0f)) * (1.0f - 0.35f * p (pDist));
            const float velAmt = sel (pVel) == 1 ? vel : 1.0f;
            const float oct = p (pCut) * 10.0f + e * velAmt * (p (pEg) - 0.5f) * 12.0f + sig (iVoct, i, glideZ) * p (pTrk)
                              + (sel (pFsrc) == 0 ? l2 : l1) * p (pFfm) * p (pFfm) * 4.0f + sig (iFlt, i) * 4.0f;
            float lp12 = 0.0f;
            const float lp24 = ladder.process (x, clampv (20.0f * std::exp2 (oct), 10.0f, 20000.0f), p (pRes) * 1.15f, 1.1f, sampleRate, &lp12);
            const float f = sat ((lp24 + lp12) * 0.75f);                  // Mitte aus 12 und 24 dB
            out (oVcf)[i] = f;

            const int vca = sel (pVca);                                   // Filter EG, Hold, Gate+Rel
            rel = g > 0.5f ? std::min (1.0f, rel + 1.0f / (0.003f * sr)) : rel * decayCoef (release, sampleRate);
            const float level = clampv ((vca == 0 ? e : (vca == 1 ? 1.0f : rel)) + sig (iVcaCv, i), 0.0f, 1.3f);
            const float y = sat (f * level * p (pMain) * 1.4f);
            out (oMain)[i] = y;
            out (oPh)[i] = y;
        }
        shownAct.store (mono.gate); shown1.store (ph1 < 0.5); shown2.store (ph2 < 0.5);
    }

private:
    int kn (const char* id, const char* name, float def, float x, float y, const char* label)
    {
        const int i = k (id, name, def, x, y, 92, nullptr, kBlk, kWht);
        text (x, y - 92.0f, label, 3);
        return i;
    }
    /** wave: 0 Puls, 1 Zufallsstufen, 2 Dreieck/Rampe. */
    float lfo (double& ph, float rate, int range, float shape, int wave, float sr, bool first)
    {
        const float lo = range == 0 ? 0.1f : (range == 1 ? 3.0f : 85.0f), hi = range == 0 ? 3.0f : (range == 1 ? 100.0f : 2400.0f);
        ph += std::min (lo * std::pow (hi / lo, rate), 0.4f * sr) / sr;
        if (ph >= 1.0) { ph -= std::floor (ph); if (first) sh = noise.next(); }
        const float x = (float) ph, sk = 0.01f + 0.98f * shape;
        if (wave == 0) return x < sk ? 1.0f : -1.0f;
        if (wave == 1) return sh;
        return x < sk ? 2.0f * x / sk - 1.0f : 1.0f - 2.0f * (x - sk) / (1.0f - sk);
    }

    int pMidi, pVel, pGlide, pBend, pTune, pOct, pWave, pPwm, pPwmSrc, pFmSrc, pFm, pLvco, pLsub, pLnoise, pVca, pMain, pR1, pG1, pS1, pW1,
        pR2, pG2, pS2, pW2, pCut, pRes, pDist, pTrk, pFsrc, pFfm, pA, pD, pS, pR, pRange, pEg, iVoct, iGate, iPwmCv, iFlt, iVcaCv, iExt,
        oVco, oVcf, oEg, oL1, oL2, oPh, oMain;
    Noise noise;
    blocks::MonoMidi mono;
    Vco osc;
    Adsr env;
    Ladder ladder;
    double ph1 = 0.0, ph2 = 0.0;
    float sh = 0.0f, glideZ = 0.0f, vel = 1.0f, rel = 0.0f, sub = 1.0f;
    std::atomic<int> shownAct { 0 }, shown1 { 0 }, shown2 { 0 };
};
} // namespace

void registerDeviceBeast (std::vector<ModuleType>& list)
{
    more::addType<OstBiest> (list, "x_eastbiest_synth", "Ost-Biest Semi-Modular", "Sources");
    more::addType<WestPlage> (list, "x_westplage_synth", "West-Plage Semi-Modular", "Sources");
    more::addType<AUno> (list, "x_auno_synth", "A-Uno Mono-Synth", "Sources");
}
} // namespace mod
