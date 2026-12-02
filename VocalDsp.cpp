#include "VocalDsp.h"

#include <algorithm>
#include <cmath>

namespace
{
constexpr float pi = 3.14159265358979323846f;

float dbToGain(float decibels)
{
    return std::pow(10.0f, decibels / 20.0f);
}

float onePoleCoefficient(double frequency, double rate)
{
    return static_cast<float>(1.0 - std::exp(-2.0 * juce::MathConstants<double>::pi * frequency / rate));
}

float wrapPhase(float phase)
{
    while (phase < 0.0f)
        phase += 1.0f;
    while (phase >= 1.0f)
        phase -= 1.0f;
    return phase;
}
}

void VocalDsp::prepare(double newSampleRate, int maximumBlockSize, int channelCount)
{
    sampleRate = std::max(8000.0, newSampleRate);
    channels = juce::jlimit(1, 2, channelCount);

    const auto delayCapacity = static_cast<size_t>(std::ceil(sampleRate * 2.5)) + 8;
    const auto shortCapacity = static_cast<size_t>(std::ceil(sampleRate * 0.12)) + 8;
    const auto ghostCapacity = static_cast<size_t>(std::ceil(sampleRate * 1.2)) + 8;

    for (int channel = 0; channel < 2; ++channel)
    {
        pitchDelay[static_cast<size_t>(channel)].assign(4096, 0.0f);
        doubleDelay[static_cast<size_t>(channel)].assign(shortCapacity, 0.0f);
        chorusDelay[static_cast<size_t>(channel)].assign(shortCapacity, 0.0f);
        echoDelay[static_cast<size_t>(channel)].assign(delayCapacity, 0.0f);
        ghostDelay[static_cast<size_t>(channel)].assign(ghostCapacity, 0.0f);
    }

    pitchWindow.assign(pitchWindowSize, 0.0f);
    reverbBuffer.setSize(channels, maximumBlockSize, false, true, false);

    juce::dsp::ProcessSpec spec;
    spec.sampleRate = sampleRate;
    spec.maximumBlockSize = static_cast<juce::uint32>(std::max(1, maximumBlockSize));
    spec.numChannels = static_cast<juce::uint32>(channels);
    reverb.prepare(spec);
    reset();
}

void VocalDsp::reset()
{
    for (auto* memories : { &pitchDelay, &doubleDelay, &chorusDelay, &echoDelay, &ghostDelay })
        for (auto& channelBuffer : *memories)
            std::fill(channelBuffer.begin(), channelBuffer.end(), 0.0f);

    std::fill(pitchWindow.begin(), pitchWindow.end(), 0.0f);
    eqLowState.fill(0.0f);
    eqMidState.fill(0.0f);
    sibilanceLowState.fill(0.0f);
    pitchShiftPhase.fill(0.0);
    pitchSamplesWritten = 0;
    pitchWindowWritePosition = 0;
    pitchDecimationCounter = 0;
    pitchSamplesSinceCheck = 0;
    pitchCorrection = 0.0f;
    detectedCorrectionSemitones = 0.0f;
    gateEnvelope = 0.0f;
    gateGain = 1.0f;
    compressorEnvelope = 0.0f;
    deEsserEnvelope.fill(0.0f);
    limiterEnvelope = 0.0f;
    limiterGain = 1.0f;
    delayWritePosition = 0;
    doubleWritePosition = 0;
    chorusWritePosition = 0;
    ghostWritePosition = 0;
    doublePhase = 0.0;
    chorusPhase = 0.0;
    ghostPhase = 0.0;
    pitchModulationPhase.fill(0.0);
    reverb.reset();
}

float VocalDsp::smooth(float current, float target, float timeMs, int samples) const
{
    const auto timeSeconds = std::max(0.0001f, timeMs * 0.001f);
    const auto coefficient = std::exp(-static_cast<float>(samples) / static_cast<float>(sampleRate * timeSeconds));
    return target + coefficient * (current - target);
}

