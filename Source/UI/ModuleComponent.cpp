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
        g.setColour (Colour (0xff0b0b0e));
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
        g.setColour (Colour (0xffe03a4e));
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

    custom = module.customPanel();
    if (custom != nullptr && custom->widthHp <= 0) custom = nullptr;

    if (custom != nullptr)
        panelW = custom->widthHp * hp;
    else
    {
        panelW = 135;
        while (panelW < 600 && contentHeight (panelW) > moduleHeight)
            panelW += hp;
    }
    layoutControls();
    setSize (panelW, moduleHeight);
    setTopLeftPosition ((int) module.x, (int) module.y);
}


namespace
{
/** Schalter fuer Auswahllisten: bis 4 Stellungen ein Schiebeschalter, darueber ein Drehschalter. */
class SwitchControl : public juce::Component
{
public:
    SwitchControl (juce::ComboBox& model, juce::Colour inkColour, bool lightPanel) : combo (model), ink (inkColour), light (lightPanel)
    {
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    }

    void paint (juce::Graphics& g) override
    {
        const int n = combo.getNumItems();
        if (n < 2) return;
        const int sel = juce::jlimit (0, n - 1, combo.getSelectedItemIndex());
        if (n > 4) { paintRotary (g, n, sel); return; }

        const float slotW = slotWidth (n), x0 = leftEdge (n);
        g.setFont (juce::FontOptions (8.5f, juce::Font::bold));
        for (int i = 0; i < n; ++i)
        {
            g.setColour (i == sel ? ink : ink.withAlpha (0.62f));
            g.drawFittedText (combo.getItemText (i).toUpperCase(),
                              juce::Rectangle<int> ((int) (x0 + slotW * (float) i), 0, (int) slotW, 10),
                              juce::Justification::centred, 1, 0.6f);
        }

        const float ty = 13.0f, th = 8.0f;
        const juce::Rectangle<float> track (x0 + slotW * 0.5f - 11.0f, ty, slotW * (float) (n - 1) + 22.0f, th);
        g.setColour (juce::Colour (0xff050506));
        g.fillRoundedRectangle (track, 4.0f);
        g.setColour (juce::Colours::white.withAlpha (light ? 0.5f : 0.2f));
        g.drawRoundedRectangle (track.reduced (0.5f), 4.0f, 1.0f);

        // Hebel
        const float cx = x0 + slotW * ((float) sel + 0.5f);
        const juce::Rectangle<float> cap (cx - 7.0f, ty - 3.0f, 14.0f, th + 6.0f);
        g.setColour (juce::Colours::black.withAlpha (0.45f));
        g.fillRoundedRectangle (cap.translated (1.0f, 1.5f), 2.5f);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xffeeeef2), cap.getX(), cap.getY(),
                                                 juce::Colour (0xff8c8c94), cap.getX(), cap.getBottom(), false));
        g.fillRoundedRectangle (cap, 2.5f);
        g.setColour (juce::Colours::black.withAlpha (0.6f));
        g.drawRoundedRectangle (cap.reduced (0.5f), 2.5f, 1.0f);
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.fillRect (cap.getCentreX() - 0.5f, cap.getY() + 2.0f, 1.0f, cap.getHeight() - 4.0f);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        const int n = combo.getNumItems();
        dragStart = combo.getSelectedItemIndex();
        dragged = false;
        if (n <= 4) pick (e);
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (combo.getNumItems() <= 4) { pick (e); return; }
        const int steps = (e.getDistanceFromDragStartX() - e.getDistanceFromDragStartY()) / 12;
        if (steps != 0) dragged = true;
        select (dragStart + steps);
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        // Klick auf den Drehschalter: eine Stellung weiter (Rechtsklick: zurueck)
        const int n = combo.getNumItems();
        if (n > 4 && ! dragged)
            select ((combo.getSelectedItemIndex() + (e.mods.isPopupMenu() ? n - 1 : 1)) % n);
    }

    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override
    {
        if (w.deltaY != 0.0f) select (combo.getSelectedItemIndex() + (w.deltaY > 0.0f ? 1 : -1));
    }

