#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

/*  Optik angelehnt an VCV Rack: helle Frontplatten, schwarze Drehregler,
    Buchsen mit Silberring, Ausgaenge auf dunklem Feld, matte Kabel mit Steckern. */

namespace ui
{
namespace colours
{
const juce::Colour background { 0xff1e1e1e };
const juce::Colour panel      { 0xffe4e4e4 };
const juce::Colour panelDark  { 0xffd4d4d4 };
const juce::Colour panelEdge  { 0xff9a9a9a };
const juce::Colour printDark  { 0xff262626 };
const juce::Colour printDim   { 0xff5a5a5a };
const juce::Colour text       { 0xffe6e8ee };
const juce::Colour textDim    { 0xff8b91a0 };
const juce::Colour accent     { 0xffffb347 };
const juce::Colour outputBox  { 0xff2f2f32 };

/** Die vier Kabelfarben von VCV Rack. */
inline juce::Colour cable (int id)
{
    static const juce::Colour list[] = { juce::Colour (0xfff9b140), juce::Colour (0xff1ea0d8),
                                         juce::Colour (0xff2fa84f), juce::Colour (0xffd8334f) };
    return list[(size_t) (id % 4)];
}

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

/** Montageschraube mit Kreuzschlitz. */
inline void drawScrew (juce::Graphics& g, juce::Point<float> c, int seed)
{
    const float r = 4.6f;
    g.setColour (juce::Colours::black.withAlpha (0.25f));
    g.fillEllipse (c.x - r + 0.5f, c.y - r + 1.0f, r * 2.0f, r * 2.0f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xfff2f2f2), c.x - r * 0.6f, c.y - r * 0.8f,
                                             juce::Colour (0xff9c9c9c), c.x + r, c.y + r, false));
    g.fillEllipse (c.x - r, c.y - r, r * 2.0f, r * 2.0f);
    g.setColour (juce::Colour (0xff6a6a6a));
    g.drawEllipse (c.x - r, c.y - r, r * 2.0f, r * 2.0f, 0.7f);

    const float a = (float) ((seed * 37) % 90) * 0.0174533f;
    juce::Path cross;
    cross.addRectangle (-r * 0.7f, -0.6f, r * 1.4f, 1.2f);
    cross.addRectangle (-0.6f, -r * 0.7f, 1.2f, r * 1.4f);
    g.setColour (juce::Colour (0xff555555));
    g.fillPath (cross, juce::AffineTransform::rotation (a).translated (c.x, c.y));
}

/** Klinkenbuchse: Silberring mit dunkler Oeffnung. */
inline void drawJack (juce::Graphics& g, juce::Point<float> c, bool /*isOutput*/)
{
    g.setColour (juce::Colours::black.withAlpha (0.25f));
    g.fillEllipse (c.x - 9.0f + 0.5f, c.y - 9.0f + 1.0f, 18.0f, 18.0f);

    g.setGradientFill (juce::ColourGradient (juce::Colour (0xffd9d9d9), c.x - 6.0f, c.y - 7.0f,
                                             juce::Colour (0xff767676), c.x + 6.0f, c.y + 7.0f, false));
    g.fillEllipse (c.x - 9.0f, c.y - 9.0f, 18.0f, 18.0f);

    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff2a2a2a), c.x - 4.0f, c.y - 4.0f,
                                             juce::Colour (0xff6a6a6a), c.x + 5.0f, c.y + 5.0f, false));
    g.fillEllipse (c.x - 6.2f, c.y - 6.2f, 12.4f, 12.4f);
    g.setColour (juce::Colour (0xff0a0a0a));
    g.fillEllipse (c.x - 4.0f, c.y - 4.0f, 8.0f, 8.0f);
}

/** Stecker (Blick von vorn) am Ende eines Kabels. */
inline void drawPlug (juce::Graphics& g, juce::Point<float> c, juce::Colour cable)
{
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.fillEllipse (c.x - 9.0f + 1.0f, c.y - 9.0f + 2.0f, 18.0f, 18.0f);

    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff6a6a6a), c.x - 6.0f, c.y - 7.0f,
                                             juce::Colour (0xff1a1a1a), c.x + 6.0f, c.y + 7.0f, false));
    g.fillEllipse (c.x - 9.0f, c.y - 9.0f, 18.0f, 18.0f);

    g.setColour (cable.darker (0.3f));
    g.fillEllipse (c.x - 6.5f, c.y - 6.5f, 13.0f, 13.0f);
    g.setGradientFill (juce::ColourGradient (cable.brighter (0.3f), c.x - 3.0f, c.y - 4.0f,
                                             cable.darker (0.2f), c.x + 3.0f, c.y + 4.0f, false));
    g.fillEllipse (c.x - 4.8f, c.y - 4.8f, 9.6f, 9.6f);
    g.setColour (juce::Colours::white.withAlpha (0.45f));
    g.fillEllipse (c.x - 2.6f, c.y - 3.4f, 3.0f, 2.0f);
}

