// =============================================================================
//  PitchShifter.h — pitch shifter mono à deux têtes de lecture (delay glissant + fenêtres Hann)
//  Utilisé : (1) dérive de pitch/détune de la voix, (2) boucle Shimmer (+1 octave) de la reverb.
//  Latence moyenne ≈ fenêtre / 2 (≈ 25 ms). Sans allocation dans process().
// =============================================================================
#pragma once
#include "DspCommon.h"

namespace ca {

class PitchShifter
{
public:
    void prepare (double sampleRate, float windowSeconds = 0.050f)
    {
        window_ = std::max (64.0f, windowSeconds * static_cast<float> (sampleRate));
        line_.allocate (static_cast<int> (window_) + 16);
        phase_ = 0.0f;
    }
    void reset () { line_.clear (); phase_ = 0.0f; }

    /// ratio < 1 : plus grave ; ratio > 1 : plus aigu (ex. 0.5 = -12 st, 2.0 = +12 st)
    inline float process (float x, float ratio)
    {
        line_.write (x);

        // Le retard de chaque tête varie linéairement à la vitesse (1 - ratio) => vitesse de lecture = ratio.
        phase_ += (1.0f - ratio) / window_;
        phase_ -= std::floor (phase_);

        float pB = phase_ + 0.5f;
        if (pB >= 1.0f) pB -= 1.0f;

        const float wA = 0.5f - 0.5f * std::cos (kTwoPi * phase_);   // Hann ; wA + wB = 1 (somme constante)
        const float wB = 0.5f - 0.5f * std::cos (kTwoPi * pB);

        return line_.read (phase_ * window_ + 2.0f) * wA + line_.read (pB * window_ + 2.0f) * wB;
    }

private:
    DelayLine line_;
    float     window_ = 2400.0f;
    float     phase_  = 0.0f;
};

} // namespace ca
