#include "Settings.h"
#include "PatchCanvas.h"
#include "Look.h"
#include "Engine/ModuleFactory.h"
#include "Engine/Rack.h"

#include <algorithm>
#include <limits>
#include <map>

using namespace juce;

PatchCanvas::PatchCanvas (ModularProcessor& p) : processor (p)
{
    addMouseListener (&wheelPan, true);
    setWantsKeyboardFocus (true);
    rebuild();
}

void PatchCanvas::rebuild (bool compactRows)
{
    namespace rack = mod::rack;
    hover.active = false;
    components.clear();
    hoveredCable = selectedCable = -1;
    drag.active = false;
    processor.getPatch().purgeRetired();   // erst jetzt zeigt nichts mehr auf alte Module

    for (auto& m : processor.getPatch().getModules())
    {
        auto* c = components.add (new ModuleComponent (*this, *m));
        addAndMakeVisible (c);
    }

    auto config = rackConfig();

    // Patch ohne Gehaeuseangabe: Reihen aus den Modulpositionen ableiten
    if (config.rows.empty())
    {
        std::vector<std::pair<float, int>> list;
        for (auto* c : components) list.push_back ({ c->getModule().y, c->getModule().rackUnits });
        const auto rows = rack::deriveRows (list, config.rows);
        for (int i = 0; i < components.size(); ++i)
            components[i]->getModule().y = (float) rack::moduleY (config.rows, rows[(size_t) i]);
    }
    processor.getPatch().setRack (config);

    // Alle Module einsortieren (Reihe passender Hoehe, HP-Spalte, ohne Ueberlappung)
    juce::Array<ModuleComponent*> placed;
    for (auto* c : components)
    {
        const Point<int> desired ((int) c->getModule().x, (int) c->getModule().y);
        auto spot = findSpot (c, desired, placed);
        if (spot.x < 0)   // kein Platz: neue Reihe passender Hoehe
        {
            auto grown = rackConfig();
            grown.rows.push_back (c->getModule().rackUnits);
            processor.getPatch().setRack (grown);
            spot = findSpot (c, { desired.x, rack::moduleY (grown.rows, (int) grown.rows.size() - 1) }, placed);
        }
        c->setRackPosition (spot);
        c->getModule().x = (float) spot.x;
        c->getModule().y = (float) spot.y;
        placed.add (c);
    }

    // Optional: Luecken schliessen, Module liegen dann wie im echten Rack direkt nebeneinander
    if (compactRows)
    {
        std::map<int, std::vector<ModuleComponent*>> byRow;
        for (auto* c : components)
            byRow[c->rackPosition().y].push_back (c);

        for (auto& entry : byRow)
        {
            auto& row = entry.second;
            std::sort (row.begin(), row.end(), [] (auto* a, auto* b) { return a->rackPosition().x < b->rackPosition().x; });
            int x = 0;
            for (auto* c : row)
            {
                c->setRackPosition ({ x, entry.first });
                c->getModule().x = (float) x;
                x += c->rackWidth();
            }
        }
    }

    updateSize();
    repaint();
}

void PatchCanvas::setMinimumSize (int w, int h)
{
    minW = w;
    minH = h;
    updateSize();
}

mod::rack::Config PatchCanvas::rackConfig() const { return processor.getPatch().getRack(); }

int PatchCanvas::rowWidth() const
{
    const int hp = rackConfig().hp;
    return hp > 0 ? hp * ModuleComponent::hp : jmax (minW, 252 * ModuleComponent::hp);
}

int PatchCanvas::rowAtPoint (int y) const
{
    const auto rows = rackConfig().rows;
    int top = 0;
    for (int i = 0; i < (int) rows.size(); ++i)
    {
        top += mod::rack::pitch (rows[(size_t) i]);
        if (y < top) return i;
    }
    return -1;
}

void PatchCanvas::updateSize()
{
    const auto rows = rackConfig().rows;
    int w = jmax (rowWidth(), minW);
    for (auto* c : components)
        w = jmax (w, c->rackBounds().getRight());
    const int h = jmax (minH, mod::rack::rowTop (rows, (int) rows.size()));
    if (w != getWidth() || h != getHeight())
        setSize (w, h);
}

