#pragma once

#include "PluginProcessor.h"
#include "GeminiTalkClient.h"

#include <juce_audio_utils/juce_audio_utils.h>

#include <array>
#include <memory>
#include <vector>

class ModulePanel;

class VoxSuiteAudioProcessorEditor final : public juce::AudioProcessorEditor,
                                           private juce::Timer
{
public:
    explicit VoxSuiteAudioProcessorEditor(VoxSuiteAudioProcessor& processor);
    ~VoxSuiteAudioProcessorEditor() override = default;

    void paint(juce::Graphics& graphics) override;
    void resized() override;

private:
    void timerCallback() override;
    void requestTalkPreset();
    void applyTalkPreset(const GeminiTalkClient::Result& result);

    VoxSuiteAudioProcessor& processor;
    juce::Label title;
    juce::Label subtitle;
    juce::Label meterText;
    juce::Label talkTitle;
    juce::Label talkStatus;
    juce::TextEditor apiKeyEditor;
    juce::TextEditor promptEditor;
    juce::TextButton talkButton{ "BUILD CHAIN" };
    std::array<std::unique_ptr<ModulePanel>, 12> modulePanels;

    float inputMeter = 0.0f;
    float outputMeter = 0.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(VoxSuiteAudioProcessorEditor)
};
