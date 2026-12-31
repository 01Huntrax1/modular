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
    void rebuild (bool compactRows = false);

    /** Oeffnet die Modulauswahl (Browser); ohne Callback faellt es auf ein einfaches Menue zurueck. */
    std::function<void (juce::Point<int>)> onOpenBrowser;
    void showAddMenu (juce::Point<int> where);
    void addModuleAt (const juce::String& typeId, juce::Point<int> where);
    void removeModule (int moduleId);

    // Gehaeuse bauen
    void addRackRow (int units, int index);
    void removeRackRow (int index);
    void setRackRowUnits (int index, int units);
    void setRackWidth (int hp);
    /** Menue "Rack": row < 0 = ohne Bezug auf eine Reihe. */
    juce::PopupMenu rackMenu (int row);
    void setMinimumSize (int w, int h);

    // Navigation
    void beginPan (juce::Point<int> screenPos);
    void continuePan (juce::Point<int> screenPos);
    void endPan();
    void autoScrollForDrag (juce::Point<int> screenPos);
    /** Holt ein Modul ins Bild und hebt es kurz hervor. */
    void revealModule (int moduleId);
    /** Zoomt auf ein Modul (Doppelklick auf die Kopfzeile). */
    void focusModule (int moduleId);
    std::function<void (juce::Rectangle<int>)> onReveal, onFocus;
    /** Liste aller Module im Rack, nach Reihen sortiert. */
    juce::PopupMenu jumpMenu();
    std::vector<juce::Rectangle<int>> moduleBounds() const;
    /** Belegte Flaeche: alle Module bzw. die Rack-Breite und alle Reihen. */
    juce::Rectangle<int> contentBounds() const;

    // Auswahl und Bearbeiten
    void selectModule (int moduleId);
    void duplicateModule (int moduleId);
    void disconnectPort (int moduleId, int port, bool isInput);
    int cablesAtPort (int moduleId, int port, bool isInput) const;
    /** Kabel: 0 = voll, 1 = blass, 2 = ausgeblendet (Kabel der Auswahl bleiben sichtbar). */
    void setCableView (int mode) { cableView = juce::jlimit (0, 2, mode); repaint(); }

    // Kabel-Interaktion (vom ModuleComponent aufgerufen)
    void beginCableDrag (int moduleId, int port, bool isInput);
    void continueCableDrag (juce::Point<float> canvasPos);
    void endCableDrag (juce::Point<float> canvasPos);
    void modulesMoved();

    // Buchsen-Anzeige: Name und Verbindungen der Buchse unter dem Mauszeiger
    void setHoveredPort (int moduleId, int port, bool isInput);
    void clearHoveredPort();

    /** Naechster freier Rasterplatz (Reihe + HP-Spalte) fuer ein Modul; beruecksichtigt alle anderen Module. */
    juce::Point<int> findFreeSpot (ModuleComponent* moving, juce::Point<int> desired) const;

    juce::Point<float> portPosition (int moduleId, bool isInput, int port) const;
    ModularProcessor& getProcessor() { return processor; }

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;

private:
    ModuleComponent* findComponent (int moduleId) const;
    int cableAt (juce::Point<float> pos) const;
    static juce::Path makeCablePath (juce::Point<float> a, juce::Point<float> b);
    static juce::Colour cableColour (int cableId);
    void updateSize();
    void drawPortInfo (juce::Graphics&);
    juce::Point<int> findSpot (ModuleComponent* moving, juce::Point<int> desired,
                               const juce::Array<ModuleComponent*>& obstacles) const;
    int rowWidth() const;
    int rowAtPoint (int y) const;
    mod::rack::Config rackConfig() const;
    void applyRack (mod::rack::Config c, const std::vector<std::pair<int, int>>& moduleRows);
    std::vector<std::pair<int, int>> moduleRows() const;
    void showCanvasMenu (juce::Point<int> where);

    /** Gedruecktes Mausrad verschiebt die Ansicht, auch ueber Modulen und Reglern. */
    struct WheelPan : public juce::MouseListener
    {
        explicit WheelPan (PatchCanvas& c) : canvas (c) {}
        void mouseDown (const juce::MouseEvent& e) override { if (e.mods.isMiddleButtonDown()) canvas.beginPan (e.getScreenPosition()); }
        void mouseDrag (const juce::MouseEvent& e) override { if (e.mods.isMiddleButtonDown()) canvas.continuePan (e.getScreenPosition()); }
        void mouseUp (const juce::MouseEvent& e) override { if (e.mods.isMiddleButtonDown()) canvas.endPan(); }
        PatchCanvas& canvas;
    } wheelPan { *this };

    ModularProcessor& processor;
    juce::OwnedArray<ModuleComponent> components;

    struct DragState
    {
        bool active = false;
        int moduleId = 0, port = 0;
        bool fromInput = false;
        juce::Point<float> pos;
    } drag;

    struct PortHover
    {
        bool active = false;
        int moduleId = 0, port = 0;
        bool isInput = false;
    } hover;

    int hoveredCable = -1, selectedCable = -1;
    int flashId = -1, flashCount = 0;
    int selectedModule = -1, cableView = 0;
    bool panning = false;
    juce::Point<int> panOrigin, panStart;
    int minW = 800, minH = 500;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PatchCanvas)
};
