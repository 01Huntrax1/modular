#include "ModuleComponent.h"
#include "PatchCanvas.h"
#include "Look.h"
#include "Engine/ModuleFactory.h"

using namespace juce;

// ---------------------------------------------------------------------------
// Oszilloskop-Anzeige
// ---------------------------------------------------------------------------
class ModuleComponent::ScopeView : public Component, private Timer
{
public:
    explicit ScopeView (mod::ScopeModule& s) : scope (s) { startTimerHz (30); }

    void paint (Graphics& g) override
    {
        auto b = getLocalBounds().toFloat();
        g.setColour (ui::colours::background);
        g.fillRoundedRectangle (b, 3.0f);
        g.setColour (ui::colours::panelEdge);
        g.drawHorizontalLine ((int) b.getCentreY(), b.getX(), b.getRight());

        std::array<float, mod::ScopeModule::kPoints> data {};
        scope.copyDisplay (data.data());

        Path path;
        for (int i = 0; i < mod::ScopeModule::kPoints; ++i)
        {
            const float x = b.getX() + b.getWidth() * (float) i / (float) (mod::ScopeModule::kPoints - 1);
            const float v = jlimit (-1.2f, 1.2f, data[(size_t) i]);
            const float y = b.getCentreY() - v * b.getHeight() * 0.42f;
            if (i == 0) path.startNewSubPath (x, y); else path.lineTo (x, y);
        }
        g.setColour (ui::colours::accent);
        g.strokePath (path, PathStrokeType (1.4f));
    }

private:
    void timerCallback() override { repaint(); }

    mod::ScopeModule& scope;
};

// ---------------------------------------------------------------------------
ModuleComponent::ModuleComponent (PatchCanvas& owner, mod::Module& m)
    : canvas (owner), module (m)
{
    buildControls();

    const int cols = jmax (1, module.uiColumns());
    const int width = jmax (150, cols * cellW + 16);
    layoutControls();

    const int rows = jmax ((int) module.inputs().size(), (int) module.outputs().size());
    setSize (width, portsTop() + rows * rowH + 16);
    setTopLeftPosition ((int) module.x, (int) module.y);
}

ModuleComponent::~ModuleComponent() = default;

void ModuleComponent::buildControls()
{
    for (int i = 0; i < module.numParams(); ++i)
    {
        const auto& info = module.paramInfo (i);
        ParamControl pc;
        pc.paramIndex = i;

        if (info.type == mod::ParamInfo::Type::Knob)
        {
            pc.slider = std::make_unique<Slider> (Slider::RotaryHorizontalVerticalDrag, Slider::TextBoxBelow);
            auto& s = *pc.slider;
            s.setRange (info.min, info.max, info.step);
            if (info.skewMid > info.min && info.skewMid < info.max)
                s.setSkewFactorFromMidPoint (info.skewMid);
            s.setValue (module.getParam (i), dontSendNotification);
            s.setDoubleClickReturnValue (true, info.def);
            s.setTextBoxStyle (Slider::TextBoxBelow, false, cellW, 12);
            s.setNumDecimalPlacesToDisplay (info.step >= 1.0f ? 0 : (info.max - info.min >= 200.0f ? 0 : (info.max - info.min >= 20.0f ? 1 : 2)));
            if (info.unit.isNotEmpty()) s.setTextValueSuffix (" " + info.unit);
            s.setRotaryParameters (MathConstants<float>::pi * 1.2f, MathConstants<float>::pi * 2.8f, true);
            s.onValueChange = [this, i, &s] { module.setParam (i, (float) s.getValue()); };
            addAndMakeVisible (s);

            pc.label = std::make_unique<Label> (String(), info.name);
            pc.label->setJustificationType (Justification::centred);
            pc.label->setColour (Label::textColourId, ui::colours::textDim);
            pc.label->setInterceptsMouseClicks (false, false);
            addAndMakeVisible (*pc.label);
        }
        else if (info.type == mod::ParamInfo::Type::Choice)
        {
            pc.combo = std::make_unique<ComboBox>();
            pc.combo->addItemList (info.choices, 1);
            pc.combo->setSelectedItemIndex ((int) std::round (module.getParam (i)), dontSendNotification);
            pc.combo->onChange = [this, i, c = pc.combo.get()] { module.setParam (i, (float) c->getSelectedItemIndex()); };
            addAndMakeVisible (*pc.combo);
        }
        else
        {
            pc.toggle = std::make_unique<ToggleButton> (info.name);
            pc.toggle->setToggleState (module.getParam (i) > 0.5f, dontSendNotification);
            pc.toggle->onClick = [this, i, t = pc.toggle.get()] { module.setParam (i, t->getToggleState() ? 1.0f : 0.0f); };
            addAndMakeVisible (*pc.toggle);
        }

        controls.push_back (std::move (pc));
    }

    if (auto* scope = dynamic_cast<mod::ScopeModule*> (&module))
    {
        scopeView = std::make_unique<ScopeView> (*scope);
        addAndMakeVisible (*scopeView);
    }
}