/** Naechster freier Platz in einer Reihe passender Hoehe; (-1, -1), wenn nirgends Platz ist. */
Point<int> PatchCanvas::findSpot (ModuleComponent* moving, Point<int> desired, const Array<ModuleComponent*>& obstacles) const
{
    using MC = ModuleComponent;
    const auto rows = rackConfig().rows;
    const int w = moving->rackWidth();
    const bool tooWide = w > rowWidth();   // passt in keine Reihe: links beginnen und ueberstehen
    const int maxX = tooWide ? 0 : ((rowWidth() - w) / MC::hp) * MC::hp;
    // 500er-Kassetten rasten nur in ganze Steckplaetze ein
    const int grid = moving->getModule().rackUnits == mod::rack::k500 ? mod::rack::slot500 : MC::hp;
    const int x0 = jlimit (0, maxX, (int) std::lround ((double) desired.x / grid) * grid);

    for (int row : mod::rack::rowsNear (rows, moving->getModule().rackUnits, (float) desired.y))
    {
        const int y = mod::rack::moduleY (rows, row);
        auto free = [&] (int x)
        {
            for (auto* o : obstacles)
                if (o != moving && o->rackPosition().y == y && x < o->rackBounds().getRight() && x + w > o->rackPosition().x)
                    return false;
            return true;
        };

        // 5U-Breiten liegen nicht immer im HP-Raster: auch direkt an die Nachbarn anlegen
        std::vector<int> candidates;
        for (int x = 0; x <= maxX; x += grid) candidates.push_back (x);
        for (auto* o : obstacles)
            if (o != moving && o->rackPosition().y == y)
                for (int x : { o->rackBounds().getRight(), o->rackPosition().x - w })
                    if (x >= 0 && x <= maxX) candidates.push_back (x);
        std::stable_sort (candidates.begin(), candidates.end(), [x0] (int a, int b) { return std::abs (a - x0) < std::abs (b - x0); });

        for (int x : candidates)
            if (free (x))
                return { x, y };
    }
    return { -1, -1 };
}

Point<int> PatchCanvas::findFreeSpot (ModuleComponent* moving, Point<int> desired) const
{
    Array<ModuleComponent*> all;
    for (auto* c : components) all.add (c);
    const auto spot = findSpot (moving, desired, all);
    return spot.x < 0 ? moving->rackPosition() : spot;
}

void PatchCanvas::modulesMoved()
{
    updateSize();
    repaint();
}

// ---------------------------------------------------------------------------
// Gehaeuse bauen
// ---------------------------------------------------------------------------
std::vector<std::pair<int, int>> PatchCanvas::moduleRows() const
{
    std::vector<std::pair<int, int>> result;   // (Modul, Reihe)
    for (auto* c : components)
        result.push_back ({ c->getModule().id, rowAtPoint (c->rackPosition().y) });
    return result;
}

void PatchCanvas::applyRack (mod::rack::Config config, const std::vector<std::pair<int, int>>& assigned)
{
    auto& patch = processor.getPatch();
    patch.setRack (config);
    for (auto& [id, row] : assigned)
        if (auto* m = patch.getModule (id))
            m->y = (float) mod::rack::moduleY (config.rows, jlimit (0, jmax (0, (int) config.rows.size() - 1), row));
    rebuild();
}

void PatchCanvas::addRackRow (int units, int index)
{
    auto config = rackConfig();
    auto assigned = moduleRows();
    index = jlimit (0, (int) config.rows.size(), index);
    config.rows.insert (config.rows.begin() + index, units);
    for (auto& a : assigned)
        if (a.second >= index) ++a.second;
    applyRack (config, assigned);
}

void PatchCanvas::removeRackRow (int index)
{
    auto config = rackConfig();
    if (index < 0 || index >= (int) config.rows.size() || config.rows.size() < 2) return;
    auto assigned = moduleRows();
    config.rows.erase (config.rows.begin() + index);
    for (auto& a : assigned)
        if (a.second > index) --a.second;   // Module der entfernten Reihe ziehen in eine passende um
    applyRack (config, assigned);
}

void PatchCanvas::setRackRowUnits (int index, int units)
{
    auto config = rackConfig();
    if (index < 0 || index >= (int) config.rows.size()) return;
    const auto assigned = moduleRows();
    config.rows[(size_t) index] = units;
    applyRack (config, assigned);
}

void PatchCanvas::setRackWidth (int hp)
{
    auto config = rackConfig();
    const auto assigned = moduleRows();
    config.hp = hp;
    applyRack (config, assigned);
}