float VocalDsp::detectPitchHz() const
{
    if (pitchSamplesWritten < pitchWindowSize)
        return 0.0f;

    const auto pitchSampleRate = sampleRate / 4.0;
    const auto minimumLag = juce::jmax(2, static_cast<int>(pitchSampleRate / maximumPitchHz));
    const auto maximumLag = juce::jmin(pitchWindowSize / 2, static_cast<int>(pitchSampleRate / minimumPitchHz));
    float bestCorrelation = 0.0f;
    int bestLag = 0;

    for (int lag = minimumLag; lag <= maximumLag; ++lag)
    {
        double cross = 0.0;
        double energyA = 0.0;
        double energyB = 0.0;
        const auto length = pitchWindowSize - lag;

        for (int index = 0; index < length; ++index)
        {
            const auto a = pitchWindow[static_cast<size_t>((pitchWindowWritePosition + index) % pitchWindowSize)];
            const auto b = pitchWindow[static_cast<size_t>((pitchWindowWritePosition + index + lag) % pitchWindowSize)];
            cross += static_cast<double>(a) * b;
            energyA += static_cast<double>(a) * a;
            energyB += static_cast<double>(b) * b;
        }

        const auto denominator = std::sqrt(energyA * energyB);
        const auto correlation = denominator > 1.0e-9 ? static_cast<float>(cross / denominator) : 0.0f;
        if (correlation > bestCorrelation)
        {
            bestCorrelation = correlation;
            bestLag = lag;
        }
    }

    if (bestLag == 0 || bestCorrelation < 0.38f)
        return 0.0f;

    return static_cast<float>(pitchSampleRate / bestLag);
}

float VocalDsp::getCorrectionSemitones(float frequency, int key, int scale) const
{
    if (frequency < minimumPitchHz || frequency > maximumPitchHz)
        return 0.0f;

    static constexpr int majorScale[] = { 0, 2, 4, 5, 7, 9, 11 };
    static constexpr int minorScale[] = { 0, 2, 3, 5, 7, 8, 10 };
    const auto midiNote = 69.0f + 12.0f * std::log2(frequency / 440.0f);
    const auto roundedMidi = static_cast<int>(std::lround(midiNote));
    const auto tonic = juce::jlimit(0, 11, key);
    auto bestMidi = roundedMidi;
    auto bestDistance = 1000.0f;

    for (int candidate = roundedMidi - 6; candidate <= roundedMidi + 6; ++candidate)
    {
        const auto noteClass = ((candidate - tonic) % 12 + 12) % 12;
        bool allowed = scale == 0;
        if (scale == 1)
            allowed = std::find(std::begin(majorScale), std::end(majorScale), noteClass) != std::end(majorScale);
        else if (scale == 2)
            allowed = std::find(std::begin(minorScale), std::end(minorScale), noteClass) != std::end(minorScale);

        const auto distance = std::abs(midiNote - static_cast<float>(candidate));
        if (allowed && distance < bestDistance)
        {
            bestDistance = distance;
            bestMidi = candidate;
        }
    }

    return juce::jlimit(-6.0f, 6.0f, static_cast<float>(bestMidi) - midiNote);
}

float VocalDsp::readInterpolated(const std::vector<float>& buffer, float delaySamples, int writePosition) const
{
    if (buffer.empty())
        return 0.0f;

    const auto size = static_cast<int>(buffer.size());
    const auto readPosition = static_cast<float>(writePosition) - delaySamples;
    auto wrapped = std::fmod(readPosition, static_cast<float>(size));
    if (wrapped < 0.0f)
        wrapped += static_cast<float>(size);
    const auto indexA = static_cast<int>(wrapped);
    const auto indexB = (indexA + 1) % size;
    const auto fraction = wrapped - static_cast<float>(indexA);
    return buffer[static_cast<size_t>(indexA)] * (1.0f - fraction)
         + buffer[static_cast<size_t>(indexB)] * fraction;
}

