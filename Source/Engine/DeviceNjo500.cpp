/* Die Effekte aus Njohrr (eigener Synth des Autors) als Kassetten im 500er-Format.
   Die Rechenkerne liegen uebertragen in Njo/NjoFxGen.h (siehe tools/njo/transpile.py). */
#include "DeviceMore.h"
#include "ModuleFactory.h"

#include "Njo/NjoFxGen.h"
#include "Njo/NjoFxTypes.h"

namespace mod
{
namespace
{
using namespace more;
using njofx::F2;
using juce::StringArray;

class NjoSlot : public Panel
{
public:
    explicit NjoSlot (int type) : Panel (("y5_nj" + std::to_string (type)).c_str(), 240, 760, 3), ty (type), def (njofx::kTypes[type])
    {
        face (0xff2a2633, 0xff17151d, true);
        text (120, 22, juce::String (def.name).toUpperCase().toRawUTF8(), 8);
        tint (120, 46, "NJOHRR FX", 5, 0xffff9a3d);

        StringArray modes;
        for (int i = 0; i < 48 && def.modes[i] != nullptr; ++i)
            if (juce::String (def.modes[i]) != "User IR")   // Laden eigener Impulsantworten fehlt hier
                modes.add (def.modes[i]);
        if (modes.size() > 1)
            iMode = stepper ("mode", "Mode", modes, 0, 120, 82);
        if (ty >= 3 && ty <= 7)
            iSync = stepper ("sync", "Sync", { "Free", "8 Bars", "4 Bars", "2 Bars", "1 Bar", "3/4", "1/2", "1/2 T", "1/4 D", "1/4", "1/4 T",
                                               "1/8 D", "1/8", "1/8 T", "1/16 D", "1/16", "1/16 T", "1/32", "1/32 T" }, 0, 120, 122);

        int shown = 0;
        for (int i = 0; i < 6; ++i)
        {
            fixed[i] = def.params[i].name != nullptr ? def.params[i].def : 0.5f;
            if (def.params[i].name == nullptr) continue;
            const juce::String n (def.params[i].name);
            if (n == "Table") { fixed[i] = 0.0f; continue; }
            if (ty == 9 && (n == "Env Amt" || n == "Env Src")) continue;   // keine Huellkurven im Modul
            const float x = shown % 2 == 0 ? 66.0f : 174.0f, y = 190.0f + 110.0f * (float) (shown / 2);
            iP[i] = k (("p" + std::to_string (i + 1)).c_str(), def.params[i].name, fixed[i], x, y, 58);
            text (x, y + 46, n.toUpperCase().toRawUTF8(), 5);
            ++shown;
        }

        iMix = k ("mix", "Mix", def.mix, 66, 522, 52, nullptr, kSil, kBlk);
        text (66, 564, "MIX", 5);
        iOn = sw ("on", "Effect", { "Bypass", "On" }, 1, 174, 522, 18);
        text (174, 564, "IN", 5);

        keyed = ty == 9;
        for (const auto& m : modes)
            keyed = keyed || m.endsWith ("Key");
        int cvs = 0;
        for (int i = 0; i < 6 && cvs < 2; ++i)
            if (iP[i] >= 0)
            {
                const char* id = cvs == 0 ? "cv1" : "cv2";
                cvTarget[cvs] = i;
                iCv[cvs] = ji (id, ("CV " + juce::String (def.params[i].name)).toRawUTF8(), cvs == 0 ? 34.0f : 90.0f, 640,
                               juce::String (def.params[i].name).toUpperCase().substring (0, 8).toRawUTF8(), -28);
                ++cvs;
            }
        if (keyed)
        {
            iGate = ji ("gate", "Gate", 150, 640, "GATE", -28);
            iVoct = ji ("voct", "V/Oct", 206, 640, "V/OCT", -28);
        }

        iInL = ji ("inl", "In L", 34, 718, "IN L", -28);
        iInR = ji ("inr", "In R", 90, 718, "IN R", -28);
        oL = jo ("outl", "Out L", 150, 718, "OUT L", -28);
        oR = jo ("outr", "Out R", 206, 718, "OUT R", -28);
    }

    void prepare (double s) override
    {
        sampleRate = s;
        build();
    }

    void reset() override
    {
        if (core != nullptr)
        {
            core->fxResetSlot (0);
            core->fxDirty.at (0) = true;   // Tabellen (z. B. Waveshaper) neu berechnen
        }
        gateHigh = false;
    }

