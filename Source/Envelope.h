#pragma once
#include <cmath>

// Shared by the audio engine and the editor's envelope graph so the display
// always matches what you hear.
namespace envelope
{
    constexpr float kReleaseRangeDb = 72.0f;   // fade-out travels this far before the voice is cut

    inline float dbToGain (float db) { return std::pow (10.0f, db / 20.0f); }

    // KNEE knob 0..1 (0.5 = natural) -> curve exponent 0.25 .. 4
    //   q < 1 : early knee  - level drops fast, then a long tail
    //   q = 1 : natural     - straight line in dB (a classic exponential decay)
    //   q > 1 : late knee   - level holds, then falls away near the end
    inline float kneeToExponent (float knee) { return std::pow (4.0f, 2.0f * knee - 1.0f); }

    // r = 0..1 progress through the release
    inline float releaseGain (float r, float q) { return dbToGain (-kReleaseRangeDb * std::pow (r, q)); }

    // d = 0..1 progress through the decay stage (falls to the sustain level, linear in dB)
    inline float decayGain (float d, float sustainDb) { return dbToGain (sustainDb * d); }
}
