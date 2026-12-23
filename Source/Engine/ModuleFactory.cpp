#include "ModuleFactory.h"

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
        registerCardinalModules (list);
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
                return m;
            };
        }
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