private:
    float slotWidth (int n) const { return juce::jmin (34.0f, (float) getWidth() / (float) n); }
    float leftEdge (int n) const { return ((float) getWidth() - slotWidth (n) * (float) n) * 0.5f; }

    void paintRotary (juce::Graphics& g, int n, int sel)
    {
        const juce::Point<float> c (13.0f, (float) getHeight() * 0.5f);
        const float r = 7.5f;
        auto angleOf = [n] (int i) { return juce::MathConstants<float>::pi * (-0.75f + 1.5f * (float) i / (float) (n - 1)); };

        g.setColour (ink.withAlpha (0.8f));
        for (int i = 0; i < n; ++i)
        {
            const float a = angleOf (i);
            g.fillEllipse (c.x + std::sin (a) * (r + 2.8f) - 0.9f, c.y - std::cos (a) * (r + 2.8f) - 0.9f, 1.8f, 1.8f);
        }
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff4a4a52), c.x - r, c.y - r, juce::Colour (0xff08080a), c.x + r, c.y + r, false));
        g.fillEllipse (c.x - r, c.y - r, r * 2.0f, r * 2.0f);
        const float a = angleOf (sel);
        g.setColour (juce::Colour (0xfff4f4f8));
        g.drawLine (c.x, c.y, c.x + std::sin (a) * r, c.y - std::cos (a) * r, 1.8f);

        g.setColour (ink);
        g.setFont (juce::FontOptions (9.5f, juce::Font::bold));
        g.drawFittedText (combo.getItemText (sel).toUpperCase(), 26, 0, getWidth() - 27, getHeight(),
                          juce::Justification::centredLeft, 1, 0.6f);
    }

    void pick (const juce::MouseEvent& e)
    {
        const int n = combo.getNumItems();
        select ((int) std::floor (((float) e.x - leftEdge (n)) / slotWidth (n)));
    }

    void select (int idx)
    {
        idx = juce::jlimit (0, combo.getNumItems() - 1, idx);
        if (idx != combo.getSelectedItemIndex())
        {
            combo.setSelectedItemIndex (idx, juce::sendNotification);
            repaint();
        }
    }

    juce::ComboBox& combo;
    juce::Colour ink;
    bool light;
    int dragStart = 0;
    bool dragged = false;
};
} // namespace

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
            s.setColour (Slider::textBoxTextColourId, ui::colours::print);
            s.setColour (Slider::textBoxBackgroundColourId, Colours::transparentBlack);
            s.setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
            s.setColour (Slider::textBoxHighlightColourId, Colour (0xff3d7fc4));
            s.setNumDecimalPlacesToDisplay (info.step >= 1.0f ? 0 : (info.max - info.min >= 200.0f ? 0 : (info.max - info.min >= 20.0f ? 1 : 2)));
            if (info.unit.isNotEmpty()) s.setTextValueSuffix (" " + info.unit);
            s.setRotaryParameters (MathConstants<float>::pi * 1.2f, MathConstants<float>::pi * 2.8f, true);
            s.onValueChange = [this, i, &s] { module.setParam (i, (float) s.getValue()); };
            addAndMakeVisible (s);

            pc.label = std::make_unique<Label> (String(), info.name.toUpperCase());
            pc.label->setJustificationType (Justification::centred);
            pc.label->setColour (Label::textColourId, ui::colours::print);
            pc.label->setInterceptsMouseClicks (false, false);
            addAndMakeVisible (*pc.label);
        }
        else if (info.type == mod::ParamInfo::Type::Choice)
        {
            pc.combo = std::make_unique<ComboBox>();
            pc.combo->setColour (ComboBox::backgroundColourId, Colour (0xff2a2b33));
            pc.combo->setColour (ComboBox::textColourId, ui::colours::print);
            pc.combo->setColour (ComboBox::outlineColourId, Colour (0xff4a4b55));
            pc.combo->setColour (ComboBox::arrowColourId, ui::colours::print);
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

int ModuleComponent::gridCols() const { return jmax (1, (panelW - 16) / cellW); }

/** Hoehe, die der Inhalt bei gegebener Breite braucht (bestimmt die minimale Breite in HP). */
int ModuleComponent::contentHeight (int width) const
{
    const int cols = jmax (1, (width - 16) / cellW);
    auto rows = [cols] (int n) { return (n + cols - 1) / cols; };

    int nKnob = 0, nCombo = 0, nToggle = 0;
    for (int i = 0; i < module.numParams(); ++i)
    {
        switch (module.paramInfo (i).type)
        {
            case mod::ParamInfo::Type::Knob:   ++nKnob; break;
            case mod::ParamInfo::Type::Choice: ++nCombo; break;
            case mod::ParamInfo::Type::Toggle: ++nToggle; break;
        }
    }

    const int nIn = (int) module.inputs().size();
    const int nOut = (int) module.outputs().size();

    int y = headerH;
    if (nIn > 0) y += 2 + rows (nIn) * portRowH + 4;
    y += rows (nKnob) * knobH + nCombo * 28 + (nToggle > 0 ? rows (nToggle) * 42 + 2 : 0);
    if (dynamic_cast<mod::ScopeModule*> (&module) != nullptr) y += 76;
    if (nOut > 0) y += 10 + rows (nOut) * portRowH + 4;
    return y + 18;
}

void ModuleComponent::layoutCustom()
{
    customIn.assign (module.inputs().size(), {});
    customOut.assign (module.outputs().size(), {});
    for (auto& c : controls)
    {
        if (c.slider) c.slider->setVisible (false);
        if (c.label)  c.label->setVisible (false);
        if (c.combo)  c.combo->setVisible (false);
        if (c.toggle) c.toggle->setVisible (false);
        if (c.sw)     c.sw->setVisible (false);
    }

    const auto cream = Colour (custom->ink);
    for (const auto& it : custom->items)
    {
        using K = mod::PanelLayout::Item::Kind;
        if (it.kind == K::Input)
        {
            const int idx = module.findInput (it.id);
            if (idx >= 0) customIn[(size_t) idx] = { (float) it.x, (float) it.y };
        }
        else if (it.kind == K::Output)
        {
            const int idx = module.findOutput (it.id);
            if (idx >= 0) customOut[(size_t) idx] = { (float) it.x, (float) it.y };
        }
        else
        {
            const int pi = module.findParam (it.id);
            for (auto& c : controls)
            {
                if (c.paramIndex != pi) continue;
                const int w = it.w > 0 ? it.w : custom->cell;
                if (c.slider && it.style == 1)
                {
                    c.slider->setSliderStyle (Slider::LinearVertical);
                    c.slider->setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
                    c.slider->setPopupDisplayEnabled (true, true, nullptr);
                    c.label->setFont (Font (FontOptions (9.0f, Font::bold)));
                    c.label->setColour (Label::textColourId, cream);
                    c.label->setBounds (it.x, it.y, w, 11);
                    c.slider->setBounds (it.x, it.y + 11, w, it.h - 11);
                    c.label->setVisible (true);
                    c.slider->setVisible (true);
                }
                else if (c.slider)
                {
                    c.label->setFont (Font (FontOptions (custom->cell < 50 ? 9.0f : 10.0f, Font::bold)));
                    c.label->setColour (Label::textColourId, cream);
                    c.label->setBounds (it.x, it.y, w, 11);
                    if (custom->values)
                        c.slider->setBounds (it.x, it.y + 11, w, 46);
                    else
                    {
                        c.slider->setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
                        c.slider->setPopupDisplayEnabled (true, true, nullptr);
                        c.slider->setBounds (it.x, it.y + 11, w, custom->cell - 11);
                    }
                    c.slider->setColour (Slider::textBoxTextColourId, Colour (custom->inkDim));
                    c.label->setVisible (true);
                    c.slider->setVisible (true);
                }
                else if (c.combo && c.combo->getNumItems() >= 2)
                {
                    if (c.sw == nullptr)
                    {
                        c.sw = std::make_unique<SwitchControl> (*c.combo, cream, custom->light);
                        addAndMakeVisible (*c.sw);
                    }
                    c.combo->setVisible (false);
                    c.sw->setBounds (it.x, it.y, w, 22);
                    c.sw->setVisible (true);
                    c.sw->repaint();
                }
                else if (c.combo) { c.combo->setBounds (it.x, it.y, w, 22); c.combo->setVisible (true); }
                else if (c.toggle) { c.toggle->setColour (ToggleButton::textColourId, cream); c.toggle->setBounds (it.x, it.y, w, 40); c.toggle->setVisible (true); }
            }
        }
    }
    totalHeight = moduleHeight;
}

void ModuleComponent::layoutControls()
{
    if (custom != nullptr) { layoutCustom(); return; }

    const int cols = gridCols();
    const int width = panelW;
    const int cw = (width - 16) / cols;
    const int gc = cols;
    int y = headerH;

    // Eingaenge oben
    inputsTop = y + 2;
    const int nIn = (int) module.inputs().size();
    if (nIn > 0) y = inputsTop + ((nIn + gc - 1) / gc) * portRowH + 4;

    // Regler im Raster, Beschriftung darueber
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
            y += 28;
        }

    // Schalter als Tasten im Raster
    n = 0;
    for (auto& c : controls)
    {
        if (c.toggle == nullptr) continue;
        const int cx = 8 + (n % cols) * cw;
        const int cy = y + (n / cols) * 42;
        c.toggle->setBounds (cx, cy, cw, 40);
        ++n;
    }
    if (n > 0) y += ((n + cols - 1) / cols) * 42 + 2;

    if (scopeView != nullptr)
    {
        scopeView->setBounds (8, y, width - 16, 70);
        y += 76;
    }

    // Ausgaenge als Block unten
    const int nOut = (int) module.outputs().size();
    const int outRows = nOut > 0 ? (nOut + gc - 1) / gc : 0;
    outputsTop = jmax (y + 10, moduleHeight - 18 - outRows * portRowH);
    totalHeight = moduleHeight;
}

