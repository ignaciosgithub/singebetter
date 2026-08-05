#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_dsp/juce_dsp.h>
#include "../offline/NoteAnalyzer.h"
#include "../offline/ClipRenderer.h"
#include "../dsp/ToneChain.h"
#include "../dsp/LoudnessGuard.h"

// Offline command-line SVB processor:
//   svbcli input.wav output.wav [snapStrength=1.0] [driftFlatten=0.35] [yinThreshold=0.15] [style]
// style: "altrock" enables expressive phrasing (onset scoops, end-of-note
// falls, nasal presence lift).
// Runs the clip-editor pipeline (analyse -> per-note correction -> render)
// followed by the tone enhancement chain.
int main (int argc, char* argv[])
{
    if (argc < 3)
    {
        std::cout << "Usage: svbcli input.wav output.wav [snapStrength] [driftFlatten]\n";
        return 1;
    }

    const juce::File inFile (juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]));
    const juce::File outFile (juce::File::getCurrentWorkingDirectory().getChildFile (argv[2]));
    const float snapStrength = argc > 3 ? (float) atof (argv[3]) : 1.0f;
    const float driftFlatten = argc > 4 ? (float) atof (argv[4]) : 0.35f;
    const float yinThreshold = argc > 5 ? (float) atof (argv[5]) : 0.15f;
    const juce::String style = argc > 6 ? juce::String (argv[6]) : juce::String();

    juce::AudioFormatManager manager;
    manager.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (manager.createReaderFor (inFile));
    if (reader == nullptr)
    {
        std::cerr << "Cannot read " << inFile.getFullPathName() << "\n";
        return 1;
    }

    juce::AudioBuffer<float> clip ((int) reader->numChannels, (int) reader->lengthInSamples);
    reader->read (&clip, 0, (int) reader->lengthInSamples, 0, true, true);
    const double sampleRate = reader->sampleRate;

    std::cout << "Analysing " << clip.getNumSamples() << " samples @ " << sampleRate << " Hz\n";
    auto analysis = offline::analyse (clip, sampleRate, yinThreshold);

    int voicedFrames = 0;
    for (const auto& f : analysis.frames)
        if (f.hz > 0.0f) ++voicedFrames;
    std::cout << analysis.notes.size() << " notes, "
              << voicedFrames << "/" << analysis.frames.size() << " voiced frames\n";

    for (auto& note : analysis.notes)
        note.driftFlatten = driftFlatten;

    offline::Phrasing phrasing;
    const bool styled = style.isNotEmpty() && style != "none";
    if (styled)
    {
        phrasing.onsetScoopCents = 70.0f;
        phrasing.endFallCents = 35.0f;
        std::cout << "Phrasing style: " << style << "\n";
    }

    auto rendered = offline::render (clip, analysis, snapStrength,
                                     styled ? &phrasing : nullptr);

    // Tone enhancement.
    ToneChain tone;
    juce::dsp::ProcessSpec spec { sampleRate, (juce::uint32) 512,
                                  (juce::uint32) rendered.getNumChannels() };
    tone.prepare (spec);
    tone.updateEQ (2.0f, 1.5f);
    tone.setDeEss (0.3f);
    tone.setWarmth (0.15f);
    tone.setCompression (0.35f);

    juce::AudioBuffer<float> blockBuffer (rendered.getNumChannels(), 512);
    for (int pos = 0; pos < rendered.getNumSamples(); pos += 512)
    {
        const int len = juce::jmin (512, rendered.getNumSamples() - pos);
        blockBuffer.setSize (rendered.getNumChannels(), len, false, false, true);
        for (int ch = 0; ch < rendered.getNumChannels(); ++ch)
            blockBuffer.copyFrom (ch, 0, rendered, ch, pos, len);
        tone.process (blockBuffer);
        for (int ch = 0; ch < rendered.getNumChannels(); ++ch)
            rendered.copyFrom (ch, pos, blockBuffer, ch, 0, len);
    }

    if (styled)
    {
        // Nasal presence lift (~1.1 kHz) characteristic of alt-rock vocals.
        juce::dsp::ProcessorDuplicator<juce::dsp::IIR::Filter<float>,
                                       juce::dsp::IIR::Coefficients<float>> nasal;
        nasal.prepare (spec);
        *nasal.state = *juce::dsp::IIR::Coefficients<float>::makePeakFilter (
            sampleRate, 1100.0f, 1.0f, juce::Decibels::decibelsToGain (2.5f));
        juce::dsp::AudioBlock<float> block (rendered);
        juce::dsp::ProcessContextReplacing<float> context (block);
        nasal.process (context);
    }

    // Transplant the source's loudness envelope onto the output and
    // hard-clip at the source peak.
    loudness::matchToSource (rendered, clip, sampleRate);

    outFile.deleteFile();
    juce::WavAudioFormat wav;
    auto stream = outFile.createOutputStream();
    if (stream == nullptr)
    {
        std::cerr << "Cannot write " << outFile.getFullPathName() << "\n";
        return 1;
    }
    std::unique_ptr<juce::AudioFormatWriter> writer (
        wav.createWriterFor (stream.get(), sampleRate,
                             (unsigned int) rendered.getNumChannels(), 24, {}, 0));
    if (writer == nullptr)
        return 1;
    stream.release();
    writer->writeFromAudioSampleBuffer (rendered, 0, rendered.getNumSamples());
    std::cout << "Wrote " << outFile.getFullPathName() << "\n";
    return 0;
}
