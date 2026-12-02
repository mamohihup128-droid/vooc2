#pragma once

#include <juce_core/juce_core.h>

class GeminiTalkClient
{
public:
    struct Result
    {
        bool succeeded = false;
        juce::String summary;
        juce::var settings;
        juce::String error;
    };

    // Call from a worker thread. The API key is sent only in the HTTPS header.
    static Result generate(const juce::String& apiKey, const juce::String& vocalDescription);
};
