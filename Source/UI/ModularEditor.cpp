#include "ModularEditor.h"

using namespace juce;

ModularEditor::ModularEditor (ModularProcessor& p)
    : AudioProcessorEditor (&p), processor (p), canvas (p)
{
    setLookAndFeel (&lookAndFeel);

    addAndMakeVisible (addButton);
    addAndMakeVisible (loadButton);
    addAndMakeVisible (saveButton);
    addAndMakeVisible (clearButton);
    addAndMakeVisible (presetBox);
    addAndMakeVisible (hint);
    addAndMakeVisible (zoomOutButton);
    addAndMakeVisible (zoomResetButton);
    addAndMakeVisible (zoomInButton);
    addAndMakeVisible (undoButton);
    addAndMakeVisible (redoButton);
    addAndMakeVisible (rackButton);
    rackButton.onClick = [this] { canvas.rackMenu (-1).showMenuAsync (PopupMenu::Options().withTargetComponent (rackButton)); };
    undoButton.setButtonText (String::fromUTF8 ("Zur\xc3\xbc" "ck"));
    undoButton.setTooltip ("Rueckgaengig (Strg+Z)");
    redoButton.setTooltip ("Wiederholen (Strg+Y)");
    undoButton.onClick = [this] { stepHistory (false); };
    redoButton.onClick = [this] { stepHistory (true); };
    setWantsKeyboardFocus (true);

    updateHint();
    addAndMakeVisible (optionsButton);
    optionsButton.setTooltip ("Maus- und Komfort-Optionen");
    optionsButton.onClick = [this] { showOptions(); };
    addAndMakeVisible (cableButton);
    addAndMakeVisible (helpButton);
    cableButton.setTooltip ("Kabel voll / blass / aus (K)");
    helpButton.setTooltip ("Bedienhilfen (F1)");
    cableButton.onClick = [this] { setCableView ((processor.viewState.cables + 1) % 3); };
    helpButton.onClick = [this] { showHelp(); };
    setCableView (processor.viewState.cables);
    hint.setMinimumHorizontalScale (0.8f);
    hint.setColour (Label::textColourId, ui::colours::textDim);
    hint.setJustificationType (Justification::centredLeft);

    addAndMakeVisible (jumpButton);
    addAndMakeVisible (fitButton);
    addAndMakeVisible (mapButton);
    jumpButton.setTooltip ("Zu einem Modul springen (Strg+F)");
    fitButton.setTooltip ("Ganzes Rack zeigen (Pos1)");
    mapButton.setTooltip ("Uebersichtskarte ein/aus");
    jumpButton.onClick = [this] { showJumpMenu(); };
    fitButton.onClick = [this] { fitAll(); };
    mapButton.setClickingTogglesState (true);
    mapButton.setColour (TextButton::buttonOnColourId, ui::colours::accent);
    mapButton.setColour (TextButton::textColourOnId, Colours::black);
    mapButton.setToggleState (processor.viewState.map, dontSendNotification);
    mapButton.onClick = [this]
    {
        processor.viewState.map = mapButton.getToggleState();
        navigator.setEnabledByUser (processor.viewState.map);
    };

    addButton.onClick = [this]
    {
        openBrowser (viewCentre());
    };
    canvas.onOpenBrowser = [this] (Point<int> p) { openBrowser (p); };
    browser.setVisible (false);
    browser.onClose = [this] { closeBrowser(); };
    browser.onPick = [this] (const String& id)
    {
        canvas.addModuleAt (id, browserPos);
        closeBrowser();
    };
    addChildComponent (browser);

    zoomOutButton.onClick = [this] { setZoom (holder.getZoom() / 1.15f, viewport.getLocalBounds().getCentre()); };
    zoomInButton.onClick = [this] { setZoom (holder.getZoom() * 1.15f, viewport.getLocalBounds().getCentre()); };
    zoomResetButton.onClick = [this] { setZoom (1.0f, viewport.getLocalBounds().getCentre()); };
    holder.onZoom = [this] (float f, Point<int> posInHolder)
    {
        setZoom (holder.getZoom() * f, posInHolder - viewport.getViewPosition());
    };
    saveButton.onClick = [this] { savePatch(); };
    loadButton.onClick = [this] { loadPatch(); };
    clearButton.onClick = [this] { processor.clearPatch(); };

    refreshPresetBox();
    presetBox.onChange = [this]
    {
        const int idx = presetBox.getSelectedItemIndex();
        if (idx >= 0) processor.loadFactoryPreset (idx);
    };

    viewport.setViewedComponent (&holder, false);
    viewport.setScrollBarsShown (true, true);
    viewport.setSingleStepSizes (60, 60);
    addAndMakeVisible (viewport);
    addChildComponent (navigator);
    navigator.setEnabledByUser (processor.viewState.map);
    canvas.onReveal = [this] (Rectangle<int> r) { showArea (r, false); };
    canvas.onFocus = [this] (Rectangle<int> r)
    {
        const float z = jmin (1.5f, (float) viewport.getMaximumVisibleHeight() * 0.96f / (float) r.getHeight(),
                                    (float) viewport.getMaximumVisibleWidth() * 0.96f / (float) r.getWidth());
        setZoom (z, viewport.getLocalBounds().getCentre());
        showArea (r, true);
    };

    // Zoom vor dem Fenster setzen, die Position danach
    const auto state = processor.viewState;
    holder.setZoom (state.zoom);
    zoomResetButton.setButtonText (String (roundToInt (holder.getZoom() * 100.0f)) + "%");

    setResizable (true, true);
    setResizeLimits (700, 450, 2800, 1800);
    setSize (state.width > 0 ? state.width : 1280, state.height > 0 ? state.height : 880);

    canvas.rebuild (processor.takeCompactRequest());
    viewport.setViewPosition (state.x, state.y);
    processor.addChangeListener (this);
    processor.getHistory().commit (processor.getPatch());
    startTimer (300);
}