PopupMenu PatchCanvas::rackMenu (int row)
{
    PopupMenu menu;
    SafePointer<PatchCanvas> safe (this);
    const auto config = rackConfig();
    const int count = (int) config.rows.size();
    auto act = [safe] (auto fn) { return [safe, fn] { if (safe != nullptr) fn (*safe); }; };

    if (row >= 0 && row < count)
    {
        PopupMenu height, above, below;
        for (int u : { 1, 3, mod::rack::k500, 5 })
        {
            const String name = u == mod::rack::k500 ? String (CharPointer_UTF8 ("500er-Rahmen")) : String (u) + "U";
            height.addItem (name, true, config.rows[(size_t) row] == u, act ([row, u] (PatchCanvas& c) { c.setRackRowUnits (row, u); }));
            above.addItem (name, act ([row, u] (PatchCanvas& c) { c.addRackRow (u, row); }));
            below.addItem (name, act ([row, u] (PatchCanvas& c) { c.addRackRow (u, row + 1); }));
        }
        menu.addSectionHeader ("Reihe " + String (row + 1));
        menu.addSubMenu (String::fromUTF8 ("H\xc3\xb6he"), height);
        menu.addSubMenu (String::fromUTF8 ("Reihe dar\xc3\xbc" "ber einf\xc3\xbc" "gen"), above);
        menu.addSubMenu (String::fromUTF8 ("Reihe darunter einf\xc3\xbc" "gen"), below);
        menu.addItem ("Reihe entfernen", count > 1, false, act ([row] (PatchCanvas& c) { c.removeRackRow (row); }));
        menu.addSeparator();
    }
    else
    {
        for (int u : { 1, 3, mod::rack::k500, 5 })
            menu.addItem ((u == mod::rack::k500 ? String (CharPointer_UTF8 ("500er-Rahmen anbauen")) : String (u) + "U-Reihe anbauen"), act ([count, u] (PatchCanvas& c) { c.addRackRow (u, count); }));
        menu.addItem ("Unterste Reihe entfernen", count > 1, false, act ([count] (PatchCanvas& c) { c.removeRackRow (count - 1); }));
        menu.addSeparator();
    }

    PopupMenu width;
    width.addItem ("Automatisch", true, config.hp == 0, act ([] (PatchCanvas& c) { c.setRackWidth (0); }));
    for (int hp : { 84, 104, 126, 168, 208, 252, 336, 420, 504 })
        width.addItem (String (hp) + " HP", true, config.hp == hp, act ([hp] (PatchCanvas& c) { c.setRackWidth (hp); }));
    menu.addSubMenu ("Rack-Breite", width);
    return menu;
}

void PatchCanvas::showCanvasMenu (Point<int> where)
{
    auto menu = rackMenu (rowAtPoint (where.y));
    SafePointer<PatchCanvas> safe (this);
    menu.addSeparator();
    menu.addItem (String::fromUTF8 ("Modul hinzuf\xc3\xbc" "gen..."), [safe, where] { if (safe != nullptr) safe->showAddMenu (where); });
    menu.showMenuAsync (PopupMenu::Options());
}

ModuleComponent* PatchCanvas::findComponent (int moduleId) const
{
    for (auto* c : components)
        if (c->getModule().id == moduleId) return c;
    return nullptr;
}

Point<float> PatchCanvas::portPosition (int moduleId, bool isInput, int port) const
{
    if (auto* c = findComponent (moduleId))
        return c->rackPosition().toFloat() + c->getPortCentre (isInput, port) * c->rackScale();
    return {};
}

// ---------------------------------------------------------------------------
// Module hinzufuegen / entfernen
// ---------------------------------------------------------------------------
void PatchCanvas::showAddMenu (Point<int> where)
{
    if (onOpenBrowser) { onOpenBrowser (where); return; }

    PopupMenu menu;
    const auto& types = mod::moduleTypes();

    for (const char* cat : { "Sources", "1U Tiles", "Sequencing", "Filters", "Modulation", "Utilities", "West Coast", "System 100", "System 55", "System 2500", "Semi-Modular", "Modular 100", "Effects", "Host", "Output" })
    {
        PopupMenu sub;
        for (size_t i = 0; i < types.size(); ++i)
            if (types[i].category == cat && ! types[i].hidden)
                sub.addItem ((int) i + 1, types[i].name);
        if (sub.getNumItems() > 0)
            menu.addSubMenu (cat, sub);
    }

    SafePointer<PatchCanvas> safe (this);
    menu.showMenuAsync (PopupMenu::Options(), [safe, where] (int result)
    {
        if (safe != nullptr && result > 0)
            safe->addModuleAt (mod::moduleTypes()[(size_t) result - 1].id, where);
    });
}

void PatchCanvas::addModuleAt (const String& typeId, Point<int> where)
{
    const int id = processor.getPatch().addModule (typeId, (float) jmax (0, where.x), (float) jmax (0, where.y));
    rebuild();
    revealModule (id);
}

// ---------------------------------------------------------------------------
// Auswahl und Bearbeiten
// ---------------------------------------------------------------------------
void PatchCanvas::selectModule (int moduleId)
{
    grabKeyboardFocus();
    if (selectedModule == moduleId && selectedCable < 0) return;
    selectedModule = moduleId;
    selectedCable = -1;
    repaint();
}