void ModuleComponent::resized() { layoutControls(); }

Point<float> ModuleComponent::getPortCentre (bool isInput, int index) const
{
    if (custom != nullptr)
    {
        const auto& v = isInput ? customIn : customOut;
        return index >= 0 && index < (int) v.size() ? v[(size_t) index] : Point<float>();
    }

    const int gc = gridCols();
    const int n = isInput ? (int) module.inputs().size() : (int) module.outputs().size();
    const float pcw = (float) (panelW - 16) / (float) gc;
    const int row = index / gc, col = index % gc;
    const int inRow = jmin (gc, n - row * gc);
    const float x0 = 8.0f + (float) (gc - inRow) * pcw * 0.5f;
    return { x0 + (float) col * pcw + pcw * 0.5f,
             (float) ((isInput ? inputsTop : outputsTop) + row * portRowH + 26) };
}

ModuleComponent::PortHit ModuleComponent::hitTestPort (Point<float> p) const
{
    for (int i = 0; i < (int) module.inputs().size(); ++i)
        if (p.getDistanceFrom (getPortCentre (true, i)) < 11.0f) return { true, true, i };
    for (int i = 0; i < (int) module.outputs().size(); ++i)
        if (p.getDistanceFrom (getPortCentre (false, i)) < 11.0f) return { true, false, i };
    return {};
}

