/* Sechsfacher Segmentgenerator und vierfacher VCA/Mixer als Rack-Module (eigene Naeherungen). */
#include "DeviceMore.h"
#include "ModuleFactory.h"

namespace mod
{
namespace
{
using namespace more;

// ================================================================ Segmentgenerator mit sechs Abschnitten
/*
    Typ je Abschnitt: Rampe (gruen), Stufe (orange), Halten (rot). Ein gestecktes Gate beginnt eine neue Gruppe,
    zu der alle folgenden Abschnitte ohne Gate gehoeren. Abschnitte ohne Gate davor stehen fuer sich.
    Eine Gruppe gibt ihr Signal am Ausgang des ersten Abschnitts aus.
*/
class Steps : public Panel
{
public:
    Steps() : Panel ("x_steps_seg", 128, 232, 3)
    {
        face (0xff23252b, 0xff17181c, true);
        tint (64, 9, "STEP SIX", 9, kWht);
        for (int s = 0; s < 6; ++s)
        {
            const std::string n = std::to_string (s + 1);
            const float x = 13.0f + 20.4f * (float) s;
            pShape[s] = k (("shape" + n).c_str(), ("Shape/Time " + n).c_str(), 0.5f, x, 29.0f, 15, n.c_str());
            led (x, 44.0f, 5, kGn, ("@seg" + n).c_str(), 1);
            led (x, 44.0f, 5, kOr, ("@seg" + n).c_str(), 2);
            led (x, 44.0f, 5, kRd, ("@seg" + n).c_str(), 3);
            pType[s] = push (("type" + n).c_str(), ("Type " + n).c_str(), { "Ramp", "Step", "Hold" }, 0, x, 55.0f, 12, kGn, 10);
            pLoop[s] = push (("loop" + n).c_str(), ("Loop " + n).c_str(), { "Off", "Loop" }, 0, x, 68.0f, 7, kSil, 6);
            pLevel[s] = fader (("level" + n).c_str(), ("Level " + n).c_str(), 0.5f, x, 80.0f, 128.0f, kRd);
            iCv[s] = ji (("cv" + n).c_str(), ("CV " + n).c_str(), x, 148.0f);
            iGate[s] = ji (("gate" + n).c_str(), ("Gate " + n).c_str(), x, 172.0f);
            oOut[s] = jo (("out" + n).c_str(), ("Out " + n).c_str(), x, 208.0f);
            text (x, 191.0f, n.c_str(), 5);
        }
        text (64, 19, "SHAPE / TIME", 4);
        text (64, 137, "TIME / LEVEL", 4); text (64, 160.5f, "GATE", 4); text (64, 184, "OUT", 4);
    }

    void prepare (double s) override { Module::prepare (s); reset(); }
    void reset() override { for (auto& g : seg) g = {}; }
    int panelState (const juce::String& key) const override
    {
        if (! key.startsWith ("@seg")) return -1;
        const int s = key.substring (4).getIntValue() - 1;
        return s >= 0 && s < 6 ? shown[s].load (std::memory_order_relaxed) : -1;
    }

    void process (int n) override
    {
        const float sr = (float) sampleRate;
        // Gruppen bilden
        int first[6], last[6], groups = 0;
        for (int s = 0; s < 6; ++s)
        {
            const bool joins = groups > 0 && ! isConnected (iGate[s]) && isConnected (iGate[first[groups - 1]]);
            if (joins) last[groups - 1] = s;
            else { first[groups] = last[groups] = s; ++groups; }
        }

        for (int i = 0; i < n; ++i)
        {
            for (int g = 0; g < groups; ++g)
            {
                const int a0 = first[g], a1 = last[g];
                Seg& st = seg[a0];
                const bool patched = isConnected (iGate[a0]);
                const bool gate = patched && sig (iGate[a0], i) > 0.5f;
                const bool rise = gate && ! st.gate;
                st.gate = gate;
                const float v = a0 == a1 ? single (st, a0, i, patched, rise, sr) : chain (st, a0, a1, i, gate, rise, sr);
                out (oOut[a0])[i] = v;
                for (int s = a0 + 1; s <= a1; ++s)      // innere Ausgaenge: Gate, solange der Abschnitt laeuft
                    out (oOut[s])[i] = st.cur == s && st.running ? 1.0f : 0.0f;
            }
        }
        for (int g = 0; g < groups; ++g)
            for (int s = first[g]; s <= last[g]; ++s)
            {
                const bool active = first[g] == last[g] || seg[first[g]].cur == s;
                const bool blinkOff = on (pLoop[s]) && (blink % 24) < 8;
                shown[s].store (active && ! blinkOff ? sel (pType[s]) + 1 : 0, std::memory_order_relaxed);
            }
        ++blink;
    }

private:
    struct Seg
    {
        double phase = 0.0, sinceRise = 0.0;
        float value = 0.0f, start = 0.0f, held = 0.0f, period = 0.0f;
        int cur = -1;
        bool gate = false, running = false, seen = false;
    };

