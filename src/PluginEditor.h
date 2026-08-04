#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "PianoRoll.h"

class SingeBetterEditor : public juce::AudioProcessorEditor,
                          private juce::Timer
{
public:
    explicit SingeBetterEditor (SingeBetterProcessor&);
    ~SingeBetterEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void renderAndMaybePreview();

    SingeBetterProcessor& processor;

    // Live section
    juce::ComboBox keyBox, scaleBox;
    juce::Slider strength, speed, warmth, presence, air, deess, comp, mix;
    juce::Label strengthL, speedL, warmthL, presenceL, airL, deessL, compL, mixL, keyL, scaleL;
    juce::ToggleButton bypassCorrection { "Bypass tuning" }, bypassTone { "Bypass tone" };
    juce::Label pitchReadout;

    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ComboAttachment = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;
    std::vector<std::unique_ptr<SliderAttachment>> sliderAttachments;
    std::unique_ptr<ComboAttachment> keyAttachment, scaleAttachment;
    std::unique_ptr<ButtonAttachment> bypassCorrectionAttachment, bypassToneAttachment;

    // Clip editor section
    PianoRoll pianoRoll;
    juce::TextButton captureButton { "Capture" },
                     analyseButton { "Analyse" },
                     previewButton { "Preview" },
                     renderButton  { "Render WAV" };
    juce::Slider clipStrength, driftFlatten;
    juce::Label clipStrengthL, driftFlattenL, clipStatus;
    std::unique_ptr<juce::FileChooser> fileChooser;

    void setupSlider (juce::Slider&, juce::Label&, const juce::String& name,
                      const juce::String& paramID);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SingeBetterEditor)
};
