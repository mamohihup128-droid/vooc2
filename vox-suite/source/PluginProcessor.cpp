#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <algorithm>
#include <cmath>

namespace
{
using ParameterLayout = VoxSuiteAudioProcessor::ParameterState::ParameterLayout;

void addSwitch(ParameterLayout& layout, const char* id, const char* name, bool defaultValue)
{
    layout.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID{ id, 1 }, name, defaultValue));
}

void addFloat(ParameterLayout& layout, const char* id, const char* name,
              float minimum, float maximum, float step, float defaultValue, const char* suffix = "")
{
    juce::NormalisableRange<float> range(minimum, maximum, step);
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ id, 1 }, name, range, defaultValue, juce::AudioParameterFloatAttributes().withLabel(suffix)));
}
}

VoxSuiteAudioProcessor::VoxSuiteAudioProcessor()
    : AudioProcessor(BusesProperties()
        .withInput("Input", juce::AudioChannelSet::stereo(), true)
        .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      parameters(*this, nullptr, "VOXSUITE_PARAMETERS", createParameterLayout())
{
}

void VoxSuiteAudioProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    dsp.prepare(sampleRate, samplesPerBlock, getTotalNumOutputChannels());
    setLatencySamples(0);
}

void VoxSuiteAudioProcessor::releaseResources()
{
    dsp.reset();
}

bool VoxSuiteAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    const auto output = layouts.getMainOutputChannelSet();
    if (output != juce::AudioChannelSet::mono() && output != juce::AudioChannelSet::stereo())
        return false;
    return output == layouts.getMainInputChannelSet();
}

void VoxSuiteAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ignoreUnused(midiMessages);
    juce::ScopedNoDenormals noDenormals;

    const auto inputChannels = getTotalNumInputChannels();
    const auto outputChannels = getTotalNumOutputChannels();
    const auto samples = buffer.getNumSamples();

    for (int channel = inputChannels; channel < outputChannels; ++channel)
        buffer.clear(channel, 0, samples);

    float inputPeak = 0.0f;
    for (int channel = 0; channel < inputChannels; ++channel)
    {
        const auto* data = buffer.getReadPointer(channel);
        for (int sample = 0; sample < samples; ++sample)
            inputPeak = std::max(inputPeak, std::abs(data[sample]));
    }

    dsp.process(buffer, readVocalParameters());

    float outputPeak = 0.0f;
    for (int channel = 0; channel < outputChannels; ++channel)
    {
        const auto* data = buffer.getReadPointer(channel);
        for (int sample = 0; sample < samples; ++sample)
            outputPeak = std::max(outputPeak, std::abs(data[sample]));
    }
    inputMeter.store(inputPeak, std::memory_order_relaxed);
    outputMeter.store(outputPeak, std::memory_order_relaxed);
}

juce::AudioProcessorEditor* VoxSuiteAudioProcessor::createEditor()
{
    return new VoxSuiteAudioProcessorEditor(*this);
}

bool VoxSuiteAudioProcessor::hasEditor() const
{
    return true;
}

const juce::String VoxSuiteAudioProcessor::getName() const
{
    return JucePlugin_Name;
}

bool VoxSuiteAudioProcessor::acceptsMidi() const
{
    return false;
}

bool VoxSuiteAudioProcessor::producesMidi() const
{
    return false;
}

bool VoxSuiteAudioProcessor::isMidiEffect() const
{
    return false;
}

double VoxSuiteAudioProcessor::getTailLengthSeconds() const
{
    return 2.5;
}

int VoxSuiteAudioProcessor::getNumPrograms()
{
    return 1;
}

int VoxSuiteAudioProcessor::getCurrentProgram()
{
    return 0;
}

void VoxSuiteAudioProcessor::setCurrentProgram(int index)
{
    juce::ignoreUnused(index);
}

const juce::String VoxSuiteAudioProcessor::getProgramName(int index)
{
    juce::ignoreUnused(index);
    return {};
}

void VoxSuiteAudioProcessor::changeProgramName(int index, const juce::String& newName)
{
    juce::ignoreUnused(index, newName);
}

