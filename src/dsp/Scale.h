#pragma once

#include <cmath>
#include <array>

namespace scales
{
    // Bitmask per scale degree, index 0 = root.
    inline const std::array<std::array<bool, 12>, 3>& masks()
    {
        static const std::array<std::array<bool, 12>, 3> m = {{
            {{ true, false, true, false, true, true, false, true, false, true, false, true }},  // Major
            {{ true, false, true, true, false, true, false, true, true, false, true, false }},  // Natural minor
            {{ true, true, true, true, true, true, true, true, true, true, true, true }},        // Chromatic
        }};
        return m;
    }

    inline double frequencyToMidi (double freqHz)
    {
        return 69.0 + 12.0 * std::log2 (freqHz / 440.0);
    }

    inline double midiToFrequency (double midi)
    {
        return 440.0 * std::pow (2.0, (midi - 69.0) / 12.0);
    }

    // Snap a MIDI note (fractional) to the nearest allowed note of the scale.
    inline double snapMidi (double midi, int rootNote, int scaleIndex)
    {
        const auto& mask = masks()[(size_t) scaleIndex];
        const int nearest = (int) std::lround (midi);

        int best = nearest;
        double bestDist = 1.0e9;
        for (int offset = -6; offset <= 6; ++offset)
        {
            const int candidate = nearest + offset;
            const int degree = ((candidate - rootNote) % 12 + 12) % 12;
            if (! mask[(size_t) degree])
                continue;
            const double dist = std::abs ((double) candidate - midi);
            if (dist < bestDist)
            {
                bestDist = dist;
                best = candidate;
            }
        }
        return (double) best;
    }
}
