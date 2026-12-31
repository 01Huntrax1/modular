#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "Look.h"
#include "ModuleBrowser.h"
#include "NavigatorMap.h"
#include "PatchCanvas.h"
#include "Settings.h"
#include "Plugin/PluginProcessor.h"

/** Haelt die Patch-Flaeche und skaliert sie (Zoom); der Viewport scrollt ueber diese Huelle. */
class CanvasHolder : public juce::Component, private juce::ComponentListener
{
public:
    explicit CanvasHolder (PatchCanvas& c) : canvas (c)
    {
        addAndMakeVisible (canvas);
        canvas.addComponentListener (this);
        apply();
    }
    ~CanvasHolder() override { canvas.removeComponentListener (this); }

    static constexpr float minZoom = 0.2f, maxZoom = 2.0f;

    float getZoom() const { return zoom; }
    void setZoom (float z) { zoom = juce::jlimit (minZoom, maxZoom, z); apply(); }

    /** Strg/Cmd + Mausrad: factor, Position in Huellen-Koordinaten. */
    std::function<void (float, juce::Point<int>)> onZoom;

    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
        const bool zoomKey = e.mods.isCtrlDown() || e.mods.isCommandDown();
        if ((zoomKey || (ui::Settings::get().wheelZooms && ! e.mods.isShiftDown())) && onZoom)
            onZoom (std::pow (1.15f, w.deltaY * 4.0f), e.getPosition());
        else
            Component::mouseWheelMove (e, w);
    }

private:
    void apply()
    {
        canvas.setTransform (juce::AffineTransform::scale (zoom));
        canvas.setTopLeftPosition (0, 0);
        setSize (juce::roundToInt ((float) canvas.getWidth() * zoom), juce::roundToInt ((float) canvas.getHeight() * zoom));
    }
    void componentMovedOrResized (juce::Component&, bool, bool wasResized) override { if (wasResized) apply(); }

    PatchCanvas& canvas;
    float zoom = 1.0f;
};

class ModularEditor : public juce::AudioProcessorEditor,
                      private juce::ChangeListener,
                      private juce::Timer
{
public:
    explicit ModularEditor (ModularProcessor&);
    ~ModularEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;

private:
    void timerCallback() override;
    void stepHistory (bool redo);
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void refreshPresetBox();
    void savePatch();
    void loadPatch();
    void setZoom (float z, juce::Point<int> anchorInViewport);
    void openBrowser (juce::Point<int> canvasPos);
    void closeBrowser();
    void fitAll();
    /** Scrollt so, dass die Flaeche (Canvas-Koordinaten) sichtbar ist; force = immer zentrieren. */
    void showArea (juce::Rectangle<int> area, bool force);
    void showJumpMenu();
    void showHelp();
    void showOptions();
    void updateHint();
    void setCableView (int mode);
    /** Zuletzt benutzter Ordner fuer Patches. */
    static juce::File patchFolder();
    static void rememberFolder (const juce::File& patchFile);
    juce::Point<int> viewCentre() const;

    ModularProcessor& processor;
    ui::ModularLookAndFeel lookAndFeel;
    struct Tooltips : public juce::TooltipWindow
    {
        using juce::TooltipWindow::TooltipWindow;
        juce::String getTipFor (juce::Component& c) override
        {
            return ui::Settings::get().tooltips ? juce::TooltipWindow::getTipFor (c) : juce::String();
        }
    } tooltips { this, 500 };

    juce::TextButton addButton { "+ Modul" }, loadButton { "Laden..." }, saveButton { "Speichern..." },
                     clearButton { "Leeren" }, zoomOutButton { "-" }, zoomResetButton { "100%" }, zoomInButton { "+" },
                     undoButton, redoButton { "Vor" },
                     rackButton { "Rack..." }, jumpButton { "Gehe zu..." }, fitButton { "Alles zeigen" },
                     mapButton { "Karte" }, cableButton, helpButton { "?" }, optionsButton { "Optionen" };
    juce::ComboBox presetBox;
    juce::Label hint;

    PatchCanvas canvas;
    CanvasHolder holder { canvas };
    juce::Viewport viewport;
    NavigatorMap navigator { canvas, holder, viewport };
    ModuleBrowser browser { canvas };
    juce::Point<int> browserPos;
    std::unique_ptr<juce::FileChooser> chooser;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ModularEditor)
};
