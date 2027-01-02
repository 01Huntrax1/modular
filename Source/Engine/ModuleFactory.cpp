#include "ModuleFactory.h"
#include "Rack.h"

namespace mod
{
const std::vector<ModuleType>& moduleTypes()
{
    static const std::vector<ModuleType> types = []
    {
        std::vector<ModuleType> list;
        registerSourceModules (list);
        registerProcessorModules (list);
        registerEffectModules (list);
        registerWestCoastModules (list);
        registerSystemModules (list);
        registerExtraModules1 (list);
        registerExtraModules2 (list);
        registerExtraModules3 (list);
        registerExtraModules4 (list);
        registerExtraModules5 (list);
        registerSampler (list);
        registerSemiModularModules (list);
        registerNeutronModule (list);
        registerMutableModules (list);
        registerStudioModules (list);
        registerTileModules (list);
        registerCreamModules (list);
        registerTerminalModules (list);
        registerA100Filters (list);
        registerA100Sources (list);
        registerA100Control (list);
        registerTwistedModule (list);
        registerDeviceSpace (list);
        registerDeviceDrive (list);
        registerDeviceSynths (list);
        registerDevicePro (list);
        registerDeviceSeq (list);
        registerDeviceKeys (list);
        registerDeviceFxStr (list);
        registerDeviceEuro (list);
        registerDeviceDice (list);
        registerDeviceCoins (list);
        registerDeviceGrand (list);
        registerDeviceCoast (list);
        registerDeviceBeast (list);
        registerDeviceFlight (list);
        registerDeviceStudio500 (list);
        registerDeviceStomp (list);
        registerDeviceAcid (list);
        registerDeviceConsole (list);
        registerDeviceDrum909 (list);
        registerDeviceRack500 (list);
        registerDevicePocket (list);
        registerDeviceSweep (list);
        registerDeviceNjo500 (list);
        registerDeviceNjoOsc (list);
        registerDeviceNjoMod (list);
        registerDeviceNjoGen (list);
        registerDeviceOutboard (list);

        // Anzeigename und Kategorie an die Instanzen weiterreichen
        for (auto& t : list)
        {
            auto inner = t.create;
            const auto name = t.name;
            const auto cat = t.category;
            t.create = [inner, name, cat]
            {
                auto m = inner();
                m->displayName = name;
                m->category = cat;
                m->rackUnits = cat == "1U Tiles" ? 1 : (cat == "System 55" || cat == "Mischpult" ? 5 : (cat.startsWith ("500er") ? rack::k500 : 3));
                return m;
            };
        }
        // Einfache Grundmodule: aus der Auswahl genommen, alte Patches laden weiterhin
        const juce::StringArray retired { "vco", "lfo", "noise", "clock", "sequencer", "vcf", "ladder", "adsr", "slew",
                                          "samplehold", "vca", "mixer", "atten", "ringmod", "waveshaper", "delay", "reverb", "scope" };
        for (auto& t : list)
            t.hidden = retired.contains (t.id);
        return list;
    }();
    return types;
}

std::unique_ptr<Module> createModule (const juce::String& typeId)
{
    for (auto& t : moduleTypes())
        if (t.id == typeId)
            return t.create();
    return nullptr;
}
} // namespace mod