void ModularEditor::timerCallback()
{
    // Aenderungen erst festhalten, wenn die Maus losgelassen ist: ein Zug = ein Schritt
    if (! ModifierKeys::getCurrentModifiersRealtime().isAnyMouseButtonDown())
        processor.getHistory().commit (processor.getPatch());
}

void ModularEditor::stepHistory (bool redo)
{
    auto& history = processor.getHistory();
    const bool changed = redo ? history.redo (processor.getPatch()) : history.undo (processor.getPatch());
    if (changed)
        canvas.rebuild();
}

bool ModularEditor::keyPressed (const KeyPress& key)
{
    if (browser.isVisible()) return false;
    const auto mods = key.getModifiers();
    const int code = key.getKeyCode();

    if (code == KeyPress::F1Key)     { showHelp(); return true; }
    if ((code == 'K' || code == 'k') && ! mods.isAnyModifierKeyDown()) { cableButton.onClick(); return true; }
    if (code == KeyPress::homeKey)   { fitAll(); return true; }
    if (code == KeyPress::returnKey) { openBrowser (viewCentre()); return true; }
    if (! mods.isCommandDown()) return false;

    if (code == 'Z' || code == 'z') { stepHistory (mods.isShiftDown()); return true; }
    if (code == 'Y' || code == 'y') { stepHistory (true); return true; }
    if (code == 'F' || code == 'f') { showJumpMenu(); return true; }
    if (code == 'S' || code == 's') { savePatch(); return true; }
    if (code == 'O' || code == 'o') { loadPatch(); return true; }
    if (code == '0') { setZoom (1.0f, viewport.getLocalBounds().getCentre()); return true; }
    if (code == '+' || code == '=' || code == KeyPress::numberPadAdd) { zoomInButton.onClick(); return true; }
    if (code == '-' || code == KeyPress::numberPadSubtract) { zoomOutButton.onClick(); return true; }
    return false;
}

Point<int> ModularEditor::viewCentre() const
{
    return (viewport.getViewPosition().toFloat() / holder.getZoom()).roundToInt()
         + Point<int> (roundToInt ((float) viewport.getWidth() * 0.4f / holder.getZoom()),
                       roundToInt ((float) viewport.getHeight() * 0.4f / holder.getZoom()));
}

