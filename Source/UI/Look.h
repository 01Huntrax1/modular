#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

/*  Optik angelehnt an VCV Rack: helle Frontplatten, schwarze Drehregler,
    Buchsen mit Silberring, Ausgaenge auf dunklem Feld, matte Kabel mit Steckern. */

namespace ui
{
namespace colours
{
const juce::Colour background { 0xff1a1a1d };
const juce::Colour panel      { 0xffe4e4e4 };
const juce::Colour panelDark  { 0xffd4d4d4 };
const juce::Colour panelEdge  { 0xff9a9a9a };
const juce::Colour print       { 0xffd6d6dc };
const juce::Colour printDim   { 0xff8e8e9a };
const juce::Colour text       { 0xffe6e8ee };
const juce::Colour textDim    { 0xff8b91a0 };
const juce::Colour accent     { 0xffffb347 };
const juce::Colour outputBox  { 0xffc4c4c8 };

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
    if (cat == "Sequencing") return juce::Colour (0xfff06292);
    if (cat == "Host")       return juce::Colour (0xff80cbc4);
    if (cat == "West Coast") return juce::Colour (0xffffb74d);
    if (cat == "Semi-Modular") return juce::Colour (0xffe57373);
    if (cat == "System 100") return juce::Colour (0xff6fcf97);
    if (cat == "System 55")  return juce::Colour (0xffe0a458);
    if (cat == "System 2500") return juce::Colour (0xff7aa2f7);
    return juce::Colour (0xff9aa3b5);
}
} // namespace colours

// Gemeinsame Werkstoffe: Licht kommt ueberall von links oben.
inline void metalDisc (juce::Graphics& g, juce::Point<float> c, float r, juce::uint32 lightArgb, juce::uint32 darkArgb)
{
    g.setGradientFill (juce::ColourGradient (juce::Colour (lightArgb), c.x - r * 0.7f, c.y - r * 0.7f,
                                             juce::Colour (darkArgb), c.x + r * 0.7f, c.y + r * 0.7f, false));
    g.fillEllipse (c.x - r, c.y - r, r * 2.0f, r * 2.0f);
}

inline void softShadow (juce::Graphics& g, juce::Point<float> c, float r, float depth)
{
    for (int i = 3; i >= 1; --i)
    {
        const float e = (float) i * depth * 0.45f;
        g.setColour (juce::Colours::black.withAlpha (0.09f));
        g.fillEllipse (c.x - r - e + depth * 0.5f, c.y - r - e + depth, (r + e) * 2.0f, (r + e) * 2.0f);
    }
}

/** Glaslinse einer Leuchtdiode mit Fassung; lit > 0 strahlt ab. */
inline void drawLed (juce::Graphics& g, juce::Point<float> c, float r, juce::Colour colour, float lit)
{
    metalDisc (g, c, r + 1.3f, 0xff2c2d31, 0xffb9bbc0);       // versenkte Fassung: unten heller
    if (lit > 0.0f)
    {
        g.setGradientFill (juce::ColourGradient (colour.withAlpha (0.5f * lit), c.x, c.y,
                                                 colour.withAlpha (0.0f), c.x + r * 3.2f, c.y, true));
        g.fillEllipse (c.x - r * 3.2f, c.y - r * 3.2f, r * 6.4f, r * 6.4f);
    }
    const auto body = colour.withMultipliedSaturation (0.45f + 0.55f * lit).withMultipliedBrightness (0.35f + 0.65f * lit);
    g.setGradientFill (juce::ColourGradient (body.brighter (0.5f * lit + 0.15f), c.x - r * 0.3f, c.y - r * 0.3f,
                                             body.darker (0.5f), c.x + r, c.y + r, true));
    g.fillEllipse (c.x - r, c.y - r, r * 2.0f, r * 2.0f);
    g.setColour (juce::Colours::white.withAlpha (0.25f + 0.35f * lit));
    g.fillEllipse (c.x - r * 0.55f, c.y - r * 0.65f, r * 0.6f, r * 0.45f);
}

