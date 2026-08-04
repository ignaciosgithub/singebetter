#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "offline/ClipSession.h"

// Simple Melodyne-style note view: detected pitch curve plus draggable note
// blobs. Dragging a note vertically changes its semitone offset.
class PianoRoll : public juce::Component
{
public:
    explicit PianoRoll (offline::ClipSession& sessionIn) : session (sessionIn) {}

    std::function<void()> onNoteEdited;

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colour (0xff1a1a22));

        const auto& analysis = session.analysis;
        if (analysis.notes.empty() && analysis.frames.empty())
        {
            g.setColour (juce::Colours::grey);
            g.drawText ("Capture a clip, then press Analyse",
                        getLocalBounds(), juce::Justification::centred);
            return;
        }

        computeRange();

        // Horizontal semitone grid lines.
        for (int midi = (int) std::floor (midiLow); midi <= (int) std::ceil (midiHigh); ++midi)
        {
            const float y = midiToY ((double) midi);
            const int pc = ((midi % 12) + 12) % 12;
            const bool isC = pc == 0;
            g.setColour (isC ? juce::Colour (0xff3a3a4c) : juce::Colour (0xff26262f));
            g.drawHorizontalLine ((int) y, 0.0f, (float) getWidth());
            if (isC)
            {
                g.setColour (juce::Colours::grey);
                g.drawText ("C" + juce::String (midi / 12 - 1), 2, (int) y - 14, 40, 14,
                            juce::Justification::left);
            }
        }

        // Pitch curve.
        g.setColour (juce::Colour (0xff5588ff).withAlpha (0.55f));
        juce::Path curve;
        bool started = false;
        for (const auto& frame : analysis.frames)
        {
            if (frame.hz <= 0.0f) { started = false; continue; }
            const float x = sampleToX (frame.startSample);
            const float y = midiToY (frame.midi);
            if (! started) { curve.startNewSubPath (x, y); started = true; }
            else curve.lineTo (x, y);
        }
        g.strokePath (curve, juce::PathStrokeType (1.5f));

        // Notes.
        for (int n = 0; n < (int) analysis.notes.size(); ++n)
        {
            const auto& note = analysis.notes[(size_t) n];
            const auto rect = noteRect (note);
            const bool selected = n == draggedNote;
            g.setColour (selected ? juce::Colour (0xffffaa33).withAlpha (0.8f)
                                  : juce::Colour (0xff33cc88).withAlpha (0.6f));
            g.fillRoundedRectangle (rect, 4.0f);
            g.setColour (juce::Colours::white.withAlpha (0.8f));
            g.drawRoundedRectangle (rect, 4.0f, 1.0f);
            if (note.userOffsetSemis != 0)
                g.drawText ((note.userOffsetSemis > 0 ? "+" : "")
                                + juce::String (note.userOffsetSemis),
                            rect, juce::Justification::centred);
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        draggedNote = -1;
        auto& notes = session.analysis.notes;
        for (int n = 0; n < (int) notes.size(); ++n)
        {
            if (noteRect (notes[(size_t) n]).contains (e.position))
            {
                draggedNote = n;
                dragStartOffset = notes[(size_t) n].userOffsetSemis;
                break;
            }
        }
        repaint();
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (draggedNote < 0)
            return;
        const double semisPerPixel = (midiHigh - midiLow) / (double) juce::jmax (1, getHeight());
        const int deltaSemis = (int) std::lround (-e.getDistanceFromDragStartY() * semisPerPixel);
        session.analysis.notes[(size_t) draggedNote].userOffsetSemis = dragStartOffset + deltaSemis;
        repaint();
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        if (draggedNote >= 0 && onNoteEdited)
            onNoteEdited();
        draggedNote = -1;
        repaint();
    }

    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        auto& notes = session.analysis.notes;
        for (auto& note : notes)
        {
            if (noteRect (note).contains (e.position))
            {
                note.userOffsetSemis = 0;
                if (onNoteEdited)
                    onNoteEdited();
                repaint();
                return;
            }
        }
    }

private:
    void computeRange()
    {
        midiLow = 127.0;
        midiHigh = 0.0;
        for (const auto& frame : session.analysis.frames)
        {
            if (frame.hz <= 0.0f) continue;
            midiLow = juce::jmin (midiLow, frame.midi);
            midiHigh = juce::jmax (midiHigh, frame.midi);
        }
        for (const auto& note : session.analysis.notes)
        {
            const double edited = note.midi + note.userOffsetSemis;
            midiLow = juce::jmin (midiLow, edited);
            midiHigh = juce::jmax (midiHigh, edited);
        }
        if (midiLow > midiHigh) { midiLow = 48.0; midiHigh = 72.0; }
        midiLow -= 3.0;
        midiHigh += 3.0;

        totalSamples = 1;
        if (! session.analysis.frames.empty())
            totalSamples = session.analysis.frames.back().startSample + session.analysis.hopSize;
    }

    float sampleToX (int sample) const
    {
        return (float) sample / (float) totalSamples * (float) getWidth();
    }

    float midiToY (double midi) const
    {
        return (float) ((midiHigh - midi) / (midiHigh - midiLow) * (double) getHeight());
    }

    juce::Rectangle<float> noteRect (const offline::Note& note) const
    {
        const double midi = note.midi + note.userOffsetSemis;
        const float x0 = sampleToX (note.startSample);
        const float x1 = sampleToX (note.endSample());
        const float yc = midiToY (midi);
        const float halfSemi = (float) (getHeight() / (midiHigh - midiLow)) * 0.5f;
        return { x0, yc - halfSemi, juce::jmax (6.0f, x1 - x0), halfSemi * 2.0f };
    }

    offline::ClipSession& session;
    double midiLow = 48.0, midiHigh = 72.0;
    int totalSamples = 1;
    int draggedNote = -1, dragStartOffset = 0;
};
