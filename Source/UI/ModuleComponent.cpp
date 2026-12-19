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
        g.setColour (Colour (0xff101214));
        g.fillRoundedRectangle (b, 3.0f);
        g.setColour (Colour (0xff3a3d42));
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
        g.setColour (Colour (0xff4cff8a));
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
    const int width = ((jmax (150, cols * cellW + 16) + 14) / 15) * 15;
    layoutControls();

    const int rows = jmax ((int) module.inputs().size(), (int) module.outputs().size());
    setSize (width, portsTop() + rows * rowH + 24);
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
            s.setColour (Slider::textBoxTextColourId, ui::colours::printDark);
            s.setColour (Slider::textBoxBackgroundColourId, Colours::transparentBlack);
            s.setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
            s.setColour (Slider::textBoxHighlightColourId, Colour (0xff3d7fc4));
            s.setNumDecimalPlacesToDisplay (info.step >= 1.0f ? 0 : (info.max - info.min >= 200.0f ? 0 : (info.max - info.min >= 20.0f ? 1 : 2)));
            if (info.unit.isNotEmpty()) s.setTextValueSuffix (" " + info.unit);
            s.setRotaryParameters (MathConstants<float>::pi * 1.2f, MathConstants<float>::pi * 2.8f, true);
            s.onValueChange = [this, i, &s] { module.setParam (i, (float) s.getValue()); };
            addAndMakeVisible (s);

            pc.label = std::make_unique<Label> (String(), info.name);
            pc.label->setJustificationType (Justification::centred);
            pc.label->setColour (Label::textColourId, ui::colours::printDark);
            pc.label->setInterceptsMouseClicks (false, false);
            addAndMakeVisible (*pc.label);
        }
        else if (info.type == mod::ParamInfo::Type::Choice)
        {
            pc.combo = std::make_unique<ComboBox>();
            pc.combo->setColour (ComboBox::backgroundColourId, Colour (0xffcfcfcf));
            pc.combo->setColour (ComboBox::textColourId, ui::colours::printDark);
            pc.combo->setColour (ComboBox::outlineColourId, Colour (0xff8a8a8a));
            pc.combo->setColour (ComboBox::arrowColourId, ui::colours::printDark);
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
    const int width = ((jmax (150, cols * cellW + 16) + 14) / 15) * 15;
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
    const int w = getWidth(), h = getHeight();
    const auto full = getLocalBounds().toFloat();

    // Schlagschatten der Platte auf dem Rack
    g.setColour (Colours::black.withAlpha (0.35f));
    g.fillRect (full.translated (2.0f, 3.0f));

    // Helle, matte Frontplatte
    g.setGradientFill (ColourGradient (Colour (0xffeaeaea), 0.0f, 0.0f, Colour (0xffdcdcdc), 0.0f, (float) h, false));
    g.fillRect (full);
    g.setColour (Colour (0xff8c8c8c));
    g.drawRect (full, 1.0f);
    g.setColour (Colours::white.withAlpha (0.7f));
    g.drawRect (full.reduced (1.0f), 1.0f);

    // Titel oben, Herstellerzeile unten
    g.setColour (ui::colours::printDark);
    g.setFont (FontOptions (12.5f, Font::bold));
    g.drawText (module.displayName.toUpperCase(), 18, 3, w - 36, headerH - 6, Justification::centred);
    g.setColour (ui::colours::printDim);
    g.setFont (FontOptions (9.0f, Font::bold));
    g.drawText ("MODULAR", 0, h - 15, w, 12, Justification::centred);

    ui::drawScrew (g, { 9.0f, 9.0f }, module.id + 1);
    ui::drawScrew (g, { (float) w - 9.0f, (float) h - 9.0f }, module.id + 2);

    g.setFont (FontOptions (11.0f));

    for (int i = 0; i < (int) module.inputs().size(); ++i)
    {
        const auto c = getPortCentre (true, i);
        ui::drawJack (g, c, false);
        g.setColour (ui::colours::printDark);
        g.drawText (module.inputs()[(size_t) i].name, (int) c.x + 13, (int) c.y - 8, w / 2 - 26, 16,
                    Justification::centredLeft);
    }

    for (int i = 0; i < (int) module.outputs().size(); ++i)
    {
        const auto c = getPortCentre (false, i);
        const auto text = module.outputs()[(size_t) i].name;

        // Ausgaenge sitzen wie in VCV Rack auf einem dunklen Feld
        GlyphArrangement ga;
        ga.addLineOfText (FontOptions (11.0f), text, 0.0f, 0.0f);
        const float tw = ga.getBoundingBox (0, -1, true).getWidth();
        const auto box = Rectangle<float> (c.x - 13.0f - tw - 10.0f, c.y - 10.5f, tw + 10.0f + 13.0f + 14.0f, 21.0f);
        g.setColour (ui::colours::outputBox);
        g.fillRoundedRectangle (box, 4.0f);

        g.setColour (Colours::white);
        g.drawText (text, Rectangle<int> ((int) (c.x - 13.0f - tw - 5.0f), (int) c.y - 8, (int) tw + 6, 16),
                    Justification::centred);
        ui::drawJack (g, c, true);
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
        setTopLeftPosition (jmax (0, (getX() + 7) / 15 * 15), jmax (0, (getY() + 5) / 10 * 10));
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