class ModularLookAndFeel : public juce::LookAndFeel_V4
{
public:
    ModularLookAndFeel()
    {
        using namespace colours;
        setColour (juce::ResizableWindow::backgroundColourId, background);

        // Regler stehen auf hellen Platten
        setColour (juce::Slider::textBoxTextColourId, printDark);
        setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
        setColour (juce::Label::textColourId, printDark);

        // Toolbar und Menues sind dunkel
        setColour (juce::ComboBox::backgroundColourId, juce::Colour (0xff2a2a2d));
        setColour (juce::ComboBox::textColourId, text);
        setColour (juce::ComboBox::outlineColourId, juce::Colour (0xff4a4a4f));
        setColour (juce::ComboBox::arrowColourId, text);
        setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xff2a2a2d));
        setColour (juce::PopupMenu::textColourId, text);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, juce::Colour (0xff3d7fc4));
        setColour (juce::TextButton::buttonColourId, juce::Colour (0xff3a3a3e));
        setColour (juce::TextButton::textColourOffId, text);
        setColour (juce::ScrollBar::thumbColourId, juce::Colour (0xff55555a));
    }

    void drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height, float pos,
                           float startAngle, float endAngle, juce::Slider&) override
    {
        const auto b = juce::Rectangle<int> (x, y, width, height).toFloat().reduced (2.0f);
        const float radius = juce::jmin (b.getWidth(), b.getHeight()) / 2.0f - 1.0f;
        const auto c = b.getCentre();
        const float angle = startAngle + pos * (endAngle - startAngle);
        const juce::Point<float> d (std::sin (angle), -std::cos (angle));

        // weicher Schlagschatten
        for (int i = 3; i >= 1; --i)
        {
            g.setColour (juce::Colours::black.withAlpha (0.07f));
            const float e = (float) i * 1.1f;
            g.fillEllipse (c.x - radius - e + 1.0f, c.y - radius - e + 2.5f, (radius + e) * 2.0f, (radius + e) * 2.0f);
        }

        // schwarzer Koerper mit heller Kante
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff5a5a5a), c.x - radius * 0.6f, c.y - radius * 0.8f,
                                                 juce::Colour (0xff0c0c0c), c.x + radius * 0.7f, c.y + radius * 0.9f, false));
        g.fillEllipse (c.x - radius, c.y - radius, radius * 2.0f, radius * 2.0f);

        const float topR = radius * 0.86f;
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff3a3a3a), c.x - topR * 0.4f, c.y - topR * 0.5f,
                                                 juce::Colour (0xff111111), c.x + topR * 0.8f, c.y + topR * 0.9f, true));
        g.fillEllipse (c.x - topR, c.y - topR, topR * 2.0f, topR * 2.0f);

        // weisser Zeiger
        g.setColour (juce::Colours::white);
        g.drawLine (c.x + d.x * topR * 0.18f, c.y + d.y * topR * 0.18f,
                    c.x + d.x * topR * 0.92f, c.y + d.y * topR * 0.92f, 2.2f);
    }

    void drawToggleButton (juce::Graphics& g, juce::ToggleButton& t, bool, bool) override
    {
        const auto b = t.getLocalBounds().toFloat();
        const auto sw = juce::Rectangle<float> (b.getX() + 2.0f, b.getCentreY() - 6.0f, 24.0f, 12.0f);
        const bool on = t.getToggleState();

        g.setColour (juce::Colour (0xff6c6c6c));
        g.fillRoundedRectangle (sw.expanded (1.0f), 7.0f);
        g.setColour (on ? juce::Colour (0xff3b9ae0) : juce::Colour (0xff1d1d1d));
        g.fillRoundedRectangle (sw, 6.0f);

        const float kx = on ? sw.getRight() - 6.0f : sw.getX() + 6.0f;
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xfff4f4f4), kx - 3.0f, sw.getY(),
                                                 juce::Colour (0xff9a9a9a), kx + 3.0f, sw.getBottom(), false));
        g.fillEllipse (kx - 5.0f, sw.getCentreY() - 5.0f, 10.0f, 10.0f);

        g.setColour (colours::printDark);
        g.setFont (juce::FontOptions (11.0f));
        g.drawText (t.getButtonText(), (int) sw.getRight() + 6, 0, t.getWidth() - (int) sw.getRight() - 6,
                    t.getHeight(), juce::Justification::centredLeft);
    }

    juce::Font getComboBoxFont (juce::ComboBox&) override { return juce::Font (juce::FontOptions (12.0f)); }
    juce::Font getLabelFont (juce::Label&) override { return juce::Font (juce::FontOptions (11.0f)); }
};
} // namespace ui
