#pragma once

#include <juce_core/juce_core.h>
#include <juce_audio_basics/juce_audio_basics.h>

#include <array>
#include <atomic>
#include <cmath>
#include <memory>
#include <utility>
#include <vector>

/*
    Signalkonventionen
    ------------------
    * Audio und CV sind beides Float-Signale, 1 Sample pro Sample (Audiorate).
    * Audio liegt ca. in -1..+1.
    * Pitch-CV: 1 V/Oktave, 0 = C4 (MIDI-Note 60).
    * Gate/Trigger: 0 oder 1 (Schwellen ~0.5).
    * Unverbundene Eingaenge liefern ihren Default-Wert (meist 0, beim VCA 1).
    * Mehrere Kabel auf einem Eingang werden summiert.
*/

namespace mod
{
/** Interne Blockgroesse (groesster Block, den ein Modul je sieht). */
constexpr int kBlock = 64;
/** Verzoegerung einer Rueckkopplung in Samples; mit Schleife rechnet der Patch in Bloecken dieser Groesse. */
constexpr int kFeedback = 8;
constexpr int kNumMacros = 8;

using Buffer = std::array<float, kBlock>;

/** Pro Chunk (max. kBlock Samples) vom Host an die Module gereichte Daten. */
struct ProcessContext
{
    const juce::MidiBuffer* midi = nullptr;
    int blockStart = 0;                 // Offset des Chunks im Host-Block (fuer MIDI-Positionen)
    const float* inL = nullptr;         // Audio-Eingang (kann null sein), bereits auf den Chunk versetzt
    const float* inR = nullptr;
    float* outL = nullptr;              // Ausgang, Output-Module addieren hier hinein
    float* outR = nullptr;
    double sampleRate = 44100.0;
    double bpm = 120.0;
    bool hostPlaying = false;
    bool hostHasPosition = false;
    int timeSigNumerator = 4, timeSigDenominator = 4;
    double ppq = 0.0;                   // Position am Chunk-Anfang
    std::array<float, kNumMacros> macros {};
};

struct ParamInfo
{
    enum class Type { Knob, Choice, Toggle };

    juce::String id, name, unit;
    Type type = Type::Knob;
    float min = 0.0f, max = 1.0f, def = 0.0f;
    float skewMid = 0.0f;   // 0 = linear, sonst Wert, der in der Reglermitte liegen soll
    float step = 0.0f;
    juce::StringArray choices;

    static ParamInfo knob (juce::String id, juce::String name, float mn, float mx, float def,
                           juce::String unit = {}, float skewMid = 0.0f, float step = 0.0f)
    {
        ParamInfo p;
        p.id = std::move (id); p.name = std::move (name); p.unit = std::move (unit);
        p.type = Type::Knob; p.min = mn; p.max = mx; p.def = def; p.skewMid = skewMid; p.step = step;
        return p;
    }

    static ParamInfo choice (juce::String id, juce::String name, juce::StringArray items, int def = 0)
    {
        ParamInfo p;
        p.id = std::move (id); p.name = std::move (name);
        p.type = Type::Choice; p.min = 0.0f; p.max = (float) (items.size() - 1);
        p.def = (float) def; p.step = 1.0f; p.choices = std::move (items);
        return p;
    }

    static ParamInfo toggle (juce::String id, juce::String name, bool def = false)
    {
        ParamInfo p;
        p.id = std::move (id); p.name = std::move (name);
        p.type = Type::Toggle; p.min = 0.0f; p.max = 1.0f; p.def = def ? 1.0f : 0.0f; p.step = 1.0f;
        return p;
    }
};

/** Freies Frontplatten-Layout fuer grosse Module (Synths). Koordinaten in Pixeln der Frontplatte. */
struct PanelLayout
{
    struct Item
    {
        enum class Kind { Param, Input, Output };
        Kind kind = Kind::Param;
        juce::String id;
        int x = 0, y = 0;   // Param: linke obere Ecke der Reglerzelle; Buchse: Mittelpunkt
        int w = 0;          // Breite fuer Auswahllisten/Schalter (0 = Reglerzelle)
        int h = 0;          // Hoehe (nur Fader)
        // 0 automatisch, 1 Fader, 2 Hebel senkrecht, 3 Hebel senkrecht (Index 0 unten), 4 Schieber waagerecht,
        // 5 Drehschalter, 6 Taste (rastend), 7 Taste (tastend), 8 Drehregler ohne Beschriftung
        int style = 0;
        uint32_t cap = 0, pointer = 0;   // Farben von Reglerkappe/Zeiger (0 = Standard)
    };
    struct Section { int x = 0, y = 0, w = 0, h = 0; juce::String title; };