/** Vernickelte Kreuzschlitzschraube mit Unterlegscheibe; jede sitzt etwas anders verdreht. */
inline void drawScrew (juce::Graphics& g, juce::Point<float> c, int)
{
    softShadow (g, c, 6.0f, 1.2f);
    metalDisc (g, c, 6.4f, 0xffc9cbd0, 0xff55575d);        // Scheibe
    metalDisc (g, c, 4.9f, 0xffeceef2, 0xff6d6f76);        // Linsenkopf
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.drawEllipse (c.x - 4.9f, c.y - 4.9f, 9.8f, 9.8f, 0.6f);

    const float angle = (float) (((int) (c.x * 7.0f + c.y * 13.0f)) % 90) * juce::MathConstants<float>::pi / 180.0f;
    juce::Path cross;
    cross.addRoundedRectangle (-3.2f, -0.75f, 6.4f, 1.5f, 0.6f);
    cross.addRoundedRectangle (-0.75f, -3.2f, 1.5f, 6.4f, 0.6f);
    g.setColour (juce::Colours::white.withAlpha (0.55f));
    g.fillPath (cross, juce::AffineTransform::rotation (angle).translated (c.x + 0.5f, c.y + 0.6f));
    g.setColour (juce::Colour (0xff33343a));
    g.fillPath (cross, juce::AffineTransform::rotation (angle).translated (c.x, c.y));
}

/** Klinkenbuchse: Sechskantmutter, Gewindehuelse und Kontaktfeder in der Oeffnung. */
inline void drawJack (juce::Graphics& g, juce::Point<float> c, bool /*isOutput*/)
{
    softShadow (g, c, 9.0f, 1.6f);
    metalDisc (g, c, 10.2f, 0xffb4b6bb, 0xff57595f);       // Scheibe

    juce::Path nut;
    nut.addPolygon (c, 6, 9.6f, juce::MathConstants<float>::pi / 12.0f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xfff1f2f5), c.x - 6.0f, c.y - 8.0f,
                                             juce::Colour (0xff6c6e75), c.x + 6.0f, c.y + 8.0f, false));
    g.fillPath (nut);
    g.setColour (juce::Colours::black.withAlpha (0.45f));
    g.strokePath (nut, juce::PathStrokeType (0.7f));

    metalDisc (g, c, 6.6f, 0xff5c5e64, 0xffd8dadf);        // Fase
    metalDisc (g, c, 5.8f, 0xffe4e6ea, 0xff70727a);        // Huelse
    g.setColour (juce::Colour (0xff060607));
    g.fillEllipse (c.x - 4.1f, c.y - 4.1f, 8.2f, 8.2f);
    juce::Path spring;
    spring.addCentredArc (c.x, c.y, 2.7f, 2.7f, 0.0f, 1.7f, 3.6f, true);
    g.setColour (juce::Colour (0xffc9a85a).withAlpha (0.8f));
    g.strokePath (spring, juce::PathStrokeType (1.0f));
}

/** Stecker (Blick von vorn) am Ende eines Kabels. */
inline void drawPlug (juce::Graphics& g, juce::Point<float> c, juce::Colour cable)
{
    g.setColour (juce::Colours::black.withAlpha (0.4f));
    g.fillEllipse (c.x - 9.0f + 1.0f, c.y - 9.0f + 2.0f, 18.0f, 18.0f);

    g.setGradientFill (juce::ColourGradient (juce::Colour (0xffe8e8ec), c.x - 6.0f, c.y - 7.0f,
                                             juce::Colour (0xff6e6e76), c.x + 6.0f, c.y + 7.0f, false));
    g.fillEllipse (c.x - 9.0f, c.y - 9.0f, 18.0f, 18.0f);

    g.setColour (cable.darker (0.4f));
    g.fillEllipse (c.x - 6.2f, c.y - 6.2f, 12.4f, 12.4f);
    g.setGradientFill (juce::ColourGradient (cable.brighter (0.3f), c.x - 3.0f, c.y - 4.0f,
                                             cable.darker (0.1f), c.x + 3.0f, c.y + 4.0f, false));
    g.fillEllipse (c.x - 4.6f, c.y - 4.6f, 9.2f, 9.2f);
    g.setColour (juce::Colours::white.withAlpha (0.4f));
    g.fillEllipse (c.x - 2.6f, c.y - 3.4f, 3.0f, 2.0f);
}

class ModularLookAndFeel : public juce::LookAndFeel_V4
{
public:
    /** Tooltips mit Abstand unter dem Mauszeiger (am Rand darueber), damit sie das Bedienelement nicht verdecken. */
    juce::Rectangle<int> getTooltipBounds (const juce::String& tip, juce::Point<int> pos, juce::Rectangle<int> area) override
    {
        auto r = juce::LookAndFeel_V4::getTooltipBounds (tip, pos, area);
        int y = pos.y + 30;
        if (y + r.getHeight() > area.getBottom()) y = pos.y - r.getHeight() - 30;
        return r.withPosition (pos.x - r.getWidth() / 2, y).constrainedWithin (area);
    }