void PatchCanvas::duplicateModule (int moduleId)
{
    auto& patch = processor.getPatch();
    auto* original = patch.getModule (moduleId);
    if (original == nullptr) return;
    const int id = patch.addModule (original->typeId, original->x + 30.0f, original->y);
    if (auto* copy = patch.getModule (id))
    {
        original = patch.getModule (moduleId);
        copy->setExtraState (original->getExtraState());
        for (int i = 0; i < original->numParams(); ++i)
            copy->setParam (i, original->getParam (i));
    }
    rebuild();
    selectedModule = id;
    revealModule (id);
}

int PatchCanvas::cablesAtPort (int moduleId, int port, bool isInput) const
{
    int n = 0;
    for (auto& c : processor.getPatch().getCables())
        if (isInput ? c.dstModule == moduleId && c.dstPort == port : c.srcModule == moduleId && c.srcPort == port)
            ++n;
    return n;
}

void PatchCanvas::disconnectPort (int moduleId, int port, bool isInput)
{
    std::vector<int> ids;
    for (auto& c : processor.getPatch().getCables())
        if (isInput ? c.dstModule == moduleId && c.dstPort == port : c.srcModule == moduleId && c.srcPort == port)
            ids.push_back (c.id);
    for (int id : ids) processor.getPatch().disconnect (id);
    rebuild();
}

// ---------------------------------------------------------------------------
// Navigation
// ---------------------------------------------------------------------------
void PatchCanvas::autoScrollForDrag (Point<int> screenPos)
{
    if (! ui::Settings::get().edgeScroll) return;
    if (auto* vp = findParentComponentOfClass<Viewport>())
    {
        const auto p = vp->getLocalPoint (nullptr, screenPos);
        vp->autoScroll (p.x, p.y, 48, 18);
    }
}

void PatchCanvas::revealModule (int moduleId)
{
    auto* c = findComponent (moduleId);
    if (c == nullptr) return;
    if (onReveal) onReveal (c->rackBounds());

    if (! ui::Settings::get().flash) return;
    flashId = moduleId;
    const int count = ++flashCount;
    repaint();
    SafePointer<PatchCanvas> safe (this);
    Timer::callAfterDelay (1400, [safe, count]
    {
        if (safe != nullptr && safe->flashCount == count) { safe->flashId = -1; safe->repaint(); }
    });
}

void PatchCanvas::focusModule (int moduleId)
{
    if (auto* c = findComponent (moduleId))
        if (onFocus) onFocus (c->rackBounds());
}

PopupMenu PatchCanvas::jumpMenu()
{
    std::vector<ModuleComponent*> sorted (components.begin(), components.end());
    std::sort (sorted.begin(), sorted.end(), [] (auto* a, auto* b)
    {
        const auto pa = a->rackPosition(), pb = b->rackPosition();
        return pa.y != pb.y ? pa.y < pb.y : pa.x < pb.x;
    });

    PopupMenu menu;
    SafePointer<PatchCanvas> safe (this);
    int row = -1, lines = 0;
    for (auto* c : sorted)
    {
        const int r = rowAtPoint (c->rackPosition().y);
        if (r != row)
        {
            row = r;
            if (lines > 24) { menu.addColumnBreak(); lines = 0; }
            menu.addSectionHeader ("Reihe " + String (r + 1));
            ++lines;
        }
        else if (lines > 30) { menu.addColumnBreak(); lines = 0; }

        const int id = c->getModule().id;
        menu.addItem (c->getModule().displayName, [safe, id] { if (safe != nullptr) safe->revealModule (id); });
        ++lines;
    }
    if (sorted.empty())
        menu.addItem ("Keine Module im Rack", false, false, {});
    return menu;
}

std::vector<Rectangle<int>> PatchCanvas::moduleBounds() const
{
    std::vector<Rectangle<int>> result;
    for (auto* c : components) result.push_back (c->rackBounds());
    return result;
}

Rectangle<int> PatchCanvas::contentBounds() const
{
    const auto config = rackConfig();
    int w = config.hp * ModuleComponent::hp;
    for (auto* c : components)
        w = jmax (w, c->rackBounds().getRight());
    return { 0, 0, jmax (w, 600), jmax (100, mod::rack::rowTop (config.rows, (int) config.rows.size())) };
}

void PatchCanvas::removeModule (int moduleId)
{
    clearHoveredPort();
    processor.getPatch().removeModule (moduleId);
    rebuild();
}

