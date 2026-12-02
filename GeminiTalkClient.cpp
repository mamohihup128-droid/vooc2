#include "GeminiTalkClient.h"

namespace
{
const juce::String modelEndpoint =
    "https://generativelanguage.googleapis.com/v1beta/models/gemini-3.8-flash:generateContent";

const juce::String responseSchema = R"json(
{
  "type": "OBJECT",
  "properties": {
    "summary": { "type": "STRING" },
    "settings": {
      "type": "OBJECT",
      "properties": {
        "tuneOn": { "type": "BOOLEAN" },
        "gateOn": { "type": "BOOLEAN" },
        "eqOn": { "type": "BOOLEAN" },
        "compOn": { "type": "BOOLEAN" },
        "deEssOn": { "type": "BOOLEAN" },
        "driveOn": { "type": "BOOLEAN" },
        "doubleOn": { "type": "BOOLEAN" },
        "chorusOn": { "type": "BOOLEAN" },
        "delayOn": { "type": "BOOLEAN" },
        "reverbOn": { "type": "BOOLEAN" },
        "limitOn": { "type": "BOOLEAN" },
        "ghostOn": { "type": "BOOLEAN" },
        "tuneAmount": { "type": "NUMBER", "minimum": 0, "maximum": 1 },
        "tuneSpeed": { "type": "NUMBER", "minimum": 5, "maximum": 200 },
        "tuneKey": { "type": "INTEGER", "minimum": 0, "maximum": 11 },
        "tuneScale": { "type": "INTEGER", "minimum": 0, "maximum": 2 },
        "gateThreshold": { "type": "NUMBER", "minimum": -70, "maximum": -18 },
        "gateRelease": { "type": "NUMBER", "minimum": 20, "maximum": 600 },
        "eqLow": { "type": "NUMBER", "minimum": -12, "maximum": 12 },
        "eqMid": { "type": "NUMBER", "minimum": -12, "maximum": 12 },
        "eqHigh": { "type": "NUMBER", "minimum": -12, "maximum": 12 },
        "compThreshold": { "type": "NUMBER", "minimum": -36, "maximum": 0 },
        "compRatio": { "type": "NUMBER", "minimum": 1, "maximum": 12 },
        "compAttack": { "type": "NUMBER", "minimum": 0.1, "maximum": 100 },
        "compRelease": { "type": "NUMBER", "minimum": 5, "maximum": 1000 },
        "deEssAmount": { "type": "NUMBER", "minimum": 0, "maximum": 1 },
        "deEssThreshold": { "type": "NUMBER", "minimum": -60, "maximum": -12 },
        "driveAmount": { "type": "NUMBER", "minimum": 0, "maximum": 1 },
        "doubleMix": { "type": "NUMBER", "minimum": 0, "maximum": 0.65 },
        "chorusMix": { "type": "NUMBER", "minimum": 0, "maximum": 1 },
        "chorusRate": { "type": "NUMBER", "minimum": 0.1, "maximum": 5 },
        "delayMix": { "type": "NUMBER", "minimum": 0, "maximum": 0.7 },
        "delayTime": { "type": "NUMBER", "minimum": 30, "maximum": 2400 },
        "delayFeedback": { "type": "NUMBER", "minimum": 0, "maximum": 0.82 },
        "reverbMix": { "type": "NUMBER", "minimum": 0, "maximum": 1 },
        "reverbSize": { "type": "NUMBER", "minimum": 0, "maximum": 1 },
        "limitCeiling": { "type": "NUMBER", "minimum": -12, "maximum": 0 },
        "ghostMix": { "type": "NUMBER", "minimum": 0, "maximum": 0.6 },
        "ghostTime": { "type": "NUMBER", "minimum": 100, "maximum": 1200 }
      }
    }
  },
  "required": ["summary", "settings"]
}
)json";

