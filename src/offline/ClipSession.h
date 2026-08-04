#pragma once

#include <juce_audio_formats/juce_audio_formats.h>
#include "NoteAnalyzer.h"
#include "ClipRenderer.h"
#include "../dsp/LoudnessGuard.h"

// Owns the captured clip, its analysis, the rendered result and preview
// playback state for the Melodyne-style editor. Capture and preview run on
// the audio thread; analysis/render/export are called from the UI thread
// while the audio thread only reads via the atomics below.
namespace offline
{
    class ClipSession
    {
    public:
        static constexpr double maxCaptureSeconds = 60.0;

        void prepare (double sampleRateIn, int numChannels)
        {
            sampleRate = sampleRateIn;
            captureBuffer.setSize (numChannels, (int) (sampleRate * maxCaptureSeconds));
            captureBuffer.clear();
            captureLength.store (0);
            capturing.store (false);
            previewing.store (false);
        }

        // ---- audio thread ----
        void processCapture (const juce::AudioBuffer<float>& input)
        {
            if (! capturing.load())
                return;

            const int pos = captureLength.load();
            const int space = captureBuffer.getNumSamples() - pos;
            const int toCopy = juce::jmin (space, input.getNumSamples());
            if (toCopy <= 0)
            {
                capturing.store (false);
                return;
            }

            for (int ch = 0; ch < captureBuffer.getNumChannels(); ++ch)
                captureBuffer.copyFrom (ch, pos, input,
                                        juce::jmin (ch, input.getNumChannels() - 1), 0, toCopy);
            captureLength.store (pos + toCopy);
        }

        // Replaces the block output with preview audio while previewing.
        void processPreview (juce::AudioBuffer<float>& output)
        {
            if (! previewing.load())
                return;

            const auto& source = renderedBuffer;
            const int pos = previewPos.load();
            const int available = source.getNumSamples() - pos;
            const int toCopy = juce::jmin (available, output.getNumSamples());

            output.clear();
            for (int ch = 0; ch < output.getNumChannels(); ++ch)
                if (toCopy > 0)
                    output.copyFrom (ch, 0, source,
                                     juce::jmin (ch, source.getNumChannels() - 1), pos, toCopy);

            if (toCopy < output.getNumSamples())
                previewing.store (false);
            previewPos.store (pos + toCopy);
        }

        // ---- UI thread ----
        void startCapture()
        {
            previewing.store (false);
            captureLength.store (0);
            capturing.store (true);
        }

        void stopCapture() { capturing.store (false); }

        bool hasClip() const { return captureLength.load() > 0 && ! capturing.load(); }

        void analyseClip()
        {
            const int length = captureLength.load();
            clipCopy.setSize (captureBuffer.getNumChannels(), length);
            for (int ch = 0; ch < clipCopy.getNumChannels(); ++ch)
                clipCopy.copyFrom (ch, 0, captureBuffer, ch, 0, length);
            analysis = analyse (clipCopy, sampleRate);
        }

        void renderClip (float globalStrength)
        {
            previewing.store (false);
            renderedBuffer = render (clipCopy, analysis, globalStrength);
            loudness::matchToSource (renderedBuffer, clipCopy, sampleRate);
        }

        void startPreview()
        {
            if (renderedBuffer.getNumSamples() == 0)
                return;
            previewPos.store (0);
            previewing.store (true);
        }

        void stopPreview() { previewing.store (false); }

        bool exportWav (const juce::File& file)
        {
            if (renderedBuffer.getNumSamples() == 0)
                return false;

            file.deleteFile();
            juce::WavAudioFormat format;
            auto stream = file.createOutputStream();
            if (stream == nullptr)
                return false;

            std::unique_ptr<juce::AudioFormatWriter> writer (
                format.createWriterFor (stream.get(), sampleRate,
                                        (unsigned int) renderedBuffer.getNumChannels(),
                                        24, {}, 0));
            if (writer == nullptr)
                return false;
            stream.release(); // writer owns the stream now

            return writer->writeFromAudioSampleBuffer (renderedBuffer, 0,
                                                       renderedBuffer.getNumSamples());
        }

        Analysis analysis;
        std::atomic<bool> capturing { false }, previewing { false };
        std::atomic<int> captureLength { 0 }, previewPos { 0 };

        const juce::AudioBuffer<float>& getClip() const     { return clipCopy; }
        const juce::AudioBuffer<float>& getRendered() const { return renderedBuffer; }
        double getSampleRate() const                        { return sampleRate; }

    private:
        double sampleRate = 44100.0;
        juce::AudioBuffer<float> captureBuffer, clipCopy, renderedBuffer;
    };
}
