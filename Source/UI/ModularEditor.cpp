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

    hint.setText ("Von Buchse zu Buchse ziehen = Kabel | Rechtsklick = Menue | Entf = Kabel loeschen",
                  dontSendNotification);
    hint.setColour (Label::textColourId, ui::colours::textDim);
    hint.setJustificationType (Justification::centredRight);

    addButton.onClick = [this]
    {
        const auto pos = viewport.getViewPosition() + Point<int> (40, 40);
        canvas.showAddMenu (pos);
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

    viewport.setViewedComponent (&canvas, false);
    viewport.setScrollBarsShown (true, true);
    addAndMakeVisible (viewport);

    setResizable (true, true);
    setResizeLimits (700, 450, 2400, 1600);
    setSize (1180, 720);

    processor.addChangeListener (this);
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
    canvas.rebuild();
    presetBox.setSelectedItemIndex (processor.getCurrentProgram(), dontSendNotification);
}

void ModularEditor::paint (Graphics& g)
{
    g.fillAll (ui::colours::background);
    g.setGradientFill (ColourGradient (Colour (0xff3a3c42), 0.0f, 0.0f, Colour (0xff25272b), 0.0f, 40.0f, false));
    g.fillRect (0, 0, getWidth(), 40);
    g.setColour (Colours::white.withAlpha (0.15f));
    g.fillRect (0, 0, getWidth(), 1);
    g.setColour (Colours::black.withAlpha (0.7f));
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
    hint.setBounds (bar);

    viewport.setBounds (r);
    canvas.setMinimumSize (r.getWidth() - viewport.getScrollBarThickness(),
                           r.getHeight() - viewport.getScrollBarThickness());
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
