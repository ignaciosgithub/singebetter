#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <cmath>

// Prevents processed audio from getting louder than the source: tracks a
// smoothed peak envelope of both signals and, wherever the processed
// envelope exceeds the source envelope (plus headroomDb), applies a
// clamping gain. A final hard clip at the source's global peak catches any
// residual overshoot.
namespace loudness
{
    inline void matchToSource (juce::AudioBuffer<float>& processed,
                               const juce::AudioBuffer<float>& source,
                               double sampleRate,
                               float headroomDb = 1.0f)
    {
        const int numSamples = juce::jmin (processed.getNumSamples(), source.getNumSamples());
        const int numChannels = processed.getNumChannels();
        if (numSamples == 0 || numChannels == 0)
            return;

        const float headroom = juce::Decibels::decibelsToGain (headroomDb);

        // Envelope followers: fast attack, ~80 ms release.
        const float release = std::exp (-1.0f / (float) (0.080 * sampleRate));
        float srcEnv = 0.0f, outEnv = 0.0f;
        float srcPeak = 0.0f;

        for (int ch = 0; ch < juce::jmin (numChannels, source.getNumChannels()); ++ch)
            srcPeak = juce::jmax (srcPeak, source.getMagnitude (ch, 0, numSamples));
        const float clipCeiling = juce::jmax (1.0e-4f, srcPeak) * headroom;

        for (int i = 0; i < numSamples; ++i)
        {
            float srcLevel = 0.0f, outLevel = 0.0f;
            for (int ch = 0; ch < numChannels; ++ch)
            {
                if (ch < source.getNumChannels())
                    srcLevel = juce::jmax (srcLevel, std::abs (source.getSample (ch, i)));
                outLevel = juce::jmax (outLevel, std::abs (processed.getSample (ch, i)));
            }

            srcEnv = srcLevel > srcEnv ? srcLevel : srcEnv * release + srcLevel * (1.0f - release);
            outEnv = outLevel > outEnv ? outLevel : outEnv * release + outLevel * (1.0f - release);

            float gain = 1.0f;
            const float allowed = srcEnv * headroom;
            if (outEnv > allowed && outEnv > 1.0e-6f)
                gain = allowed / outEnv;

            for (int ch = 0; ch < numChannels; ++ch)
            {
                float s = processed.getSample (ch, i) * gain;
                s = juce::jlimit (-clipCeiling, clipCeiling, s); // hard amplitude clip
                processed.setSample (ch, i, s);
            }
        }
    }
}