void ModularEditor::fitAll()
{
    const auto content = canvas.contentBounds();
    const float z = jmin (1.0f, (float) viewport.getMaximumVisibleWidth() / (float) content.getWidth(),
                                (float) viewport.getMaximumVisibleHeight() / (float) content.getHeight());
    setZoom (z, {});
    viewport.setViewPosition (0, 0);
}

void ModularEditor::showArea (Rectangle<int> area, bool force)
{
    const float z = holder.getZoom();
    const auto r = (area.toFloat() * z).toNearestInt();
    if (! force && viewport.getViewArea().contains (r)) return;

    // zu grosse Module: am Anfang ausrichten, sonst zentrieren
    const int w = viewport.getMaximumVisibleWidth(), h = viewport.getMaximumVisibleHeight();
    viewport.setViewPosition (r.getWidth() > w ? r.getX() : r.getCentreX() - w / 2,
                              r.getHeight() > h ? r.getY() : r.getCentreY() - h / 2);
}

void ModularEditor::showJumpMenu()
{
    canvas.jumpMenu().showMenuAsync (PopupMenu::Options().withTargetComponent (jumpButton));
}

ModularEditor::~ModularEditor()
{
    const auto view = viewport.getViewPosition();
    processor.viewState = { getWidth(), getHeight(), view.x, view.y, holder.getZoom(), mapButton.getToggleState(), processor.viewState.cables };
    processor.removeChangeListener (this);
    stopTimer();
    PopupMenu::dismissAllActiveMenus();   // offene Menues zeigen sonst auf das Aussehen dieses Fensters
    setLookAndFeel (nullptr);
}

void ModularEditor::refreshPresetBox()
{
    presetBox.clear (dontSendNotification);
    for (int i = 0; i < processor.getNumPrograms(); ++i)
        presetBox.addItem (processor.getProgramName (i), i + 1);
    presetBox.setSelectedItemIndex (processor.getCurrentProgram(), dontSendNotification);
}

void ModularEditor::changeListenerCallback (ChangeBroadcaster*)
{
    canvas.rebuild (processor.takeCompactRequest());
    presetBox.setSelectedItemIndex (processor.getCurrentProgram(), dontSendNotification);
}

void ModularEditor::paint (Graphics& g)
{
    g.fillAll (ui::colours::background);
    g.setColour (Colour (0xff22222a));
    g.fillRect (0, 0, getWidth(), 40);
    g.setColour (Colours::black.withAlpha (0.8f));
    g.fillRect (0, 39, getWidth(), 1);
    g.setColour (Colour (0xff22222a));
    g.fillRect (0, getHeight() - 32, getWidth(), 32);
}

void ModularEditor::resized()
{
    auto r = getLocalBounds();
    auto bar = r.removeFromTop (40).reduced (8, 6);

    addButton.setBounds (bar.removeFromLeft (90));
    bar.removeFromLeft (8);
    presetBox.setBounds (bar.removeFromLeft (jlimit (100, 220, getWidth() - 592)));
    bar.removeFromLeft (8);
    loadButton.setBounds (bar.removeFromLeft (75));
    bar.removeFromLeft (4);
    saveButton.setBounds (bar.removeFromLeft (95));
    bar.removeFromLeft (4);
    clearButton.setBounds (bar.removeFromLeft (65));
    bar.removeFromLeft (12);
    undoButton.setBounds (bar.removeFromLeft (60));
    bar.removeFromLeft (4);
    redoButton.setBounds (bar.removeFromLeft (45));
    bar.removeFromLeft (8);
    rackButton.setBounds (bar.removeFromLeft (65));

    auto foot = r.removeFromBottom (32).reduced (8, 4);
    zoomInButton.setBounds (foot.removeFromRight (30));
    foot.removeFromRight (4);
    zoomResetButton.setBounds (foot.removeFromRight (58));
    foot.removeFromRight (4);
    zoomOutButton.setBounds (foot.removeFromRight (30));
    foot.removeFromRight (12);
    mapButton.setBounds (foot.removeFromRight (60));
    foot.removeFromRight (4);
    fitButton.setBounds (foot.removeFromRight (100));
    foot.removeFromRight (4);
    jumpButton.setBounds (foot.removeFromRight (90));
    foot.removeFromRight (8);
    helpButton.setBounds (foot.removeFromRight (30));
    foot.removeFromRight (4);
    cableButton.setBounds (foot.removeFromRight (100));
    foot.removeFromRight (4);
    optionsButton.setBounds (foot.removeFromRight (80));
    foot.removeFromRight (8);
    hint.setBounds (foot);
    hint.setVisible (foot.getWidth() > 130);

    viewport.setBounds (r);
    const float z = holder.getZoom();
    canvas.setMinimumSize ((int) ((float) (r.getWidth() - viewport.getScrollBarThickness()) / z),
                           (int) ((float) (r.getHeight() - viewport.getScrollBarThickness()) / z));
    navigator.setAnchor (r.reduced (viewport.getScrollBarThickness() + 8));
    browser.setBounds (getLocalBounds());
}

