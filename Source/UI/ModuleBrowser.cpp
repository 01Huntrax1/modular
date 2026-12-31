#include "ModuleBrowser.h"
#include "ModuleComponent.h"
#include "PatchCanvas.h"
#include "Look.h"

using namespace juce;

namespace
{
constexpr float kPreviewScale = 0.4f;
constexpr int kCardPad = 8, kNameH = 38, kGap = 10;
constexpr int kMinCardW = 130, kRowH = 30, kSideW = 190, kDetailW = 290;

File favouritesFile()
{
    return File::getSpecialLocation (File::userApplicationDataDirectory).getChildFile ("ModularSynth").getChildFile ("favourites.txt");
}

File recentFile() { return favouritesFile().getSiblingFile ("recent.txt"); }
File viewFile() { return favouritesFile().getSiblingFile ("browser.txt"); }

Colour categoryColour (const String& cat)
{
    const auto c = ui::colours::forCategory (cat);
    if (c != ui::colours::forCategory ({})) return c;
    return Colour::fromHSV ((float) (((uint32) cat.hashCode()) % 360u) / 360.0f, 0.5f, 0.92f, 1.0f);
}

void drawStar (Graphics& g, Point<float> at, bool fav, float alpha)
{
    Path star;
    star.addStar (at, 5, 3.6f, 7.5f);
    if (fav) { g.setColour (ui::colours::accent); g.fillPath (star); }
    else     { g.setColour (Colours::white.withAlpha (alpha)); g.strokePath (star, PathStrokeType (1.0f)); }
}

/** Bild mittig und unverzerrt in ein Feld, nie groesser als maxScale. */
Rectangle<float> fitted (int w, int h, Rectangle<float> area, float maxScale)
{
    const float k = jmin (maxScale, area.getWidth() / (float) jmax (1, w), area.getHeight() / (float) jmax (1, h));
    return Rectangle<float> ((float) w * k, (float) h * k).withCentre (area.getCentre());
}
} // namespace

// ---------------------------------------------------------------------------
class ModuleBrowser::Sidebar : public Component
{
public:
    static constexpr int kItemH = 24;
    explicit Sidebar (ModuleBrowser& o) : owner (o) {}

    void paint (Graphics& g) override
    {
        const bool searching = owner.search.getText().trim().isNotEmpty();
        for (int i = 0; i < (int) owner.categories.size(); ++i)
        {
            const auto& c = owner.categories[(size_t) i];
            const auto r = Rectangle<int> (0, itemY (i), getWidth(), kItemH);
            const bool on = searching ? c.filter.isEmpty() : c.filter == owner.categoryFilter;
            if (on || i == over)
            {
                g.setColour (on ? Colour (0xff4a4a55) : Colour (0xff34343b));
                g.fillRoundedRectangle (r.toFloat().reduced (1.0f), 4.0f);
            }
            g.setColour (c.filter.startsWithChar ('*') || c.filter.isEmpty() ? ui::colours::accent : categoryColour (c.filter));
            g.fillRoundedRectangle (4.0f, (float) r.getY() + 6.0f, 3.0f, (float) kItemH - 12.0f, 1.5f);
            g.setColour (on ? Colours::white : ui::colours::text);
            g.setFont (Font (FontOptions (13.0f, on ? Font::bold : Font::plain)));
            g.drawText (c.label, r.withTrimmedLeft (13).withTrimmedRight (34), Justification::centredLeft, true);
            g.setColour (ui::colours::textDim);
            g.setFont (Font (FontOptions (11.0f)));
            g.drawText (String (c.count), r.withTrimmedRight (7), Justification::centredRight, false);
        }
        g.setColour (Colour (0xff4a4a52));
        g.fillRect (8, itemY (3) - 5, getWidth() - 16, 1);
    }

    static int itemY (int i) { return i * kItemH + (i >= 3 ? 9 : 0); }
    int totalHeight() const { return itemY ((int) owner.categories.size()) + 4; }