// ---------------------------------------------------------------------------
// Kabel ziehen
// ---------------------------------------------------------------------------
void PatchCanvas::beginCableDrag (int moduleId, int port, bool isInput)
{
    auto& patch = processor.getPatch();

    // Ein Kabel an einem belegten Eingang wird aufgenommen und neu gesteckt
    if (isInput)
    {
        const int cableId = patch.findCableToInput (moduleId, port);
        if (cableId >= 0)
        {
            for (auto& c : patch.getCables())
                if (c.id == cableId)
                {
                    const int srcM = c.srcModule, srcP = c.srcPort;
                    patch.disconnect (cableId);
                    drag = { true, srcM, srcP, false, {} };
                    for (auto* mc : components) mc->repaint();
                    repaint();
                    return;
                }
        }
    }

    drag = { true, moduleId, port, isInput, {} };
}

void PatchCanvas::continueCableDrag (Point<float> pos)
{
    if (! drag.active) return;
    drag.pos = pos;

    hover.active = false;
    for (auto* c : components)
    {
        const auto hit = c->hitTestPort ((pos - c->rackPosition().toFloat()) / c->rackScale());
        if (hit.found)
        {
            hover = { true, c->getModule().id, hit.index, hit.isInput };
            break;
        }
    }
    repaint();
}

void PatchCanvas::endCableDrag (Point<float> pos)
{
    if (! drag.active) return;
    drag.active = false;

    for (auto* c : components)
    {
        const auto hit = c->hitTestPort ((pos - c->rackPosition().toFloat()) / c->rackScale());
        if (! hit.found || hit.isInput == drag.fromInput)
            continue;

        auto& patch = processor.getPatch();
        if (drag.fromInput)
            patch.connect (c->getModule().id, hit.index, drag.moduleId, drag.port);
        else
            patch.connect (drag.moduleId, drag.port, c->getModule().id, hit.index);
        break;
    }

    for (auto* c : components) c->repaint();
    repaint();
}

// ---------------------------------------------------------------------------
// Zeichnen
// ---------------------------------------------------------------------------
Path PatchCanvas::makeCablePath (Point<float> a, Point<float> b)
{
    const float sag = 30.0f + 0.15f * a.getDistanceFrom (b);
    Path p;
    p.startNewSubPath (a);
    p.cubicTo (a.translated (sag * 0.6f, sag), b.translated (-sag * 0.6f, sag), b);
    return p;
}

Colour PatchCanvas::cableColour (int id)
{
    return ui::colours::cable (id);
}

void PatchCanvas::paint (Graphics& g)
{
    using MC = ModuleComponent;
    g.fillAll (Colour (0xff1b1b1e));

    const auto rows = rackConfig().rows;
    const int width = jmin (getWidth(), rowWidth());
    int top = 0;
    for (int units : rows)
    {
        const int height = mod::rack::pitch (units);

        // Hintergrund der Reihe (Gehaeuse-Innenraum)
        g.setGradientFill (ColourGradient (Colour (0xff2e2e33), 0.0f, (float) top, Colour (0xff202024),
                                           0.0f, (float) (top + height), false));
        g.fillRect (0, top, width, height);

        // Obere und untere Schiene mit Montagelochern (alle 2 HP ein Loch)
        for (int rail : { top, top + height - MC::railH })
        {
            g.setGradientFill (ColourGradient (Colour (0xffcbcbcf), 0.0f, (float) rail, Colour (0xff8c8c92),
                                               0.0f, (float) rail + (float) MC::railH, false));
            g.fillRect (0, rail, width, MC::railH);
            g.setColour (Colour (0xff4a4a50));
            g.drawHorizontalLine (rail + MC::railH - 1, 0.0f, (float) width);
            for (int x = MC::hp; x < width; x += MC::hp * 2)
            {
                g.setColour (Colour (0xff3a3a40));
                g.fillEllipse ((float) x - 4.5f, (float) rail + 3.5f, 9.0f, 9.0f);
                g.setColour (Colour (0xff0c0c0e));
                g.fillEllipse ((float) x - 3.5f, (float) rail + 4.5f, 7.0f, 7.0f);
            }
        }
        // 500er-Rahmen: Steckplaetze mit Fuehrungen, Steckleiste und Nummer
        if (units == mod::rack::k500)
            for (int x = 0, slot = 1; x + mod::rack::slot500 <= width; x += mod::rack::slot500, ++slot)
            {
                g.setColour (Colour (0xff121214));
                g.fillRect (x + 2, top + MC::railH + 4, mod::rack::slot500 - 4, height - 2 * MC::railH - 8);
                g.setColour (Colour (0xff6d5a2a));
                g.fillRect (x + 42, top + height - MC::railH - 40, 36, 12);
                g.setColour (Colour (0xff55555c));
                g.setFont (FontOptions (22.0f, Font::bold));
                g.drawText (String (slot), x, top + height / 2 - 14, mod::rack::slot500, 28, Justification::centred);
            }
        // Reihenhoehe am rechten Ende der oberen Schiene
        g.setColour (Colour (0xff26262a));
        g.fillRoundedRectangle ((float) width - 36.0f, (float) top + 1.0f, 30.0f, (float) MC::railH - 3.0f, 3.0f);
        g.setColour (Colour (0xffeeeef2));
        g.setFont (FontOptions (11.0f, Font::bold));
        g.drawText (units == mod::rack::k500 ? String ("500") : String (units) + "U", width - 36, top, 30, MC::railH - 1, Justification::centred);
        top += height;
    }
}

