#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "Look.h"
#include "PatchCanvas.h"

/** Kleine Uebersichtskarte unten rechts: zeigt alle Module und den sichtbaren Ausschnitt;
    Klicken oder Ziehen springt dorthin. Sie erscheint nur, wenn nicht alles sichtbar ist. */
class NavigatorMap : public juce::Component,
                     private juce::Timer
{
public:
    NavigatorMap (PatchCanvas& c, juce::Component& canvasHolder, juce::Viewport& v)
        : canvas (c), holder (canvasHolder), viewport (v)
    {
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        startTimerHz (15);
    }

    void setEnabledByUser (bool b) { enabled = b; refresh(); }
    /** Bereich im Editor, in dessen rechter unterer Ecke die Karte sitzt. */
    void setAnchor (juce::Rectangle<int> a) { anchor = a; refresh(); }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colour (0xe6141418));
        g.setColour (juce::Colour (0xff8c8c96));
        for (auto& m : modules)
            g.fillRect ((m.toFloat() * scale).reduced (0.5f).translated ((float) pad, (float) pad));
        const auto v = (view.toFloat() * scale).translated ((float) pad, (float) pad)
                           .getIntersection (getLocalBounds().toFloat().reduced (1.0f));
        g.setColour (ui::colours::accent.withAlpha (0.18f));
        g.fillRect (v);
        g.setColour (ui::colours::accent);
        g.drawRect (v, 1.5f);
        g.setColour (juce::Colour (0xff55555e));
        g.drawRect (getLocalBounds(), 1);
    }

    void mouseDown (const juce::MouseEvent& e) override { jumpTo (e.position); }
    void mouseDrag (const juce::MouseEvent& e) override { jumpTo (e.position); }

private:
    static constexpr int pad = 4;

    float zoom() const { return (float) holder.getWidth() / (float) juce::jmax (1, canvas.getWidth()); }

    void jumpTo (juce::Point<float> p)
    {
        const auto target = (p - juce::Point<float> ((float) pad, (float) pad)) / scale * zoom();
        viewport.setViewPosition (juce::roundToInt (target.x) - viewport.getViewWidth() / 2,
                                  juce::roundToInt (target.y) - viewport.getViewHeight() / 2);
        refresh();
    }

    void refresh()
    {
        const auto content = canvas.contentBounds();
        const auto newView = (viewport.getViewArea().toFloat() / zoom()).toNearestInt();
        auto newModules = canvas.moduleBounds();

        // nur noetig, wenn ein Teil des Racks ausserhalb liegt
        const bool needed = enabled && ! newView.expanded (8).contains (content);
        const float s = juce::jmin (juce::jmin (220.0f, (float) anchor.getWidth() * 0.22f) / (float) content.getWidth(),
                                  juce::jmin (120.0f, (float) anchor.getHeight() * 0.22f) / (float) content.getHeight());
        const int w = juce::roundToInt ((float) content.getWidth() * s) + 2 * pad;
        const int h = juce::roundToInt ((float) content.getHeight() * s) + 2 * pad;
        const juce::Rectangle<int> bounds (anchor.getRight() - w, anchor.getBottom() - h, w, h);

        if (needed == isVisible() && bounds == getBounds() && newView == view && newModules == modules)
            return;
        scale = s;
        view = newView;
        modules = std::move (newModules);
        setBounds (bounds);
        setVisible (needed);
        repaint();
    }

    void timerCallback() override { refresh(); }

    PatchCanvas& canvas;
    juce::Component& holder;
    juce::Viewport& viewport;
    juce::Rectangle<int> anchor, view;
    std::vector<juce::Rectangle<int>> modules;
    float scale = 0.1f;
    bool enabled = true;
};