    int indexAt (int y) const
    {
        for (int i = 0; i < (int) owner.categories.size(); ++i)
            if (y >= itemY (i) && y < itemY (i) + kItemH) return i;
        return -1;
    }
    void mouseMove (const MouseEvent& e) override { const int i = indexAt (e.y); if (i != over) { over = i; repaint(); } }
    void mouseExit (const MouseEvent&) override { over = -1; repaint(); }
    void mouseDown (const MouseEvent& e) override
    {
        const int i = indexAt (e.y);
        if (i >= 0) owner.setCategory (owner.categories[(size_t) i].filter);
    }

private:
    ModuleBrowser& owner;
    int over = -1;
};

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
            const int index = owner.visible[v];
            const auto& e = owner.entries[(size_t) index];
            if (! e.rect.intersects (clip)) continue;

            const bool sel = (int) v == owner.selected;
            const bool hov = (int) v == owner.hovered;
            const bool fav = owner.favourites.contains (e.type->id);
            const auto r = e.rect.toFloat();
            g.setColour (sel ? Colour (0xff4a4a55) : (hov ? Colour (0xff3e3e46) : Colour (0xff323238)));
            g.fillRoundedRectangle (r, 4.0f);
            if (sel)
            {
                g.setColour (ui::colours::accent);
                g.drawRoundedRectangle (r.reduced (0.5f), 4.0f, 1.5f);
            }

            if (owner.listView)
            {
                drawStar (g, starRect (e).getCentre().toFloat(), fav, hov ? 0.6f : 0.2f);
                auto row = e.rect.withTrimmedLeft (10).withTrimmedRight (32);
                g.setColour (categoryColour (e.type->category));
                g.setFont (Font (FontOptions (11.0f)));
                g.drawText (e.type->category, row.removeFromRight (jmin (150, row.getWidth() / 3)), Justification::centredRight, true);
                g.setColour (ui::colours::text);
                g.setFont (Font (FontOptions (13.0f, Font::bold)));
                g.drawText (e.type->name, row, Justification::centredLeft, true);
                continue;
            }

            // Vorschau (wird bei Bedarf nachgeladen)
            const auto area = e.rect.reduced (kCardPad).withTrimmedBottom (kNameH - 4).toFloat();
            const auto pr = fitted (e.fullW, e.fullH, area, kPreviewScale);
            if (e.preview.isValid())
            {
                g.setOpacity (1.0f);
                g.drawImage (e.preview, pr);
            }
            else
            {
                g.setColour (Colour (0xff222227));
                g.fillRect (pr);
                owner.request (index);
            }
            g.setColour (Colours::black.withAlpha (0.5f));
            g.drawRect (pr, 1.0f);

            auto textArea = Rectangle<int> (e.rect.getX() + 6, e.rect.getBottom() - kNameH, e.rect.getWidth() - 12, kNameH - 4);
            g.setColour (ui::colours::text);
            g.setFont (Font (FontOptions (13.0f, Font::bold)));
            g.drawText (e.type->name, textArea.removeFromTop (17), Justification::centred, true);
            g.setColour (categoryColour (e.type->category));
            g.setFont (Font (FontOptions (11.0f)));
            g.drawText (e.type->category, textArea, Justification::centred, true);
            drawStar (g, starRect (e).getCentre().toFloat(), fav, hov ? 0.6f : 0.25f);
        }

        if (owner.visible.empty())
        {
            g.setColour (ui::colours::textDim);
            g.setFont (Font (FontOptions (14.0f)));
            g.drawText (owner.categoryFilter == "*fav" && owner.search.isEmpty()
                            ? "Noch keine Favoriten - Stern an einem Modul anklicken" : "Keine Module gefunden",
                        getLocalBounds().withHeight (80), Justification::centred, true);
        }
    }

    Rectangle<int> starRect (const Entry& e) const
    {
        return owner.listView ? Rectangle<int> (e.rect.getRight() - 26, e.rect.getCentreY() - 10, 20, 20)
                              : Rectangle<int> (e.rect.getRight() - 24, e.rect.getY() + 4, 20, 20);
    }

    int indexAt (Point<int> p) const
    {
        for (size_t v = 0; v < owner.visible.size(); ++v)
            if (owner.entries[(size_t) owner.visible[v]].rect.contains (p)) return (int) v;
        return -1;
    }

    void mouseMove (const MouseEvent& e) override
    {
        const int h = indexAt (e.getPosition());
        if (h >= 0 && h != owner.hovered) { owner.hovered = h; repaint(); owner.repaint(); }
    }

    void mouseDown (const MouseEvent& e) override
    {
        const int v = indexAt (e.getPosition());
        if (v < 0) return;
        const auto& en = owner.entries[(size_t) owner.visible[(size_t) v]];
        if (starRect (en).expanded (2).contains (e.getPosition()) || e.mods.isRightButtonDown())
        {
            owner.toggleFavourite (en.type->id);
            return;
        }
        owner.pick (v);
    }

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
    sidebar = std::make_unique<Sidebar> (*this);
    sideViewport.setViewedComponent (sidebar.get(), false);
    sideViewport.setScrollBarsShown (true, false);
    sideViewport.setScrollBarThickness (6);
    addAndMakeVisible (sideViewport);

    for (auto* b : { &cardsButton, &listButton, &favButton, &addButton })
    {
        b->setColour (TextButton::buttonColourId, Colour (0xff2c2c32));
        b->setColour (TextButton::buttonOnColourId, ui::colours::accent);
        b->setColour (TextButton::textColourOffId, ui::colours::text);
        b->setColour (TextButton::textColourOnId, Colours::black);
        b->setWantsKeyboardFocus (false);
        addAndMakeVisible (b);
    }
    cardsButton.onClick = [this] { setListView (false); };
    listButton.onClick = [this] { setListView (true); };
    favButton.onClick = [this]
    {
        if (const int i = detailEntry(); i >= 0) toggleFavourite (entries[(size_t) i].type->id);
    };
    addButton.onClick = [this]
    {
        const int i = detailEntry();
        for (size_t v = 0; v < visible.size(); ++v)
            if (visible[v] == i) { pick ((int) v); return; }
    };

    const auto view = StringArray::fromLines (viewFile().loadFileAsString());
    listView = view[0] == "list";
    categoryFilter = view[1];
    loadFavourites();
}

