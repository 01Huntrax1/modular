#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace ui
{
namespace colours
{
const juce::Colour background { 0xff15171c };
const juce::Colour panel      { 0xff23262e };
const juce::Colour panelEdge  { 0xff3a3f4b };
const juce::Colour text       { 0xffe6e8ee };
const juce::Colour textDim    { 0xff8b91a0 };
const juce::Colour accent     { 0xffffb347 };
const juce::Colour jackIn     { 0xff4aa3ff };
const juce::Colour jackOut    { 0xffff6b6b };

inline juce::Colour forCategory (const juce::String& cat)
{
    if (cat == "Sources")    return juce::Colour (0xff4aa3ff);
    if (cat == "Filters")    return juce::Colour (0xffb06bff);
    if (cat == "Modulation") return juce::Colour (0xff4ad6a0);
    if (cat == "Utilities")  return juce::Colour (0xffd9c04a);
    if (cat == "Effects")    return juce::Colour (0xffff7a59);
    return juce::Colour (0xff9aa3b5);
}
} // namespace colours

class ModularLookAndFeel : public juce::LookAndFeel_V4
{
public:
    ModularLookAndFeel()
    {
        setColour (juce::ResizableWindow::backgroundColourId, colours::background);
        setColour (juce::Slider::textBoxTextColourId, colours::text);
        setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
        setColour (juce::Label::textColourId, colours::text);
        setColour (juce::ComboBox::backgroundColourId, colours::background);
        setColour (juce::ComboBox::textColourId, colours::text);
        setColour (juce::ComboBox::outlineColourId, colours::panelEdge);
        setColour (juce::PopupMenu::backgroundColourId, colours::panel);
        setColour (juce::PopupMenu::textColourId, colours::text);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, colours::accent.darker (0.3f));
        setColour (juce::TextButton::buttonColourId, colours::panel);
        setColour (juce::TextButton::textColourOffId, colours::text);
        setColour (juce::ToggleButton::textColourId, colours::text);
        setColour (juce::ToggleButton::tickColourId, colours::accent);
        setColour (juce::ScrollBar::thumbColourId, colours::panelEdge);
    }

    void drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height, float pos,
                           float startAngle, float endAngle, juce::Slider& s) override
    {
        const auto bounds = juce::Rectangle<int> (x, y, width, height).toFloat().reduced (4.0f);
        const float radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) / 2.0f;
        const auto centre = bounds.getCentre();
        const float angle = startAngle + pos * (endAngle - startAngle);
        const float track = 3.0f;

        juce::Path bg;
        bg.addCentredArc (centre.x, centre.y, radius - track, radius - track, 0.0f, startAngle, endAngle, true);
        g.setColour (colours::panelEdge);
        g.strokePath (bg, juce::PathStrokeType (track, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // Bipolare Regler zeichnen den Bogen ab der Mitte
        const bool bipolar = s.getMinimum() < 0.0 && s.getMaximum() > 0.0;
        const float zeroPos = bipolar ? (float) s.valueToProportionOfLength (0.0) : 0.0f;
        const float zeroAngle = startAngle + zeroPos * (endAngle - startAngle);

        juce::Path val;
        val.addCentredArc (centre.x, centre.y, radius - track, radius - track, 0.0f,
                           juce::jmin (zeroAngle, angle), juce::jmax (zeroAngle, angle), true);
        g.setColour (s.isEnabled() ? colours::accent : colours::textDim);
        g.strokePath (val, juce::PathStrokeType (track, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        const float knobR = radius - track - 4.0f;
        g.setColour (colours::background.brighter (0.15f));
        g.fillEllipse (centre.x - knobR, centre.y - knobR, knobR * 2.0f, knobR * 2.0f);

        juce::Path tick;
        tick.addRectangle (-1.2f, -knobR, 2.4f, knobR * 0.55f);
        g.setColour (colours::text);
        g.fillPath (tick, juce::AffineTransform::rotation (angle).translated (centre.x, centre.y));
    }

    juce::Font getComboBoxFont (juce::ComboBox&) override { return juce::Font (juce::FontOptions (12.0f)); }
    juce::Font getLabelFont (juce::Label&) override { return juce::Font (juce::FontOptions (11.0f)); }
};
} // namespace ui
