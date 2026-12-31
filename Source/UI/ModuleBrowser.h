#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "Engine/ModuleFactory.h"

class PatchCanvas;

/** Modul-Auswahl: Suchfeld, Kategorienleiste, Karten- oder Listenansicht und eine grosse Vorschau
    mit Angaben zum Modul. Die Bilder werden erst bei Bedarf aus dem eigenen UI-Code gerendert. */
class ModuleBrowser : public juce::Component,
                      private juce::KeyListener,
                      private juce::Timer
{
public:
    explicit ModuleBrowser (PatchCanvas& owner);
    ~ModuleBrowser() override;

    /** Wird mit der Typ-ID aufgerufen, wenn ein Modul gewaehlt wurde. */
    std::function<void (const juce::String&)> onPick;
    std::function<void()> onClose;

    void open();

    /** Rendert angeforderte Vorschaubilder (hoechstens so viele Millisekunden). */
    void renderPending (int budgetMs);

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;

private:
    bool keyPressed (const juce::KeyPress& k, juce::Component*) override { return handleKey (k); }

public:

private:
    class Grid;
    class Sidebar;
    struct Entry
    {
        const mod::ModuleType* type = nullptr;
        juce::Image preview;
        bool requested = false;
        int fullW = 0, fullH = 0;               // Groesse im Rack
        int numIn = 0, numOut = 0, numParams = 0;
        juce::String ports;                     // Namen der Buchsen
        juce::Rectangle<int> rect;              // in Grid-Koordinaten
    };
    struct Category { juce::String filter, label; int count = 0; };

    void timerCallback() override { renderPending (25); }
    void buildEntries();
    void applyFilter();
    void layoutGrid();
    void pick (int visibleIndex);
    void toggleFavourite (const juce::String& id);
    void loadFavourites();
    void saveFavourites() const;
    void addRecent (const juce::String& id);
    void saveView() const;
    void setCategory (const juce::String& filter);
    void setListView (bool shouldBeList);
    void request (int entry);
    int detailEntry() const;
    void updateCounts();
    bool handleKey (const juce::KeyPress&);
    juce::Rectangle<int> panelBounds() const;
    juce::Rectangle<int> detailBounds() const;

    PatchCanvas& canvas;
    juce::TextEditor search;
    juce::TextButton cardsButton { "Karten" }, listButton { "Liste" }, favButton, addButton { "Hinzufuegen" };
    juce::Viewport sideViewport, viewport;
    std::unique_ptr<Sidebar> sidebar;
    std::unique_ptr<Grid> grid;

    std::vector<Entry> entries;
    std::vector<int> visible;      // Indizes in entries
    std::vector<int> pending;      // noch zu rendernde Vorschauen
    std::vector<Category> categories;
    juce::StringArray favourites, recent;
    juce::String categoryFilter;   // "" = alle, "*fav" = Favoriten, "*recent" = zuletzt
    bool listView = false;
    int selected = 0, hovered = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ModuleBrowser)
};
