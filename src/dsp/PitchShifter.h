#pragma once

#include <vector>
#include <cmath>

// Real-time time-domain pitch shifter using two crossfaded read heads on a
// ring buffer (delay-line / "rotating tape head" method). Latency is roughly
// half the grain size. Suitable for the modest ratios used in vocal tuning,
// where it preserves the original timbre well.
class PitchShifter
{
public:
    void prepare (double sampleRateIn)
    {
        sampleRate = sampleRateIn;
        grainSize = (int) (sampleRate * 0.040); // 40 ms grains
        bufferSize = 1;
        while (bufferSize < grainSize * 4)
            bufferSize <<= 1;
        mask = bufferSize - 1;
        buffer.assign ((size_t) bufferSize, 0.0f);
        writePos = 0;
        phase = 0.0;
        reset();
    }

    void reset()
    {
        std::fill (buffer.begin(), buffer.end(), 0.0f);
        writePos = 0;
        phase = 0.0;
    }

    // ratio > 1 shifts up, < 1 shifts down, 1 is (near) passthrough.
    float process (float input, float ratio)
    {
        buffer[(size_t) writePos] = input;

        // Advance sawtooth phase; the read heads sweep through the delay
        // line at a rate proportional to (1 - ratio).
        const double increment = (1.0 - (double) ratio);
        phase += increment;
        const double g = (double) grainSize;
        if (phase >= g) phase -= g;
        if (phase < 0.0) phase += g;

        const double delayA = phase;
        double delayB = phase + g * 0.5;
        if (delayB >= g) delayB -= g;

        // Triangular crossfade between the two heads.
        const float fadeA = crossfadeGain (delayA);
        const float fadeB = crossfadeGain (delayB);

        const float outA = readInterpolated (delayA + (double) grainSize); // keep heads behind write pos
        const float outB = readInterpolated (delayB + (double) grainSize);

        writePos = (writePos + 1) & mask;

        const float norm = fadeA + fadeB;
        return norm > 1.0e-6f ? (outA * fadeA + outB * fadeB) / norm : 0.0f;
    }

    int getLatencySamples() const { return grainSize; }

private:
    float crossfadeGain (double delayWithinGrain) const
    {
        // Triangle window over the grain: max in the middle, zero at edges.
        const double half = (double) grainSize * 0.5;
        const double dist = std::abs (delayWithinGrain - half);
        return (float) (1.0 - dist / half);
    }

    float readInterpolated (double delay) const
    {
        double readPos = (double) writePos - delay;
        while (readPos < 0.0)
            readPos += (double) bufferSize;
        const int i0 = (int) readPos & mask;
        const int i1 = (i0 + 1) & mask;
        const float frac = (float) (readPos - std::floor (readPos));
        return buffer[(size_t) i0] + frac * (buffer[(size_t) i1] - buffer[(size_t) i0]);
    }

    double sampleRate = 44100.0;
    std::vector<float> buffer;
    int bufferSize = 0, mask = 0, grainSize = 0, writePos = 0;
    double phase = 0.0;
};
