#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <cmath>
#include <vector>

// Offline loudness transplant: forces the processed clip's short-term level
// envelope to follow the source's, so the processing chain cannot introduce
// level changes of its own. Envelopes and the correction gain are smoothed
// with zero-phase (forward + backward) one-pole filters, and a final hard
// clip at the source's global peak catches residual overshoot.
namespace loudness
{
    namespace detail
    {
        inline void zeroPhaseSmooth (std::vector<float>& data, double sampleRate, double timeSeconds)
        {
            const float a = std::exp (-1.0f / (float) (timeSeconds * sampleRate));
            const float b = 1.0f - a;
            float state = data.empty() ? 0.0f : data.front();
            for (auto& v : data) { state = state * a + v * b; v = state; }
            state = data.empty() ? 0.0f : data.back();
            for (auto it = data.rbegin(); it != data.rend(); ++it)
            { state = state * a + *it * b; *it = state; }
        }

        inline std::vector<float> monoLevel (const juce::AudioBuffer<float>& buffer, int numSamples)
        {
            std::vector<float> level ((size_t) numSamples, 0.0f);
            for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
            {
                const float* data = buffer.getReadPointer (ch);
                for (int i = 0; i < numSamples; ++i)
                    level[(size_t) i] = juce::jmax (level[(size_t) i], std::abs (data[i]));
            }
            return level;
        }
    }

    inline void matchToSource (juce::AudioBuffer<float>& processed,
                               const juce::AudioBuffer<float>& source,
                               double sampleRate,
                               float headroomDb = 1.0f)
    {
        const int numSamples = juce::jmin (processed.getNumSamples(), source.getNumSamples());
        const int numChannels = processed.getNumChannels();
        if (numSamples == 0 || numChannels == 0)
            return;

        auto srcEnv = detail::monoLevel (source, numSamples);
        auto outEnv = detail::monoLevel (processed, numSamples);
        detail::zeroPhaseSmooth (srcEnv, sampleRate, 0.030);
        detail::zeroPhaseSmooth (outEnv, sampleRate, 0.030);

        float srcPeak = 0.0f;
        for (int ch = 0; ch < juce::jmin (numChannels, source.getNumChannels()); ++ch)
            srcPeak = juce::jmax (srcPeak, source.getMagnitude (ch, 0, numSamples));
        const float clipCeiling = juce::jmax (1.0e-4f, srcPeak)
                                  * juce::Decibels::decibelsToGain (headroomDb);

        // Full envelope transplant: gain that maps the output envelope onto
        // the source envelope, limited to +/-9 dB, unity in silence.
        const float noiseFloor = srcPeak * 0.001f;
        std::vector<float> gain ((size_t) numSamples, 1.0f);
        for (int i = 0; i < numSamples; ++i)
        {
            const float s = srcEnv[(size_t) i];
            const float o = outEnv[(size_t) i];
            gain[(size_t) i] = (s > noiseFloor && o > noiseFloor)
                ? juce::jlimit (0.35f, 2.8f, s / o)
                : 1.0f;
        }
        detail::zeroPhaseSmooth (gain, sampleRate, 0.015);

        for (int ch = 0; ch < numChannels; ++ch)
        {
            float* data = processed.getWritePointer (ch);
            for (int i = 0; i < numSamples; ++i)
                data[i] = juce::jlimit (-clipCeiling, clipCeiling, data[i] * gain[(size_t) i]);
        }
    }
}
