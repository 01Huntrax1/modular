#include "ModuleBrowser.h"
#include "ModuleComponent.h"
#include "PatchCanvas.h"
#include "Look.h"

using namespace juce;

namespace
{
constexpr float kPreviewScale = 0.4f;
constexpr int kCardPad = 8, kNameH = 38, kGap = 10;
constexpr int kMinCardW = 120;

File favouritesFile()
{
    return File::getSpecialLocation (File::userApplicationDataDirectory).getChildFile ("ModularSynth").getChildFile ("favourites.txt");
}

File recentFile() { return favouritesFile().getSiblingFile ("recent.txt"); }
} // namespace

// ---------------------------------------------------------------------------
class ModuleBrowser::Grid : public Component
{
public:
    explicit Grid (ModuleBrowser& o) : owner (o) {}

    void paint (Graphics& g) override
    {
        const auto clip = g.getClipBounds();
        for (size_t v = 0; v < owner.visible.size(); ++v)
        {
            const auto& e = owner.entries[(size_t) owner.visible[v]];
            if (! e.rect.intersects (clip)) continue;

            const bool sel = (int) v == owner.selected;
            const bool hov = (int) v == hovered;
            const auto r = e.rect.toFloat();
            g.setColour (sel ? Colour (0xff4a4a55) : (hov ? Colour (0xff3e3e46) : Colour (0xff323238)));
            g.fillRoundedRectangle (r, 4.0f);
            if (sel)
            {
                g.setColour (ui::colours::accent);
                g.drawRoundedRectangle (r.reduced (0.5f), 4.0f, 1.5f);
            }

            // Vorschau
            const int pw = e.previewW, ph = e.previewH;
            const auto pr = Rectangle<int> (e.rect.getCentreX() - pw / 2, e.rect.getY() + kCardPad, pw, ph);
            g.setOpacity (1.0f);
            g.drawImage (e.preview, pr.toFloat());
            g.setColour (Colours::black.withAlpha (0.5f));
            g.drawRect (pr, 1);

            // Name + Kategorie
            auto textArea = Rectangle<int> (e.rect.getX() + 6, pr.getBottom() + 4, e.rect.getWidth() - 12, kNameH - 4);
            g.setColour (ui::colours::text);
            g.setFont (Font (FontOptions (13.0f, Font::bold)));
            g.drawText (e.type->name, textArea.removeFromTop (16), Justification::centred, true);
            g.setColour (ui::colours::forCategory (e.type->category));
            g.setFont (Font (FontOptions (11.0f)));
            g.drawText (e.type->category, textArea, Justification::centred, true);

            // Favoriten-Stern
            const bool fav = owner.favourites.contains (e.type->id);
            Path star;
            const auto sc = starRect (e).getCentre();
            star.addStar (sc.toFloat(), 5, 3.6f, 7.5f);
            if (fav) { g.setColour (ui::colours::accent); g.fillPath (star); }
            else     { g.setColour (Colours::white.withAlpha (hov ? 0.6f : 0.25f)); g.strokePath (star, PathStrokeType (1.0f)); }
        }
    }

    static Rectangle<int> starRect (const Entry& e) { return Rectangle<int> (e.rect.getRight() - 24, e.rect.getY() + 4, 20, 20); }

    int indexAt (Point<int> p) const
    {
        for (size_t v = 0; v < owner.visible.size(); ++v)
            if (owner.entries[(size_t) owner.visible[v]].rect.contains (p)) return (int) v;
        return -1;
    }

    void mouseMove (const MouseEvent& e) override
    {
        const int h = indexAt (e.getPosition());
        if (h != hovered) { hovered = h; repaint(); }
    }
    void mouseExit (const MouseEvent&) override { hovered = -1; repaint(); }

    void mouseDown (const MouseEvent& e) override
    {
        const int v = indexAt (e.getPosition());
        if (v < 0) return;
        const auto& en = owner.entries[(size_t) owner.visible[(size_t) v]];
        if (starRect (en).expanded (2).contains (e.getPosition()) || e.mods.isRightButtonDown())
        {
            owner.toggleFavourite (en.type->id);
            owner.applyFilter();
            return;
        }
        owner.pick (v);
    }

    int hovered = -1;

private:
    ModuleBrowser& owner;
};

// ---------------------------------------------------------------------------
ModuleBrowser::ModuleBrowser (PatchCanvas& owner) : canvas (owner)
{
    setWantsKeyboardFocus (true);
    setInterceptsMouseClicks (true, true);

    search.setTextToShowWhenEmpty ("Module suchen ...", ui::colours::textDim);
    search.setFont (Font (FontOptions (15.0f)));
    search.setColour (TextEditor::backgroundColourId, Colour (0xff1c1c20));
    search.setColour (TextEditor::textColourId, ui::colours::text);
    search.setColour (TextEditor::outlineColourId, Colour (0xff4a4a52));
    search.setColour (TextEditor::focusedOutlineColourId, ui::colours::accent);
    search.onTextChange = [this] { selected = 0; applyFilter(); };
    search.onReturnKey = [this] { if (! visible.empty()) pick (selected); };
    search.onEscapeKey = [this] { if (onClose) onClose(); };
    search.addKeyListener (this);
    addAndMakeVisible (search);

    grid = std::make_unique<Grid> (*this);
    viewport.setViewedComponent (grid.get(), false);
    viewport.setScrollBarsShown (true, false);
    addAndMakeVisible (viewport);

    loadFavourites();
}