ModuleBrowser::~ModuleBrowser()
{
    search.removeKeyListener (this);
}

Rectangle<int> ModuleBrowser::panelBounds() const
{
    return getLocalBounds().withSizeKeepingCentre (jmin (getWidth() - 40, 1400), jmin (getHeight() - 40, 920));
}

Rectangle<int> ModuleBrowser::detailBounds() const
{
    const auto p = panelBounds();
    if (p.getWidth() < 860) return {};
    return p.reduced (14, 12).withTrimmedTop (40).withTrimmedBottom (26).removeFromRight (kDetailW);
}

void ModuleBrowser::saveView() const
{
    const auto f = viewFile();
    f.getParentDirectory().createDirectory();
    f.replaceWithText (String (listView ? "list" : "cards") + "\n" + categoryFilter);
}

void ModuleBrowser::setCategory (const String& filter)
{
    categoryFilter = filter;
    search.setText ({}, false);
    selected = 0;
    saveView();
    applyFilter();
    viewport.setViewPosition (0, 0);
    search.grabKeyboardFocus();
}

void ModuleBrowser::setListView (bool shouldBeList)
{
    listView = shouldBeList;
    saveView();
    applyFilter();
    search.grabKeyboardFocus();
}

void ModuleBrowser::request (int entry)
{
    auto& e = entries[(size_t) entry];
    if (e.requested) return;
    e.requested = true;
    pending.push_back (entry);
    if (! isTimerRunning()) startTimer (15);
}

