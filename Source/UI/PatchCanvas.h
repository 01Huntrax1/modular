#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "ModuleComponent.h"
#include "Plugin/PluginProcessor.h"

/** Die Patch-Flaeche: platziert Module, zeichnet und bearbeitet Kabel. */
class PatchCanvas : public juce::Component
{
public:
    explicit PatchCanvas (ModularProcessor& p);

    /** Baut alle Modul-Komponenten aus dem Patch neu auf. */
    void rebuild();

    void showAddMenu (juce::Point<int> where);
    void addModuleAt (const juce::String& typeId, juce::Point<int> where);
    void removeModule (int moduleId);
    void setMinimumSize (int w, int h);

    // Kabel-Interaktion (vom ModuleComponent aufgerufen)
    void beginCableDrag (int moduleId, int port, bool isInput);
    void continueCableDrag (juce::Point<float> canvasPos);
    void endCableDrag (juce::Point<float> canvasPos);
    void modulesMoved();

    juce::Point<float> portPosition (int moduleId, bool isInput, int port) const;
    ModularProcessor& getProcessor() { return processor; }

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;

private:
    ModuleComponent* findComponent (int moduleId) const;
    int cableAt (juce::Point<float> pos) const;
    static juce::Path makeCablePath (juce::Point<float> a, juce::Point<float> b);
    static juce::Colour cableColour (int cableId);
    void updateSize();

    ModularProcessor& processor;
    juce::OwnedArray<ModuleComponent> components;

    struct DragState
    {
        bool active = false;
        int moduleId = 0, port = 0;
        bool fromInput = false;
        juce::Point<float> pos;
    } drag;

    int hoveredCable = -1, selectedCable = -1;
    int minW = 800, minH = 500;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PatchCanvas)
};
