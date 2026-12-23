#pragma once

#include "Module.h"

#include <functional>

namespace mod
{
struct ModuleType
{
    juce::String id, name, category;
    std::function<std::unique_ptr<Module>()> create;
};

/** Alle verfuegbaren Modultypen (nach Kategorie sortiert). */
const std::vector<ModuleType>& moduleTypes();

/** Erzeugt ein Modul oder nullptr bei unbekanntem Typ. */
std::unique_ptr<Module> createModule (const juce::String& typeId);

// Interne Registrierungsfunktionen der einzelnen Modulgruppen
void registerSourceModules (std::vector<ModuleType>&);
void registerProcessorModules (std::vector<ModuleType>&);
void registerEffectModules (std::vector<ModuleType>&);
void registerCardinalModules (std::vector<ModuleType>&);
void registerWestCoastModules (std::vector<ModuleType>&);
void registerSystemModules (std::vector<ModuleType>&);
void registerExtraModules1 (std::vector<ModuleType>&);
void registerExtraModules2 (std::vector<ModuleType>&);
void registerExtraModules3 (std::vector<ModuleType>&);
void registerExtraModules4 (std::vector<ModuleType>&);
void registerSemiModularModules (std::vector<ModuleType>&);
void registerNeutronModule (std::vector<ModuleType>&);
void registerMutableModules (std::vector<ModuleType>&);

/** Oszilloskop-Modul, der Editor liest die Anzeigedaten. */
class ScopeModule : public Module
{
public:
    static constexpr int kPoints = 256;

    explicit ScopeModule (juce::String type) : Module (std::move (type)) {}
    virtual void copyDisplay (float* dest) const = 0;
};
} // namespace mod