void ModuleBrowser::renderPending (int budgetMs)
{
    const auto start = Time::getMillisecondCounter();
    while (! pending.empty())
    {
        auto& e = entries[(size_t) pending.front()];
        pending.erase (pending.begin());

        // Vorschau: das Modul wie im Rack zeichnen (nur zum Rendern, nicht im Patch)
        if (auto m = mod::createModule (e.type->id))
        {
            ModuleComponent mc (canvas, *m);
            mc.setLookAndFeel (&getLookAndFeel());
            e.preview = mc.createComponentSnapshot (mc.getLocalBounds(), true, 1.0f);
            mc.setLookAndFeel (nullptr);
        }
        if ((int) (Time::getMillisecondCounter() - start) >= budgetMs) break;
    }
    if (pending.empty()) stopTimer();
    grid->repaint();
    repaint();
}

int ModuleBrowser::detailEntry() const
{
    const int v = hovered >= 0 ? hovered : selected;
    return isPositiveAndBelow (v, (int) visible.size()) ? visible[(size_t) v] : -1;
}

void ModuleBrowser::updateCounts()
{
    for (auto& c : categories)
    {
        c.count = 0;
        for (const auto& e : entries)
            if (c.filter.isEmpty() || (c.filter == "*fav" && favourites.contains (e.type->id))
                || (c.filter == "*recent" && recent.contains (e.type->id)) || c.filter == e.type->category)
                ++c.count;
    }
    sidebar->repaint();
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
    updateCounts();
    // In der Favoritenliste verschwindet das Modul, sonst bleibt die Reihenfolge stehen
    if (categoryFilter == "*fav") applyFilter();
    else { grid->repaint(); repaint(); }
}

void ModuleBrowser::buildEntries()
{
    if (! entries.empty()) return;

    StringArray cats;
    for (const auto& t : mod::moduleTypes())
    {
        if (t.hidden) continue;
        auto m = mod::createModule (t.id);
        if (m == nullptr) continue;
        cats.addIfNotAlreadyThere (t.category);

        Entry e;
        e.type = &t;
        const auto* panel = m->customPanel();
        if (panel != nullptr && panel->widthHp > 0 && m->rackUnits <= 1)
        {
            e.fullW = panel->widthHp * ModuleComponent::hp;
            e.fullH = mod::rack::moduleHeight (1);
        }
        else
        {
            ModuleComponent mc (canvas, *m);
            e.fullW = mc.getWidth();
            e.fullH = mc.getHeight();
        }
        e.numIn = (int) m->inputs().size();
        e.numOut = (int) m->outputs().size();
        e.numParams = m->numParams();
        StringArray in, out;
        for (const auto& port : m->inputs()) in.add (port.name);
        for (const auto& port : m->outputs()) out.add (port.name);
        if (! in.isEmpty()) e.ports << "Eingaenge: " << in.joinIntoString (", ");
        if (! out.isEmpty()) e.ports << (e.ports.isEmpty() ? "" : "\n") << "Ausgaenge: " << out.joinIntoString (", ");
        entries.push_back (std::move (e));
    }

    categories = { { "", "Alle Module" }, { "*fav", "Favoriten" }, { "*recent", "Zuletzt benutzt" } };
    cats.sortNatural();
    for (auto& c : cats) categories.push_back ({ c, c });
}

void ModuleBrowser::open()
{
    buildEntries();
    loadFavourites();
    search.clear();
    bool known = false;
    for (const auto& c : categories) known = known || c.filter == categoryFilter;
    if (! known) categoryFilter = {};
    selected = 0;
    setVisible (true);
    toFront (false);
    resized();
    updateCounts();
    applyFilter();
    viewport.setViewPosition (0, 0);
    search.grabKeyboardFocus();
}