void ModuleComponent::paintCustom (Graphics& g)
{
    const int w = getWidth(), h = getHeight();
    const auto full = getLocalBounds().toFloat();
    const Colour accent (custom->accent);
    const Colour cream (custom->ink);

    // Gebuerstetes Metall: warmes Anthrazit mit feinen Linien
    g.setGradientFill (ColourGradient (Colour (custom->top), 0.0f, 0.0f, Colour (custom->bottom), 0.0f, (float) h, false));
    g.fillRect (full);
    g.setColour ((custom->light ? Colours::black : Colours::white).withAlpha (0.018f));
    for (int y = 0; y < h; y += 3) g.fillRect (0, y, w, 1);
    g.setColour (Colours::black.withAlpha (0.9f));
    g.drawRect (full, 1.0f);
    g.setColour (Colour (custom->line));
    g.drawRect (full.reduced (1.0f), 1.0f);

    // Kopfzeile
    g.setColour (cream);
    g.setFont (FontOptions (15.0f, Font::bold));
    g.drawText (custom->title, 24, 5, jmax (40, w - 36), 18, Justification::centredLeft);
    g.setColour (Colour (custom->inkDim));
    g.setFont (FontOptions (9.5f));
    if (w > 500)
    g.drawText (custom->subtitle, w - 24 - 470, 5, 470, 18, Justification::centredRight);
    g.setGradientFill (ColourGradient (accent, 8.0f, 0.0f, accent.withAlpha (0.0f), (float) w - 8.0f, 0.0f, false));
    g.fillRect (8.0f, 25.0f, (float) w - 16.0f, 2.0f);

    ui::drawScrew (g, { 11.0f, 11.0f }, 0);
    ui::drawScrew (g, { (float) w - 11.0f, 11.0f }, 0);
    ui::drawScrew (g, { 11.0f, (float) h - 9.0f }, 0);
    ui::drawScrew (g, { (float) w - 11.0f, (float) h - 9.0f }, 0);

    // Gruppen
    for (const auto& s : custom->sections)
    {
        const auto r = Rectangle<int> (s.x, s.y, s.w, s.h).toFloat();
        g.setColour ((custom->light ? Colours::white : Colours::black).withAlpha (custom->light ? 0.35f : 0.28f));
        g.fillRoundedRectangle (r, 6.0f);
        g.setColour (Colour (custom->line));
        g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, 1.0f);
        g.setColour (accent);
        g.setFont (FontOptions (9.5f, Font::bold));
        g.drawText (s.title, (int) r.getX() + 9, (int) r.getY() + 3, s.w - 12, 12, Justification::centredLeft);
    }

    // Heller Block fuer die Ausgaenge
    std::vector<Rectangle<int>> plateRects;
    if (custom->plateW > 0) plateRects.push_back ({ custom->plateX, custom->plateY, custom->plateW, custom->plateH });
    for (const auto& pl : custom->plates) plateRects.push_back ({ pl.x, pl.y, pl.w, pl.h });
    for (const auto& pr : plateRects)
    {
        const auto box = pr.toFloat();
        g.setGradientFill (ColourGradient (Colour (custom->plateTop), 0.0f, box.getY(), Colour (custom->plateBottom), 0.0f, box.getBottom(), false));
        g.fillRoundedRectangle (box, 7.0f);
        g.setColour (Colours::white.withAlpha (0.4f));
        g.drawRoundedRectangle (box.reduced (0.5f), 7.0f, 1.0f);
    }

    g.setFont (FontOptions (9.5f, Font::bold));
    for (int i = 0; i < (int) module.inputs().size(); ++i)
    {
        const auto c = customIn[(size_t) i];
        g.setColour (cream);
        g.drawText (module.inputs()[(size_t) i].name.toUpperCase(), Rectangle<float> (c.x - 29.0f, c.y - 25.0f, 58.0f, 12.0f),
                    Justification::centred);
        ui::drawJack (g, c, false);
    }
    for (int i = 0; i < (int) module.outputs().size(); ++i)
    {
        const auto c = customOut[(size_t) i];
        const bool main = module.outputs()[(size_t) i].id == "out";
        g.setColour (main ? Colour (custom->plateMain) : Colour (custom->plateInk));
        g.drawText (module.outputs()[(size_t) i].name.toUpperCase(), Rectangle<float> (c.x - 34.0f, c.y - 24.0f, 68.0f, 12.0f),
                    Justification::centred);
        ui::drawJack (g, c, true);
    }
}