ModuleBrowser::~ModuleBrowser()
{
    search.removeKeyListener (this);
}

Rectangle<int> ModuleBrowser::panelBounds() const
{
    return getLocalBounds().withSizeKeepingCentre (jmin (getWidth() - 60, 1040), jmin (getHeight() - 60, 760));
}

void ModuleBrowser::loadFavourites()
{
    favourites.clear();
    const auto f = favouritesFile();
    if (f.existsAsFile()) favourites.addLines (f.loadFileAsString());
    favourites.removeEmptyStrings();

    recent.clear();
    if (recentFile().existsAsFile()) recent.addLines (recentFile().loadFileAsString());
    recent.removeEmptyStrings();
}

void ModuleBrowser::addRecent (const String& id)
{
    recent.removeString (id);
    recent.insert (0, id);
    while (recent.size() > 24) recent.remove (recent.size() - 1);
    const auto f = recentFile();
    f.getParentDirectory().createDirectory();
    f.replaceWithText (recent.joinIntoString ("\n"));
}

void ModuleBrowser::saveFavourites() const
{
    const auto f = favouritesFile();
    f.getParentDirectory().createDirectory();
    f.replaceWithText (favourites.joinIntoString ("\n"));
}

void ModuleBrowser::toggleFavourite (const String& id)
{
    if (favourites.contains (id)) favourites.removeString (id); else favourites.add (id);
    saveFavourites();
}

void ModuleBrowser::buildEntries()
{
    if (! entries.empty()) return;

    StringArray cats;
    for (const auto& t : mod::moduleTypes())
    {
        if (t.hidden) continue;
        cats.addIfNotAlreadyThere (t.category);

        // Vorschau: das Modul wie im Rack zeichnen (nur zum Rendern, nicht im Patch)
        auto m = mod::createModule (t.id);
        if (m == nullptr) continue;
        std::unique_ptr<ModuleComponent> mc (new ModuleComponent (canvas, *m));
        mc->setLookAndFeel (&getLookAndFeel());
        const auto img = mc->createComponentSnapshot (mc->getLocalBounds(), true, 1.0f);
        mc->setLookAndFeel (nullptr);

        Entry e;
        e.type = &t;
        e.preview = img;
        e.previewW = roundToInt ((float) mc->getWidth() * kPreviewScale);
        e.previewH = roundToInt ((float) mc->getHeight() * kPreviewScale);
        entries.push_back (std::move (e));
    }

    // Filter-Chips
    chipFilters = StringArray { "", "*fav", "*recent" };
    StringArray labels { "Alle", "Favoriten", "Zuletzt" };
    for (auto& c : cats) { chipFilters.add (c); labels.add (c); }
    for (int i = 0; i < labels.size(); ++i)
    {
        auto* b = chips.add (new TextButton (labels[i]));
        b->setClickingTogglesState (true);
        b->setRadioGroupId (4711);
        b->setColour (TextButton::buttonColourId, Colour (0xff2c2c32));
        b->setColour (TextButton::buttonOnColourId, ui::colours::accent);
        b->setColour (TextButton::textColourOffId, ui::colours::text);
        b->setColour (TextButton::textColourOnId, Colours::black);
        b->setToggleState (i == 0, dontSendNotification);
        b->onClick = [this, i]
        {
            categoryFilter = chipFilters[i];
            selected = 0;
            applyFilter();
            search.grabKeyboardFocus();
        };
        addAndMakeVisible (b);
    }
}

void ModuleBrowser::open()
{
    buildEntries();
    loadFavourites();
    search.clear();
    categoryFilter = {};
    for (int i = 0; i < chips.size(); ++i) chips[i]->setToggleState (i == 0, dontSendNotification);
    selected = 0;
    setVisible (true);
    toFront (false);
    resized();
    applyFilter();
    search.grabKeyboardFocus();
}