void ModuleComponent::layoutControls()
{
    const int cols = jmax (1, module.uiColumns());
    const int width = jmax (150, cols * cellW + 16);
    const int cw = (width - 16) / cols;
    int y = headerH + 4;

    // Regler im Raster
    int n = 0;
    for (auto& c : controls)
    {
        if (c.slider == nullptr) continue;
        const int cx = 8 + (n % cols) * cw;
        const int cy = y + (n / cols) * knobH;
        c.label->setBounds (cx, cy, cw, 12);
        c.slider->setBounds (cx, cy + 11, cw, knobH - 11);
        ++n;
    }
    if (n > 0) y += ((n + cols - 1) / cols) * knobH;

    // Auswahllisten, eine pro Zeile
    for (auto& c : controls)
        if (c.combo != nullptr)
        {
            c.combo->setBounds (8, y, width - 16, 22);
            y += 26;
        }

    // Schalter im Raster
    n = 0;
    for (auto& c : controls)
    {
        if (c.toggle == nullptr) continue;
        const int cx = 8 + (n % cols) * cw;
        const int cy = y + (n / cols) * 22;
        c.toggle->setBounds (cx, cy, cw, 22);
        ++n;
    }
    if (n > 0) y += ((n + cols - 1) / cols) * 22 + 2;

    if (scopeView != nullptr)
    {
        scopeView->setBounds (8, y, width - 16, 70);
        y += 76;
    }

    controlsBottom = y;
}

void ModuleComponent::resized() { layoutControls(); }

int ModuleComponent::portsTop() const { return controlsBottom + 4; }

Point<float> ModuleComponent::getPortCentre (bool isInput, int index) const
{
    const float y = (float) (portsTop() + index * rowH + rowH / 2);
    return { isInput ? 14.0f : (float) getWidth() - 14.0f, y };
}

ModuleComponent::PortHit ModuleComponent::hitTestPort (Point<float> p) const
{
    for (int i = 0; i < (int) module.inputs().size(); ++i)
        if (p.getDistanceFrom (getPortCentre (true, i)) < 11.0f) return { true, true, i };
    for (int i = 0; i < (int) module.outputs().size(); ++i)
        if (p.getDistanceFrom (getPortCentre (false, i)) < 11.0f) return { true, false, i };
    return {};
}