    ModularLookAndFeel()
    {
        using namespace colours;
        setColour (juce::ResizableWindow::backgroundColourId, background);

        // Regler stehen auf hellen Platten
        setColour (juce::Slider::textBoxTextColourId, print);
        setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
        setColour (juce::Label::textColourId, print);
        setColour (juce::ToggleButton::textColourId, print);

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
                           float startAngle, float endAngle, juce::Slider& slider) override
    {
        const auto capArgb = (uint32_t) (juce::int64) slider.getProperties().getWithDefault ("cap", 0);
        const auto ptrArgb = (uint32_t) (juce::int64) slider.getProperties().getWithDefault ("pointer", 0);
        const auto b = juce::Rectangle<int> (x, y, width, height).toFloat().reduced (2.0f);
        const float radius = juce::jmin (b.getWidth(), b.getHeight()) / 2.0f - 1.0f;
        const auto c = b.getCentre();
        const float angle = startAngle + pos * (endAngle - startAngle);
        const juce::Point<float> d (std::sin (angle), -std::cos (angle));

        softShadow (g, c, radius, juce::jlimit (1.0f, 3.5f, radius * 0.14f));

        // Sockel: gefraester Rand
        g.setColour (juce::Colour (0xff060607));
        g.fillEllipse (c.x - radius, c.y - radius, radius * 2.0f, radius * 2.0f);
        metalDisc (g, c, radius * 0.97f, 0xff55565e, 0xff0c0c0f);

        // Griffmulden drehen sich mit dem Knopf
        if (radius > 7.0f)
        {
            const int ridges = juce::jlimit (16, 40, (int) (radius * 1.5f));
            const float w = juce::jmax (0.6f, radius * 0.045f);
            for (int i = 0; i < ridges; ++i)
            {
                const float a = angle + juce::MathConstants<float>::twoPi * (float) i / (float) ridges;
                const juce::Point<float> u (std::sin (a), -std::cos (a));
                const float light = juce::jlimit (0.0f, 1.0f, 0.5f - 0.5f * (u.x + u.y) * 0.707f);
                g.setColour (juce::Colours::black.withAlpha (0.7f));
                g.drawLine (c.x + u.x * radius * 0.82f, c.y + u.y * radius * 0.82f, c.x + u.x * radius * 0.96f, c.y + u.y * radius * 0.96f, w);
                g.setColour (juce::Colours::white.withAlpha (0.04f + 0.2f * light));
                g.drawLine (c.x + u.x * radius * 0.83f + w, c.y + u.y * radius * 0.83f + w * 0.4f,
                            c.x + u.x * radius * 0.95f + w, c.y + u.y * radius * 0.95f + w * 0.4f, w * 0.7f);
            }
        }

        const float topR = radius * 0.80f;
        metalDisc (g, c, topR + radius * 0.035f, 0xff6b6c75, 0xff050506);      // Fase
        metalDisc (g, c, topR - radius * 0.02f, 0xff3b3c42, 0xff141417);

        if (capArgb != 0)
        {
            const float cr = radius * 0.68f;
            const juce::Colour capColour (capArgb);
            g.setColour (juce::Colours::black.withAlpha (0.5f));
            g.fillEllipse (c.x - cr - 0.8f, c.y - cr - 0.4f, (cr + 0.8f) * 2.0f, (cr + 0.8f) * 2.0f);
            g.setGradientFill (juce::ColourGradient (capColour.brighter (0.55f), c.x - cr * 0.7f, c.y - cr * 0.7f,
                                                     capColour.darker (0.35f), c.x + cr * 0.7f, c.y + cr * 0.7f, false));
            g.fillEllipse (c.x - cr, c.y - cr, cr * 2.0f, cr * 2.0f);
        }

        // Drehriefen und Glanzlicht auf der Oberseite
        if (radius > 10.0f)
        {
            const float faceR = capArgb != 0 ? radius * 0.68f : topR;
            g.setColour (juce::Colours::white.withAlpha (0.035f));
            for (float rr = faceR * 0.3f; rr < faceR * 0.95f; rr += 2.2f)
                g.drawEllipse (c.x - rr, c.y - rr, rr * 2.0f, rr * 2.0f, 0.6f);
            juce::Path gloss;
            gloss.addCentredArc (c.x, c.y, faceR * 0.82f, faceR * 0.82f, 0.0f, -1.5f, -0.1f, true);
            g.setColour (juce::Colours::white.withAlpha (0.18f));
            g.strokePath (gloss, juce::PathStrokeType (juce::jmax (1.0f, faceR * 0.09f), juce::PathStrokeType::curved,
                                                       juce::PathStrokeType::rounded));
        }

        // Wertbogen am Rand (nicht bei nachgebauten Frontplatten, dort steht die aufgedruckte Skala)
        if (! (bool) slider.getProperties().getWithDefault ("plain", false))
        {
            const float ar = radius + 1.8f;
            const bool bipolar = slider.getMinimum() < 0.0 && std::abs (slider.getMinimum() + slider.getMaximum()) < 1.0e-6;
            const float from = bipolar ? (startAngle + endAngle) * 0.5f : startAngle;
            juce::Path track, value;
            track.addCentredArc (c.x, c.y, ar, ar, 0.0f, startAngle, endAngle, true);
            value.addCentredArc (c.x, c.y, ar, ar, 0.0f, juce::jmin (from, angle), juce::jmax (from, angle), true);
            g.setColour (juce::Colour (0xff6a6a72).withAlpha (0.45f));
            g.strokePath (track, juce::PathStrokeType (1.6f));
            g.setColour (juce::Colour (0xffffa53d));
            g.strokePath (value, juce::PathStrokeType (1.6f));
        }

        // Markierung durch den schwarzen Ring (Kappe mit Kerbe)
        if (ptrArgb == 0xfffefefeu)
        {
            g.setColour (capArgb != 0 ? juce::Colour (capArgb) : juce::Colour (0xfff4f4f8));
            g.drawLine (c.x + d.x * radius * 0.5f, c.y + d.y * radius * 0.5f,
                        c.x + d.x * radius * 0.99f, c.y + d.y * radius * 0.99f, radius * 0.2f);
            return;
        }

        // Zeiger
        g.setColour (ptrArgb != 0 ? juce::Colour (ptrArgb)
                                  : (capArgb != 0 && juce::Colour (capArgb).getPerceivedBrightness() > 0.55f ? juce::Colour (0xff15151a)
                                                                                                          : juce::Colour (0xfff4f4f8)));
        g.drawLine (c.x + d.x * topR * 0.45f, c.y + d.y * topR * 0.45f,
                    c.x + d.x * topR * 0.92f, c.y + d.y * topR * 0.92f, 2.0f);
    }