void PatchCanvas::paintOverChildren (Graphics& g)
{
    auto& patch = processor.getPatch();

    // Matte, leicht transparente Kabel wie in VCV Rack
    auto drawCable = [&g] (const Path& path, Colour col, bool hot)
    {
        const float w = hot ? 5.5f : 4.5f;
        g.setColour (Colours::black.withAlpha (0.3f));
        g.strokePath (path, PathStrokeType (w + 1.0f, PathStrokeType::curved, PathStrokeType::rounded),
                      AffineTransform::translation (1.5f, 4.0f));
        g.setColour (col.darker (0.5f).withAlpha (0.95f));
        g.strokePath (path, PathStrokeType (w + 1.0f, PathStrokeType::curved, PathStrokeType::rounded));
        g.setColour (col.brighter (hot ? 0.3f : 0.0f).withAlpha (0.95f));
        g.strokePath (path, PathStrokeType (w - 0.8f, PathStrokeType::curved, PathStrokeType::rounded));
    };

    // Erst alle zurueckgenommenen Kabel, dann die hervorgehobenen obenauf
    for (int pass = 0; pass < 2; ++pass)
    {
        const bool top = pass == 1;
        if (! top)
        {
            if (cableView == 2) continue;
            // beim Zeigen auf eine Buchse treten die uebrigen Kabel zurueck
            const float alpha = cableView == 1 ? 0.22f : (hover.active && ! drag.active ? 0.35f : 1.0f);
            g.beginTransparencyLayer (alpha);
        }
        for (auto& c : patch.getCables())
        {
            const bool atPort = hover.active && (hover.isInput ? c.dstModule == hover.moduleId && c.dstPort == hover.port
                                                               : c.srcModule == hover.moduleId && c.srcPort == hover.port);
            const bool hot = c.id == hoveredCable || c.id == selectedCable || atPort
                             || c.srcModule == selectedModule || c.dstModule == selectedModule;
            if (hot != top) continue;
            const auto a = portPosition (c.srcModule, false, c.srcPort);
            const auto b = portPosition (c.dstModule, true, c.dstPort);
            drawCable (makeCablePath (a, b), cableColour (c.id), hot);
            ui::drawPlug (g, a, cableColour (c.id));
            ui::drawPlug (g, b, cableColour (c.id));
        }
        if (! top) g.endTransparencyLayer();
    }

    if (auto* sm = findComponent (selectedModule))
    {
        g.setColour (ui::colours::accent.withAlpha (0.85f));
        g.drawRect (sm->rackBounds(), 2);
    }

    if (drag.active)
    {
        const auto anchor = portPosition (drag.moduleId, drag.fromInput, drag.port);
        const auto path = drag.fromInput ? makeCablePath (drag.pos, anchor) : makeCablePath (anchor, drag.pos);
        const auto col = cableColour (processor.getPatch().getCables().size() + 1);
        drawCable (path, col, true);
        ui::drawPlug (g, anchor, col);
        ui::drawPlug (g, drag.pos, col);
    }

    if (auto* c = findComponent (flashId))
    {
        g.setColour (ui::colours::accent);
        g.drawRect (c->rackBounds(), 5);
    }

    drawPortInfo (g);
}

// ---------------------------------------------------------------------------
// Buchsen-Anzeige
// ---------------------------------------------------------------------------
void PatchCanvas::setHoveredPort (int moduleId, int port, bool isInput)
{
    if (hover.active && hover.moduleId == moduleId && hover.port == port && hover.isInput == isInput)
        return;
    hover = { true, moduleId, port, isInput };
    repaint();
}

void PatchCanvas::clearHoveredPort()
{
    if (hover.active) { hover.active = false; repaint(); }
}

