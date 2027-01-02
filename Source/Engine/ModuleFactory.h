#pragma once

#include "Module.h"

#include <functional>

namespace mod
{
struct ModuleType
{
    juce::String id, name, category;
    std::function<std::unique_ptr<Module>()> create;
    /** Nicht mehr im Browser/Menue; nur noch, damit alte Patches laden. */
    bool hidden = false;
};

/** Alle verfuegbaren Modultypen (nach Kategorie sortiert). */
const std::vector<ModuleType>& moduleTypes();

/** Erzeugt ein Modul oder nullptr bei unbekanntem Typ. */
std::unique_ptr<Module> createModule (const juce::String& typeId);

// Interne Registrierungsfunktionen der einzelnen Modulgruppen
void registerSourceModules (std::vector<ModuleType>&);
void registerProcessorModules (std::vector<ModuleType>&);
void registerEffectModules (std::vector<ModuleType>&);
void registerWestCoastModules (std::vector<ModuleType>&);
void registerSystemModules (std::vector<ModuleType>&);
void registerExtraModules1 (std::vector<ModuleType>&);
void registerExtraModules2 (std::vector<ModuleType>&);
void registerExtraModules3 (std::vector<ModuleType>&);
void registerExtraModules4 (std::vector<ModuleType>&);
void registerExtraModules5 (std::vector<ModuleType>&);
void registerSampler (std::vector<ModuleType>&);
void registerSemiModularModules (std::vector<ModuleType>&);
void registerNeutronModule (std::vector<ModuleType>&);
void registerTileModules (std::vector<ModuleType>&);
void registerCreamModules (std::vector<ModuleType>&);
void registerTerminalModules (std::vector<ModuleType>&);
void registerStudioModules (std::vector<ModuleType>&);
void registerMutableModules (std::vector<ModuleType>&);
void registerA100Filters (std::vector<ModuleType>&);
void registerA100Sources (std::vector<ModuleType>&);
void registerA100Control (std::vector<ModuleType>&);
void registerTwistedModule (std::vector<ModuleType>&);
void registerDeviceSpace (std::vector<ModuleType>&);
void registerDeviceDrive (std::vector<ModuleType>&);
void registerDeviceSynths (std::vector<ModuleType>&);
void registerDevicePro (std::vector<ModuleType>&);
void registerDeviceSeq (std::vector<ModuleType>&);
void registerDeviceKeys (std::vector<ModuleType>&);
void registerDeviceFxStr (std::vector<ModuleType>&);
void registerDeviceEuro (std::vector<ModuleType>&);
void registerDeviceDice (std::vector<ModuleType>&);
void registerDeviceCoins (std::vector<ModuleType>&);
void registerDeviceGrand (std::vector<ModuleType>&);
void registerDeviceCoast (std::vector<ModuleType>&);
void registerDeviceBeast (std::vector<ModuleType>&);
void registerDeviceFlight (std::vector<ModuleType>&);
void registerDeviceStudio500 (std::vector<ModuleType>&);
void registerDeviceStomp (std::vector<ModuleType>&);
void registerDeviceAcid (std::vector<ModuleType>&);
void registerDeviceConsole (std::vector<ModuleType>&);
void registerDeviceDrum909 (std::vector<ModuleType>&);
void registerDeviceRack500 (std::vector<ModuleType>&);
void registerDevicePocket (std::vector<ModuleType>&);
void registerDeviceSweep (std::vector<ModuleType>&);
void registerDeviceNjo500 (std::vector<ModuleType>&);
void registerDeviceNjoOsc (std::vector<ModuleType>&);
void registerDeviceNjoMod (std::vector<ModuleType>&);
void registerDeviceNjoGen (std::vector<ModuleType>&);
void registerDeviceOutboard (std::vector<ModuleType>&);

/** Module, die Audiodateien annehmen (Ziehen und Ablegen); index = wievielte Datei des Wurfs. */
struct SampleTarget
{
    virtual ~SampleTarget() = default;
    virtual void dropSample (const juce::AudioBuffer<float>& data, double rate, int index) = 0;
};

/** Oszilloskop-Modul, der Editor liest die Anzeigedaten. */
class SamplerModule : public Module, public SampleTarget
{
public:
    using Module::Module;
    void dropSample (const juce::AudioBuffer<float>& data, double rate, int index) override { if (index == 0) setSample (data, rate); }
    static constexpr int kMaxFrames = 1 << 20;   // gut 21 s bei 48 kHz

    virtual void setSample (const juce::AudioBuffer<float>& data, double rate) = 0;
    /** Kopiert das Sample (regionOnly: nur Start bis Ende). False, wenn leer. */
    virtual bool copySample (juce::AudioBuffer<float>& dest, double& rate, bool regionOnly) const = 0;
    /** Fuer die Anzeige: Spitzenwerte und Markierungen (0..1). */
    virtual void getView (float* peaks, int numPeaks, float& start, float& end, float& loop, float& playPos, bool& recording) const = 0;
};

class ScopeModule : public Module
{
public:
    static constexpr int kPoints = 256;

    explicit ScopeModule (juce::String type) : Module (std::move (type)) {}
    virtual void copyDisplay (float* dest) const = 0;
};
} // namespace mod