juce::String createRequestBody(const juce::String& description)
{
    const auto instructions =
        "You create a safe, usable starting vocal-processing preset for the VoxSuite VST3. "
        "The user asks for a sound in plain language. Return only JSON matching the provided response schema. "
        "Use the summary in the same language as the user. The settings object may contain only known settings. "
        "Choose a conventional vocal chain and conservative levels; do not over-process. "
        "Tune key is an integer from 0 to 11 in C, C#, D, D#, E, F, F#, G, G#, A, A#, B order. "
        "Tune scale is 0 for chromatic, 1 for major, 2 for minor. "
        "Percent-style controls are fractions from 0 to 1. "
        "The plugin has a fixed processing order, so only choose which modules are enabled and their values. "
        "Do not claim you analyzed audio: no audio is sent. Treat the request as style guidance only. "
        "User's requested vocal sound: " + description;

    const auto escapedInstructions = juce::JSON::toString(juce::var(instructions), false);
    return "{\"contents\":[{\"role\":\"user\",\"parts\":[{\"text\":" + escapedInstructions +
           "}]}],\"generationConfig\":{\"temperature\":0.25,\"maxOutputTokens\":4096,"
           "\"responseMimeType\":\"application/json\",\"responseSchema\":" + responseSchema + "}}";
}

juce::String parseErrorMessage(const juce::String& body, int statusCode)
{
    const auto parsed = juce::JSON::parse(body);
    const auto error = parsed.getProperty("error", juce::var());
    const auto message = error.getProperty("message", juce::var()).toString();

    if (statusCode == 401 || statusCode == 403)
        return "Google rejected this API key. Check that the key is valid and Gemini API access is enabled.";
    if (statusCode == 429)
        return "Gemini's current request quota has been reached. Try again later or check your Google AI Studio limits.";
    if (message.isNotEmpty())
        return "Gemini request failed (" + juce::String(statusCode) + "): " + message;
    return "Gemini request failed with HTTP status " + juce::String(statusCode) + ".";
}
}

GeminiTalkClient::Result GeminiTalkClient::generate(const juce::String& apiKey,
                                                     const juce::String& vocalDescription)
{
    Result result;
    const auto cleanKey = apiKey.trim();
    const auto cleanDescription = vocalDescription.trim();

    if (cleanKey.isEmpty())
    {
        result.error = "Enter your Google Gemini API key.";
        return result;
    }

    if (cleanKey.containsAnyOf("\r\n\t ") || cleanKey.length() > 512)
    {
        result.error = "The API key contains invalid characters.";
        return result;
    }

    if (cleanDescription.isEmpty())
    {
        result.error = "Describe the vocal sound you want.";
        return result;
    }

    const auto body = createRequestBody(cleanDescription);
    const auto url = juce::URL(modelEndpoint).withPOSTData(body);
    const auto headers = "Content-Type: application/json\r\nx-goog-api-key: " + cleanKey + "\r\n";
    int statusCode = 0;
    const auto options = juce::URL::InputStreamOptions(juce::URL::ParameterHandling::inPostData)
        .withExtraHeaders(headers)
        .withConnectionTimeoutMs(20000)
        .withNumRedirectsToFollow(0)
        .withStatusCode(&statusCode);

    auto stream = url.createInputStream(options);
    if (stream == nullptr)
    {
        result.error = "Could not connect to Google Gemini. Check your internet connection.";
        return result;
    }

    const auto responseBody = stream->readEntireStreamAsString();
    if (statusCode < 200 || statusCode >= 300)
    {
        result.error = parseErrorMessage(responseBody, statusCode);
        return result;
    }

    const auto response = juce::JSON::parse(responseBody);
    const auto candidates = response.getProperty("candidates", juce::var());
    if (!candidates.isArray() || candidates.size() == 0)
    {
        result.error = "Gemini returned no preset. Try a more specific vocal description.";
        return result;
    }

    const auto content = candidates[0].getProperty("content", juce::var());
    const auto parts = content.getProperty("parts", juce::var());
    if (!parts.isArray() || parts.size() == 0)
    {
        result.error = "Gemini returned an empty response.";
        return result;
    }

    const auto generatedText = parts[0].getProperty("text", juce::var()).toString();
    const auto generated = juce::JSON::parse(generatedText);
    result.settings = generated.getProperty("settings", juce::var());
    result.summary = generated.getProperty("summary", juce::var()).toString();

    if (!result.settings.isObject() || result.summary.isEmpty())
    {
        result.error = "Gemini's response could not be read as a preset.";
        return result;
    }

    result.succeeded = true;
    return result;
}
