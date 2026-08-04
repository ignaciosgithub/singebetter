#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <vector>
#include "../dsp/PitchDetector.h"
#include "../dsp/Scale.h"

// Offline note analysis for the clip editor: frame-wise pitch track plus
// segmentation into note events that can be edited on the piano roll.
namespace offline
{
    struct PitchFrame
    {
        int startSample = 0;
        float hz = 0.0f;      // 0 = unvoiced
        double midi = 0.0;    // valid when hz > 0
    };

    struct Note
    {
        int startSample = 0;
        int lengthSamples = 0;
        double midi = 0.0;          // median detected pitch
        int userOffsetSemis = 0;    // user drag on the piano roll
        float driftFlatten = 0.0f;  // 0..1, flattens vibrato/drift toward note centre

        int endSample() const { return startSample + lengthSamples; }
    };

    struct Analysis
    {
        std::vector<PitchFrame> frames;
        std::vector<Note> notes;
        int hopSize = 0;
        double sampleRate = 44100.0;
    };

    inline Analysis analyse (const juce::AudioBuffer<float>& clip, double sampleRate,
                             float yinThreshold = 0.15f)
    {
        Analysis result;
        result.sampleRate = sampleRate;

        constexpr int window = 2048;
        const int hop = 256;
        result.hopSize = hop;

        const int numSamples = clip.getNumSamples();
        if (numSamples < window)
            return result;

        // Mono mix.
        std::vector<float> mono ((size_t) numSamples, 0.0f);
        for (int ch = 0; ch < clip.getNumChannels(); ++ch)
        {
            const float* data = clip.getReadPointer (ch);
            for (int i = 0; i < numSamples; ++i)
                mono[(size_t) i] += data[i] / (float) clip.getNumChannels();
        }

        PitchDetector detector;
        detector.threshold = yinThreshold;
        detector.prepare (sampleRate, window);

        for (int start = 0; start + window <= numSamples; start += hop)
        {
            PitchFrame frame;
            frame.startSample = start;
            frame.hz = detector.detect (mono.data() + start);
            if (frame.hz > 0.0f)
                frame.midi = scales::frequencyToMidi ((double) frame.hz);
            result.frames.push_back (frame);
        }

        // Segment voiced runs into notes; split when pitch jumps > 0.8 semitone
        // (against a running median) or on unvoiced gaps.
        const int minNoteFrames = juce::jmax (1, (int) (0.06 * sampleRate / hop)); // 60 ms
        std::vector<double> runPitches;
        int runStartFrame = -1;

        auto flushRun = [&] (int endFrameExclusive)
        {
            if (runStartFrame < 0 || (int) runPitches.size() < minNoteFrames)
            {
                runStartFrame = -1;
                runPitches.clear();
                return;
            }
            std::vector<double> sorted = runPitches;
            std::sort (sorted.begin(), sorted.end());
            Note note;
            note.startSample = result.frames[(size_t) runStartFrame].startSample;
            note.lengthSamples = result.frames[(size_t) (endFrameExclusive - 1)].startSample
                                 + hop - note.startSample;
            note.midi = sorted[sorted.size() / 2];
            result.notes.push_back (note);
            runStartFrame = -1;
            runPitches.clear();
        };

        for (int f = 0; f < (int) result.frames.size(); ++f)
        {
            const auto& frame = result.frames[(size_t) f];
            if (frame.hz <= 0.0f)
            {
                flushRun (f);
                continue;
            }

            if (runStartFrame < 0)
            {
                runStartFrame = f;
                runPitches.push_back (frame.midi);
                continue;
            }

            std::vector<double> sorted = runPitches;
            std::sort (sorted.begin(), sorted.end());
            const double median = sorted[sorted.size() / 2];
            if (std::abs (frame.midi - median) > 0.8)
            {
                flushRun (f);
                runStartFrame = f;
            }
            runPitches.push_back (frame.midi);
        }
        flushRun ((int) result.frames.size());

        return result;
    }
}
