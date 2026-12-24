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

    hint.setText ("Doppelklick: Modul | Rechtsklick: Reihen | Strg+Mausrad: Zoom",
                  dontSendNotification);
    hint.setColour (Label::textColourId, ui::colours::textDim);
    hint.setJustificationType (Justification::centredRight);

    addButton.onClick = [this]
    {
        const float z = holder.getZoom();
        openBrowser ((viewport.getViewPosition() + Point<int> (40, 40)) / z);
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
    addAndMakeVisible (viewport);

    setResizable (true, true);
    setResizeLimits (700, 450, 2800, 1800);
    setSize (1280, 880);

    canvas.rebuild (processor.takeCompactRequest());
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
    const auto mods = key.getModifiers();
    if (! mods.isCommandDown()) return false;
    const int code = key.getKeyCode();
    if (code == 'Z' || code == 'z') { stepHistory (mods.isShiftDown()); return true; }
    if (code == 'Y' || code == 'y') { stepHistory (true); return true; }
    return false;
}

ModularEditor::~ModularEditor()
{
    processor.removeChangeListener (this);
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
}

void ModularEditor::resized()
{
    auto r = getLocalBounds();
    auto bar = r.removeFromTop (40).reduced (8, 6);

    addButton.setBounds (bar.removeFromLeft (90));
    bar.removeFromLeft (8);
    presetBox.setBounds (bar.removeFromLeft (190));
    bar.removeFromLeft (8);
    loadButton.setBounds (bar.removeFromLeft (90));
    bar.removeFromLeft (4);
    saveButton.setBounds (bar.removeFromLeft (110));
    bar.removeFromLeft (4);
    clearButton.setBounds (bar.removeFromLeft (80));
    zoomInButton.setBounds (bar.removeFromRight (30));
    bar.removeFromRight (4);
    zoomResetButton.setBounds (bar.removeFromRight (58));
    bar.removeFromRight (4);
    zoomOutButton.setBounds (bar.removeFromRight (30));
    bar.removeFromRight (10);
    bar.removeFromLeft (12);
    undoButton.setBounds (bar.removeFromLeft (70));
    bar.removeFromLeft (4);
    redoButton.setBounds (bar.removeFromLeft (50));
    bar.removeFromLeft (8);
    rackButton.setBounds (bar.removeFromLeft (70));
    bar.removeFromLeft (8);
    hint.setBounds (bar);

    viewport.setBounds (r);
    const float z = holder.getZoom();
    canvas.setMinimumSize ((int) ((float) (r.getWidth() - viewport.getScrollBarThickness()) / z),
                           (int) ((float) (r.getHeight() - viewport.getScrollBarThickness()) / z));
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

void ModularEditor::savePatch()
{
    chooser = std::make_unique<FileChooser> ("Patch speichern",
                                             File::getSpecialLocation (File::userDocumentsDirectory)
                                                 .getChildFile ("patch.modpatch"),
                                             "*.modpatch");
    chooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::canSelectFiles
                              | FileBrowserComponent::warnAboutOverwriting,
                          [this] (const FileChooser& fc)
                          {
                              auto f = fc.getResult();
                              if (f == File()) return;
                              f = f.withFileExtension ("modpatch");
                              f.replaceWithText (processor.getPatch().toJson());
                          });
}

void ModularEditor::loadPatch()
{
    chooser = std::make_unique<FileChooser> ("Patch laden",
                                             File::getSpecialLocation (File::userDocumentsDirectory),
                                             "*.modpatch;*.json");
    chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles,
                          [this] (const FileChooser& fc)
                          {
                              const auto f = fc.getResult();
                              if (! f.existsAsFile()) return;

                              if (! processor.loadPatchJson (f.loadFileAsString()))
                                  AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "Fehler",
                                                                    "Die Datei ist kein gueltiger Patch.");
                          });
}