    void drawLinearSlider (juce::Graphics& g, int x, int y, int width, int height, float pos, float minPos, float maxPos,
                           juce::Slider::SliderStyle style, juce::Slider& s) override
    {
        if (style == juce::Slider::LinearHorizontal)
        {
            const float cy = (float) y + (float) height * 0.5f;
            g.setColour (juce::Colour (0xff050506));
            g.fillRoundedRectangle ((float) x + 3.0f, cy - 3.0f, (float) width - 6.0f, 6.0f, 3.0f);
            const juce::Rectangle<float> knob (pos - 6.0f, cy - 9.0f, 12.0f, 18.0f);
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xffdedee2), knob.getX(), knob.getY(),
                                                     juce::Colour (0xff77777f), knob.getX(), knob.getBottom(), false));
            g.fillRoundedRectangle (knob, 2.5f);
            g.setColour (juce::Colours::black.withAlpha (0.7f));
            g.drawRoundedRectangle (knob, 2.5f, 1.0f);
            g.fillRect (pos - 0.5f, cy - 7.0f, 1.0f, 14.0f);
            return;
        }
        if (style != juce::Slider::LinearVertical)
        {
            juce::LookAndFeel_V4::drawLinearSlider (g, x, y, width, height, pos, minPos, maxPos, style, s);
            return;
        }
        const float cx = (float) x + (float) width * 0.5f;
        const float top = (float) y + 6.0f, bot = (float) (y + height) - 6.0f;
        // Skalenstriche
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        for (int i = 0; i <= 10; ++i)
        {
            const float ty = top + (bot - top) * (float) i / 10.0f;
            const float len = (i % 5 == 0) ? 7.0f : 4.0f;
            g.drawLine (cx - 12.0f - len + 4.0f, ty, cx - 12.0f + 4.0f, ty, 1.0f);
            g.drawLine (cx + 12.0f - 4.0f, ty, cx + 12.0f + len - 4.0f, ty, 1.0f);
        }
        // Schlitz
        g.setColour (juce::Colour (0xff050506));
        g.fillRoundedRectangle (cx - 3.0f, top - 3.0f, 6.0f, bot - top + 6.0f, 3.0f);
        g.setColour (juce::Colours::white.withAlpha (0.25f));
        g.drawRoundedRectangle (cx - 3.5f, top - 3.5f, 7.0f, bot - top + 7.0f, 3.5f, 1.0f);
        // Kappe
        const float cw = 22.0f, ch = 17.0f;
        // Schatten im Schlitz und Raststrich in der Mitte
        g.setColour (juce::Colours::white.withAlpha (0.12f));
        g.fillRect (cx + 0.8f, top, 1.0f, bot - top);
        const juce::Rectangle<float> cap (cx - cw * 0.5f, pos - ch * 0.5f, cw, ch);
        g.setColour (juce::Colours::black.withAlpha (0.45f));
        g.fillRoundedRectangle (cap.translated (1.0f, 2.0f), 2.5f);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff4a4a50), cap.getX(), cap.getY(),
                                                 juce::Colour (0xff1b1b1f), cap.getX(), cap.getBottom(), false));
        g.fillRoundedRectangle (cap, 2.5f);
        g.setColour (juce::Colour (0xff8a8a92));
        g.drawRoundedRectangle (cap.reduced (0.5f), 2.5f, 1.0f);
        const auto mark = (uint32_t) (juce::int64) s.getProperties().getWithDefault ("cap", 0);
        g.setColour (mark != 0 ? juce::Colour (mark) : juce::Colour (0xfff2f2f6));
        g.fillRect (cap.getX() + 3.0f, pos - 1.5f, cap.getWidth() - 6.0f, 3.0f);
        // Griffrillen
        for (const float dy : { -6.0f, -3.8f, 3.8f, 6.0f })
        {
            g.setColour (juce::Colours::black.withAlpha (0.65f));
            g.fillRect (cap.getX() + 2.0f, pos + dy - 0.5f, cap.getWidth() - 4.0f, 1.0f);
            g.setColour (juce::Colours::white.withAlpha (0.16f));
            g.fillRect (cap.getX() + 2.0f, pos + dy + 0.5f, cap.getWidth() - 4.0f, 0.8f);
        }
    }

    void drawToggleButton (juce::Graphics& g, juce::ToggleButton& t, bool, bool) override
    {
        const auto b = t.getLocalBounds().toFloat();
        const bool on = t.getToggleState();

        g.setColour (t.findColour (juce::ToggleButton::textColourId));
        g.setFont (juce::FontOptions (11.0f));
        g.drawText (t.getButtonText().toUpperCase(), b.withHeight (13.0f), juce::Justification::centred);

        const juce::Point<float> c (b.getCentreX(), b.getY() + 27.0f);
        const float r = 9.5f;

        if (on)
        {
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xffff4a5c).withAlpha (0.55f), c.x, c.y,
                                                     juce::Colour (0xffff4a5c).withAlpha (0.0f), c.x + 17.0f, c.y, true));
            g.fillEllipse (c.x - 17.0f, c.y - 17.0f, 34.0f, 34.0f);
        }

        g.setColour (juce::Colours::black.withAlpha (0.5f));
        g.fillEllipse (c.x - r - 1.5f, c.y - r - 0.5f, (r + 1.5f) * 2.0f, (r + 1.5f) * 2.0f);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff9a9aa2), c.x - r, c.y - r, juce::Colour (0xff4c4c54),
                                                 c.x + r, c.y + r, false));
        g.fillEllipse (c.x - r - 1.0f, c.y - r - 1.0f, (r + 1.0f) * 2.0f, (r + 1.0f) * 2.0f);
        g.setGradientFill (juce::ColourGradient (on ? juce::Colour (0xffff8a96) : juce::Colour (0xffb8a6aa),
                                                 c.x - 3.0f, c.y - 4.0f,
                                                 on ? juce::Colour (0xffd8344a) : juce::Colour (0xff7e6e72),
                                                 c.x + 4.0f, c.y + 5.0f, false));
        g.fillEllipse (c.x - r + 2.5f, c.y - r + 2.5f, (r - 2.5f) * 2.0f, (r - 2.5f) * 2.0f);
    }

    juce::Font getComboBoxFont (juce::ComboBox&) override { return juce::Font (juce::FontOptions (12.0f)); }
    juce::Font getLabelFont (juce::Label&) override { return juce::Font (juce::FontOptions (11.0f)); }
};
} // namespace ui