void PatchCanvas::drawPortInfo (Graphics& g)
{
    if (! hover.active || ! ui::Settings::get().portInfo)
        return;

    auto* comp = findComponent (hover.moduleId);
    if (comp == nullptr)
        return;

    auto& module = comp->getModule();
    const auto& ports = hover.isInput ? module.inputs() : module.outputs();
    if (hover.port < 0 || hover.port >= (int) ports.size())
        return;

    // Gegenstellen aller Kabel an dieser Buchse
    StringArray links;
    for (auto& c : processor.getPatch().getCables())
    {
        const bool here = hover.isInput ? c.dstModule == hover.moduleId && c.dstPort == hover.port
                                        : c.srcModule == hover.moduleId && c.srcPort == hover.port;
        if (! here)
            continue;
        if (auto* other = findComponent (hover.isInput ? c.srcModule : c.dstModule))
        {
            auto& m = other->getModule();
            const auto& otherPorts = hover.isInput ? m.outputs() : m.inputs();
            const int index = hover.isInput ? c.srcPort : c.dstPort;
            if (index >= 0 && index < (int) otherPorts.size())
                links.add ((hover.isInput ? "von " : "nach ") + m.displayName + ": " + otherPorts[(size_t) index].name);
        }
    }
    if (links.isEmpty())
        links.add ("nicht verbunden");
    else if (links.size() > 5)
    {
        const int more = links.size() - 4;
        links.removeRange (4, more);
        links.add ("+ " + String (more) + " weitere");
    }

    const String title = ports[(size_t) hover.port].name;
    const String sub = String (hover.isInput ? "Eingang" : "Ausgang") + " - " + module.displayName;
    const Font titleFont (FontOptions (14.0f, Font::bold));
    const Font small (FontOptions (11.5f));

    float w = jmax (GlyphArrangement::getStringWidth (titleFont, title), GlyphArrangement::getStringWidth (small, sub));
    for (auto& l : links)
        w = jmax (w, GlyphArrangement::getStringWidth (small, l));
    w = jmin (w + 20.0f, 340.0f);
    const float h = 40.0f + 15.0f * (float) links.size() + 6.0f;

    // Die Anzeige behaelt bei jedem Zoom dieselbe Groesse und bleibt im sichtbaren Ausschnitt.
    // Von oben, unten, rechts und links nimmt sie den Platz, der die wenigsten Buchsen verdeckt.
    const auto port = portPosition (hover.moduleId, hover.isInput, hover.port);
    float zoom = 1.0f;
    auto visible = getLocalBounds().toFloat();
    if (auto* vp = findParentComponentOfClass<Viewport>())
    {
        zoom = jmax (0.05f, getTransform().getScaleFactor());
        visible = visible.getIntersection (getLocalArea (vp, Rectangle<int> (vp->getViewWidth(), vp->getViewHeight())).toFloat());
    }
    const float unit = 1.0f / zoom, bw = w * unit, bh = h * unit, gap = jmax (18.0f * unit, 22.0f);
    const Rectangle<float> candidates[4] = {
        { port.x - bw * 0.5f, port.y - bh - gap, bw, bh }, { port.x - bw * 0.5f, port.y + gap, bw, bh },
        { port.x + gap, port.y - bh * 0.5f, bw, bh },      { port.x - gap - bw, port.y - bh * 0.5f, bw, bh } };

    std::vector<Point<float>> jacks;
    for (auto* c : components)
        for (const bool in : { true, false })
            for (int p = 0; p < (int) (in ? c->getModule().inputs() : c->getModule().outputs()).size(); ++p)
                jacks.push_back (portPosition (c->getModule().id, in, p));

    Rectangle<float> place;
    int best = std::numeric_limits<int>::max();
    for (auto candidate : candidates)
    {
        // in den Ausschnitt schieben; verdeckt das die Buchse selbst, ist der Platz schlecht
        candidate = candidate.constrainedWithin (visible);
        int score = candidate.expanded (10.0f).contains (port) ? 1000 : 0;
        for (auto& jack : jacks)
            if (candidate.expanded (9.0f).contains (jack))
                ++score;
        if (score < best) { best = score; place = candidate; }
    }

    const auto accent = hover.isInput ? Colour (0xff5ec8ff) : Colour (0xffffa340);
    g.setColour (accent);
    g.drawEllipse (port.x - 13.0f, port.y - 13.0f, 26.0f, 26.0f, 2.0f);
    // ab hier in Bildschirmgroesse zeichnen
    Graphics::ScopedSaveState state (g);
    g.addTransform (AffineTransform::scale (unit).translated (place.getX(), place.getY()));
    const Rectangle<float> box (w, h);
    g.setColour (Colour (0xf2141418));
    g.fillRoundedRectangle (box, 5.0f);
    g.setColour (accent);
    g.drawRoundedRectangle (box, 5.0f, 1.2f);

    auto text = box.reduced (10.0f, 4.0f);
    g.setColour (Colours::white);
    g.setFont (titleFont);
    g.drawText (title, text.removeFromTop (19.0f), Justification::centredLeft);
    g.setFont (small);
    g.setColour (accent);
    g.drawText (sub, text.removeFromTop (16.0f), Justification::centredLeft);
    g.setColour (Colour (0xffc8c8d0));
    for (auto& l : links)
        g.drawText (l, text.removeFromTop (15.0f), Justification::centredLeft);
}

