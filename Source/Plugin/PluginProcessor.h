#pragma once

#include "Engine/History.h"
#include <juce_audio_processors/juce_audio_processors.h>

#include "Engine/Patch.h"
#include "Engine/Presets.h"

class ModularProcessor : public juce::AudioProcessor,
                         public juce::ChangeBroadcaster
{
public:
    ModularProcessor();
    ~ModularProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 5.0; }

    int getNumPrograms() override;
    int getCurrentProgram() override { return currentProgram; }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    /** Ansicht des Editors, damit sie beim erneuten Oeffnen des Fensters erhalten bleibt. */
    struct ViewState
    {
        int width = 0, height = 0, x = 0, y = 0;
        float zoom = 1.0f;
        bool map = true;
        int cables = 0;
    } viewState;

    mod::History& getHistory() { return history; }
    mod::Patch& getPatch() { return patch; }
    juce::AudioProcessorValueTreeState& getParameters() { return apvts; }

    /** Ersetzt den Patch (Message-Thread) und benachrichtigt den Editor. */
    bool loadPatchJson (const juce::String& json);
    void loadFactoryPreset (int index);
    void clearPatch();

    /** True genau einmal nach dem Laden eines Factory-Presets: Editor schliesst dann Luecken im Rack. */
    bool takeCompactRequest() { return compactNext.exchange (false); }

private:
    void notifyPatchReplaced();
    mod::History history;
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    mod::Patch patch;
    juce::AudioProcessorValueTreeState apvts;
    std::array<std::atomic<float>*, mod::kNumMacros> macroParams {};

    juce::AudioBuffer<float> inputCopy;
    std::vector<float> scratchR;
    int currentProgram = 1;
    std::atomic<bool> compactNext { false };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ModularProcessor)
};