    struct Text { int x = 0, y = 0; juce::String text; int size = 8; bool pill = false; uint32_t colour = 0; };   // x/y = Mitte
    // Punkt/LED; mit param leuchtet er nur, wenn der Regler auf value steht
    struct Dot { float x = 0, y = 0, r = 3; uint32_t colour = 0xff000000; juce::String param {}; int value = 0; };

    int widthHp = 0;                // 0 = kein eigenes Layout (automatisches Raster)
    bool autoLabels = true;         // false: keine Kopfzeile und keine Buchsen-/Reglernamen, nur texts
    std::vector<Text> texts;
    std::vector<Section> lines;     // Trennlinien (title unbenutzt)
    int cell = 58;                  // Breite einer Reglerzelle in Pixeln
    bool values = true;             // Wertanzeige unter den Reglern (false: nur beim Ziehen)
    std::vector<Item> items;
    std::vector<Section> sections;
    std::vector<std::vector<float>> strokes;   // Linienzuege fuer Schaubilder (x, y, x, y, ...)
    std::vector<Dot> dots;
    std::vector<Section> displays;  // Zeichenanzeigen, Inhalt aus Module::displayText()
    // Skalen der Drehregler ohne eigene Angabe: 0 Punkte, 1 keine, 2 Zahlen rundum, 3 nur Anfang und Ende
    int dials = 0;
    int plateX = 0, plateY = 0, plateW = 0, plateH = 0;   // heller Ausgangsblock (plateW = 0: keiner)
    std::vector<Section> plates;    // weitere helle Ausgangsbloecke (title unbenutzt)
    juce::String title, subtitle;
    uint32_t accent = 0xffff8a3d;      // ARGB-Farben des Panels
    uint32_t top = 0xff38322e, bottom = 0xff1c1917;          // Verlauf der Frontplatte
    uint32_t ink = 0xffe8dccb, inkDim = 0xffb9ab98;          // Beschriftung, Wertanzeigen
    uint32_t line = 0xff5d544c;                              // Rahmenlinien
    uint32_t plateTop = 0xffdcd3c6, plateBottom = 0xffb9aea0; // Ausgangsblock
    uint32_t plateInk = 0xff2a2622, plateMain = 0xffb5460f;
    bool light = false;                                      // helles Panel (Schatten/Linien invertiert)
};

class Patch;

class Module
{
public:
    struct Port { juce::String id, name; float def = 0.0f; };

    explicit Module (juce::String type) : typeId (std::move (type)) {}
    virtual ~Module() = default;

    /** Wird bei jeder Aenderung der Samplerate aufgerufen. Hier Speicher allokieren. */
    virtual void prepare (double sr) { sampleRate = sr; }
    virtual void process (int numSamples) = 0;
    virtual void reset() {}
    /** Zusaetzlicher Zustand ausserhalb der Parameter (z. B. ein Sample); wird mit dem Patch gespeichert. */
    virtual juce::String getExtraState() const { return {}; }
    virtual void setExtraState (const juce::String&) {}
    /** Aendert sich, sobald sich der Zusatzzustand aendert (fuer Rueckgaengig). */
    virtual int getStateVersion() const { return 0; }
    /** Aendert sich, wenn das Modul selbst Regler umstellt (z. B. Part-Wahl); der Editor liest dann neu. */
    virtual int getParamRevision() const { return -1; }
    /** Spalten des Regler-Rasters im Editor. */
    virtual int uiColumns() const { return 3; }
    /** Eigenes Frontplatten-Layout; nullptr = automatisches Raster. */
    virtual const PanelLayout* customPanel() const { return nullptr; }
    /** Text der Anzeige auf der Frontplatte (wird vom UI-Thread gelesen). */
    virtual juce::String displayText() const { return {}; }

