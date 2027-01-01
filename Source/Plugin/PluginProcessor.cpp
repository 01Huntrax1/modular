#include "PluginProcessor.h"
#include "UI/ModularEditor.h"

using namespace juce;

ModularProcessor::ModularProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", AudioChannelSet::stereo(), JucePlugin_IsSynth == 0)
                          .withOutput ("Output", AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
    for (int i = 0; i < mod::kNumMacros; ++i)
        macroParams[(size_t) i] = apvts.getRawParameterValue ("macro" + String (i + 1));

    // Startpatch; das Effekt-Plugin beginnt mit durchgeschleiftem Eingang (letztes Preset)
   #if ! JucePlugin_IsSynth
    currentProgram = getNumPrograms() - 1;
   #endif
    mod::factoryPresets()[(size_t) currentProgram].build (patch);
    compactNext = true;
}

AudioProcessorValueTreeState::ParameterLayout ModularProcessor::createLayout()
{
    AudioProcessorValueTreeState::ParameterLayout layout;
    for (int i = 1; i <= mod::kNumMacros; ++i)
        layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "macro" + String (i), 1 },
                                                           "Macro " + String (i),
                                                           NormalisableRange<float> (0.0f, 1.0f, 0.0f), 0.0f));
    return layout;
}

bool ModularProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    if (layouts.getMainOutputChannelSet() != AudioChannelSet::stereo())
        return false;

    const auto in = layouts.getMainInputChannelSet();
    return in.isDisabled() || in == AudioChannelSet::stereo() || in == AudioChannelSet::mono();
}

void ModularProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    inputCopy.setSize (2, jmax (samplesPerBlock, 1024));
    inputCopy.clear();
    scratchR.assign ((size_t) jmax (samplesPerBlock, 1024), 0.0f);
    patch.prepare (sampleRate);
}

void ModularProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer& midi)
{
    ScopedNoDenormals noDenormals;

    const int numSamples = buffer.getNumSamples();
    const int numOut = getTotalNumOutputChannels();
    const int numIn = getTotalNumInputChannels();

    for (int ch = numOut; ch < buffer.getNumChannels(); ++ch)
        buffer.clear (ch, 0, numSamples);

    // Host-Transport
    double bpm = 120.0, ppq = 0.0;
    bool playing = false, hasPos = false;
    int tsNum = 4, tsDen = 4;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto b = pos->getBpm()) bpm = *b;
            if (auto q = pos->getPpqPosition()) { ppq = *q; hasPos = true; }
            playing = pos->getIsPlaying();
            if (auto ts = pos->getTimeSignature()) { tsNum = ts->numerator; tsDen = ts->denominator; }
        }

    mod::ProcessContext ctx;
    ctx.midi = &midi;
    ctx.sampleRate = getSampleRate();
    ctx.bpm = bpm;
    ctx.hostPlaying = playing;
    ctx.hostHasPosition = hasPos;
    ctx.timeSigNumerator = tsNum;
    ctx.timeSigDenominator = tsDen;
    for (int i = 0; i < mod::kNumMacros; ++i)
        ctx.macros[(size_t) i] = macroParams[(size_t) i]->load();

    const auto* inBus = getBus (true, 0);
    const bool useInput = numIn > 0 && inBus != nullptr && inBus->isEnabled();

    const int maxSeg = inputCopy.getNumSamples();
    int done = 0;

    while (done < numSamples)
    {
        const int n = jmin (maxSeg, numSamples - done);

        ctx.blockStart = done;
        ctx.ppq = ppq + (double) done * bpm / (60.0 * getSampleRate());

        if (useInput)
        {
            // Der Host liefert Ein- und Ausgang im selben Puffer, daher vorher kopieren.
            inputCopy.copyFrom (0, 0, buffer, 0, done, n);
            inputCopy.copyFrom (1, 0, buffer, jmin (1, numIn - 1), done, n);
            ctx.inL = inputCopy.getReadPointer (0);
            ctx.inR = inputCopy.getReadPointer (1);
        }
        else
        {
            ctx.inL = ctx.inR = nullptr;
        }

        float* outL = buffer.getWritePointer (0) + done;
        float* outR = numOut > 1 ? buffer.getWritePointer (1) + done : scratchR.data();
        ctx.outL = outL;
        ctx.outR = outR;

        // Die Zeiger zeigen auf den Segmentanfang, blockStart haelt den Offset fuer die MIDI-Positionen.
        if (! patch.process (ctx, n))
        {
            FloatVectorOperations::clear (outL, n);
            if (numOut > 1) FloatVectorOperations::clear (outR, n);
        }

        done += n;
    }

    midi.clear();
}

AudioProcessorEditor* ModularProcessor::createEditor()
{
    return new ModularEditor (*this);
}

// ---------------------------------------------------------------------------
// Programme = Factory-Presets
// ---------------------------------------------------------------------------
int ModularProcessor::getNumPrograms() { return (int) mod::factoryPresets().size(); }

void ModularProcessor::setCurrentProgram (int index)
{
    if (index >= 0 && index < getNumPrograms())
        loadFactoryPreset (index);
}

const String ModularProcessor::getProgramName (int index)
{
    if (index >= 0 && index < getNumPrograms())
        return mod::factoryPresets()[(size_t) index].name;
    return {};
}

void ModularProcessor::notifyPatchReplaced()
{
    // Mit offenem Fenster raeumt erst dessen Neuaufbau die alten Module weg.
    if (getActiveEditor() == nullptr)
        patch.purgeRetired();
    sendChangeMessage();
}

void ModularProcessor::loadFactoryPreset (int index)
{
    currentProgram = index;
    mod::factoryPresets()[(size_t) index].build (patch);
    compactNext = true;
    notifyPatchReplaced();
}

void ModularProcessor::clearPatch()
{
    patch.clear();
    patch.addModule ("output", 0.0f, 16.0f);
    compactNext = true;
    notifyPatchReplaced();
}

bool ModularProcessor::loadPatchJson (const String& json)
{
    const bool ok = patch.fromJson (json);
    if (ok) notifyPatchReplaced();
    return ok;
}

// ---------------------------------------------------------------------------
// Zustand
// ---------------------------------------------------------------------------
void ModularProcessor::getStateInformation (MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("patch", patch.toJson(), nullptr);
    state.setProperty ("program", currentProgram, nullptr);

    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void ModularProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
    {
        auto state = ValueTree::fromXml (*xml);
        if (! state.isValid()) return;

        currentProgram = jlimit (0, getNumPrograms() - 1, (int) state.getProperty ("program", currentProgram));
        const String json = state["patch"].toString();
        state.removeProperty ("patch", nullptr);
        apvts.replaceState (state);

        if (json.isNotEmpty())
            patch.fromJson (json);

        notifyPatchReplaced();
    }
}

// Plugin-Einstiegspunkt
AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new ModularProcessor();
}
