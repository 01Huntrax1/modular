/*
    System-Module: drei klassische Modularsysteme als Eurorack-Module nach dem Vorbild der
    Bedienelemente und Modulbreiten der Handbuecher (HP-Breite, Regler, Schalter, Buchsen).
    Eigene Implementierungen; Hersteller- und Markennamen werden nicht verwendet.
*/
#include "ModuleFactory.h"

namespace mod
{
void registerSystem100Modules (std::vector<ModuleType>&);
void registerSystem55Modules (std::vector<ModuleType>&);
void registerSystem2500Modules (std::vector<ModuleType>&);

void registerSystemModules (std::vector<ModuleType>& list)
{
    registerSystem100Modules (list);
    registerSystem55Modules (list);
    registerSystem2500Modules (list);
}
} // namespace mod
