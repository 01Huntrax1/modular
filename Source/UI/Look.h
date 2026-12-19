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


/** Schlitzschraube, seed bestimmt die Drehung des Schlitzes. */
inline void drawScrew (juce::Graphics& g, juce::Point<float> c, int seed)
{
    const float r = 4.2f;
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.fillEllipse (c.x - r + 0.6f, c.y - r + 1.2f, r * 2.0f, r * 2.0f);

    g.setGradientFill (juce::ColourGradient (juce::Colour (0xffd8dbe0), c.x - r * 0.6f, c.y - r * 0.8f,
                                             juce::Colour (0xff6a6d74), c.x + r, c.y + r, false));
    g.fillEllipse (c.x - r, c.y - r, r * 2.0f, r * 2.0f);

    g.setColour (juce::Colour (0xff2a2b2e));
    const float a = (float) ((seed * 37) % 180) * 0.0174533f;
    juce::Path slot;
    slot.addRoundedRectangle (-r * 0.8f, -0.7f, r * 1.6f, 1.4f, 0.5f);
    g.fillPath (slot, juce::AffineTransform::rotation (a).translated (c.x, c.y));
}

/** 3,5-mm-Klinkenbuchse mit Sechskantmutter. */
inline void drawJack (juce::Graphics& g, juce::Point<float> c, bool isOutput)
{
    g.setColour (juce::Colours::black.withAlpha (0.55f));
    g.fillEllipse (c.x - 8.5f + 0.5f, c.y - 8.5f + 1.2f, 17.0f, 17.0f);

    juce::Path hex;
    hex.addPolygon (c, 6, 8.6f, 0.0f);
    const auto top = isOutput ? juce::Colour (0xff9a9ea6) : juce::Colour (0xffe4e7ec);
    const auto bottom = isOutput ? juce::Colour (0xff3d4046) : juce::Colour (0xff7d818a);
    g.setGradientFill (juce::ColourGradient (top, c.x - 6.0f, c.y - 7.0f, bottom, c.x + 6.0f, c.y + 7.0f, false));
    g.fillPath (hex);
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.strokePath (hex, juce::PathStrokeType (0.8f));

    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff1b1c1f), c.x - 4.0f, c.y - 4.0f,
                                             juce::Colour (0xff5b5e65), c.x + 4.0f, c.y + 4.0f, false));
    g.fillEllipse (c.x - 5.6f, c.y - 5.6f, 11.2f, 11.2f);
    g.setColour (juce::Colour (0xff050506));
    g.fillEllipse (c.x - 3.3f, c.y - 3.3f, 6.6f, 6.6f);
    g.setColour (juce::Colours::white.withAlpha (0.18f));
    g.drawEllipse (c.x - 5.6f, c.y - 5.6f, 11.2f, 11.2f, 0.8f);
}

/** Aufgesetzter Stecker (Blick von vorn) am Ende eines Kabels. */
inline void drawPlug (juce::Graphics& g, juce::Point<float> c, juce::Colour cable)
{
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.fillEllipse (c.x - 8.0f + 0.5f, c.y - 8.0f + 1.5f, 16.0f, 16.0f);
    g.setGradientFill (juce::ColourGradient (cable.brighter (0.5f), c.x - 5.0f, c.y - 6.0f,
                                             cable.darker (0.7f), c.x + 5.0f, c.y + 6.0f, false));
    g.fillEllipse (c.x - 7.5f, c.y - 7.5f, 15.0f, 15.0f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff4a4d54), c.x - 3.0f, c.y - 4.0f,
                                             juce::Colour (0xff0c0d0f), c.x + 3.0f, c.y + 4.0f, false));
    g.fillEllipse (c.x - 5.0f, c.y - 5.0f, 10.0f, 10.0f);
    g.setColour (juce::Colours::white.withAlpha (0.35f));
    g.fillEllipse (c.x - 3.2f, c.y - 3.8f, 3.4f, 2.2f);
}

