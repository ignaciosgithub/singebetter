#include "PluginEditor.h"

SingeBetterEditor::SingeBetterEditor (SingeBetterProcessor& p)
    : AudioProcessorEditor (p), processor (p), pianoRoll (p.clipSession)
{
    // Key / scale
    keyBox.addItemList ({ "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }, 1);
    scaleBox.addItemList ({ "Major", "Minor", "Chromatic" }, 1);
    addAndMakeVisible (keyBox);
    addAndMakeVisible (scaleBox);
    keyAttachment = std::make_unique<ComboAttachment> (processor.apvts, "key", keyBox);
    scaleAttachment = std::make_unique<ComboAttachment> (processor.apvts, "scale", scaleBox);
    keyL.setText ("Key", juce::dontSendNotification);
    scaleL.setText ("Scale", juce::dontSendNotification);
    addAndMakeVisible (keyL);
    addAndMakeVisible (scaleL);

    setupSlider (strength, strengthL, "Strength", "strength");
    setupSlider (speed, speedL, "Speed", "speed");
    setupSlider (warmth, warmthL, "Warmth", "warmth");
    setupSlider (presence, presenceL, "Presence", "presence");
    setupSlider (air, airL, "Air", "air");
    setupSlider (deess, deessL, "De-Ess", "deess");
    setupSlider (comp, compL, "Comp", "comp");
    setupSlider (mix, mixL, "Mix", "mix");

    addAndMakeVisible (bypassCorrection);
    addAndMakeVisible (bypassTone);
    bypassCorrectionAttachment = std::make_unique<ButtonAttachment> (
        processor.apvts, "bypass_correction", bypassCorrection);
    bypassToneAttachment = std::make_unique<ButtonAttachment> (
        processor.apvts, "bypass_tone", bypassTone);

    pitchReadout.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (pitchReadout);

    // Clip editor
    addAndMakeVisible (pianoRoll);
    pianoRoll.onNoteEdited = [this] { renderAndMaybePreview(); };

    addAndMakeVisible (captureButton);
    addAndMakeVisible (analyseButton);
    addAndMakeVisible (previewButton);
    addAndMakeVisible (renderButton);

    captureButton.setClickingTogglesState (true);
    captureButton.onClick = [this]
    {
        if (captureButton.getToggleState())
        {
            processor.clipSession.startCapture();
            captureButton.setButtonText ("Stop");
        }
        else
        {
            processor.clipSession.stopCapture();
            captureButton.setButtonText ("Capture");
        }
    };

    analyseButton.onClick = [this]
    {
        if (! processor.clipSession.hasClip())
        {
            clipStatus.setText ("No clip captured yet", juce::dontSendNotification);
            return;
        }
        processor.clipSession.analyseClip();
        clipStatus.setText (juce::String (processor.clipSession.analysis.notes.size())
                                + " notes detected — drag to edit, double-click to reset",
                            juce::dontSendNotification);
        pianoRoll.repaint();
    };

    previewButton.onClick = [this]
    {
        if (processor.clipSession.previewing.load())
        {
            processor.clipSession.stopPreview();
            return;
        }
        processor.clipSession.renderClip ((float) clipStrength.getValue());
        processor.clipSession.startPreview();
    };

    renderButton.onClick = [this]
    {
        processor.clipSession.renderClip ((float) clipStrength.getValue());
        fileChooser = std::make_unique<juce::FileChooser> (
            "Save corrected clip", juce::File::getSpecialLocation (juce::File::userMusicDirectory),
            "*.wav");
        fileChooser->launchAsync (juce::FileBrowserComponent::saveMode
                                      | juce::FileBrowserComponent::canSelectFiles,
                                  [this] (const juce::FileChooser& chooser)
                                  {
                                      auto file = chooser.getResult();
                                      if (file == juce::File())
                                          return;
                                      if (! file.hasFileExtension ("wav"))
                                          file = file.withFileExtension ("wav");
                                      const bool ok = processor.clipSession.exportWav (file);
                                      clipStatus.setText (ok ? "Saved " + file.getFullPathName()
                                                             : "Failed to save WAV",
                                                          juce::dontSendNotification);
                                  });
    };

    clipStrength.setSliderStyle (juce::Slider::LinearHorizontal);
    clipStrength.setRange (0.0, 1.0, 0.01);
    clipStrength.setValue (1.0);
    clipStrength.setTextBoxStyle (juce::Slider::TextBoxRight, false, 50, 18);
    addAndMakeVisible (clipStrength);
    clipStrengthL.setText ("Snap", juce::dontSendNotification);
    addAndMakeVisible (clipStrengthL);

    driftFlatten.setSliderStyle (juce::Slider::LinearHorizontal);
    driftFlatten.setRange (0.0, 1.0, 0.01);
    driftFlatten.setValue (0.0);
    driftFlatten.setTextBoxStyle (juce::Slider::TextBoxRight, false, 50, 18);
    driftFlatten.onValueChange = [this]
    {
        for (auto& note : processor.clipSession.analysis.notes)
            note.driftFlatten = (float) driftFlatten.getValue();
    };
    addAndMakeVisible (driftFlatten);
    driftFlattenL.setText ("Flatten", juce::dontSendNotification);
    addAndMakeVisible (driftFlattenL);

    clipStatus.setJustificationType (juce::Justification::centredLeft);
    addAndMakeVisible (clipStatus);

    setSize (760, 640);
    startTimerHz (15);
}

SingeBetterEditor::~SingeBetterEditor() = default;

void SingeBetterEditor::setupSlider (juce::Slider& slider, juce::Label& label,
                                     const juce::String& name, const juce::String& paramID)
{
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 60, 16);
    addAndMakeVisible (slider);
    sliderAttachments.push_back (std::make_unique<SliderAttachment> (processor.apvts, paramID, slider));

    label.setText (name, juce::dontSendNotification);
    label.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (label);
}

void SingeBetterEditor::renderAndMaybePreview()
{
    // Note edits take effect on the next Preview / Render click; nothing to do
    // eagerly, but keep the hook for future auto-preview behaviour.
}

void SingeBetterEditor::timerCallback()
{
    const float detected = processor.getDetectedHz();
    const float target = processor.getTargetHz();
    juce::String text;
    if (detected > 0.0f)
    {
        text << juce::String (detected, 1) << " Hz";
        if (target > 0.0f)
            text << "  \u2192  " << juce::String (target, 1) << " Hz";
    }
    else
    {
        text = "no pitch";
    }
    pitchReadout.setText (text, juce::dontSendNotification);

    if (processor.clipSession.capturing.load())
    {
        const double seconds = processor.clipSession.captureLength.load()
                               / processor.clipSession.getSampleRate();
        clipStatus.setText ("Recording... " + juce::String (seconds, 1) + " s",
                            juce::dontSendNotification);
    }
}

void SingeBetterEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff14141a));
    g.setColour (juce::Colours::white);
    g.setFont (20.0f);
    g.drawText ("SingeBetter", 10, 6, 300, 24, juce::Justification::left);
    g.setFont (13.0f);
    g.setColour (juce::Colours::grey);
    g.drawText ("Real-time singing voice beautifier", 10, 28, 400, 18, juce::Justification::left);
    g.drawText ("Clip editor (capture \u2192 analyse \u2192 edit \u2192 preview / render)",
                10, 318, 500, 18, juce::Justification::left);
}