void ModuleComponent::paint (Graphics& g)
{
    const auto full = getLocalBounds().toFloat().reduced (1.0f);
    const auto accent = ui::colours::forCategory (module.category);
    const int w = getWidth(), h = getHeight();

    // Schatten der Frontplatte
    g.setColour (Colours::black.withAlpha (0.45f));
    g.fillRoundedRectangle (full.translated (1.5f, 2.5f), 2.5f);

    // Satinierte Frontplatte
    g.setGradientFill (ColourGradient (Colour (0xff35373d), 0.0f, 0.0f, Colour (0xff222428), 0.0f, (float) h, false));
    g.fillRoundedRectangle (full, 2.5f);

    // Gebuerstete Struktur
    for (int y = 2; y < h - 2; y += 2)
    {
        g.setColour (Colours::white.withAlpha ((float) ((y * 7919) % 13) / 13.0f * 0.04f));
        g.drawHorizontalLine (y, 2.0f, (float) w - 2.0f);
    }

    // Kanten: oben/links hell, unten/rechts dunkel
    g.setColour (Colours::white.withAlpha (0.22f));
    g.drawLine (2.0f, 1.5f, (float) w - 2.0f, 1.5f, 1.0f);
    g.drawLine (1.5f, 2.0f, 1.5f, (float) h - 2.0f, 1.0f);
    g.setColour (Colours::black.withAlpha (0.55f));
    g.drawLine (2.0f, (float) h - 1.5f, (float) w - 2.0f, (float) h - 1.5f, 1.0f);
    g.drawLine ((float) w - 1.5f, 2.0f, (float) w - 1.5f, (float) h - 2.0f, 1.0f);

    // Titel (aufgedruckt) mit Farbband der Kategorie
    g.setColour (Colour (0xfff0f0ea));
    g.setFont (FontOptions (12.5f, Font::bold));
    g.drawText (module.displayName.toUpperCase(), 20, 2, w - 40, headerH - 6, Justification::centred);
    g.setColour (accent.withAlpha (0.9f));
    g.fillRect (12.0f, (float) headerH - 3.0f, (float) w - 24.0f, 2.0f);
    g.setColour (Colours::black.withAlpha (0.5f));
    g.fillRect (12.0f, (float) headerH - 1.0f, (float) w - 24.0f, 1.0f);

    // Schrauben
    ui::drawScrew (g, { 9.0f, 9.0f }, module.id + 1);
    ui::drawScrew (g, { (float) w - 9.0f, 9.0f }, module.id + 2);
    ui::drawScrew (g, { 9.0f, (float) h - 9.0f }, module.id + 3);
    ui::drawScrew (g, { (float) w - 9.0f, (float) h - 9.0f }, module.id + 4);

    g.setFont (FontOptions (11.0f));

    for (int i = 0; i < (int) module.inputs().size(); ++i)
    {
        const auto c = getPortCentre (true, i);
        ui::drawJack (g, c, false);
        g.setColour (Colour (0xffe8e8e2));
        g.drawText (module.inputs()[(size_t) i].name, (int) c.x + 12, (int) c.y - 8, w / 2 - 24, 16,
                    Justification::centredLeft);
    }

    for (int i = 0; i < (int) module.outputs().size(); ++i)
    {
        const auto c = getPortCentre (false, i);
        ui::drawJack (g, c, true);

        // Ausgaenge: invertiert bedruckt (heller Balken, dunkle Schrift)
        const auto text = module.outputs()[(size_t) i].name;
        GlyphArrangement ga;
        ga.addLineOfText (FontOptions (11.0f), text, 0.0f, 0.0f);
        const float tw = ga.getBoundingBox (0, -1, true).getWidth();
        const auto pill = Rectangle<float> (c.x - 12.0f - tw - 8.0f, c.y - 7.5f, tw + 10.0f, 15.0f);
        g.setColour (Colour (0xffe2e2dc));
        g.fillRoundedRectangle (pill, 2.0f);
        g.setColour (Colour (0xff1b1c1f));
        g.drawText (text, pill.toNearestInt(), Justification::centred);
    }
}

void ModuleComponent::mouseDown (const MouseEvent& e)
{
    if (e.mods.isPopupMenu())
    {
        PopupMenu m;
        m.addItem (1, "Modul loeschen");
        m.addItem (2, "Parameter zuruecksetzen");
        Component::SafePointer<PatchCanvas> safeCanvas (&canvas);
        const int id = module.id;
        auto* mp = &module;
        m.showMenuAsync (PopupMenu::Options(), [safeCanvas, id, mp] (int result)
        {
            if (safeCanvas == nullptr) return;
            if (result == 1)
                safeCanvas->removeModule (id);
            else if (result == 2)
            {
                for (int i = 0; i < mp->numParams(); ++i)
                    mp->setParam (i, mp->paramInfo (i).def);
                safeCanvas->rebuild();
            }
        });
        return;
    }

    const auto hit = hitTestPort (e.position);
    if (hit.found)
    {
        mode = Mode::DragCable;
        canvas.beginCableDrag (module.id, hit.index, hit.isInput);
        canvas.continueCableDrag (e.getEventRelativeTo (&canvas).position);
        return;
    }

    if (e.y < headerH)
    {
        mode = Mode::MoveModule;
        dragger.startDraggingComponent (this, e);
        toFront (false);
    }
}

void ModuleComponent::mouseDrag (const MouseEvent& e)
{
    if (mode == Mode::DragCable)
    {
        canvas.continueCableDrag (e.getEventRelativeTo (&canvas).position);
    }
    else if (mode == Mode::MoveModule)
    {
        dragger.dragComponent (this, e, nullptr);
        setTopLeftPosition (jmax (0, getX()), jmax (0, getY()));
        module.x = (float) getX();
        module.y = (float) getY();
        canvas.modulesMoved();
    }
}

void ModuleComponent::mouseUp (const MouseEvent& e)
{
    if (mode == Mode::DragCable)
        canvas.endCableDrag (e.getEventRelativeTo (&canvas).position);
    mode = Mode::None;
}