void VoxSuiteAudioProcessor::getStateInformation(juce::MemoryBlock& destination)
{
    if (auto xml = parameters.copyState().createXml())
        copyXmlToBinary(*xml, destination);
}

void VoxSuiteAudioProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary(data, sizeInBytes))
        if (xml->hasTagName(parameters.state.getType()))
            parameters.replaceState(juce::ValueTree::fromXml(*xml));
}

float VoxSuiteAudioProcessor::getInputMeter() const noexcept
{
    return inputMeter.load(std::memory_order_relaxed);
}

float VoxSuiteAudioProcessor::getOutputMeter() const noexcept
{
    return outputMeter.load(std::memory_order_relaxed);
}

float VoxSuiteAudioProcessor::readParameter(const char* parameterId) const
{
    if (const auto* value = parameters.getRawParameterValue(parameterId))
        return value->load(std::memory_order_relaxed);
    return 0.0f;
}

VocalParameters VoxSuiteAudioProcessor::readVocalParameters() const
{
    VocalParameters p;
    p.tuneEnabled = readParameter("tuneOn") > 0.5f;
    p.gateEnabled = readParameter("gateOn") > 0.5f;
    p.eqEnabled = readParameter("eqOn") > 0.5f;
    p.compressorEnabled = readParameter("compOn") > 0.5f;
    p.deEsserEnabled = readParameter("deEssOn") > 0.5f;
    p.driveEnabled = readParameter("driveOn") > 0.5f;
    p.doubleEnabled = readParameter("doubleOn") > 0.5f;
    p.chorusEnabled = readParameter("chorusOn") > 0.5f;
    p.delayEnabled = readParameter("delayOn") > 0.5f;
    p.reverbEnabled = readParameter("reverbOn") > 0.5f;
    p.limiterEnabled = readParameter("limitOn") > 0.5f;
    p.ghostEnabled = readParameter("ghostOn") > 0.5f;
    p.tuneAmount = readParameter("tuneAmount");
    p.tuneSpeedMs = readParameter("tuneSpeed");
    p.tuneKey = static_cast<int>(std::lround(readParameter("tuneKey")));
    p.tuneScale = static_cast<int>(std::lround(readParameter("tuneScale")));
    p.gateThresholdDb = readParameter("gateThreshold");
    p.gateReleaseMs = readParameter("gateRelease");
    p.eqLowDb = readParameter("eqLow");
    p.eqMidDb = readParameter("eqMid");
    p.eqHighDb = readParameter("eqHigh");
    p.compressorThresholdDb = readParameter("compThreshold");
    p.compressorRatio = readParameter("compRatio");
    p.compressorAttackMs = readParameter("compAttack");
    p.compressorReleaseMs = readParameter("compRelease");
    p.deEsserAmount = readParameter("deEssAmount");
    p.deEsserThresholdDb = readParameter("deEssThreshold");
    p.driveAmount = readParameter("driveAmount");
    p.doubleMix = readParameter("doubleMix");
    p.chorusMix = readParameter("chorusMix");
    p.chorusRateHz = readParameter("chorusRate");
    p.delayMix = readParameter("delayMix");
    p.delayTimeMs = readParameter("delayTime");
    p.delayFeedback = readParameter("delayFeedback");
    p.reverbMix = readParameter("reverbMix");
    p.reverbSize = readParameter("reverbSize");
    p.limiterCeilingDb = readParameter("limitCeiling");
    p.ghostMix = readParameter("ghostMix");
    p.ghostTimeMs = readParameter("ghostTime");
    return p;
}

