#include "PluginEditor.h"

#include <algorithm>
#include <memory>
#include <thread>
#include <vector>

namespace
{
const auto backgroundColour = juce::Colour(0xff0c0e14);
const auto panelColour = juce::Colour(0xff171a23);
const auto accentColour = juce::Colour(0xffa58cff);
const auto mutedColour = juce::Colour(0xff9298a8);
const auto textColour = juce::Colour(0xfff4f3fb);

struct SliderSpec
{
    const char* id;
    const char* label;
    const char* suffix;
    float displayScale = 1.0f;
};

struct ChoiceSpec
{
    const char* id;
    const char* label;
    juce::StringArray choices;
};
}

class ModulePanel final : public juce::Component
{
public:
    ModulePanel(VoxSuiteAudioProcessor::ParameterState& state,
                const juce::String& moduleName,
                const char* enableId,
                std::vector<SliderSpec> sliderSpecs,
                std::vector<ChoiceSpec> choiceSpecs = {})
        : title(moduleName)
    {
        setOpaque(false);

        title.setFont(juce::Font(14.0f, juce::Font::bold));
        title.setColour(juce::Label::textColourId, textColour);
        addAndMakeVisible(title);

        enabled.setButtonText({});
        enabled.setTooltip("Enable or bypass " + moduleName);
        enabledAttachment = std::make_unique<VoxSuiteAudioProcessor::ParameterState::ButtonAttachment>(
            state, enableId, enabled);
        addAndMakeVisible(enabled);

        for (const auto& spec : sliderSpecs)
        {
            auto row = std::make_unique<SliderRow>();
            row->label.setText(spec.label, juce::dontSendNotification);
            row->label.setFont(juce::Font(10.5f));
            row->label.setColour(juce::Label::textColourId, mutedColour);
            row->label.setJustificationType(juce::Justification::centredLeft);

            row->slider.setSliderStyle(juce::Slider::LinearHorizontal);
            row->slider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 48, 17);
            row->slider.setColour(juce::Slider::trackColourId, accentColour);
            row->slider.setColour(juce::Slider::thumbColourId, textColour);
            row->slider.setColour(juce::Slider::textBoxTextColourId, textColour);
            row->slider.setColour(juce::Slider::textBoxBackgroundColourId, panelColour.brighter(0.12f));
            row->slider.setTextValueSuffix(spec.suffix);
            if (spec.displayScale != 1.0f)
            {
                const auto scale = spec.displayScale;
                row->slider.setNumDecimalPlacesToDisplay(0);
                row->slider.textFromValueFunction = [scale](double value)
                {
                    return juce::String(value * scale, 0);
                };
                row->slider.valueFromTextFunction = [scale](const juce::String& text)
                {
                    return text.getDoubleValue() / scale;
                };
            }
            row->attachment = std::make_unique<VoxSuiteAudioProcessor::ParameterState::SliderAttachment>(
                state, spec.id, row->slider);

            addAndMakeVisible(row->label);
            addAndMakeVisible(row->slider);
            sliders.push_back(std::move(row));
        }