void ModuleBrowser::applyFilter()
{
    StringArray tokens;
    tokens.addTokens (search.getText().toLowerCase(), " ", "");
    tokens.removeEmptyStrings();

    visible.clear();
    for (size_t i = 0; i < entries.size(); ++i)
    {
        const auto& t = *entries[i].type;
        if (categoryFilter == "*fav" && ! favourites.contains (t.id)) continue;
        if (categoryFilter == "*recent" && ! recent.contains (t.id)) continue;
        if (categoryFilter.isNotEmpty() && ! categoryFilter.startsWithChar ('*') && t.category != categoryFilter) continue;

        const auto hay = (t.name + " " + t.category + " " + t.id).toLowerCase();
        bool ok = true;
        for (auto& tok : tokens) if (! hay.contains (tok)) { ok = false; break; }
        if (ok) visible.push_back ((int) i);
    }

    // Favoriten zuerst, danach nach Name; "Zuletzt": neueste zuerst
    std::stable_sort (visible.begin(), visible.end(), [this] (int a, int b)
    {
        if (categoryFilter == "*recent")
            return recent.indexOf (entries[(size_t) a].type->id) < recent.indexOf (entries[(size_t) b].type->id);

        const bool fa = favourites.contains (entries[(size_t) a].type->id);
        const bool fb = favourites.contains (entries[(size_t) b].type->id);
        if (fa != fb) return fa;
        return entries[(size_t) a].type->name.compareIgnoreCase (entries[(size_t) b].type->name) < 0;
    });

    selected = jlimit (0, jmax (0, (int) visible.size() - 1), selected);
    layoutGrid();
    repaint();
}

void ModuleBrowser::layoutGrid()
{
    const int width = jmax (200, viewport.getMaximumVisibleWidth());
    int x = kGap, y = kGap, rowH = 0;
    for (int idx : visible)
    {
        auto& e = entries[(size_t) idx];
        const int cw = jmax (kMinCardW, e.previewW) + 2 * kCardPad;
        const int ch = e.previewH + kCardPad + kNameH + 4;
        if (x + cw > width - kGap && x > kGap) { x = kGap; y += rowH + kGap; rowH = 0; }
        e.rect = { x, y, cw, ch };
        x += cw + kGap;
        rowH = jmax (rowH, ch);
    }
    grid->setSize (width, y + rowH + kGap);
    grid->repaint();
}

void ModuleBrowser::pick (int visibleIndex)
{
    if (visibleIndex < 0 || visibleIndex >= (int) visible.size()) return;
    const auto id = entries[(size_t) visible[(size_t) visibleIndex]].type->id;
    addRecent (id);
    if (onPick) onPick (id);
}

void ModuleBrowser::paint (Graphics& g)
{
    g.fillAll (Colours::black.withAlpha (0.55f));
    const auto p = panelBounds().toFloat();
    g.setColour (Colour (0xff25252a));
    g.fillRoundedRectangle (p, 8.0f);
    g.setColour (Colour (0xff4a4a52));
    g.drawRoundedRectangle (p.reduced (0.5f), 8.0f, 1.0f);

    g.setColour (ui::colours::textDim);
    g.setFont (Font (FontOptions (12.0f)));
    g.drawText (String ((int) visible.size()) + " Module   |   Enter = hinzufuegen   |   Stern / Rechtsklick = Favorit   |   Esc = schliessen",
                panelBounds().withTrimmedTop (panelBounds().getHeight() - 24).reduced (14, 0), Justification::centredLeft);
}

void ModuleBrowser::resized()
{
    auto r = panelBounds().reduced (14, 12);
    search.setBounds (r.removeFromTop (30));
    r.removeFromTop (8);

    // Chips in Zeilen umbrechen
    int x = r.getX(), y = r.getY();
    for (auto* b : chips)
    {
        const int w = b->getBestWidthForHeight (24) + 10;
        if (x + w > r.getRight()) { x = r.getX(); y += 28; }
        b->setBounds (x, y, w, 24);
        x += w + 6;
    }
    const int top = chips.isEmpty() ? r.getY() : y + 30;
    viewport.setBounds (r.getX(), top, r.getWidth(), r.getBottom() - 26 - top);
    layoutGrid();
}

void ModuleBrowser::mouseDown (const MouseEvent& e)
{
    if (! panelBounds().contains (e.getPosition()) && onClose) onClose();
}

bool ModuleBrowser::handleKey (const KeyPress& k)
{
    const int n = (int) visible.size();
    if (k == KeyPress::escapeKey) { if (onClose) onClose(); return true; }
    if (n == 0) return false;

    int cols = 1;
    if (n > 1)
        while (cols < n && entries[(size_t) visible[(size_t) cols]].rect.getY() == entries[(size_t) visible[0]].rect.getY()) ++cols;

    int next = selected;
    if (k == KeyPress::downKey)        next = jmin (n - 1, selected + cols);
    else if (k == KeyPress::upKey)     next = jmax (0, selected - cols);
    else if (k == KeyPress::tabKey)    next = (selected + 1) % n;
    else return false;

    selected = next;
    viewport.setViewPosition (viewport.getViewPositionX(),
        jlimit (0, jmax (0, grid->getHeight() - viewport.getHeight()),
                entries[(size_t) visible[(size_t) selected]].rect.getCentreY() - viewport.getHeight() / 2));
    grid->repaint();
    return true;
}

bool ModuleBrowser::keyPressed (const KeyPress& k) { return handleKey (k); }