    /** Laufender Zustand fuer LEDs der Frontplatte (Dot::param beginnt mit "@"). */
    virtual int panelState (const juce::String&) const { return -1; }

    const std::vector<Port>& inputs() const  { return inPorts; }
    const std::vector<Port>& outputs() const { return outPorts; }
    int numParams() const { return (int) params.size(); }
    const ParamInfo& paramInfo (int i) const { return params[(size_t) i]->info; }

    float getParam (int i) const { return params[(size_t) i]->value.load (std::memory_order_relaxed); }
    void setParam (int i, float v);

    int findParam (const juce::String& id) const;
    int findInput (const juce::String& id) const;
    int findOutput (const juce::String& id) const;
    bool isConnected (int inputIndex) const { return ! links[(size_t) inputIndex].empty(); }
    /** Wie oft das Modul ungueltige Werte geliefert hat (es wird dann zurueckgesetzt). */
    int getFaults() const { return faults.load (std::memory_order_relaxed); }
    /** Letzter berechneter Block eines Ausgangs (fuer Tests und Anzeigen). */
    const Buffer& getOutputBuffer (int i) const { return outBuf[(size_t) i]; }

    int id = 0;
    const juce::String typeId;
    int rackUnits = 3;   // Bauhoehe: 1, 3 oder 5 U
    juce::String displayName, category;
    float x = 0.0f, y = 0.0f;       // Position im Editor

protected:
    int addInput (juce::String portId, juce::String name, float def = 0.0f);
    int addOutput (juce::String portId, juce::String name);
    int addParam (ParamInfo info);

    /** Regler gleiten in ca. 5 ms zum Zielwert (kein Knacken/Zippern); Schalter und Rasterregler springen. */
    float p (int i) const { return params[(size_t) i]->smoothed; }
    /** Fuer Aenderungen aus process() heraus: gilt sofort. */
    void setParamNow (int i, float v) { setParam (i, v); params[(size_t) i]->smoothed = getParam (i); }
    const float* in (int i) const { return inPtr[(size_t) i]; }
    float* out (int i) { return outBuf[(size_t) i].data(); }

    double sampleRate = 44100.0;
    const ProcessContext* ctx = nullptr;

private:
    friend class Patch;

    struct ParamSlot
    {
        ParamInfo info;
        std::atomic<float> value { 0.0f };
        float smoothed = 0.0f;       // nur Audio-Thread
    };

    /** Von Patch vor jedem process(); der erste Block uebernimmt die Werte direkt. */
    void updateParams (int numSamples)
    {
        const float k = snapParams ? 1.0f : 1.0f - std::exp (-(float) numSamples / (0.005f * (float) sampleRate));
        snapParams = false;
        for (auto& s : params)
        {
            const float target = s->value.load (std::memory_order_relaxed);
            const bool glide = s->info.type == ParamInfo::Type::Knob && s->info.step <= 0.0f;
            const float d = target - s->smoothed;
            s->smoothed = ! glide || std::abs (d) <= 1.0e-4f * (s->info.max - s->info.min) ? target : s->smoothed + d * k;
        }
    }

    bool snapParams = true;
    std::atomic<int> faults { 0 };
    int recoverWait = 0;        // Samples bis zum naechsten erlaubten Zuruecksetzen
    std::vector<Port> inPorts, outPorts;
    std::vector<std::unique_ptr<ParamSlot>> params;
    std::vector<Buffer> outBuf;
    std::vector<Buffer> inScratch;
    std::vector<const float*> inPtr;
    struct Source { Module* module; int port; const float* data; };
    std::vector<std::vector<Source>> links;   // pro Eingang
};
} // namespace mod
