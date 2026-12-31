#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "Engine/ModuleFactory.h"

class PatchCanvas;

/** Modul-Auswahl im Stil des Rack-Browsers: Suchfeld, Kategorie-Filter, Favoriten und
    Vorschaukarten mit dem echten Aussehen jedes Moduls (aus dem eigenen UI-Code gerendert). */
class ModuleBrowser : public juce::Component,
                      private juce::KeyListener
{
public:
    explicit ModuleBrowser (PatchCanvas& owner);
    ~ModuleBrowser() override;

    /** Wird mit der Typ-ID aufgerufen, wenn ein Modul gewaehlt wurde. */
    std::function<void (const juce::String&)> onPick;
    std::function<void()> onClose;

    void open();

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;

private:
    bool keyPressed (const juce::KeyPress& k, juce::Component*) override { return handleKey (k); }

public:

private:
    class Grid;
    struct Entry
    {
        const mod::ModuleType* type = nullptr;
        juce::Image preview;
        int previewW = 0, previewH = 0;
        juce::Rectangle<int> rect;   // in Grid-Koordinaten
    };

    void buildEntries();
    void applyFilter();
    void layoutGrid();
    void pick (int visibleIndex);
    void toggleFavourite (const juce::String& id);
    void loadFavourites();
    void saveFavourites() const;
    void addRecent (const juce::String& id);
    bool handleKey (const juce::KeyPress&);
    juce::Rectangle<int> panelBounds() const;

    PatchCanvas& canvas;
    juce::TextEditor search;
    juce::OwnedArray<juce::TextButton> chips;
    juce::StringArray chipFilters;
    juce::Viewport viewport;
    std::unique_ptr<Grid> grid;

    std::vector<Entry> entries;
    std::vector<int> visible;      // Indizes in entries
    juce::StringArray favourites, recent;
    juce::String categoryFilter;   // "" = alle, "*fav" = Favoriten
    int selected = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ModuleBrowser)
};
