#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
    const juce::StringArray keyNames { "C", "C#", "D", "D#", "E", "F",
                                       "F#", "G", "G#", "A", "A#", "B" };
    const juce::StringArray scaleNames { "Major", "Minor", "Chromatic" };
}

SingeBetterProcessor::SingeBetterProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createLayout())
{
}

juce::AudioProcessorValueTreeState::ParameterLayout SingeBetterProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    layout.add (std::make_unique<AudioParameterChoice> ("key", "Key", keyNames, 0));
    layout.add (std::make_unique<AudioParameterChoice> ("scale", "Scale", scaleNames, 2));
    layout.add (std::make_unique<AudioParameterFloat> ("strength", "Correction Strength",
                                                       NormalisableRange<float> (0.0f, 1.0f), 0.8f));
    layout.add (std::make_unique<AudioParameterFloat> ("speed", "Retune Speed (ms)",
                                                       NormalisableRange<float> (1.0f, 400.0f, 0.0f, 0.5f), 60.0f));
    layout.add (std::make_unique<AudioParameterFloat> ("warmth", "Warmth",
                                                       NormalisableRange<float> (0.0f, 1.0f), 0.15f));
    layout.add (std::make_unique<AudioParameterFloat> ("presence", "Presence (dB)",
                                                       NormalisableRange<float> (-6.0f, 9.0f), 2.0f));
    layout.add (std::make_unique<AudioParameterFloat> ("air", "Air (dB)",
                                                       NormalisableRange<float> (-6.0f, 9.0f), 1.5f));
    layout.add (std::make_unique<AudioParameterFloat> ("deess", "De-Ess",
                                                       NormalisableRange<float> (0.0f, 1.0f), 0.3f));
    layout.add (std::make_unique<AudioParameterFloat> ("comp", "Compression",
                                                       NormalisableRange<float> (0.0f, 1.0f), 0.35f));
    layout.add (std::make_unique<AudioParameterFloat> ("mix", "Mix",
                                                       NormalisableRange<float> (0.0f, 1.0f), 1.0f));
    layout.add (std::make_unique<AudioParameterBool> ("bypass_correction", "Bypass Correction", false));
    layout.add (std::make_unique<AudioParameterBool> ("bypass_tone", "Bypass Tone", false));

    return layout;
}

void SingeBetterProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    const int numChannels = getTotalNumOutputChannels();

    corrector.prepare (sampleRate, numChannels);

    juce::dsp::ProcessSpec spec { sampleRate,
                                  (juce::uint32) samplesPerBlock,
                                  (juce::uint32) numChannels };
    toneChain.prepare (spec);

    clipSession.prepare (sampleRate, numChannels);
    dryBuffer.setSize (numChannels, samplesPerBlock);

    setLatencySamples (corrector.getLatencySamples());
}

void SingeBetterProcessor::releaseResources()
{
    corrector.reset();
    toneChain.reset();
}

bool SingeBetterProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    return layouts.getMainInputChannelSet() == out;
}

void SingeBetterProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    for (int ch = getTotalNumInputChannels(); ch < getTotalNumOutputChannels(); ++ch)
        buffer.clear (ch, 0, buffer.getNumSamples());

    clipSession.processCapture (buffer);

    const bool bypassCorrection = apvts.getRawParameterValue ("bypass_correction")->load() > 0.5f;
    const bool bypassTone = apvts.getRawParameterValue ("bypass_tone")->load() > 0.5f;
    const float mix = apvts.getRawParameterValue ("mix")->load();

    dryBuffer.makeCopyOf (buffer, true);

    if (! bypassCorrection)
    {
        corrector.setParameters ((int) apvts.getRawParameterValue ("key")->load(),
                                 (int) apvts.getRawParameterValue ("scale")->load(),
                                 apvts.getRawParameterValue ("strength")->load(),
                                 apvts.getRawParameterValue ("speed")->load());
        corrector.process (buffer);
    }

    if (! bypassTone)
    {
        toneChain.updateEQ (apvts.getRawParameterValue ("presence")->load(),
                            apvts.getRawParameterValue ("air")->load());
        toneChain.setDeEss (apvts.getRawParameterValue ("deess")->load());
        toneChain.setWarmth (apvts.getRawParameterValue ("warmth")->load());
        toneChain.setCompression (apvts.getRawParameterValue ("comp")->load());
        toneChain.process (buffer);
    }

    if (mix < 0.999f)
    {
        for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
        {
            buffer.applyGain (ch, 0, buffer.getNumSamples(), mix);
            buffer.addFrom (ch, 0, dryBuffer, ch, 0, buffer.getNumSamples(), 1.0f - mix);
        }
    }

    clipSession.processPreview (buffer);
}

juce::AudioProcessorEditor* SingeBetterProcessor::createEditor()
{
    return new SingeBetterEditor (*this);
}

void SingeBetterProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void SingeBetterProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new SingeBetterProcessor();
}
