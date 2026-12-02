# VoxSuite VST3

VoxSuite is a cross-platform JUCE VST3 vocal processor prototype. It is an original project inspired by the all-in-one workflow described in the request; it does not use Syrup's branding or assets.

## Included processing

- Tune: monophonic pitch detection with selectable key and scale, plus adjustable correction speed.
- Gate, three-band tone shaping, compressor, and de-esser.
- Drive, double, chorus, delay, reverb, output limiter, and a moving-delay/swell Ghost effect.
- Plugin parameters are automatable and saved in the DAW project.
- Talk asks Gemini Flash for a parameter preset based on a text description, then applies it to the plugin.

The current Tune and Ghost algorithms are first-pass real-time implementations, not substitutes for a mature pitch-correction engine or true offline reverse audio. Ghost creates a moving delay and swell rather than reversing a recorded audio segment.

## Build

Requirements: CMake 3.22+, a C++17 compiler, Git, and the platform audio/UI development libraries required by JUCE. CMake fetches JUCE 9.0.6 when configuring.

```sh
cmake -S plugins/vox-suite -B plugins/vox-suite/build -DCMAKE_BUILD_TYPE=Release
cmake --build plugins/vox-suite/build --target VoxSuite_VST3 --config Release
```

The VST3 bundle is written under `plugins/vox-suite/build/VoxSuite_artefacts/`. The build is platform-specific; a Linux build cannot be loaded by a Windows or macOS DAW.

### Build for Windows with GitHub Actions

The repository includes `.github/workflows/build-windows-vst3.yml`. Push changes to `plugins/vox-suite/` to build automatically, or open **Actions → Build Windows VST3 → Run workflow** to start a build manually. Download the `VoxSuite-Windows-x64` artifact from the completed run; it contains the Windows VST3 bundle. No API key or GitHub secret is needed. CMake downloads JUCE during configuration, so the runner needs internet access.

## Gemini Talk

1. Create an API key in Google AI Studio and enable Gemini API access for it.
2. Paste the key into the masked key field in the plugin.
3. Describe the vocal sound, then choose **Build Chain**.

The plugin calls Google's `gemini-3.8-flash` `generateContent` endpoint over HTTPS. Only the text description is sent; audio never leaves the DAW through Talk. The key is kept in memory for the current plugin session and is not included in DAW presets or project state. Google free-tier access, model availability, and request limits depend on the Google account and can change; check Google's current pricing and rate limits.

- [Gemini API models](https://ai.google.dev/gemini-api/docs/models)
- [Gemini API pricing](https://ai.google.dev/gemini-api/docs/pricing)

## Licensing

JUCE is distributed under GPLv3 or a commercial license. Review JUCE's current licensing terms before distributing a closed-source plugin or selling binaries.