void ModularEditor::setZoom (float z, Point<int> anchor)
{
    const float oldZ = holder.getZoom();
    const auto canvasPt = (viewport.getViewPosition() + anchor).toFloat() / oldZ;
    holder.setZoom (z);
    const float nz = holder.getZoom();
    viewport.setViewPosition ((canvasPt * nz).roundToInt() - anchor);
    zoomResetButton.setButtonText (String (roundToInt (nz * 100.0f)) + "%");
    resized();
}

void ModularEditor::openBrowser (Point<int> canvasPos)
{
    browserPos = canvasPos;
    browser.setBounds (getLocalBounds());
    browser.open();
}

void ModularEditor::closeBrowser()
{
    browser.setVisible (false);
    canvas.grabKeyboardFocus();
}

void ModularEditor::setCableView (int mode)
{
    processor.viewState.cables = jlimit (0, 2, mode);
    canvas.setCableView (processor.viewState.cables);
    static const char* names[3] = { "Kabel: an", "Kabel: blass", "Kabel: aus" };
    cableButton.setButtonText (names[processor.viewState.cables]);
}

void ModularEditor::updateHint()
{
    const auto& o = ui::Settings::get();
    String text = o.wheelNav ? "Rad: scrollen, gedrueckt: verschieben" : "Ziehen: verschieben";
    text << (o.wheelZooms ? " | Shift+Rad: scrollen" : " | Strg+Rad: Zoom") << " | ? Hilfe";
    hint.setText (text, dontSendNotification);
}

void ModularEditor::showOptions()
{
    PopupMenu menu;
    SafePointer<ModularEditor> safe (this);
    auto option = [&menu, safe] (const char* name, bool ui::Settings::* member)
    {
        menu.addItem (name, true, ui::Settings::get().*member, [safe, member]
        {
            auto& o = ui::Settings::get();
            o.*member = ! (o.*member);
            o.save();
            if (safe != nullptr) { safe->updateHint(); safe->canvas.repaint(); }
        });
    };

    menu.addSectionHeader ("Maus");
    option ("Navigieren nur mit dem Mausrad", &ui::Settings::wheelNav);
    option ("Parameter nur mit linker Maustaste", &ui::Settings::leftOnly);
    option ("Mausrad zoomt (ohne Strg)", &ui::Settings::wheelZooms);
    option ("Beim Ziehen am Rand mitscrollen", &ui::Settings::edgeScroll);
    option ("Doppelklick auf Kopfzeile zoomt", &ui::Settings::headerZoom);

    menu.addSectionHeader ("Anzeige");
    option ("Tooltips", &ui::Settings::tooltips);
    option ("Buchsen-Info", &ui::Settings::portInfo);
    option ("Neue Module hervorheben", &ui::Settings::flash);
    menu.addItem (String::fromUTF8 ("\xc3\x9c" "bersichtskarte"), true, mapButton.getToggleState(),
                  [safe] { if (safe != nullptr) safe->mapButton.triggerClick(); });
    PopupMenu cables;
    static const char* names[3] = { "An", "Blass", "Aus" };
    for (int i = 0; i < 3; ++i)
        cables.addItem (names[i], true, processor.viewState.cables == i,
                        [safe, i] { if (safe != nullptr) safe->setCableView (i); });
    menu.addSubMenu ("Kabel", cables);

    menu.addSeparator();
    menu.addItem ("Standard wiederherstellen", [safe]
    {
        ui::Settings::get() = ui::Settings();
        ui::Settings::get().save();
        if (safe != nullptr) { safe->updateHint(); safe->canvas.repaint(); }
    });
    menu.showMenuAsync (PopupMenu::Options().withTargetComponent (optionsButton));
}