float VocalDsp::pitchShiftSample(int channel, float input, float semitones)
{
    auto& memory = pitchDelay[static_cast<size_t>(channel)];
    auto& phase = pitchShiftPhase[static_cast<size_t>(channel)];
    auto ringWrite = static_cast<int>(phase) % static_cast<int>(memory.size());
    ringWrite = juce::jmax(0, ringWrite);
    memory[static_cast<size_t>(ringWrite)] = input;

    const auto shift = juce::jlimit(-6.0f, 6.0f, semitones);
    if (std::abs(shift) < 0.015f)
    {
        phase = static_cast<double>((ringWrite + 1) % static_cast<int>(memory.size()));
        return input;
    }

    const auto ratio = std::pow(2.0f, shift / 12.0f);
    constexpr float minimumDelay = 128.0f;
    constexpr float sweepDepth = 1024.0f;
    auto& modPhase = pitchModulationPhase[static_cast<size_t>(channel)];
    modPhase = static_cast<double>(wrapPhase(static_cast<float>(modPhase + (1.0f - ratio) / sweepDepth)));

    const auto phaseA = static_cast<float>(modPhase);
    const auto phaseB = wrapPhase(phaseA + 0.5f);
    const auto delayA = minimumDelay + phaseA * sweepDepth;
    const auto delayB = minimumDelay + phaseB * sweepDepth;

    const auto sampleA = readInterpolated(memory, delayA, ringWrite);
    const auto sampleB = readInterpolated(memory, delayB, ringWrite);
    const auto weightA = std::sin(pi * phaseA);
    const auto weightB = std::sin(pi * phaseB);
    const auto weightSum = std::max(0.001f, weightA + weightB);

    phase = static_cast<double>((ringWrite + 1) % static_cast<int>(memory.size()));
    return (sampleA * weightA + sampleB * weightB) / weightSum;
}