class ModularLookAndFeel : public juce::LookAndFeel_V4
{
public:
    ModularLookAndFeel()
    {
        setColour (juce::ResizableWindow::backgroundColourId, colours::background);
        setColour (juce::Slider::textBoxTextColourId, juce::Colour (0xffffc266));
        setColour (juce::Slider::textBoxOutlineColourId, juce::Colour (0xff3a3c42));
        setColour (juce::Slider::textBoxBackgroundColourId, juce::Colour (0xff0a0b0c));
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
        const auto b = juce::Rectangle<int> (x, y, width, height).toFloat().reduced (2.0f);
        const float radius = juce::jmin (b.getWidth(), b.getHeight()) / 2.0f;
        const auto c = b.getCentre();
        const float angle = startAngle + pos * (endAngle - startAngle);

        auto dir = [] (float a) { return juce::Point<float> (std::sin (a), -std::cos (a)); };

        // LED-Skala rund um den Regler
        const bool bipolar = s.getMinimum() < 0.0 && s.getMaximum() > 0.0;
        const float zeroPos = bipolar ? (float) s.valueToProportionOfLength (0.0) : 0.0f;
        const int ticks = 11;
        for (int i = 0; i < ticks; ++i)
        {
            const float t = (float) i / (float) (ticks - 1);
            const bool lit = bipolar ? (t >= juce::jmin (zeroPos, pos) - 0.01f && t <= juce::jmax (zeroPos, pos) + 0.01f)
                                     : t <= pos + 0.01f;
            const auto d = dir (startAngle + t * (endAngle - startAngle));
            g.setColour (lit ? colours::accent : juce::Colour (0xff55585f));
            g.drawLine (c.x + d.x * (radius - 3.5f), c.y + d.y * (radius - 3.5f),
                        c.x + d.x * (radius - 0.5f), c.y + d.y * (radius - 0.5f), lit ? 1.8f : 1.2f);
        }

        const float knobR = radius - 6.0f;

        // Schatten
        g.setColour (juce::Colours::black.withAlpha (0.25f));
        g.fillEllipse (c.x - knobR - 1.0f, c.y - knobR + 1.0f, knobR * 2.0f + 2.0f, knobR * 2.0f + 2.5f);
        g.setColour (juce::Colours::black.withAlpha (0.45f));
        g.fillEllipse (c.x - knobR + 1.0f, c.y - knobR + 2.5f, knobR * 2.0f, knobR * 2.0f);

        // Metallischer Aussenring
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff80848c), c.x - knobR * 0.7f, c.y - knobR * 0.9f,
                                                 juce::Colour (0xff17181b), c.x + knobR * 0.7f, c.y + knobR * 0.9f, false));
        g.fillEllipse (c.x - knobR, c.y - knobR, knobR * 2.0f, knobR * 2.0f);

        // Raendelung
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        for (int i = 0; i < 30; ++i)
        {
            const auto d = dir ((float) i * juce::MathConstants<float>::twoPi / 30.0f);
            g.drawLine (c.x + d.x * knobR * 0.86f, c.y + d.y * knobR * 0.86f,
                        c.x + d.x * knobR * 0.99f, c.y + d.y * knobR * 0.99f, 1.0f);
        }

        // Gummierte Kappe
        const float capR = knobR * 0.78f;
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff53565d), c.x - capR * 0.35f, c.y - capR * 0.45f,
                                                 juce::Colour (0xff1c1d20), c.x + capR * 0.9f, c.y + capR * 0.9f, true));
        g.fillEllipse (c.x - capR, c.y - capR, capR * 2.0f, capR * 2.0f);
        g.setColour (juce::Colours::white.withAlpha (0.12f));
        g.drawEllipse (c.x - capR, c.y - capR, capR * 2.0f, capR * 2.0f, 1.0f);

        // Markierung
        const auto d = dir (angle);
        g.setColour (juce::Colours::black.withAlpha (0.5f));
        g.drawLine (c.x + d.x * capR * 0.2f + 0.5f, c.y + d.y * capR * 0.2f + 0.8f,
                    c.x + d.x * capR * 0.95f + 0.5f, c.y + d.y * capR * 0.95f + 0.8f, 2.6f);
        g.setColour (juce::Colour (0xfff2f2ee));
        g.drawLine (c.x + d.x * capR * 0.2f, c.y + d.y * capR * 0.2f,
                    c.x + d.x * capR * 0.95f, c.y + d.y * capR * 0.95f, 2.4f);
    }

    void drawToggleButton (juce::Graphics& g, juce::ToggleButton& t, bool highlighted, bool) override
    {
        const auto b = t.getLocalBounds().toFloat();
        const float r = 6.0f;
        const juce::Point<float> c (b.getX() + 10.0f, b.getCentreY());

        // Metallischer Rahmen der LED-Taste
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xffcfd2d8), c.x - r, c.y - r,
                                                 juce::Colour (0xff4a4d54), c.x + r, c.y + r, false));
        g.fillEllipse (c.x - r - 1.5f, c.y - r - 1.5f, (r + 1.5f) * 2.0f, (r + 1.5f) * 2.0f);

        const bool on = t.getToggleState();
        if (on)
        {
            g.setGradientFill (juce::ColourGradient (colours::accent.withAlpha (0.45f), c.x, c.y,
                                                     colours::accent.withAlpha (0.0f), c.x + 13.0f, c.y, true));
            g.fillEllipse (c.x - 13.0f, c.y - 13.0f, 26.0f, 26.0f);
        }
        g.setGradientFill (juce::ColourGradient (on ? colours::accent.brighter (0.5f) : juce::Colour (0xff3b3d42),
                                                 c.x - 2.0f, c.y - 3.0f,
                                                 on ? colours::accent.darker (0.3f) : juce::Colour (0xff131416),
                                                 c.x + 3.0f, c.y + 4.0f, false));
        g.fillEllipse (c.x - r, c.y - r, r * 2.0f, r * 2.0f);

        g.setColour (highlighted ? colours::text : colours::textDim.brighter (0.3f));
        g.setFont (juce::FontOptions (11.0f));
        g.drawText (t.getButtonText(), (int) (c.x + r + 6.0f), 0, t.getWidth() - (int) (c.x + r + 6.0f),
                    t.getHeight(), juce::Justification::centredLeft);
    }

    juce::Font getComboBoxFont (juce::ComboBox&) override { return juce::Font (juce::FontOptions (12.0f)); }
    juce::Font getLabelFont (juce::Label&) override { return juce::Font (juce::FontOptions (11.0f)); }
};
} // namespace ui