VoxSuiteAudioProcessor::ParameterState::ParameterLayout VoxSuiteAudioProcessor::createParameterLayout()
{
    ParameterLayout layout;

    addSwitch(layout, "tuneOn", "Tune", false);
    addSwitch(layout, "gateOn", "Gate", true);
    addSwitch(layout, "eqOn", "EQ", true);
    addSwitch(layout, "compOn", "Compressor", true);
    addSwitch(layout, "deEssOn", "De-Esser", true);
    addSwitch(layout, "driveOn", "Drive", false);
    addSwitch(layout, "doubleOn", "Double", false);
    addSwitch(layout, "chorusOn", "Chorus", false);
    addSwitch(layout, "delayOn", "Delay", false);
    addSwitch(layout, "reverbOn", "Reverb", false);
    addSwitch(layout, "limitOn", "Limiter", true);
    addSwitch(layout, "ghostOn", "Ghost", false);

    addFloat(layout, "tuneAmount", "Tune Amount", 0.0f, 1.0f, 0.01f, 0.8f, "%");
    addFloat(layout, "tuneSpeed", "Tune Speed", 5.0f, 200.0f, 1.0f, 35.0f, "ms");
    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{ "tuneKey", 1 }, "Key",
        juce::StringArray{ "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }, 0));
    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{ "tuneScale", 1 }, "Scale",
        juce::StringArray{ "Chromatic", "Major", "Minor" }, 1));

    addFloat(layout, "gateThreshold", "Gate Threshold", -70.0f, -18.0f, 0.1f, -48.0f, "dB");
    addFloat(layout, "gateRelease", "Gate Release", 20.0f, 600.0f, 1.0f, 180.0f, "ms");
    addFloat(layout, "eqLow", "Low", -12.0f, 12.0f, 0.1f, 0.0f, "dB");
    addFloat(layout, "eqMid", "Presence", -12.0f, 12.0f, 0.1f, 1.5f, "dB");
    addFloat(layout, "eqHigh", "Air", -12.0f, 12.0f, 0.1f, 1.5f, "dB");
    addFloat(layout, "compThreshold", "Comp Threshold", -36.0f, 0.0f, 0.1f, -20.0f, "dB");
    addFloat(layout, "compRatio", "Comp Ratio", 1.0f, 12.0f, 0.1f, 3.0f, ":1");
    addFloat(layout, "compAttack", "Comp Attack", 0.1f, 100.0f, 0.1f, 10.0f, "ms");
    addFloat(layout, "compRelease", "Comp Release", 5.0f, 1000.0f, 1.0f, 120.0f, "ms");
    addFloat(layout, "deEssAmount", "De-Esser Amount", 0.0f, 1.0f, 0.01f, 0.55f, "%");
    addFloat(layout, "deEssThreshold", "De-Esser Threshold", -60.0f, -12.0f, 0.1f, -30.0f, "dB");
    addFloat(layout, "driveAmount", "Drive", 0.0f, 1.0f, 0.01f, 0.2f, "%");
    addFloat(layout, "doubleMix", "Double Mix", 0.0f, 0.65f, 0.01f, 0.25f, "%");
    addFloat(layout, "chorusMix", "Chorus Mix", 0.0f, 1.0f, 0.01f, 0.22f, "%");
    addFloat(layout, "chorusRate", "Chorus Rate", 0.1f, 5.0f, 0.01f, 0.6f, "Hz");
    addFloat(layout, "delayMix", "Delay Mix", 0.0f, 0.7f, 0.01f, 0.18f, "%");
    addFloat(layout, "delayTime", "Delay Time", 30.0f, 2400.0f, 1.0f, 280.0f, "ms");
    addFloat(layout, "delayFeedback", "Delay Feedback", 0.0f, 0.82f, 0.01f, 0.28f, "%");
    addFloat(layout, "reverbMix", "Reverb Mix", 0.0f, 1.0f, 0.01f, 0.2f, "%");
    addFloat(layout, "reverbSize", "Reverb Size", 0.0f, 1.0f, 0.01f, 0.42f, "%");
    addFloat(layout, "limitCeiling", "Limiter Ceiling", -12.0f, 0.0f, 0.1f, -1.0f, "dB");
    addFloat(layout, "ghostMix", "Ghost Mix", 0.0f, 0.6f, 0.01f, 0.18f, "%");
    addFloat(layout, "ghostTime", "Ghost Time", 100.0f, 1200.0f, 1.0f, 420.0f, "ms");

    return layout;
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new VoxSuiteAudioProcessor();
}
