#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "Look.h"
#include "PatchCanvas.h"
#include "Plugin/PluginProcessor.h"

class ModularEditor : public juce::AudioProcessorEditor,
                      private juce::ChangeListener
{
public:
    explicit ModularEditor (ModularProcessor&);
    ~ModularEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void refreshPresetBox();
    void savePatch();
    void loadPatch();

    ModularProcessor& processor;
    ui::ModularLookAndFeel lookAndFeel;

    juce::TextButton addButton { "+ Modul" }, loadButton { "Laden..." }, saveButton { "Speichern..." },
                     clearButton { "Leeren" };
    juce::ComboBox presetBox;
    juce::Label hint;

    PatchCanvas canvas;
    juce::Viewport viewport;
    std::unique_ptr<juce::FileChooser> chooser;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ModularEditor)
};