    float level (int s, int i) const { return clampv (p (pLevel[s]) + sig (iCv[s], i), isConnected (iCv[s]) ? -1.0f : 0.0f, 1.0f); }
    static float seconds (float x) { return 0.001f * std::pow (16000.0f, clampv (x, 0.0f, 1.0f)); }
    static float curve (float t, float shape)
    {
        const float k = std::exp2 ((shape - 0.5f) * 5.0f);
        return std::pow (clampv (t, 0.0f, 1.0f), k);
    }
    static float slew (float from, float to, float amount, float sr)
    {
        if (amount < 0.02f) return to;
        const float tau = amount * amount * 0.5f;
        return from + (to - from) * (1.0f - std::exp (-1.0f / (tau * sr)));
    }

    float single (Seg& st, int s, int i, bool patched, bool rise, float sr)
    {
        st.cur = s; st.running = true;
        const int type = sel (pType[s]);
        const float shape = p (pShape[s]);
        st.sinceRise += 1.0 / sr;
        if (type == 0)
        {
            if (on (pLoop[s]))      // LFO; mit Takt am Gate teilt bzw. vervielfacht der Schieber
            {
                double hz;
                if (patched)
                {
                    if (rise)
                    {
                        if (st.seen) st.period = (float) st.sinceRise;
                        st.seen = true; st.sinceRise = 0.0;
                    }
                    static const float ratio[9] = { 0.25f, 0.333333f, 0.5f, 0.666667f, 1.0f, 1.5f, 2.0f, 3.0f, 4.0f };
                    const int r = clampv ((int) (level (s, i) * 8.99f), 0, 8);
                    hz = st.period > 0.0005f ? ratio[r] / st.period : 0.0;
                }
                else hz = 0.03 * std::pow (10000.0, (double) clampv (level (s, i), 0.0f, 1.0f));
                st.phase += hz / sr;
                st.phase -= std::floor (st.phase);
                const float t = (float) st.phase, peak = 0.5f;
                return t < peak ? curve (t / peak, shape) : curve ((1.0f - t) / (1.0f - peak), shape);
            }
            if (patched)            // abklingende Huellkurve, vom Gate ausgeloest
            {
                if (rise) { st.phase = 0.0; st.seen = true; }
                if (! st.seen) return 0.0f;
                st.phase = std::min (1.0, st.phase + 1.0 / (seconds (level (s, i)) * sr));
                return 1.0f - curve ((float) st.phase, 1.0f - shape);
            }
            st.value = slew (st.value, level (s, i), shape, sr);
            return st.value;
        }
        if (type == 1)              // Abtasten und Halten, mit Gleiten
        {
            if (! patched || rise) st.held = level (s, i);
            st.value = slew (st.value, st.held, shape, sr);
            return st.value;
        }
        // Halten: Verzoegerung der Spannung, mit Gate ein Impuls fester Laenge
        if (patched)
        {
            if (rise) st.sinceRise = 0.0, st.seen = true;
            return st.seen && st.sinceRise < seconds (shape) ? level (s, i) : 0.0f;
        }
        st.value = slew (st.value, level (s, i), shape, sr);
        return st.value;
    }

    float chain (Seg& st, int a0, int a1, int i, bool gate, bool rise, float sr)
    {
        int loopFrom = -1, loopTo = -1;
        for (int s = a0; s <= a1; ++s)
            if (on (pLoop[s])) { if (loopFrom < 0) loopFrom = s; loopTo = s; }

        auto enter = [&st] (int s) { st.cur = s; st.phase = 0.0; st.start = st.value; };
        if (rise) { enter (a0); st.running = true; }
        if (! st.running || st.cur < a0 || st.cur > a1) return st.value;

        const int s = st.cur;
        const int type = sel (pType[s]);
        const float shape = p (pShape[s]);
        auto advance = [&]
        {
            if (loopTo == s && gate) enter (loopFrom);
            else if (s < a1) enter (s + 1);
            else st.running = false;
        };
        if (type == 0)
        {
            const bool nextIsLevel = s < a1 && sel (pType[s + 1]) != 0;
            const float target = nextIsLevel ? level (s + 1, i) : (s == a1 ? 0.0f : 1.0f);
            const float dur = seconds (level (s, i));
            st.phase = std::min (1.0, st.phase + 1.0 / (dur * sr));
            st.value = st.start + (target - st.start) * curve ((float) st.phase, 1.0f - shape);
            if (st.phase >= 1.0) advance();
        }
        else if (type == 1)         // Stufe: wartet auf das Ende des Gates bzw. bleibt in der Schleife
        {
            st.value = slew (st.value, level (s, i), shape, sr);
            if (! gate) advance();
        }
        else                        // Halten: feste Dauer aus dem Regler
        {
            st.value = level (s, i);
            st.phase += 1.0 / (seconds (shape) * sr);
            if (st.phase >= 1.0) advance();
        }
        return st.value;
    }