// ---------------------------------------------------------------------------
// Maus und Tastatur
// ---------------------------------------------------------------------------
int PatchCanvas::cableAt (Point<float> pos) const
{
    if (cableView == 2) return -1;   // ausgeblendete Kabel nicht anklickbar
    int best = -1;
    float bestDist = 9.0f;

    for (auto& c : processor.getPatch().getCables())
    {
        const auto path = makeCablePath (portPosition (c.srcModule, false, c.srcPort),
                                         portPosition (c.dstModule, true, c.dstPort));
        Point<float> nearest;
        path.getNearestPoint (pos, nearest);
        const float d = nearest.getDistanceFrom (pos);
        if (d < bestDist) { bestDist = d; best = c.id; }
    }
    return best;
}

void PatchCanvas::mouseDoubleClick (const MouseEvent& e)
{
    if (cableAt (e.position) < 0 && e.mods.isLeftButtonDown())
        showAddMenu (e.getPosition());
}

void PatchCanvas::beginPan (Point<int> screenPos)
{
    if (auto* vp = findParentComponentOfClass<Viewport>())
    {
        panning = true;
        panOrigin = vp->getViewPosition();
        panStart = screenPos;
    }
}

void PatchCanvas::continuePan (Point<int> screenPos)
{
    if (! panning) return;
    if (auto* vp = findParentComponentOfClass<Viewport>())
    {
        setMouseCursor (MouseCursor::DraggingHandCursor);
        vp->setViewPosition (panOrigin + (panStart - screenPos));
    }
}

void PatchCanvas::endPan()
{
    if (panning) { panning = false; setMouseCursor (MouseCursor::NormalCursor); }
}

void PatchCanvas::mouseDrag (const MouseEvent& e) { continuePan (e.getScreenPosition()); }

void PatchCanvas::mouseUp (const MouseEvent&) { endPan(); }

void PatchCanvas::mouseDown (const MouseEvent& e)
{
    grabKeyboardFocus();

    if (e.mods.isMiddleButtonDown())
        return;   // erledigt wheelPan
    const int cable = cableAt (e.position);

    if (e.mods.isPopupMenu())
    {
        if (cable >= 0)
        {
            PopupMenu m;
            m.addItem (1, "Kabel entfernen");
            SafePointer<PatchCanvas> safe (this);
            m.showMenuAsync (PopupMenu::Options(), [safe, cable] (int r)
            {
                if (safe != nullptr && r == 1)
                {
                    safe->processor.getPatch().disconnect (cable);
                    safe->rebuild();
                }
            });
        }
        else
        {
            showCanvasMenu (e.getPosition());
        }
        return;
    }

    selectedCable = cable;
    selectedModule = -1;
    if (cable < 0 && ! ui::Settings::get().wheelNav)
        beginPan (e.getScreenPosition());   // Ziehen auf freier Flaeche verschiebt die Ansicht
    repaint();
}

void PatchCanvas::mouseMove (const MouseEvent& e)
{
    const int c = cableAt (e.position);
    if (c != hoveredCable)
    {
        hoveredCable = c;
        repaint();
    }
}

void PatchCanvas::mouseExit (const MouseEvent&)
{
    if (hoveredCable != -1) { hoveredCable = -1; repaint(); }
}

bool PatchCanvas::keyPressed (const KeyPress& key)
{
    const bool del = key == KeyPress::deleteKey || key == KeyPress::backspaceKey;
    if (del && selectedCable >= 0)
    {
        processor.getPatch().disconnect (selectedCable);
        rebuild();
        return true;
    }
    if (findComponent (selectedModule) != nullptr)
    {
        if (del) { removeModule (selectedModule); return true; }
        if (key.getModifiers().isCommandDown() && (key.getKeyCode() == 'D' || key.getKeyCode() == 'd'))
        {
            duplicateModule (selectedModule);
            return true;
        }
        if (key == KeyPress::escapeKey) { selectedModule = -1; repaint(); return true; }
    }
    return false;
}
