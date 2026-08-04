#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include "PitchDetector.h"
#include "PitchShifter.h"
#include "Scale.h"

// Real-time pitch correction: detects pitch on a mono mix, snaps to the
// selected scale, and applies a smoothed correction ratio to each channel.
class VoiceCorrector
{
public:
    static constexpr int analysisWindow = 2048;
    static constexpr int hopSize = 512;

    void prepare (double sampleRateIn, int numChannels)
    {
        sampleRate = sampleRateIn;
        detector.prepare (sampleRate, analysisWindow);

        shifters.resize ((size_t) numChannels);
        for (auto& s : shifters)
            s.prepare (sampleRate);

        analysisBuffer.assign ((size_t) analysisWindow, 0.0f);
        linearWindow.assign ((size_t) analysisWindow, 0.0f);
        analysisPos = 0;
        analysisFill = 0;
        hopCounter = 0;
        currentRatio = 1.0f;
        targetRatio = 1.0f;
        lastDetectedHz = 0.0f;
        lastTargetHz = 0.0f;
    }

    void reset()
    {
        for (auto& s : shifters)
            s.reset();
        std::fill (analysisBuffer.begin(), analysisBuffer.end(), 0.0f);
        analysisPos = 0;
        analysisFill = 0;
        hopCounter = 0;
        currentRatio = 1.0f;
        targetRatio = 1.0f;
    }

    void setParameters (int rootNoteIn, int scaleIndexIn, float strength01, float speedMsIn)
    {
        rootNote = rootNoteIn;
        scaleIndex = scaleIndexIn;
        strength = strength01;
        speedMs = juce::jmax (1.0f, speedMsIn);
    }

    void process (juce::AudioBuffer<float>& buffer)
    {
        const int numSamples = buffer.getNumSamples();
        const int numChannels = juce::jmin (buffer.getNumChannels(), (int) shifters.size());

        // Smoothing coefficient per sample from retune speed.
        const float smoothing = std::exp (-1.0f / (float) (0.001 * speedMs * sampleRate));

        for (int i = 0; i < numSamples; ++i)
        {
            // Mono mix for analysis.
            float mono = 0.0f;
            for (int ch = 0; ch < numChannels; ++ch)
                mono += buffer.getSample (ch, i);
            mono /= (float) juce::jmax (1, numChannels);

            pushAnalysisSample (mono);

            currentRatio = targetRatio + (currentRatio - targetRatio) * smoothing;

            for (int ch = 0; ch < numChannels; ++ch)
            {
                float* data = buffer.getWritePointer (ch);
                data[i] = shifters[(size_t) ch].process (data[i], currentRatio);
            }
        }
    }

    int getLatencySamples() const
    {
        return shifters.empty() ? 0 : shifters[0].getLatencySamples();
    }

    float getLastDetectedHz() const { return lastDetectedHz; }
    float getLastTargetHz() const   { return lastTargetHz; }

private:
    void pushAnalysisSample (float sample)
    {
        analysisBuffer[(size_t) analysisPos] = sample;
        analysisPos = (analysisPos + 1) % analysisWindow;
        if (analysisFill < analysisWindow)
        {
            ++analysisFill;
            return;
        }

        if (++hopCounter >= hopSize)
        {
            hopCounter = 0;
            runDetection();
        }
    }

    void runDetection()
    {
        // Unwrap the ring buffer into a linear window (oldest sample first).
        const int tail = analysisWindow - analysisPos;
        std::copy (analysisBuffer.begin() + analysisPos, analysisBuffer.end(), linearWindow.begin());
        std::copy (analysisBuffer.begin(), analysisBuffer.begin() + analysisPos, linearWindow.begin() + tail);

        const float freq = detector.detect (linearWindow.data());
        lastDetectedHz = freq;

        if (freq <= 0.0f)
        {
            // Unvoiced / silence: glide back to unity.
            targetRatio = 1.0f;
            lastTargetHz = 0.0f;
            return;
        }

        const double midi = scales::frequencyToMidi ((double) freq);
        const double snapped = scales::snapMidi (midi, rootNote, scaleIndex);
        const double corrected = midi + ((double) strength) * (snapped - midi);
        const double targetHz = scales::midiToFrequency (corrected);
        lastTargetHz = (float) targetHz;

        const float ratio = (float) (targetHz / (double) freq);
        targetRatio = juce::jlimit (0.5f, 2.0f, ratio);
    }

    double sampleRate = 44100.0;
    PitchDetector detector;
    std::vector<PitchShifter> shifters;
    std::vector<float> analysisBuffer, linearWindow;
    int analysisPos = 0, analysisFill = 0, hopCounter = 0;

    int rootNote = 0, scaleIndex = 0;
    float strength = 1.0f, speedMs = 40.0f;
    float currentRatio = 1.0f, targetRatio = 1.0f;
    float lastDetectedHz = 0.0f, lastTargetHz = 0.0f;
};