void SingeBetterEditor::resized()
{
    auto area = getLocalBounds().reduced (10);
    area.removeFromTop (40);

    auto topRow = area.removeFromTop (26);
    keyL.setBounds (topRow.removeFromLeft (34));
    keyBox.setBounds (topRow.removeFromLeft (70));
    topRow.removeFromLeft (10);
    scaleL.setBounds (topRow.removeFromLeft (44));
    scaleBox.setBounds (topRow.removeFromLeft (100));
    pitchReadout.setBounds (topRow);

    area.removeFromTop (6);
    auto knobRow = area.removeFromTop (110);
    const int knobWidth = knobRow.getWidth() / 8;
    juce::Slider* sliders[] = { &strength, &speed, &warmth, &presence, &air, &deess, &comp, &mix };
    juce::Label* labels[] = { &strengthL, &speedL, &warmthL, &presenceL, &airL, &deessL, &compL, &mixL };
    for (int i = 0; i < 8; ++i)
    {
        auto cell = knobRow.removeFromLeft (knobWidth);
        labels[i]->setBounds (cell.removeFromTop (16));
        sliders[i]->setBounds (cell);
    }

    auto bypassRow = area.removeFromTop (26);
    bypassCorrection.setBounds (bypassRow.removeFromLeft (140));
    bypassTone.setBounds (bypassRow.removeFromLeft (140));

    area.removeFromTop (30); // section label painted in paint()

    auto clipButtons = area.removeFromTop (28);
    captureButton.setBounds (clipButtons.removeFromLeft (90));
    clipButtons.removeFromLeft (6);
    analyseButton.setBounds (clipButtons.removeFromLeft (90));
    clipButtons.removeFromLeft (6);
    previewButton.setBounds (clipButtons.removeFromLeft (90));
    clipButtons.removeFromLeft (6);
    renderButton.setBounds (clipButtons.removeFromLeft (110));
    clipButtons.removeFromLeft (12);
    clipStrengthL.setBounds (clipButtons.removeFromLeft (40));
    clipStrength.setBounds (clipButtons.removeFromLeft (130));
    clipButtons.removeFromLeft (8);
    driftFlattenL.setBounds (clipButtons.removeFromLeft (50));
    driftFlatten.setBounds (clipButtons);

    area.removeFromTop (6);
    clipStatus.setBounds (area.removeFromBottom (22));
    pianoRoll.setBounds (area);
}
