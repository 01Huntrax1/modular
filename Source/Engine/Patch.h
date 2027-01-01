#pragma once

#include "Module.h"
#include "Rack.h"

namespace mod
{
struct Cable
{
    int id = 0;
    int srcModule = 0, srcPort = 0;
    int dstModule = 0, dstPort = 0;
};

/**
    Der Patch-Graph: Module und Kabel.

    Threading: Aenderungen (addModule, connect, ...) kommen vom Message-Thread und
    halten ein Lock. Der Audio-Thread verwendet tryLock; schlaegt das fehl, wird
    der Block uebersprungen (Stille). Parameteraenderungen sind Atomics und brauchen kein Lock.
*/
class Patch
{
public:
    Patch();

    void prepare (double sampleRate);

    /** Audio-Thread. Gibt false zurueck, wenn der Block uebersprungen wurde. */
    bool process (const ProcessContext& hostContext, int numSamples);

    // --- Aufbau (Message-Thread) ---
    int addModule (const juce::String& typeId, float x = 0.0f, float y = 0.0f, int forcedId = -1);
    void removeModule (int moduleId);
    int connect (int srcModule, int srcPort, int dstModule, int dstPort);
    int connect (int srcModule, const juce::String& srcPortId, int dstModule, const juce::String& dstPortId);
    void disconnect (int cableId);
    void clear();
    /** Gibt entfernte Module frei. Erst aufrufen, wenn keine Anzeige mehr auf sie zeigt (Message-Thread). */
    void purgeRetired();

    Module* getModule (int moduleId) const;
    const std::vector<std::unique_ptr<Module>>& getModules() const { return modules; }
    const std::vector<Cable>& getCables() const { return cables; }
    int findCableToInput (int moduleId, int inputPort) const;

    void setParam (int moduleId, const juce::String& paramId, float value);

    /** Gehaeuse (nur Message-Thread). */
    const rack::Config& getRack() const { return rackConfig; }
    void setRack (rack::Config c) { rackConfig = std::move (c); }

    // --- Speichern/Laden ---
    juce::var toVar() const;
    bool fromVar (const juce::var& v);
    /** Gleicht den Patch an v an, ohne unveraenderte Module neu anzulegen. */
    void applyVar (const juce::var& v);
    /** Kurzbeschreibung aller speicherbaren Werte; nur vom Message-Thread aufrufen. */
    juce::String fingerprint() const;
    juce::String toJson() const;
    bool fromJson (const juce::String& json);

    double getSampleRate() const { return sampleRate; }
    /** true, wenn mindestens ein Kabel eine Rueckkopplung schliesst. */
    bool hasFeedback() const { return ! taps.empty(); }

private:
    /** Verzoegerungsstrecke eines rueckgekoppelten Ausgangs. */
    struct Tap
    {
        Module* source = nullptr;
        int port = 0, pos = 0;
        std::array<float, kFeedback> ring {};
        Buffer out {};
    };

    void rebuild();
    void visit (Module* m, std::vector<int>& state, std::vector<Module*>& result);
    void protectOutput (float* left, float* right, int n);

    mutable juce::CriticalSection lock;
    rack::Config rackConfig;
    std::vector<std::unique_ptr<Module>> modules;
    /** Entfernte Module, auf die die Oberflaeche noch bis zum naechsten Neuaufbau zeigen kann. */
    std::vector<std::unique_ptr<Module>> retired;
    std::vector<Cable> cables;
    std::vector<Module*> order;
    std::vector<std::unique_ptr<Tap>> taps;
    juce::Random floorNoise { 4711 };
    float dcIn[2] = {}, dcOut[2] = {};
    double sampleRate = 44100.0;
    int nextModuleId = 1, nextCableId = 1;
};
} // namespace mod
