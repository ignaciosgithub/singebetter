#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include "NoteAnalyzer.h"
#include "../dsp/PitchShifter.h"

// Renders the edited clip: for each sample, computes the pitch ratio implied
// by the note edits (semitone offsets + drift flattening + optional snap) and
// runs the audio through the time-domain shifter.
namespace offline
{
    inline juce::AudioBuffer<float> render (const juce::AudioBuffer<float>& clip,
                                            const Analysis& analysis,
                                            float globalStrength /* 0..1 snap-to-note-centre */)
    {
        const int numSamples = clip.getNumSamples();
        const int numChannels = clip.getNumChannels();
        juce::AudioBuffer<float> out (numChannels, numSamples);
        out.clear();

        if (numSamples == 0)
            return out;

        // Per-sample target ratio curve.
        std::vector<float> ratio ((size_t) numSamples, 1.0f);

        const int hop = analysis.hopSize > 0 ? analysis.hopSize : 256;
        for (const auto& note : analysis.notes)
        {
            const int noteStart = juce::jlimit (0, numSamples, note.startSample);
            const int noteEnd = juce::jlimit (0, numSamples, note.endSample());

            for (const auto& frame : analysis.frames)
            {
                if (frame.startSample < noteStart || frame.startSample >= noteEnd || frame.hz <= 0.0f)
                    continue;

                // Flatten drift toward note centre, snap toward centre by
                // strength, then apply the user's semitone offset.
                double corrected = frame.midi
                                   + (double) note.driftFlatten * (note.midi - frame.midi);
                corrected += (double) globalStrength * (std::round (note.midi) - note.midi);
                corrected += (double) note.userOffsetSemis;

                const float r = (float) (scales::midiToFrequency (corrected)
                                         / scales::midiToFrequency (frame.midi));

                const int frameEnd = juce::jmin (noteEnd, frame.startSample + hop);
                for (int i = frame.startSample; i < frameEnd; ++i)
                    ratio[(size_t) i] = juce::jlimit (0.5f, 2.0f, r);
            }
        }

        // Smooth the ratio curve (5 ms one-pole) to avoid clicks at boundaries.
        const float alpha = std::exp (-1.0f / (float) (0.005 * analysis.sampleRate));
        float smoothed = 1.0f;
        for (int i = 0; i < numSamples; ++i)
        {
            smoothed = ratio[(size_t) i] + (smoothed - ratio[(size_t) i]) * alpha;
            ratio[(size_t) i] = smoothed;
        }

        for (int ch = 0; ch < numChannels; ++ch)
        {
            PitchShifter shifter;
            shifter.prepare (analysis.sampleRate);
            const int latency = shifter.getLatencySamples();
            const float* in = clip.getReadPointer (ch);
            float* dst = out.getWritePointer (ch);

            // Feed with latency compensation: run latency extra samples.
            for (int i = 0; i < numSamples + latency; ++i)
            {
                const float input = i < numSamples ? in[i] : 0.0f;
                const float r = ratio[(size_t) juce::jlimit (0, numSamples - 1, i)];
                const float y = shifter.process (input, r);
                const int outIndex = i - latency;
                if (outIndex >= 0)
                    dst[outIndex] = y;
            }
        }

        return out;
    }
}