void VocalDsp::process(juce::AudioBuffer<float>& buffer, const VocalParameters& p)
{
    const auto numChannels = juce::jmin(buffer.getNumChannels(), channels);
    const auto numSamples = buffer.getNumSamples();
    if (numChannels == 0 || numSamples == 0)
        return;

    float blockPeak = 0.0f;
    for (int sample = 0; sample < numSamples; ++sample)
    {
        float mono = 0.0f;
        for (int channel = 0; channel < numChannels; ++channel)
        {
            const auto input = buffer.getSample(channel, sample);
            mono += input / static_cast<float>(numChannels);
            blockPeak = std::max(blockPeak, std::abs(input));
        }

        if (++pitchDecimationCounter >= 4)
        {
            pitchDecimationCounter = 0;
            pitchWindow[static_cast<size_t>(pitchWindowWritePosition)] = mono;
            pitchWindowWritePosition = (pitchWindowWritePosition + 1) % pitchWindowSize;
            pitchSamplesWritten = juce::jmin(pitchWindowSize, pitchSamplesWritten + 1);
            ++pitchSamplesSinceCheck;
        }
    }

    auto targetCorrection = 0.0f;
    if (p.tuneEnabled && p.tuneAmount > 0.001f)
    {
        if (pitchSamplesWritten >= pitchWindowSize && pitchSamplesSinceCheck >= 256)
        {
            detectedCorrectionSemitones = getCorrectionSemitones(detectPitchHz(), p.tuneKey, p.tuneScale);
            pitchSamplesSinceCheck = 0;
        }
        targetCorrection = detectedCorrectionSemitones * juce::jlimit(0.0f, 1.0f, p.tuneAmount);
    }
    else
    {
        detectedCorrectionSemitones = 0.0f;
        pitchSamplesSinceCheck = 0;
    }

    const auto tuningTime = juce::jlimit(5.0f, 200.0f, p.tuneSpeedMs);
    pitchCorrection = smooth(pitchCorrection, targetCorrection, tuningTime, numSamples);

    const auto eqLowCoefficient = onePoleCoefficient(180.0, sampleRate);
    const auto eqMidCoefficient = onePoleCoefficient(4200.0, sampleRate);
    const auto deEssCoefficient = onePoleCoefficient(5200.0, sampleRate);
    const auto lowGain = dbToGain(juce::jlimit(-12.0f, 12.0f, p.eqLowDb));
    const auto midGain = dbToGain(juce::jlimit(-12.0f, 12.0f, p.eqMidDb));
    const auto highGain = dbToGain(juce::jlimit(-12.0f, 12.0f, p.eqHighDb));
    const auto gateThreshold = dbToGain(p.gateThresholdDb);
    const auto compThreshold = dbToGain(p.compressorThresholdDb);
    const auto compRatio = juce::jlimit(1.0f, 12.0f, p.compressorRatio);
    const auto deEssThreshold = dbToGain(p.deEsserThresholdDb);
    const auto delaySize = static_cast<int>(echoDelay[0].size());
    const auto shortSize = static_cast<int>(doubleDelay[0].size());
    const auto ghostSize = static_cast<int>(ghostDelay[0].size());
    const auto echoSamples = juce::jlimit(1, delaySize - 2, static_cast<int>(sampleRate * p.delayTimeMs * 0.001f));
    const auto ghostSamples = juce::jlimit(1, ghostSize - 2, static_cast<int>(sampleRate * p.ghostTimeMs * 0.001f));
    const auto doubleBase = juce::jlimit(1.0f, static_cast<float>(shortSize - 2), static_cast<float>(sampleRate * 0.018));
    const auto chorusBase = juce::jlimit(1.0f, static_cast<float>(shortSize - 2), static_cast<float>(sampleRate * 0.012));
    const auto gateAttack = 2.0f;
    const auto compAttack = juce::jlimit(0.1f, 200.0f, p.compressorAttackMs);
    const auto compRelease = juce::jlimit(5.0f, 1000.0f, p.compressorReleaseMs);

    for (int sample = 0; sample < numSamples; ++sample)
    {
        std::array<float, 2> values{};
        float detector = 0.0f;
        for (int channel = 0; channel < numChannels; ++channel)
        {
            values[static_cast<size_t>(channel)] = buffer.getSample(channel, sample);
            detector += std::abs(values[static_cast<size_t>(channel)]) / static_cast<float>(numChannels);
        }

        if (p.tuneEnabled)
            for (int channel = 0; channel < numChannels; ++channel)
                values[static_cast<size_t>(channel)] = pitchShiftSample(channel, values[static_cast<size_t>(channel)], pitchCorrection);
        else
            for (int channel = 0; channel < numChannels; ++channel)
                pitchShiftSample(channel, values[static_cast<size_t>(channel)], 0.0f);

        const auto gateTime = detector > gateEnvelope ? gateAttack : p.gateReleaseMs;
        gateEnvelope = smooth(gateEnvelope, detector, gateTime, 1);
        const auto gateTarget = p.gateEnabled && gateEnvelope < gateThreshold ? 0.0005f : 1.0f;
        gateGain = smooth(gateGain, gateTarget, gateTarget < gateGain ? gateAttack : p.gateReleaseMs, 1);

        compressorEnvelope = smooth(compressorEnvelope, detector, detector > compressorEnvelope ? compAttack : compRelease, 1);
        const auto overThreshold = compressorEnvelope > compThreshold ? compressorEnvelope / compThreshold : 1.0f;
        const auto compressedLevel = std::pow(overThreshold, 1.0f / compRatio - 1.0f);
        const auto compressorGain = p.compressorEnabled ? juce::jlimit(0.12f, 1.0f, compressedLevel) : 1.0f;

        std::array<float, 2> dryBeforeEcho = values;
        for (int channel = 0; channel < numChannels; ++channel)
        {
            auto& value = values[static_cast<size_t>(channel)];
            const auto ch = static_cast<size_t>(channel);
            value *= gateGain;

            if (p.eqEnabled)
            {
                eqLowState[ch] += eqLowCoefficient * (value - eqLowState[ch]);
                eqMidState[ch] += eqMidCoefficient * (value - eqMidState[ch]);
                const auto low = eqLowState[ch];
                const auto mid = eqMidState[ch] - low;
                const auto high = value - eqMidState[ch];
                value = low * lowGain + mid * midGain + high * highGain;
            }

            sibilanceLowState[ch] += deEssCoefficient * (value - sibilanceLowState[ch]);
            const auto highBand = value - sibilanceLowState[ch];
            auto& deEsserLevel = deEsserEnvelope[ch];
            deEsserLevel = smooth(deEsserLevel, std::abs(highBand),
                                  std::abs(highBand) > deEsserLevel ? 1.0f : 40.0f, 1);
            if (p.deEsserEnabled && deEsserLevel > deEssThreshold)
            {
                const auto reduction = juce::jlimit(0.15f, 1.0f,
                                                     deEssThreshold / std::max(deEsserLevel, 1.0e-6f));
                value -= highBand * (1.0f - reduction) * juce::jlimit(0.0f, 1.0f, p.deEsserAmount);
            }

            value *= compressorGain;

            if (p.driveEnabled && p.driveAmount > 0.001f)
            {
                const auto drive = 1.0f + p.driveAmount * 5.0f;
                value = std::tanh(value * drive) / std::tanh(drive);
            }

            auto& doubleBuffer = doubleDelay[ch];
            const auto doubleModulation = 0.004f * static_cast<float>(sampleRate)
                                        * std::sin(static_cast<float>(doublePhase + (channel == 0 ? 0.0 : pi)));
            doubleBuffer[static_cast<size_t>(doubleWritePosition)] = value;
            const auto doubled = readInterpolated(doubleBuffer, doubleBase + doubleModulation, doubleWritePosition);
            if (p.doubleEnabled)
                value += doubled * juce::jlimit(0.0f, 0.65f, p.doubleMix);

            auto& chorusBuffer = chorusDelay[ch];
            chorusBuffer[static_cast<size_t>(chorusWritePosition)] = value;
            const auto chorusDepth = static_cast<float>(sampleRate * 0.008);
            const auto chorusModulation = chorusBase + chorusDepth * (0.5f + 0.5f * std::sin(static_cast<float>(chorusPhase + (channel == 0 ? 0.0 : pi))));
            const auto chorusSample = readInterpolated(chorusBuffer, chorusModulation, chorusWritePosition);
            if (p.chorusEnabled)
                value = value * (1.0f - p.chorusMix) + chorusSample * p.chorusMix;

            dryBeforeEcho[ch] = value;
        }

        std::array<float, 2> echoSamplesRead{};
        for (int channel = 0; channel < numChannels; ++channel)
            echoSamplesRead[static_cast<size_t>(channel)] = readInterpolated(echoDelay[static_cast<size_t>(channel)],
                                                                              static_cast<float>(echoSamples),
                                                                              delayWritePosition);

        for (int channel = 0; channel < numChannels; ++channel)
        {
            const auto ch = static_cast<size_t>(channel);
            const auto other = static_cast<size_t>(numChannels > 1 ? 1 - channel : channel);
            const auto echo = echoSamplesRead[ch];
            const auto feedback = juce::jlimit(0.0f, 0.82f, p.delayFeedback);
            echoDelay[ch][static_cast<size_t>(delayWritePosition)] = dryBeforeEcho[ch]
                + echoSamplesRead[other] * feedback;
            values[ch] = dryBeforeEcho[ch] + (p.delayEnabled ? echo * p.delayMix : 0.0f);

            auto& ghostBuffer = ghostDelay[ch];
            ghostBuffer[static_cast<size_t>(ghostWritePosition)] = values[ch];
            const auto sweep = static_cast<float>(0.5 + 0.5 * std::sin(static_cast<float>(ghostPhase)));
            const auto movingDelay = static_cast<float>(ghostSamples) * (0.72f + 0.28f * sweep);
            const auto ghost = readInterpolated(ghostBuffer, movingDelay, ghostWritePosition);
            if (p.ghostEnabled)
            {
                const auto swell = 0.4f + 0.6f * sweep;
                values[ch] += ghost * swell * juce::jlimit(0.0f, 0.6f, p.ghostMix);
            }

            buffer.setSample(channel, sample, values[ch]);
        }

        delayWritePosition = (delayWritePosition + 1) % delaySize;
        doubleWritePosition = (doubleWritePosition + 1) % shortSize;
        chorusWritePosition = (chorusWritePosition + 1) % shortSize;
        ghostWritePosition = (ghostWritePosition + 1) % ghostSize;
        doublePhase += 2.0 * juce::MathConstants<double>::pi * 0.17 / sampleRate;
        chorusPhase += 2.0 * juce::MathConstants<double>::pi * juce::jlimit(0.1f, 5.0f, p.chorusRateHz) / sampleRate;
        ghostPhase += 2.0 * juce::MathConstants<double>::pi * 0.8 / sampleRate;
        if (doublePhase > 2.0 * juce::MathConstants<double>::pi)
            doublePhase -= 2.0 * juce::MathConstants<double>::pi;
        if (chorusPhase > 2.0 * juce::MathConstants<double>::pi)
            chorusPhase -= 2.0 * juce::MathConstants<double>::pi;
        if (ghostPhase > 2.0 * juce::MathConstants<double>::pi)
            ghostPhase -= 2.0 * juce::MathConstants<double>::pi;
    }

    if (p.reverbEnabled && p.reverbMix > 0.001f)
    {
        for (int channel = 0; channel < numChannels; ++channel)
            reverbBuffer.copyFrom(channel, 0, buffer, channel, 0, numSamples);
        auto reverbParameters = reverb.getParameters();
        reverbParameters.roomSize = juce::jlimit(0.0f, 1.0f, p.reverbSize);
        reverbParameters.damping = 0.55f;
        reverbParameters.wetLevel = 1.0f;
        reverbParameters.dryLevel = 0.0f;
        reverbParameters.width = 1.0f;
        reverbParameters.freezeMode = 0.0f;
        reverb.setParameters(reverbParameters);

        juce::dsp::AudioBlock<float> reverbBlock(reverbBuffer);
        auto activeReverbBlock = reverbBlock.getSubBlock(0, static_cast<size_t>(numSamples));
        juce::dsp::ProcessContextReplacing<float> reverbContext(activeReverbBlock);
        reverb.process(reverbContext);

        for (int channel = 0; channel < numChannels; ++channel)
            for (int sample = 0; sample < numSamples; ++sample)
            {
                const auto dry = buffer.getSample(channel, sample);
                const auto wet = reverbBuffer.getSample(channel, sample);
                buffer.setSample(channel, sample, dry * (1.0f - p.reverbMix) + wet * p.reverbMix);
            }
    }

    const auto limiterCeiling = dbToGain(juce::jlimit(-12.0f, 0.0f, p.limiterCeilingDb));
    for (int sample = 0; sample < numSamples; ++sample)
    {
        float peak = 0.0f;
        for (int channel = 0; channel < numChannels; ++channel)
            peak = std::max(peak, std::abs(buffer.getSample(channel, sample)));

        limiterEnvelope = smooth(limiterEnvelope, peak, peak > limiterEnvelope ? 0.1f : 80.0f, 1);
        const auto desiredGain = p.limiterEnabled && limiterEnvelope > limiterCeiling
                               ? limiterCeiling / std::max(limiterEnvelope, 1.0e-6f)
                               : 1.0f;
        limiterGain = desiredGain < limiterGain ? desiredGain : smooth(limiterGain, desiredGain, 60.0f, 1);
        for (int channel = 0; channel < numChannels; ++channel)
            buffer.setSample(channel, sample, buffer.getSample(channel, sample) * limiterGain);
    }

    juce::ignoreUnused(blockPeak);
}