void ModuleBrowser::applyFilter()
{
    const auto query = search.getText().trim().toLowerCase();
    StringArray tokens;
    tokens.addTokens (query, " ", "");
    tokens.removeEmptyStrings();
    // Die Suche geht immer ueber alle Module
    const String filter = tokens.isEmpty() ? categoryFilter : String();

    visible.clear();
    for (size_t i = 0; i < entries.size(); ++i)
    {
        const auto& t = *entries[i].type;
        if (filter == "*fav" && ! favourites.contains (t.id)) continue;
        if (filter == "*recent" && ! recent.contains (t.id)) continue;
        if (filter.isNotEmpty() && ! filter.startsWithChar ('*') && t.category != filter) continue;

        const auto hay = (t.name + " " + t.category + " " + t.id).toLowerCase();
        bool ok = true;
        for (auto& tok : tokens) if (! hay.contains (tok)) { ok = false; break; }
        if (ok) visible.push_back ((int) i);
    }

    // Beim Suchen: Treffer am Namensanfang vor Treffern im Namen; dann Favoriten, dann Name
    const auto rank = [this, &query] (int i)
    {
        if (query.isEmpty()) return 0;
        const auto name = entries[(size_t) i].type->name.toLowerCase();
        return name.startsWith (query) ? 0 : (name.contains (query) ? 1 : 2);
    };
    std::stable_sort (visible.begin(), visible.end(), [&] (int a, int b)
    {
        if (filter == "*recent")
            return recent.indexOf (entries[(size_t) a].type->id) < recent.indexOf (entries[(size_t) b].type->id);

        if (rank (a) != rank (b)) return rank (a) < rank (b);
        const bool fa = favourites.contains (entries[(size_t) a].type->id);
        const bool fb = favourites.contains (entries[(size_t) b].type->id);
        if (fa != fb) return fa;
        return entries[(size_t) a].type->name.compareNatural (entries[(size_t) b].type->name) < 0;
    });

    selected = jlimit (0, jmax (0, (int) visible.size() - 1), selected);
    hovered = -1;
    cardsButton.setToggleState (! listView, dontSendNotification);
    listButton.setToggleState (listView, dontSendNotification);
    layoutGrid();
    sidebar->repaint();
    repaint();
}

void ModuleBrowser::layoutGrid()
{
    const int width = jmax (200, viewport.getMaximumVisibleWidth());
    int x = kGap, y = kGap, rowH = 0;
    if (listView)
    {
        for (int idx : visible)
        {
            entries[(size_t) idx].rect = { 4, y, width - 8, kRowH };
            y += kRowH + 3;
        }
    }
    else
    {
        for (int idx : visible)
        {
            auto& e = entries[(size_t) idx];
            const int cw = jmin (width - 2 * kGap, jmax (kMinCardW, roundToInt ((float) e.fullW * kPreviewScale)) + 2 * kCardPad);
            const int ch = roundToInt ((float) e.fullH * kPreviewScale) + kCardPad + kNameH + 4;
            if (x + cw > width - kGap && x > kGap) { x = kGap; y += rowH + kGap; rowH = 0; }
            e.rect = { x, y, cw, ch };
            x += cw + kGap;
            rowH = jmax (rowH, ch);
        }
    }
    grid->setSize (width, jmax (100, y + rowH + kGap));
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
    g.drawText (String ((int) visible.size()) + " Module   |   Pfeile = waehlen   |   Enter = hinzufuegen   |   Stern / Rechtsklick = Favorit   |   Esc = schliessen",
                panelBounds().withTrimmedTop (panelBounds().getHeight() - 24).reduced (14, 0), Justification::centredLeft);

    // Grosse Vorschau mit Angaben
    auto d = detailBounds();
    const int index = detailEntry();
    favButton.setVisible (index >= 0 && ! d.isEmpty());
    addButton.setVisible (index >= 0 && ! d.isEmpty());
    if (d.isEmpty()) return;
    g.setColour (Colour (0xff1c1c20));
    g.fillRoundedRectangle (d.toFloat(), 6.0f);
    if (index < 0) return;

    auto& e = entries[(size_t) index];
    auto inner = d.reduced (12);
    inner.removeFromBottom (34);   // Knoepfe
    auto text = inner.removeFromBottom (jmin (170, inner.getHeight() / 2));
    const auto pr = fitted (e.fullW, e.fullH, inner.toFloat(), 1.0f);
    if (e.preview.isValid())
    {
        g.setOpacity (1.0f);
        g.drawImage (e.preview, pr);
    }
    else
    {
        g.setColour (Colour (0xff2a2a30));
        g.fillRect (pr);
        request (index);
    }

    text.removeFromTop (10);
    g.setColour (Colours::white);
    g.setFont (Font (FontOptions (17.0f, Font::bold)));
    g.drawFittedText (e.type->name, text.removeFromTop (24), Justification::centredLeft, 1, 0.7f);
    g.setColour (categoryColour (e.type->category));
    g.setFont (Font (FontOptions (13.0f)));
    g.drawText (e.type->category, text.removeFromTop (18), Justification::centredLeft, true);
    g.setColour (ui::colours::textDim);
    g.setFont (Font (FontOptions (12.0f)));
    g.drawText (String (e.numParams) + " Regler   |   " + String (e.numIn) + " In   |   " + String (e.numOut) + " Out   |   "
                    + String (e.fullW / ModuleComponent::hp) + " TE",
                text.removeFromTop (20), Justification::centredLeft, true);
    text.removeFromTop (4);
    g.drawFittedText (e.ports, text, Justification::topLeft, jmax (1, text.getHeight() / 15), 1.0f);

    favButton.setButtonText (favourites.contains (e.type->id) ? "Favorit entfernen" : "Als Favorit");
}