        for (const auto& spec : choiceSpecs)
        {
            auto row = std::make_unique<ChoiceRow>();
            row->label.setText(spec.label, juce::dontSendNotification);
            row->label.setFont(juce::Font(10.5f));
            row->label.setColour(juce::Label::textColourId, mutedColour);
            row->label.setJustificationType(juce::Justification::centredLeft);

            row->combo.addItemList(spec.choices, 1);
            row->combo.setColour(juce::ComboBox::backgroundColourId, panelColour.brighter(0.12f));
            row->combo.setColour(juce::ComboBox::textColourId, textColour);
            row->combo.setColour(juce::ComboBox::outlineColourId, juce::Colours::transparentBlack);
            row->attachment = std::make_unique<VoxSuiteAudioProcessor::ParameterState::ComboBoxAttachment>(
                state, spec.id, row->combo);

            addAndMakeVisible(row->label);
            addAndMakeVisible(row->combo);
            choices.push_back(std::move(row));
        }
    }

    void paint(juce::Graphics& graphics) override
    {
        auto bounds = getLocalBounds().toFloat();
        graphics.setColour(panelColour);
        graphics.fillRoundedRectangle(bounds, 12.0f);
        graphics.setColour(juce::Colour(0xff2c303d));
        graphics.drawRoundedRectangle(bounds.reduced(0.5f), 12.0f, 1.0f);
    }

    void resized() override
    {
        auto bounds = getLocalBounds().reduced(12, 8);
        auto header = bounds.removeFromTop(23);
        enabled.setBounds(header.removeFromRight(24).withSizeKeepingCentre(18, 18));
        title.setBounds(header);

        const auto rowCount = static_cast<int>(sliders.size() + choices.size());
        if (rowCount == 0)
            return;

        const auto rowHeight = juce::jmax(18, bounds.getHeight() / rowCount);
        for (auto& row : sliders)
        {
            auto rowBounds = bounds.removeFromTop(rowHeight);
            row->label.setBounds(rowBounds.removeFromLeft(78));
            row->slider.setBounds(rowBounds);
        }
        for (auto& row : choices)
        {
            auto rowBounds = bounds.removeFromTop(rowHeight);
            row->label.setBounds(rowBounds.removeFromLeft(78));
            row->combo.setBounds(rowBounds);
        }
    }

private:
    struct SliderRow
    {
        juce::Label label;
        juce::Slider slider;
        std::unique_ptr<VoxSuiteAudioProcessor::ParameterState::SliderAttachment> attachment;
    };

    struct ChoiceRow
    {
        juce::Label label;
        juce::ComboBox combo;
        std::unique_ptr<VoxSuiteAudioProcessor::ParameterState::ComboBoxAttachment> attachment;
    };

    juce::Label title;
    juce::ToggleButton enabled;
    std::unique_ptr<VoxSuiteAudioProcessor::ParameterState::ButtonAttachment> enabledAttachment;
    std::vector<std::unique_ptr<SliderRow>> sliders;
    std::vector<std::unique_ptr<ChoiceRow>> choices;
};

namespace
{
void drawMeter(juce::Graphics& graphics, juce::Rectangle<int> bounds, float value, const juce::String& label)
{
    graphics.setColour(juce::Colour(0xff181b25));
    graphics.fillRoundedRectangle(bounds.toFloat(), 6.0f);
    auto fill = bounds.reduced(3);
    fill.setWidth(static_cast<int>(fill.getWidth() * juce::jlimit(0.0f, 1.0f, value)));
    graphics.setColour(value > 0.92f ? juce::Colour(0xffff6f7d) : accentColour);
    graphics.fillRoundedRectangle(fill.toFloat(), 4.0f);
    graphics.setColour(textColour);
    graphics.setFont(10.0f);
    graphics.drawText(label, bounds, juce::Justification::centred, false);
}
}

