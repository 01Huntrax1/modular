#include "PatchCanvas.h"
#include "Look.h"
#include "Engine/ModuleFactory.h"

using namespace juce;

PatchCanvas::PatchCanvas (ModularProcessor& p) : processor (p)
{
    setWantsKeyboardFocus (true);
    rebuild();
}

void PatchCanvas::rebuild()
{
    components.clear();
    hoveredCable = selectedCable = -1;
    drag.active = false;

    for (auto& m : processor.getPatch().getModules())
    {
        auto* c = components.add (new ModuleComponent (*this, *m));
        addAndMakeVisible (c);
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

void PatchCanvas::updateSize()
{
    int w = minW, h = minH;
    for (auto* c : components)
    {
        w = jmax (w, c->getRight() + 300);
        h = jmax (h, c->getBottom() + 200);
    }
    if (w != getWidth() || h != getHeight())
        setSize (w, h);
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
    PopupMenu menu;
    const auto& types = mod::moduleTypes();

    for (const char* cat : { "Sources", "Filters", "Modulation", "Utilities", "Effects", "Output" })
    {
        PopupMenu sub;
        for (size_t i = 0; i < types.size(); ++i)
            if (types[i].category == cat)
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
    return Colour::fromHSV (std::fmod ((float) id * 0.173f + 0.02f, 1.0f), 0.65f, 0.85f, 1.0f);
}

void PatchCanvas::paint (Graphics& g)
{
    // Dunkles Rack-Gehaeuse mit leichter Struktur
    g.setGradientFill (ColourGradient (Colour (0xff1d1e22), 0.0f, 0.0f, Colour (0xff111214), 0.0f, (float) getHeight(), false));
    g.fillAll();

    g.setColour (Colours::white.withAlpha (0.018f));
    for (int y = 0; y < getHeight(); y += 3)
        g.drawHorizontalLine (y, 0.0f, (float) getWidth());
}

void PatchCanvas::paintOverChildren (Graphics& g)
{
    auto& patch = processor.getPatch();

    auto drawCable = [&g] (const Path& path, Colour col, bool hot)
    {
        const float w = hot ? 5.2f : 4.2f;
        g.setColour (Colours::black.withAlpha (0.38f));
        g.strokePath (path, PathStrokeType (w + 1.5f, PathStrokeType::curved, PathStrokeType::rounded),
                      AffineTransform::translation (2.0f, 5.0f));
        g.setColour (col.darker (0.45f));
        g.strokePath (path, PathStrokeType (w + 1.0f, PathStrokeType::curved, PathStrokeType::rounded));
        g.setColour (col.brighter (hot ? 0.35f : 0.0f));
        g.strokePath (path, PathStrokeType (w - 0.6f, PathStrokeType::curved, PathStrokeType::rounded));
        g.setColour (Colours::white.withAlpha (0.32f));
        g.strokePath (path, PathStrokeType (1.2f, PathStrokeType::curved, PathStrokeType::rounded),
                      AffineTransform::translation (-0.9f, -0.9f));
    };

    for (auto& c : patch.getCables())
    {
        const auto a = portPosition (c.srcModule, false, c.srcPort);
        const auto b = portPosition (c.dstModule, true, c.dstPort);
        const bool hot = c.id == hoveredCable || c.id == selectedCable;
        drawCable (makeCablePath (a, b), cableColour (c.id), hot);
        ui::drawPlug (g, a, cableColour (c.id));
        ui::drawPlug (g, b, cableColour (c.id));
    }

    if (drag.active)
    {
        const auto anchor = portPosition (drag.moduleId, drag.fromInput, drag.port);
        const auto path = drag.fromInput ? makeCablePath (drag.pos, anchor) : makeCablePath (anchor, drag.pos);
        const auto col = ui::colours::accent;
        drawCable (path, col, true);
        ui::drawPlug (g, anchor, col);
        ui::drawPlug (g, drag.pos, col);
    }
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

void PatchCanvas::mouseDown (const MouseEvent& e)
{
    grabKeyboardFocus();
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