void ModularEditor::showHelp()
{
    const auto& o = ui::Settings::get();
    PopupMenu menu;
    auto row = [&menu] (const char* keys, const char* what) { menu.addItem (String (keys) + "   -   " + what, false, false, {}); };
    menu.addSectionHeader ("Ansicht");
    row ("Mausrad gedrueckt ziehen", "verschieben");
    if (! o.wheelNav) row ("Links ziehen auf Flaeche oder Frontplatte", "verschieben");
    row (o.wheelZooms ? "Mausrad" : "Strg+Mausrad", "Zoom (Strg +/-, Strg+0 = 100 %)");
    if (! o.wheelZooms) row ("Mausrad", "scrollen");
    row ("Shift+Mausrad", o.wheelZooms ? "scrollen" : "seitlich scrollen");
    row ("Pos1", "ganzes Rack zeigen");
    row ("Strg+F", "zu einem Modul springen");
    if (o.headerZoom) row ("Doppelklick auf Kopfzeile", "Modul heranzoomen");
    row ("K", "Kabel an / blass / aus");
    menu.addSectionHeader ("Module und Kabel");
    row ("Enter oder Doppelklick auf Flaeche", "Modul einfuegen");
    row ("Klick auf Modul", "auswaehlen, Kabel hervorheben");
    row ("Entf", "ausgewaehltes Modul oder Kabel loeschen");
    row ("Strg+D", "Modul duplizieren");
    row ("Rechtsklick auf Buchse", "Kabel dort entfernen");
    menu.addSectionHeader ("Regler und Dateien");
    row ("Links ziehen", "Wert aendern (Shift: fein)");
    row ("Doppelklick", "Standardwert");
    row (o.leftOnly ? "Alt+Klick" : "Rechtsklick", "Wert eingeben");
    row ("Strg+Z / Strg+Y", "rueckgaengig / wiederholen");
    row ("Strg+S / Strg+O", "Patch speichern / laden");
    menu.showMenuAsync (PopupMenu::Options().withTargetComponent (helpButton));
}

File ModularEditor::patchFolder()
{
    const auto note = File::getSpecialLocation (File::userApplicationDataDirectory).getChildFile ("ModularSynth").getChildFile ("folder.txt");
    const File folder (note.existsAsFile() ? note.loadFileAsString().trim() : String());
    return folder.isDirectory() ? folder : File::getSpecialLocation (File::userDocumentsDirectory);
}

void ModularEditor::rememberFolder (const File& patchFile)
{
    const auto note = File::getSpecialLocation (File::userApplicationDataDirectory).getChildFile ("ModularSynth").getChildFile ("folder.txt");
    note.getParentDirectory().createDirectory();
    note.replaceWithText (patchFile.getParentDirectory().getFullPathName());
}

void ModularEditor::savePatch()
{
    chooser = std::make_unique<FileChooser> ("Patch speichern",
                                             patchFolder().getChildFile ("patch.modpatch"),
                                             "*.modpatch");
    chooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::canSelectFiles
                              | FileBrowserComponent::warnAboutOverwriting,
                          [this] (const FileChooser& fc)
                          {
                              auto f = fc.getResult();
                              if (f == File()) return;
                              f = f.withFileExtension ("modpatch");
                              rememberFolder (f);
                              f.replaceWithText (processor.getPatch().toJson());
                          });
}

void ModularEditor::loadPatch()
{
    chooser = std::make_unique<FileChooser> ("Patch laden",
                                             patchFolder(),
                                             "*.modpatch;*.json");
    chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles,
                          [this] (const FileChooser& fc)
                          {
                              const auto f = fc.getResult();
                              if (! f.existsAsFile()) return;
                              rememberFolder (f);

                              if (! processor.loadPatchJson (f.loadFileAsString()))
                                  AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "Fehler",
                                                                    "Die Datei ist kein gueltiger Patch.");
                          });
}
