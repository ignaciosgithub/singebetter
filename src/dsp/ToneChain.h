#pragma once

#include <juce_dsp/juce_dsp.h>

// Vocal tone enhancement: high-pass, de-esser, warmth saturation,
// presence/air shelves and gentle compression.
class ToneChain
{
public:
    void prepare (const juce::dsp::ProcessSpec& spec)
    {
        sampleRate = spec.sampleRate;

        highPass.prepare (spec);
        highPass.setType (juce::dsp::LinkwitzRileyFilterType::highpass);
        highPass.setCutoffFrequency (80.0f);

        sibilantBand.prepare (spec);
        sibilantBand.setType (juce::dsp::LinkwitzRileyFilterType::highpass);
        sibilantBand.setCutoffFrequency (5500.0f);

        presence.prepare (spec);
        air.prepare (spec);
        updateEQ (0.0f, 0.0f);

        compressor.prepare (spec);
        compressor.setRatio (3.0f);
        compressor.setAttack (8.0f);
        compressor.setRelease (120.0f);

        envelope = 0.0f;
        const float releaseMs = 60.0f;
        envRelease = std::exp (-1.0f / (float) (0.001 * releaseMs * sampleRate));
    }

    void reset()
    {
        highPass.reset();
        sibilantBand.reset();
        presence.reset();
        air.reset();
        compressor.reset();
        envelope = 0.0f;
    }

    void updateEQ (float presenceDb, float airDb)
    {
        *presence.state = *juce::dsp::IIR::Coefficients<float>::makePeakFilter (
            sampleRate, 3200.0f, 0.9f, juce::Decibels::decibelsToGain (presenceDb));
        *air.state = *juce::dsp::IIR::Coefficients<float>::makeHighShelf (
            sampleRate, 11000.0f, 0.7f, juce::Decibels::decibelsToGain (airDb));
    }

    void setCompression (float amount01)
    {
        compressor.setThreshold (juce::jmap (amount01, 0.0f, 1.0f, 0.0f, -24.0f));
        makeupGain = juce::Decibels::decibelsToGain (amount01 * 6.0f);
        compressionAmount = amount01;
    }

    void setDeEss (float amount01)  { deEssAmount = amount01; }
    void setWarmth (float amount01) { warmthAmount = amount01; }

    void process (juce::AudioBuffer<float>& buffer)
    {
        juce::dsp::AudioBlock<float> block (buffer);
        juce::dsp::ProcessContextReplacing<float> context (block);

        highPass.process (context);

        if (deEssAmount > 0.001f)
            processDeEsser (buffer);

        if (warmthAmount > 0.001f)
        {
            const float drive = 1.0f + warmthAmount * 3.0f;
            const float norm = 1.0f / std::tanh (drive);
            for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
            {
                float* data = buffer.getWritePointer (ch);
                for (int i = 0; i < buffer.getNumSamples(); ++i)
                    data[i] = std::tanh (data[i] * drive) * norm;
            }
        }

        presence.process (context);
        air.process (context);

        if (compressionAmount > 0.001f)
        {
            compressor.process (context);
            buffer.applyGain (makeupGain);
        }
    }

private:
    void processDeEsser (juce::AudioBuffer<float>& buffer)
    {
        const int numSamples = buffer.getNumSamples();
        const int numChannels = buffer.getNumChannels();

        sidechain.setSize (numChannels, numSamples, false, false, true);
        for (int ch = 0; ch < numChannels; ++ch)
            sidechain.copyFrom (ch, 0, buffer, ch, 0, numSamples);

        juce::dsp::AudioBlock<float> scBlock (sidechain);
        juce::dsp::ProcessContextReplacing<float> scContext (scBlock);
        sibilantBand.process (scContext);

        const float thresholdDb = juce::jmap (deEssAmount, 0.0f, 1.0f, -18.0f, -42.0f);
        const float threshold = juce::Decibels::decibelsToGain (thresholdDb);

        for (int i = 0; i < numSamples; ++i)
        {
            float level = 0.0f;
            for (int ch = 0; ch < numChannels; ++ch)
                level = juce::jmax (level, std::abs (sidechain.getSample (ch, i)));

            envelope = level > envelope ? level : envelope * envRelease + level * (1.0f - envRelease);

            float gain = 1.0f;
            if (envelope > threshold)
                gain = juce::jmax (0.25f, threshold / envelope);

            for (int ch = 0; ch < numChannels; ++ch)
                buffer.getWritePointer (ch)[i] *= gain;
        }
    }

    double sampleRate = 44100.0;
    juce::dsp::LinkwitzRileyFilter<float> highPass, sibilantBand;
    juce::dsp::ProcessorDuplicator<juce::dsp::IIR::Filter<float>,
                                   juce::dsp::IIR::Coefficients<float>> presence, air;
    juce::dsp::Compressor<float> compressor;
    juce::AudioBuffer<float> sidechain;

    float deEssAmount = 0.0f, warmthAmount = 0.0f, compressionAmount = 0.0f;
    float makeupGain = 1.0f, envelope = 0.0f, envRelease = 0.99f;
};