VoxSuiteAudioProcessorEditor::VoxSuiteAudioProcessorEditor(VoxSuiteAudioProcessor& owner)
    : AudioProcessorEditor(&owner), processor(owner)
{
    setSize(1120, 790);
    setResizable(true, true);
    setResizeLimits(880, 650, 1600, 1200);

    title.setText("VOXSUITE", juce::dontSendNotification);
    title.setFont(juce::Font(25.0f, juce::Font::bold));
    title.setColour(juce::Label::textColourId, textColour);
    addAndMakeVisible(title);

    subtitle.setText("VOCAL PROCESSOR  /  VST3", juce::dontSendNotification);
    subtitle.setFont(juce::Font(10.0f, juce::Font::bold));
    subtitle.setColour(juce::Label::textColourId, mutedColour);
    addAndMakeVisible(subtitle);

    meterText.setText("INPUT                              OUTPUT", juce::dontSendNotification);
    meterText.setFont(juce::Font(9.0f, juce::Font::bold));
    meterText.setColour(juce::Label::textColourId, mutedColour);
    meterText.setJustificationType(juce::Justification::centredRight);
    addAndMakeVisible(meterText);

    modulePanels[0] = std::make_unique<ModulePanel>(processor.parameters, "TUNE", "tuneOn",
        std::vector<SliderSpec>{ { "tuneAmount", "Amount", "%", 100.0f }, { "tuneSpeed", "Speed", " ms" } },
        std::vector<ChoiceSpec>{
            { "tuneKey", "Key", { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" } },
            { "tuneScale", "Scale", { "Chromatic", "Major", "Minor" } }
        });
    modulePanels[1] = std::make_unique<ModulePanel>(processor.parameters, "GATE", "gateOn",
        std::vector<SliderSpec>{ { "gateThreshold", "Threshold", " dB" }, { "gateRelease", "Release", " ms" } });
    modulePanels[2] = std::make_unique<ModulePanel>(processor.parameters, "EQ", "eqOn",
        std::vector<SliderSpec>{ { "eqLow", "Low", " dB" }, { "eqMid", "Presence", " dB" }, { "eqHigh", "Air", " dB" } });
    modulePanels[3] = std::make_unique<ModulePanel>(processor.parameters, "COMPRESSOR", "compOn",
        std::vector<SliderSpec>{
            { "compThreshold", "Threshold", " dB" },
            { "compRatio", "Ratio", ":1" },
            { "compAttack", "Attack", " ms" },
            { "compRelease", "Release", " ms" }
        });
    modulePanels[4] = std::make_unique<ModulePanel>(processor.parameters, "DE-ESSER", "deEssOn",
        std::vector<SliderSpec>{ { "deEssAmount", "Amount", "%", 100.0f }, { "deEssThreshold", "Threshold", " dB" } });
    modulePanels[5] = std::make_unique<ModulePanel>(processor.parameters, "DRIVE", "driveOn",
        std::vector<SliderSpec>{ { "driveAmount", "Saturation", "%", 100.0f } });
    modulePanels[6] = std::make_unique<ModulePanel>(processor.parameters, "DOUBLE", "doubleOn",
        std::vector<SliderSpec>{ { "doubleMix", "Blend", "%", 100.0f } });
    modulePanels[7] = std::make_unique<ModulePanel>(processor.parameters, "CHORUS", "chorusOn",
        std::vector<SliderSpec>{ { "chorusMix", "Blend", "%", 100.0f }, { "chorusRate", "Rate", " Hz" } });
    modulePanels[8] = std::make_unique<ModulePanel>(processor.parameters, "DELAY", "delayOn",
        std::vector<SliderSpec>{
            { "delayMix", "Blend", "%", 100.0f },
            { "delayTime", "Time", " ms" },
            { "delayFeedback", "Feedback", "%", 100.0f }
        });
    modulePanels[9] = std::make_unique<ModulePanel>(processor.parameters, "REVERB", "reverbOn",
        std::vector<SliderSpec>{ { "reverbMix", "Blend", "%", 100.0f }, { "reverbSize", "Size", "%", 100.0f } });
    modulePanels[10] = std::make_unique<ModulePanel>(processor.parameters, "LIMIT", "limitOn",
        std::vector<SliderSpec>{ { "limitCeiling", "Ceiling", " dB" } });
    modulePanels[11] = std::make_unique<ModulePanel>(processor.parameters, "GHOST", "ghostOn",
        std::vector<SliderSpec>{ { "ghostMix", "Blend", "%", 100.0f }, { "ghostTime", "Tail", " ms" } });

    for (auto& panel : modulePanels)
        addAndMakeVisible(*panel);

    talkTitle.setText("TALK  /  GEMINI FLASH", juce::dontSendNotification);
    talkTitle.setFont(juce::Font(12.0f, juce::Font::bold));
    talkTitle.setColour(juce::Label::textColourId, textColour);
    addAndMakeVisible(talkTitle);

    apiKeyEditor.setTextToShowWhenEmpty("Gemini API key", mutedColour);
    apiKeyEditor.setPasswordCharacter(0x2022);
    apiKeyEditor.setMultiLine(false);
    apiKeyEditor.setReturnKeyStartsNewLine(false);
    apiKeyEditor.setColour(juce::TextEditor::backgroundColourId, panelColour.brighter(0.08f));
    apiKeyEditor.setColour(juce::TextEditor::textColourId, textColour);
    apiKeyEditor.setColour(juce::TextEditor::outlineColourId, juce::Colour(0xff353949));
    apiKeyEditor.setTooltip("The key stays in memory for this plugin session and is not saved with the DAW project.");
    addAndMakeVisible(apiKeyEditor);

    promptEditor.setTextToShowWhenEmpty("Describe the vocal sound you want, e.g. warm, clear and upfront", mutedColour);
    promptEditor.setMultiLine(false);
    promptEditor.setReturnKeyStartsNewLine(false);
    promptEditor.setColour(juce::TextEditor::backgroundColourId, panelColour.brighter(0.08f));
    promptEditor.setColour(juce::TextEditor::textColourId, textColour);
    promptEditor.setColour(juce::TextEditor::outlineColourId, juce::Colour(0xff353949));
    addAndMakeVisible(promptEditor);

    talkButton.setColour(juce::TextButton::buttonColourId, accentColour);
    talkButton.setColour(juce::TextButton::textColourOffId, backgroundColour);
    talkButton.onClick = [this] { requestTalkPreset(); };
    addAndMakeVisible(talkButton);

    talkStatus.setText("Your API key is not stored in presets or DAW project files.", juce::dontSendNotification);
    talkStatus.setFont(juce::Font(10.0f));
    talkStatus.setColour(juce::Label::textColourId, mutedColour);
    addAndMakeVisible(talkStatus);

    startTimerHz(20);
}

void VoxSuiteAudioProcessorEditor::paint(juce::Graphics& graphics)
{
    graphics.fillAll(backgroundColour);

    const auto meterArea = getLocalBounds().reduced(22, 0).withTop(51).withHeight(28);
    const auto meterWidth = juce::jmax(80, (meterArea.getWidth() - 150) / 2);
    drawMeter(graphics, { meterArea.getX(), meterArea.getY(), meterWidth, 18 }, inputMeter, "INPUT");
    drawMeter(graphics, { meterArea.getX() + meterWidth + 10, meterArea.getY(), meterWidth, 18 }, outputMeter, "OUTPUT");

    auto talkBounds = getLocalBounds().reduced(20).removeFromBottom(114);
    graphics.setColour(panelColour);
    graphics.fillRoundedRectangle(talkBounds.toFloat(), 12.0f);
    graphics.setColour(juce::Colour(0xff2c303d));
    graphics.drawRoundedRectangle(talkBounds.toFloat().reduced(0.5f), 12.0f, 1.0f);
}

void VoxSuiteAudioProcessorEditor::resized()
{
    auto area = getLocalBounds().reduced(20, 14);
    auto header = area.removeFromTop(38);
    title.setBounds(header.removeFromLeft(190));
    subtitle.setBounds(header.removeFromLeft(260));
    meterText.setBounds(header.removeFromRight(300));

    area.removeFromTop(34);
    auto talkArea = area.removeFromBottom(114).reduced(14, 8);
    talkTitle.setBounds(talkArea.removeFromTop(22));
    auto inputRow = talkArea.removeFromTop(36);
    apiKeyEditor.setBounds(inputRow.removeFromLeft(205).reduced(0, 2));
    inputRow.removeFromLeft(10);
    talkButton.setBounds(inputRow.removeFromRight(132).reduced(0, 2));
    promptEditor.setBounds(inputRow.reduced(0, 2));
    talkStatus.setBounds(talkArea.removeFromTop(18));

    area.removeFromBottom(10);
    const auto columnGap = 10;
    const auto rowGap = 9;
    const auto panelWidth = (area.getWidth() - columnGap * 2) / 3;
    const auto panelHeight = (area.getHeight() - rowGap * 3) / 4;

    for (int index = 0; index < static_cast<int>(modulePanels.size()); ++index)
    {
        const auto column = index % 3;
        const auto row = index / 3;
        modulePanels[static_cast<size_t>(index)]->setBounds(
            area.getX() + column * (panelWidth + columnGap),
            area.getY() + row * (panelHeight + rowGap),
            panelWidth,
            panelHeight);
    }
}

void VoxSuiteAudioProcessorEditor::timerCallback()
{
    inputMeter = std::max(processor.getInputMeter(), inputMeter * 0.86f);
    outputMeter = std::max(processor.getOutputMeter(), outputMeter * 0.86f);
    repaint();
}

void VoxSuiteAudioProcessorEditor::requestTalkPreset()
{
    const auto apiKey = apiKeyEditor.getText().trim();
    const auto description = promptEditor.getText().trim();
    if (apiKey.isEmpty())
    {
        talkStatus.setText("Enter a Google Gemini API key to create a chain.", juce::dontSendNotification);
        return;
    }
    if (description.isEmpty())
    {
        talkStatus.setText("Describe the vocal sound you want first.", juce::dontSendNotification);
        return;
    }

    talkButton.setEnabled(false);
    talkStatus.setColour(juce::Label::textColourId, mutedColour);
    talkStatus.setText("Asking Gemini Flash for a starting chain…", juce::dontSendNotification);

    juce::Component::SafePointer<VoxSuiteAudioProcessorEditor> safeEditor(this);
    std::thread([safeEditor, apiKey, description]
    {
        auto result = GeminiTalkClient::generate(apiKey, description);
        juce::MessageManager::callAsync([safeEditor, result = std::move(result)]() mutable
        {
            if (safeEditor != nullptr)
                safeEditor->applyTalkPreset(result);
        });
    }).detach();
}

void VoxSuiteAudioProcessorEditor::applyTalkPreset(const GeminiTalkClient::Result& result)
{
    talkButton.setEnabled(true);
    if (!result.succeeded)
    {
        talkStatus.setColour(juce::Label::textColourId, juce::Colour(0xffff8490));
        talkStatus.setText(result.error, juce::dontSendNotification);
        return;
    }

    static constexpr const char* parameterIds[] = {
        "tuneOn", "gateOn", "eqOn", "compOn", "deEssOn", "driveOn", "doubleOn",
        "chorusOn", "delayOn", "reverbOn", "limitOn", "ghostOn",
        "tuneAmount", "tuneSpeed", "tuneKey", "tuneScale", "gateThreshold", "gateRelease",
        "eqLow", "eqMid", "eqHigh", "compThreshold", "compRatio", "compAttack", "compRelease",
        "deEssAmount", "deEssThreshold", "driveAmount", "doubleMix", "chorusMix", "chorusRate",
        "delayMix", "delayTime", "delayFeedback", "reverbMix", "reverbSize", "limitCeiling",
        "ghostMix", "ghostTime"
    };

    for (const auto* id : parameterIds)
    {
        const auto value = result.settings.getProperty(juce::Identifier(id), juce::var());
        if (value.isVoid())
            continue;

        const auto requestedValue = value.isBool()
                                  ? (static_cast<bool>(value) ? 1.0f : 0.0f)
                                  : static_cast<float>(static_cast<double>(value));
        if (auto* parameter = processor.parameters.getParameter(id))
        {
            const auto normalized = parameter->convertTo0to1(requestedValue);
            parameter->setValueNotifyingHost(normalized);
        }
    }

    talkStatus.setColour(juce::Label::textColourId, juce::Colour(0xffa9e6c3));
    talkStatus.setText("Chain applied in the plugin's fixed order. " + result.summary,
                       juce::dontSendNotification);
}
