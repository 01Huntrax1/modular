#include "PatchCanvas.h"
#include "Look.h"
#include "Engine/ModuleFactory.h"

#include <algorithm>
#include <map>

using namespace juce;

PatchCanvas::PatchCanvas (ModularProcessor& p) : processor (p)
{
    setWantsKeyboardFocus (true);
    rebuild();
}

void PatchCanvas::rebuild (bool compactRows)
{
    hover.active = false;
    components.clear();
    hoveredCable = selectedCable = -1;
    drag.active = false;

    for (auto& m : processor.getPatch().getModules())
    {
        auto* c = components.add (new ModuleComponent (*this, *m));
        addAndMakeVisible (c);
    }

    // Alle Module ins Rack-Raster einsortieren (Reihe, HP-Spalte, ohne Ueberlappung)
    juce::Array<ModuleComponent*> placed;
    for (auto* c : components)
    {
        const auto spot = findSpot (c, c->getPosition(), placed);
        c->setTopLeftPosition (spot);
        c->getModule().x = (float) spot.x;
        c->getModule().y = (float) spot.y;
        placed.add (c);
    }

    // Optional: Luecken schliessen, Module liegen dann wie im echten Rack direkt nebeneinander
    if (compactRows)
    {
        std::map<int, std::vector<ModuleComponent*>> byRow;
        for (auto* c : components)
            byRow[c->getY()].push_back (c);

        for (auto& entry : byRow)
        {
            auto& row = entry.second;
            std::sort (row.begin(), row.end(), [] (auto* a, auto* b) { return a->getX() < b->getX(); });
            int x = 0;
            for (auto* c : row)
            {
                c->setTopLeftPosition (x, c->getY());
                c->getModule().x = (float) x;
                x += c->getWidth();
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

int PatchCanvas::numRows() const
{
    int rows = 1;
    for (auto* mc : components)
        rows = jmax (rows, (mc->getY() - ModuleComponent::railH) / ModuleComponent::rowPitch + 1);
    return rows;
}

void PatchCanvas::updateSize()
{
    // Immer eine freie Reihe unter dem letzten Modul, mindestens so viele Reihen wie das Fenster fasst
    const int rows = jmax (numRows() + 1, (minH + ModuleComponent::rowPitch - 1) / ModuleComponent::rowPitch);
    const int w = rowWidth();
    const int h = rows * ModuleComponent::rowPitch;
    if (w != getWidth() || h != getHeight())
        setSize (w, h);
}

Point<int> PatchCanvas::findSpot (ModuleComponent* moving, Point<int> desired, const Array<ModuleComponent*>& obstacles) const
{
    using MC = ModuleComponent;
    const int w = moving->getWidth();
    const int maxX = ((rowWidth() - w) / MC::hp) * MC::hp;

    int highestRow = 0;
    for (auto* o : obstacles)
        highestRow = jmax (highestRow, (o->getY() - MC::railH) / MC::rowPitch);
    const int maxRow = highestRow + 1;

    const int row0 = jlimit (0, maxRow, (int) std::lround ((double) (desired.y - MC::railH) / MC::rowPitch));
    const int x0 = jlimit (0, maxX, (int) std::lround ((double) desired.x / MC::hp) * MC::hp);

    auto free = [&] (int row, int x)
    {
        const int y = row * MC::rowPitch + MC::railH;
        for (auto* o : obstacles)
            if (o != moving && o->getY() == y && x < o->getRight() && x + w > o->getX())
                return false;
        return true;
    };

    for (int dr = 0; dr <= maxRow + 1; ++dr)
        for (int sign : { 1, -1 })
        {
            if (dr == 0 && sign == -1) continue;
            const int row = row0 + sign * dr;
            if (row < 0 || row > maxRow) continue;

            for (int d = 0; d <= maxX; d += MC::hp)
                for (int s : { 1, -1 })
                {
                    if (d == 0 && s == -1) continue;
                    const int x = x0 + s * d;
                    if (x < 0 || x > maxX) continue;
                    if (free (row, x))
                        return { x, row * MC::rowPitch + MC::railH };
                }
        }

    return moving->getPosition();
}

Point<int> PatchCanvas::findFreeSpot (ModuleComponent* moving, Point<int> desired) const
{
    Array<ModuleComponent*> all;
    for (auto* c : components) all.add (c);
    return findSpot (moving, desired, all);
}

void PatchCanvas::modulesMoved()
{
    updateSize();
    repaint();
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
        return c->getPosition().toFloat() + c->getPortCentre (isInput, port);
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

    for (const char* cat : { "Sources", "Sequencing", "Filters", "Modulation", "Utilities", "West Coast", "System 100", "System 55", "System 2500", "Semi-Modular", "Effects", "Host", "Output" })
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
    processor.getPatch().addModule (typeId, (float) jmax (0, where.x), (float) jmax (0, where.y));
    rebuild();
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
        const auto hit = c->hitTestPort (pos - c->getPosition().toFloat());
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
        const auto hit = c->hitTestPort (pos - c->getPosition().toFloat());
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

    const int rows = getHeight() / MC::rowPitch;
    for (int row = 0; row < rows; ++row)
    {
        const int top = row * MC::rowPitch;

        // Hintergrund der Reihe (Gehaeuse-Innenraum)
        g.setGradientFill (ColourGradient (Colour (0xff2e2e33), 0.0f, (float) top, Colour (0xff202024),
                                           0.0f, (float) (top + MC::rowPitch), false));
        g.fillRect (0, top, getWidth(), MC::rowPitch);

        // Obere und untere Schiene mit Montagelochern (alle 2 HP ein Loch)
        for (int rail : { top, top + MC::railH + MC::moduleHeight })
        {
            g.setGradientFill (ColourGradient (Colour (0xffcbcbcf), 0.0f, (float) rail, Colour (0xff8c8c92),
                                               0.0f, (float) rail + (float) MC::railH, false));
            g.fillRect (0, rail, getWidth(), MC::railH);
            g.setColour (Colour (0xff4a4a50));
            g.drawHorizontalLine (rail + MC::railH - 1, 0.0f, (float) getWidth());
            for (int x = MC::hp; x < getWidth(); x += MC::hp * 2)
            {
                g.setColour (Colour (0xff3a3a40));
                g.fillEllipse ((float) x - 4.5f, (float) rail + 3.5f, 9.0f, 9.0f);
                g.setColour (Colour (0xff0c0c0e));
                g.fillEllipse ((float) x - 3.5f, (float) rail + 4.5f, 7.0f, 7.0f);
            }
        }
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

    for (auto& c : patch.getCables())
    {
        const auto a = portPosition (c.srcModule, false, c.srcPort);
        const auto b = portPosition (c.dstModule, true, c.dstPort);
        const bool atPort = hover.active && (hover.isInput ? c.dstModule == hover.moduleId && c.dstPort == hover.port
                                                           : c.srcModule == hover.moduleId && c.srcPort == hover.port);
        const bool hot = c.id == hoveredCable || c.id == selectedCable || atPort;
        drawCable (makeCablePath (a, b), cableColour (c.id), hot);
        ui::drawPlug (g, a, cableColour (c.id));
        ui::drawPlug (g, b, cableColour (c.id));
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
    if (! hover.active)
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

    const auto port = portPosition (hover.moduleId, hover.isInput, hover.port);
    Rectangle<float> box (port.x - w * 0.5f, port.y - h - 18.0f, w, h);
    if (box.getY() < 2.0f)
        box.setY (port.y + 18.0f);
    box.setX (jlimit (2.0f, jmax (2.0f, (float) getWidth() - w - 2.0f), box.getX()));

    const auto accent = hover.isInput ? Colour (0xff5ec8ff) : Colour (0xffffa340);
    g.setColour (accent);
    g.drawEllipse (port.x - 13.0f, port.y - 13.0f, 26.0f, 26.0f, 2.0f);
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

void PatchCanvas::mouseDrag (const MouseEvent& e)
{
    if (! panning) return;
    if (auto* vp = findParentComponentOfClass<Viewport>())
        vp->setViewPosition (panOrigin + (panStart - e.getScreenPosition()));
}

void PatchCanvas::mouseUp (const MouseEvent&)
{
    if (panning) { panning = false; setMouseCursor (MouseCursor::NormalCursor); }
}

void PatchCanvas::mouseDown (const MouseEvent& e)
{
    grabKeyboardFocus();

    if (e.mods.isMiddleButtonDown())
    {
        if (auto* vp = findParentComponentOfClass<Viewport>())
        {
            panning = true;
            panOrigin = vp->getViewPosition();
            panStart = e.getScreenPosition();
            setMouseCursor (MouseCursor::DraggingHandCursor);
        }
        return;
    }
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
            showAddMenu (e.getPosition());
        }
        return;
    }

    selectedCable = cable;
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
    if ((key == KeyPress::deleteKey || key == KeyPress::backspaceKey) && selectedCable >= 0)
    {
        processor.getPatch().disconnect (selectedCable);
        rebuild();
        return true;
    }
    return false;
}
