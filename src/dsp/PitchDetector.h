#pragma once

#include <vector>
#include <cmath>
#include <algorithm>

// YIN pitch detector operating on fixed-size analysis windows.
class PitchDetector
{
public:
    void prepare (double sampleRateIn, int windowSizeIn)
    {
        sampleRate = sampleRateIn;
        windowSize = windowSizeIn;
        halfWindow = windowSize / 2;
        diff.assign ((size_t) halfWindow, 0.0f);
        cmnd.assign ((size_t) halfWindow, 0.0f);
    }

    // Returns detected frequency in Hz, or 0 if unvoiced.
    float detect (const float* samples)
    {
        if (halfWindow < 8)
            return 0.0f;

        for (int tau = 0; tau < halfWindow; ++tau)
        {
            float sum = 0.0f;
            for (int i = 0; i < halfWindow; ++i)
            {
                const float d = samples[i] - samples[i + tau];
                sum += d * d;
            }
            diff[(size_t) tau] = sum;
        }

        cmnd[0] = 1.0f;
        float runningSum = 0.0f;
        for (int tau = 1; tau < halfWindow; ++tau)
        {
            runningSum += diff[(size_t) tau];
            cmnd[(size_t) tau] = runningSum > 0.0f
                ? diff[(size_t) tau] * (float) tau / runningSum
                : 1.0f;
        }

        const int minTau = std::max (2, (int) (sampleRate / maxFrequency));
        const int maxTau = std::min (halfWindow - 2, (int) (sampleRate / minFrequency));

        int bestTau = -1;
        for (int tau = minTau; tau <= maxTau; ++tau)
        {
            if (cmnd[(size_t) tau] < threshold)
            {
                while (tau + 1 <= maxTau && cmnd[(size_t) (tau + 1)] < cmnd[(size_t) tau])
                    ++tau;
                bestTau = tau;
                break;
            }
        }

        if (bestTau < 0)
            return 0.0f;

        // Parabolic interpolation for sub-sample precision.
        float refined = (float) bestTau;
        if (bestTau > 0 && bestTau < halfWindow - 1)
        {
            const float s0 = cmnd[(size_t) (bestTau - 1)];
            const float s1 = cmnd[(size_t) bestTau];
            const float s2 = cmnd[(size_t) (bestTau + 1)];
            const float denom = 2.0f * (2.0f * s1 - s2 - s0);
            if (std::abs (denom) > 1.0e-12f)
                refined += (s2 - s0) / denom;
        }

        return (float) sampleRate / refined;
    }

    float minFrequency = 60.0f;
    float maxFrequency = 1200.0f;
    float threshold    = 0.15f;

private:
    double sampleRate = 44100.0;
    int windowSize = 0;
    int halfWindow = 0;
    std::vector<float> diff, cmnd;
};