    int pShape[6], pLevel[6], pType[6], pLoop[6], iCv[6], iGate[6], oOut[6];
    Seg seg[6];
    std::array<std::atomic<int>, 6> shown {};
    int blink = 0;
};

// ================================================================ Vierfach-VCA und Mixer
class QuadVca : public Panel
{
public:
    QuadVca() : Panel ("x_fourplay_vca", 113, 232, 3)
    {
        face (0xff1b1c20, 0xff101114, true);
        tint (56, 9, "QUAD PLAY", 8, kWht);
        static const float ys[4] = { 36.0f, 74.0f, 112.0f, 150.0f };
        for (int c = 0; c < 4; ++c)
        {
            const std::string n = std::to_string (c + 1);
            const float y = ys[c];
            text (14, y - 11.0f, "CV IN", 4);
            iCv[c] = ji (("cv" + n).c_str(), ("CV " + n).c_str(), 14, y + 14.0f);
            led (25, y - 3.0f, 5, kGn, ("@cv" + n).c_str(), 1);
            led (25, y - 3.0f, 5, kRd, ("@cv" + n).c_str(), 2);
            pAtt[c] = k (("cvatt" + n).c_str(), ("CV Amount " + n).c_str(), 1.0f, 42, y - 3.0f, 14, nullptr);
            text (42, y - 15.0f, n.c_str(), 5);
            pBoost[c] = btn (("boost" + n).c_str(), ("Boost " + n).c_str(), 66, y - 10.0f, 11, kSil, false);
            text (66, y - 20.0f, "BOOST", 4);
            pCurve[c] = k (("curve" + n).c_str(), ("Curve " + n).c_str(), 0.5f, 66, y + 9.0f, 11, nullptr, kBlk, kWht);
            pLevel[c] = k (("level" + n).c_str(), ("Level " + n).c_str(), 0.0f, 94, y, 25, nullptr);
            text (94, y + 18.0f, ("LEVEL " + n).c_str(), 4);
            const float x = 16.0f + 27.0f * (float) c;
            iIn[c] = ji (("in" + n).c_str(), ("In " + n).c_str(), x, 188.0f, ("IN " + n).c_str(), -10);
            oOut[c] = jo (("out" + n).c_str(), c == 3 ? "4 / Mix" : ("Out " + n).c_str(), x, 214.0f, c == 3 ? "4/MIX" : ("OUT " + n).c_str(), -10);
        }
    }
    void prepare (double s) override { Module::prepare (s); reset(); }
    void reset() override { for (auto& g : gain) g = 0.0f; }
    int panelState (const juce::String& key) const override
    {
        if (! key.startsWith ("@cv")) return -1;
        const int c = key.substring (3).getIntValue() - 1;
        return c >= 0 && c < 4 ? shown[c].load (std::memory_order_relaxed) : -1;
    }
    void process (int n) override
    {
        const float smooth = 1.0f - std::exp (-1.0f / (0.0005f * (float) sampleRate));
        float peak[4] = {};
        for (int i = 0; i < n; ++i)
        {
            float cv = 0.0f, mix = 0.0f;
            bool patched = false;
            for (int c = 0; c < 4; ++c)
            {
                // CV-Normalisierung: ohne eigenes Kabel gilt die CV des Kanals davor
                if (isConnected (iCv[c])) { cv = sig (iCv[c], i); patched = true; }
                const float amount = patched ? cv * p (pAtt[c]) : 0.0f;
                if (std::abs (amount) > std::abs (peak[c])) peak[c] = amount;
                const float lin = clampv (p (pLevel[c]) + amount, 0.0f, 1.0f);
                const float expo = lin <= 0.0f ? 0.0f : (std::exp2 (lin * 8.0f) - 1.0f) / 255.0f;
                const float g = expo + (lin - expo) * p (pCurve[c]);
                gain[c] += (g * (on (pBoost[c]) ? 2.0f : 1.0f) - gain[c]) * smooth;
                mix += sig (iIn[c], i) * gain[c];
                if (isConnected (oOut[c]) || c == 3)
                {
                    out (oOut[c])[i] = sat (mix);
                    mix = 0.0f;
                }
                else out (oOut[c])[i] = 0.0f;
            }
        }
        for (int c = 0; c < 4; ++c)
            shown[c].store (peak[c] > 0.02f ? 1 : (peak[c] < -0.02f ? 2 : 0), std::memory_order_relaxed);
    }
private:
    int pAtt[4], pBoost[4], pCurve[4], pLevel[4], iCv[4], iIn[4], oOut[4];
    float gain[4] = {};
    std::array<std::atomic<int>, 4> shown {};
};
} // namespace

void registerDeviceEuro (std::vector<ModuleType>& list)
{
    more::addType<Steps> (list, "x_steps_seg", "Step Six Segmentgenerator", "Envelopes");
    more::addType<QuadVca> (list, "x_fourplay_vca", "Quad Play VCA", "Utilities");
}
} // namespace mod
