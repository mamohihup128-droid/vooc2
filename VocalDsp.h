#pragma once

#include <juce_dsp/juce_dsp.h>

#include <array>
#include <vector>

struct VocalParameters
{
    bool tuneEnabled = false;
    bool gateEnabled = true;
    bool eqEnabled = true;
    bool compressorEnabled = true;
    bool deEsserEnabled = true;
    bool driveEnabled = false;
    bool doubleEnabled = false;
    bool chorusEnabled = false;
    bool delayEnabled = false;
    bool reverbEnabled = false;
    bool limiterEnabled = true;
    bool ghostEnabled = false;

    float tuneAmount = 0.8f;
    float tuneSpeedMs = 35.0f;
    int tuneKey = 0;
    int tuneScale = 1;

    float gateThresholdDb = -48.0f;
    float gateReleaseMs = 180.0f;

    float eqLowDb = 0.0f;
    float eqMidDb = 1.5f;
    float eqHighDb = 1.5f;

    float compressorThresholdDb = -20.0f;
    float compressorRatio = 3.0f;
    float compressorAttackMs = 10.0f;
    float compressorReleaseMs = 120.0f;

    float deEsserAmount = 0.55f;
    float deEsserThresholdDb = -30.0f;
    float driveAmount = 0.2f;
    float doubleMix = 0.25f;
    float chorusMix = 0.22f;
    float chorusRateHz = 0.6f;
    float delayMix = 0.18f;
    float delayTimeMs = 280.0f;
    float delayFeedback = 0.28f;
    float reverbMix = 0.2f;
    float reverbSize = 0.42f;
    float limiterCeilingDb = -1.0f;
    float ghostMix = 0.18f;
    float ghostTimeMs = 420.0f;
};

class VocalDsp
{
public:
    void prepare(double sampleRate, int maximumBlockSize, int channelCount);
    void reset();
    void process(juce::AudioBuffer<float>& buffer, const VocalParameters& parameters);

private:
    static constexpr int pitchWindowSize = 2048;
    static constexpr float minimumPitchHz = 70.0f;
    static constexpr float maximumPitchHz = 1000.0f;

    float detectPitchHz() const;
    float getCorrectionSemitones(float frequency, int key, int scale) const;
    float pitchShiftSample(int channel, float input, float semitones);
    float readInterpolated(const std::vector<float>& buffer, float delaySamples, int writePosition) const;
    float smooth(float current, float target, float timeMs, int samples) const;

    double sampleRate = 44100.0;
    int channels = 2;
    int delayWritePosition = 0;
    int doubleWritePosition = 0;
    int chorusWritePosition = 0;
    int ghostWritePosition = 0;
    int pitchSamplesWritten = 0;
    int pitchWindowWritePosition = 0;
    int pitchDecimationCounter = 0;
    int pitchSamplesSinceCheck = 0;
    float pitchCorrection = 0.0f;
    float detectedCorrectionSemitones = 0.0f;
    float gateEnvelope = 0.0f;
    float gateGain = 1.0f;
    float compressorEnvelope = 0.0f;
    std::array<float, 2> deEsserEnvelope{};
    float limiterEnvelope = 0.0f;
    float limiterGain = 1.0f;
    double doublePhase = 0.0;
    double chorusPhase = 0.0;
    double ghostPhase = 0.0;

    std::array<float, 2> eqLowState{};
    std::array<float, 2> eqMidState{};
    std::array<float, 2> sibilanceLowState{};
    std::array<double, 2> pitchShiftPhase{};
    std::array<double, 2> pitchModulationPhase{};
    std::array<std::vector<float>, 2> pitchDelay;
    std::array<std::vector<float>, 2> doubleDelay;
    std::array<std::vector<float>, 2> chorusDelay;
    std::array<std::vector<float>, 2> echoDelay;
    std::array<std::vector<float>, 2> ghostDelay;
    std::vector<float> pitchWindow;
    juce::AudioBuffer<float> reverbBuffer;
    juce::dsp::Reverb reverb;
};
