#pragma once

#include "VocalDsp.h"

#include <juce_audio_processors/juce_audio_processors.h>

class VoxSuiteAudioProcessor final : public juce::AudioProcessor
{
public:
    using ParameterState = juce::AudioProcessorValueTreeState;

    VoxSuiteAudioProcessor();
    ~VoxSuiteAudioProcessor() override = default;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages) override;
    using juce::AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override;

    const juce::String getName() const override;
    bool acceptsMidi() const override;
    bool producesMidi() const override;
    bool isMidiEffect() const override;
    double getTailLengthSeconds() const override;

    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram(int index) override;
    const juce::String getProgramName(int index) override;
    void changeProgramName(int index, const juce::String& newName) override;

    void getStateInformation(juce::MemoryBlock& destination) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    ParameterState parameters;
    float getInputMeter() const noexcept;
    float getOutputMeter() const noexcept;

private:
    static ParameterState::ParameterLayout createParameterLayout();
    float readParameter(const char* parameterId) const;
    VocalParameters readVocalParameters() const;

    VocalDsp dsp;
    std::atomic<float> inputMeter{ 0.0f };
    std::atomic<float> outputMeter{ 0.0f };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(VoxSuiteAudioProcessor)
};