void ModuleBrowser::resized()
{
    auto r = panelBounds().reduced (14, 12);
    auto top = r.removeFromTop (30);
    listButton.setBounds (top.removeFromRight (70));
    top.removeFromRight (4);
    cardsButton.setBounds (top.removeFromRight (70));
    top.removeFromRight (10);
    search.setBounds (top);
    r.removeFromTop (10);
    r.removeFromBottom (26);

    sideViewport.setBounds (r.removeFromLeft (kSideW));
    r.removeFromLeft (10);
    const auto d = detailBounds();
    if (! d.isEmpty())
    {
        r.removeFromRight (kDetailW + 10);
        auto buttons = d.reduced (12).removeFromBottom (28);
        addButton.setBounds (buttons.removeFromRight (buttons.getWidth() / 2 - 4));
        buttons.removeFromRight (8);
        favButton.setBounds (buttons);
    }
    viewport.setBounds (r);
    sidebar->setSize (kSideW - 8, jmax (r.getHeight(), sidebar->totalHeight()));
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
    if (! listView)
        while (cols < n && entries[(size_t) visible[(size_t) cols]].rect.getY() == entries[(size_t) visible[0]].rect.getY()) ++cols;

    const int page = listView ? jmax (1, viewport.getHeight() / (kRowH + 3) - 1) : cols * 2;
    int next = selected;
    if (k.getKeyCode() == KeyPress::downKey)          next = jmin (n - 1, selected + cols);
    else if (k.getKeyCode() == KeyPress::upKey)       next = jmax (0, selected - cols);
    else if (k.getKeyCode() == KeyPress::pageDownKey) next = jmin (n - 1, selected + page);
    else if (k.getKeyCode() == KeyPress::pageUpKey)   next = jmax (0, selected - page);
    else if (k.getKeyCode() == KeyPress::tabKey)      next = (selected + (k.getModifiers().isShiftDown() ? n - 1 : 1)) % n;
    else return false;

    selected = next;
    hovered = -1;
    viewport.setViewPosition (viewport.getViewPositionX(),
        jlimit (0, jmax (0, grid->getHeight() - viewport.getHeight()),
                entries[(size_t) visible[(size_t) selected]].rect.getCentreY() - viewport.getHeight() / 2));
    grid->repaint();
    repaint();
    return true;
}

bool ModuleBrowser::keyPressed (const KeyPress& k) { return handleKey (k); }
