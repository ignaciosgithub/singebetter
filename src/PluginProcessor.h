#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "dsp/VoiceCorrector.h"
#include "dsp/ToneChain.h"
#include "offline/ClipSession.h"

class SingeBetterProcessor : public juce::AudioProcessor
{
public:
    SingeBetterProcessor();

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override  { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState apvts;
    VoiceCorrector corrector;
    offline::ClipSession clipSession;

    float getDetectedHz() const { return corrector.getLastDetectedHz(); }
    float getTargetHz() const   { return corrector.getLastTargetHz(); }

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    ToneChain toneChain;
    juce::AudioBuffer<float> dryBuffer;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SingeBetterProcessor)
};