void ModuleComponent::paint (Graphics& g)
{
    if (custom != nullptr) { paintCustom (g); return; }

    const int w = getWidth(), h = getHeight();
    const auto full = getLocalBounds().toFloat();

    // Dunkle Frontplatte mit Verlauf und leichtem Diagonalglanz
    g.setGradientFill (ColourGradient (Colour (0xff23242e), 0.0f, 0.0f, Colour (0xff09090c), 0.0f, (float) h, false));
    g.fillRect (full);

    {
        Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (getLocalBounds());
        for (int k = -1; k < 4; ++k)
        {
            Path band;
            const float x = (float) k * (float) w * 0.55f;
            band.addQuadrilateral (x, 0.0f, x + 26.0f, 0.0f, x + 26.0f + (float) h * 0.45f, (float) h,
                                   x + (float) h * 0.45f, (float) h);
            g.setColour (Colours::white.withAlpha (0.022f));
            g.fillPath (band);
        }
    }

    g.setColour (Colour (0xff000000));
    g.drawRect (full, 1.0f);
    g.setColour (Colour (0xff3a3b48));
    g.drawRect (full.reduced (1.0f), 1.0f);

    // Grosser Titel mit Trennlinie
    const String title = module.displayName.toUpperCase();
    float fs = 18.0f;
    {
        GlyphArrangement ga;
        ga.addLineOfText (FontOptions (fs), title, 0.0f, 0.0f);
        const float tw = ga.getBoundingBox (0, -1, true).getWidth();
        const float avail = (float) w - 46.0f;
        if (tw > avail) fs = jmax (10.0f, fs * avail / tw);
    }
    g.setColour (Colour (0xffe2e2e8));
    g.setFont (FontOptions (fs));
    g.drawText (title, 22, 4, w - 44, headerH - 12, Justification::centred);
    g.setColour (Colour (0xff4a4b58));
    g.fillRect (10.0f, (float) headerH - 6.0f, (float) w - 20.0f, 1.0f);

    ui::drawScrew (g, { 11.0f, 11.0f }, 0);
    ui::drawScrew (g, { (float) w - 11.0f, 11.0f }, 0);
    ui::drawScrew (g, { 11.0f, (float) h - 11.0f }, 0);
    ui::drawScrew (g, { (float) w - 11.0f, (float) h - 11.0f }, 0);

    g.setFont (FontOptions (11.0f));

    // Eingaenge: Beschriftung ueber der Buchse
    const float pcw = (float) (w - 16) / (float) gridCols();
    for (int i = 0; i < (int) module.inputs().size(); ++i)
    {
        const auto c = getPortCentre (true, i);
        g.setColour (ui::colours::print);
        g.drawText (module.inputs()[(size_t) i].name.toUpperCase(), Rectangle<float> (c.x - pcw * 0.5f, c.y - 25.0f, pcw, 13.0f),
                    Justification::centred);
        ui::drawJack (g, c, false);
    }

    // Trennlinie ueber dem Ausgangsblock
    if (! module.outputs().empty())
    {
        g.setColour (Colour (0xff4a4b58));
        g.fillRect (10.0f, (float) outputsTop - 6.0f, (float) w - 20.0f, 1.0f);
    }

    // Ausgaenge: hellgraue Felder, Beschriftung ueber der Buchse
    const int gc = gridCols();
    const int nOut = (int) module.outputs().size();
    for (int row = 0; row * gc < nOut; ++row)
    {
        const int inRow = jmin (gc, nOut - row * gc);
        const float x0 = 8.0f + (float) (gc - inRow) * pcw * 0.5f;
        const auto box = Rectangle<float> (x0 + 2.0f, (float) (outputsTop + row * portRowH), pcw * (float) inRow - 4.0f,
                                           (float) portRowH - 4.0f);
        g.setGradientFill (ColourGradient (Colour (0xffd2d2d6), 0.0f, box.getY(), Colour (0xffb4b4ba), 0.0f, box.getBottom(), false));
        g.fillRoundedRectangle (box, 7.0f);
        g.setColour (Colours::white.withAlpha (0.4f));
        g.drawRoundedRectangle (box.reduced (0.5f), 7.0f, 1.0f);
    }

    for (int i = 0; i < nOut; ++i)
    {
        const auto c = getPortCentre (false, i);
        g.setColour (Colour (0xff1d1d22));
        g.drawText (module.outputs()[(size_t) i].name.toUpperCase(), Rectangle<float> (c.x - pcw * 0.5f, c.y - 24.0f, pcw, 13.0f),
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
        m.addItem (3, "Duplizieren");
        Component::SafePointer<PatchCanvas> safeCanvas (&canvas);
        const int id = module.id;
        auto* mp = &module;
        m.showMenuAsync (PopupMenu::Options(), [safeCanvas, id, mp] (int result)
        {
            if (safeCanvas == nullptr) return;
            if (result == 1)
                safeCanvas->removeModule (id);
            else if (result == 3)
            {
                auto& patch = safeCanvas->getProcessor().getPatch();
                const int nid = patch.addModule (mp->typeId, mp->x + 30.0f, mp->y + 30.0f);
                if (auto* nm = patch.getModule (nid))
                    for (int i = 0; i < mp->numParams(); ++i)
                        nm->setParam (i, mp->getParam (i));
                safeCanvas->rebuild();
            }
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
        dragOffset = e.getPosition();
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
        const auto desired = e.getEventRelativeTo (&canvas).getPosition() - dragOffset;
        const auto spot = canvas.findFreeSpot (this, desired);
        setTopLeftPosition (spot);
        module.x = (float) spot.x;
        module.y = (float) spot.y;
        canvas.modulesMoved();
    }
}

void ModuleComponent::mouseUp (const MouseEvent& e)
{
    if (mode == Mode::DragCable)
        canvas.endCableDrag (e.getEventRelativeTo (&canvas).position);
    mode = Mode::None;
}