    void process (int n) override
    {
        auto& c = *core;
        bool dirty = false;

        for (int i = 0; i < 6; ++i)
        {
            float v = iP[i] >= 0 ? p (iP[i]) : fixed[i];
            for (int j = 0; j < 2; ++j)
                if (cvTarget[j] == i && isConnected (iCv[j]))
                    v = juce::jlimit (0.0f, 1.0f, v + in (iCv[j])[0]);
            if (ty == 9 && i == 3) v = 0.5f;
            if (ty == 9 && i == 4) v = 0.0f;
            if (std::abs (v - c.fxP.at (i)) > 1.0e-5f) { c.fxP.at (i) = v; dirty = true; }
        }
        if (iMode >= 0 && sel (iMode) != c.fxMode.at (0)) { c.fxMode.at (0) = sel (iMode); dirty = true; }

        const double bpm = ctx != nullptr && ctx->bpm > 1.0 ? ctx->bpm : 120.0;
        if (std::abs ((float) bpm - c.hostBpm) > 0.01f) { c.hostBpm = (float) bpm; dirty = true; }
        if (iSync >= 0 && sel (iSync) != c.fxSync.at (0)) { c.fxSync.at (0) = sel (iSync); dirty = true; }
        if (ctx != nullptr && ctx->hostPlaying)
            c.fxBeat = ctx->ppq;

        if (iVoct >= 0 && isConnected (iVoct))
        {
            const int note = juce::jlimit (0, 127, 60 + (int) std::lround (12.0f * in (iVoct)[0]));
            if (note != c.fxLastNote) { c.fxLastNote = note; dirty = true; }
        }

        c.fxMix.at (0) = p (iMix);
        c.fxOn.at (0) = on (iOn) ? 1.0f : 0.0f;
        if (dirty)
            c.fxDirty.at (0) = true;

        const double beatStep = bpm / 60.0 / sampleRate;
        for (int i = 0; i < n; ++i)
        {
            if (iGate >= 0)
            {
                const bool g = sig (iGate, i) > 0.5f;
                if (g && ! gateHigh) ++c.fxNoteSeq;
                gateHigh = g;
                c.fxHeld = g;
            }
            const float l = sig (iInL, i), r = sig (iInR, i, l);
            const F2 y = c.fxRunSlot (0, F2 (l, r));
            c.fxBeat += beatStep;
            out (oL)[i] = y[0];
            out (oR)[i] = y[1];
        }
    }

private:
    int ty;
    const njofx::NjoTypeDef& def;
    std::unique_ptr<njofx::NjoFxCore> core;
    float fixed[6] {};
    int iP[6] { -1, -1, -1, -1, -1, -1 };
    int cvTarget[2] { -1, -1 }, iCv[2] { 0, 0 };
    int iMode = -1, iSync = -1, iMix = 0, iOn = 0, iGate = -1, iVoct = -1, iInL = 0, iInR = 0, oL = 0, oR = 0;
    bool keyed = false, gateHigh = false;

    int stepper (const char* id, const char* name, const StringArray& items, int d, float x, float y)
    {
        const int i = addParam (ParamInfo::choice (id, name, items, d));
        const int w = D (214) / 2, h = 14;
        a.add (Abs::K::Param, id, X (x) / 2 - w / 2, X (y) / 2 - h / 2, w, h, 12, 0xffffc98a);
        return i;
    }

    /** Neuer Rechenkern; legt alle Speicher an, damit process() nichts mehr anfordern muss. */
    void build()
    {
        core.reset (new njofx::NjoFxCore());
        auto& c = *core;
        c.sampleRate = sampleRate;
        c.period = 1.0 / sampleRate;
        c.fxInit();
        c.cvInit();
        c.fxGateInit();

        static const float beats[18] = { 32, 16, 8, 4, 3, 2, 1.3333f, 1.5f, 1, 0.6667f, 0.75f, 0.5f, 0.3333f, 0.375f, 0.25f, 0.1667f, 0.125f, 0.0833f };
        for (int i = 0; i < 18; ++i) c.divBeats.at (i) = beats[i];
        for (int b = 0; b < 24; ++b)
        {
            c.wfL.at (b) = 4.907f + 0.4f * (float) b;
            // obere Baender bei kleinen Abtastraten unter der Nyquist-Grenze halten, sonst schwingt die Bank auf
            c.wfG.at (b) = (float) std::tan (std::min (30.0 * std::pow (2.0, 0.4 * b), 0.45 * sampleRate) * juce::MathConstants<double>::pi / sampleRate);
            c.teqP.at (b * 4) = 1.0f;
        }
        c.fxEnvSus.at (0) = 1.0f;
        c.fxEnvRel.at (0) = 0.3f;
        const float env[5] = { 0.3f, 0.6f, 0.4f, 0.5f, 0.0f };
        for (int i = 0; i < 5; ++i) c.fxEnvO.at (i) = env[i];

        c.tblDefault (0);
        c.tblDefault (6);
        c.tblDefault (36);
        c.fxSetType (0, ty);
        for (int i = 0; i < 6; ++i) c.fxP.at (i) = fixed[i];
        c.fxMix.at (0) = def.mix;
        c.fxMode.at (0) = 0;
        c.fxDirty.at (0) = true;
        for (int i = 0; i < 4096; ++i)
        {
            const float x = 0.2f * std::sin ((float) i * 0.05f);
            c.fxRunSlot (0, F2 (x, x));
        }
        c.fxResetSlot (0);
        c.fxDirty.at (0) = true;
    }
};
} // namespace

void registerDeviceNjo500 (std::vector<ModuleType>& list)
{
    for (int t = 1; t <= 41; ++t)
    {
        if (t == 13 || t == 38)   // Parametric/Phase EQ brauchen den Band-Editor
            continue;
        const juce::String id = "y5_nj" + juce::String (t), name = "500 NJ " + juce::String (njofx::kTypes[t].name);
        list.push_back ({ id, name, "500er Njohrr", [t] { return std::unique_ptr<Module> (new NjoSlot (t)); } });
    }
}
} // namespace mod
