// =============================================================================
//  CloudReverb.h — réverbe algorithmique "Cloud / Shimmer XXL"
//
//   in --> [diffuseurs allpass (3/canal)] --> FDN 8 lignes (matrice de Hadamard)
//                                              |  lignes modulées (chorus interne)
//                                              |  amortissement des aigus par ligne (Damping)
//                                              |  gain par ligne calculé depuis le RT60 (Decay)
//   out <-- sorties décorrélées L/R
//   Shimmer : sortie -> pitch +12 st -> passe-bas -> soft-clip -> réinjection à l'entrée
//
//  Le Decay (RT60) est lissé : un changement de BPM fait glisser doucement le déclin.
//  Aucune allocation dans process().
// =============================================================================
#pragma once
#include "DspCommon.h"
#include "PitchShifter.h"

namespace ca {

class Allpass
{
public:
    void prepare (int length, float g)
    {
        len_ = std::max (length, 2);
        g_   = g;
        line_.allocate (len_ + 4);
    }
    void reset () { line_.clear (); }
    inline float process (float x)
    {
        const float d = line_.read (static_cast<float> (len_ - 1));
        const float v = x + g_ * d;
        line_.write (v);
        return d - g_ * v;
    }
private:
    DelayLine line_;
    int   len_ = 2;
    float g_   = 0.6f;
};

class CloudReverb
{
public:
    static constexpr int kLines = 8;

    void prepare (double sampleRate)
    {
        sr_ = static_cast<float> (sampleRate);
        const float scale = sr_ / 48000.0f;

        // Longueurs (échantillons @48 kHz) quasi premières entre elles : 44 à 106 ms => grand volume
        static const float kBase[kLines] = { 2113, 2551, 2999, 3347, 3793, 4219, 4663, 5077 };
        for (int i = 0; i < kLines; ++i)
        {
            len_[i] = std::floor (kBase[i] * scale);
            lines_[i].allocate (static_cast<int> (len_[i]) + 64 + static_cast<int> (12.0f * scale));
            lfoInc_[i] = (0.07f + 0.037f * static_cast<float> (i)) / sr_;   // 0.07 .. 0.33 Hz
            lfoPhase_[i] = static_cast<float> (i) / static_cast<float> (kLines);
        }
        static const int kApL[3] = { 113, 167, 241 };
        static const int kApR[3] = { 127, 181, 257 };
        for (int k = 0; k < 3; ++k)
        {
            apL_[k].prepare (static_cast<int> (kApL[k] * scale), 0.6f);
            apR_[k].prepare (static_cast<int> (kApR[k] * scale), 0.6f);
        }
        shL_.prepare (sampleRate);
        shR_.prepare (sampleRate);

        decaySm_.prepare (sampleRate, 0.60f);   // glissement lent du RT60 (changement de BPM)
        dampSm_.prepare  (sampleRate, 0.05f);
        shimSm_.prepare  (sampleRate, 0.05f);
        shimLpA_ = 1.0f - std::exp (-kTwoPi * 6000.0f / sr_);
        reset ();
    }

    void reset ()
    {
        for (auto& l : lines_) l.clear ();
        for (auto& a : apL_) a.reset ();
        for (auto& a : apR_) a.reset ();
        shL_.reset (); shR_.reset ();
        for (int i = 0; i < kLines; ++i) z_[i] = 0.0f;
        sL_ = sR_ = shLpL_ = shLpR_ = 0.0f;
        counter_ = 0;
    }

    void snapToTargets ()
    {
        decaySm_.snapToTarget (); dampSm_.snapToTarget (); shimSm_.snapToTarget ();
        decay_ = decaySm_.current (); damp_ = dampSm_.current (); shim_ = shimSm_.current ();
        updateCoefficients ();
    }

    void setDecaySeconds (float s) { decaySm_.setTarget (clampf (s, 0.5f, 60.0f)); }
    void setDamping (float d01)    { dampSm_.setTarget (clampf (d01, 0.0f, 1.0f)); }
    void setShimmer (float s01)    { shimSm_.setTarget (clampf (s01, 0.0f, 1.0f)); }

    inline void process (float inL, float inR, float& outL, float& outR)
    {
        decay_ = decaySm_.next ();
        damp_  = dampSm_.next ();
        shim_  = shimSm_.next ();
        if (--counter_ <= 0) { updateCoefficients (); counter_ = kUpdateEvery; }

        // Injection : entrée + boucle shimmer (bornée par soft-clip => stabilité garantie)
        const float shimGain = shimGain_;
        float xL = inL + shimGain * sL_;
        float xR = inR + shimGain * sR_;
        for (int k = 0; k < 3; ++k) { xL = apL_[k].process (xL); xR = apR_[k].process (xR); }

        // --- FDN
        float f[kLines], v[kLines];
        for (int i = 0; i < kLines; ++i)
        {
            lfoPhase_[i] += lfoInc_[i];
            lfoPhase_[i] -= std::floor (lfoPhase_[i]);
            const float d = len_[i] - 1.0f + modDepth_ * std::sin (kTwoPi * lfoPhase_[i]);
            const float y = lines_[i].read (d);
            z_[i] = y + dampCoeff_ * (z_[i] - y);          // passe-bas 1 pôle (Damping)
            f[i]  = z_[i];
            v[i]  = f[i] * gain_[i];                        // décroissance (RT60)
        }
        hadamard8 (v);
        for (int i = 0; i < kLines; ++i)
            lines_[i].write (((i & 1) ? xR : xL) * 0.5f + v[i]);

        outL = 0.5f * (f[0] - f[2] + f[4] - f[6]);
        outR = 0.5f * (f[1] - f[3] + f[5] - f[7]);

        // --- Shimmer : +1 octave sur la sortie, pour le prochain échantillon
        shLpL_ += shimLpA_ * (shL_.process (outL, 2.0f) - shLpL_);
        shLpR_ += shimLpA_ * (shR_.process (outR, 2.0f) - shLpR_);
        sL_ = softClip (shLpL_);
        sR_ = softClip (shLpR_);
    }

private:
    static constexpr int   kUpdateEvery = 16;
    static constexpr float kShimmerMax  = 0.30f;

    static inline void hadamard8 (float* v)
    {
        for (int h = 1; h < kLines; h <<= 1)
            for (int i = 0; i < kLines; i += h * 2)
                for (int j = i; j < i + h; ++j)
                {
                    const float a = v[j], b = v[j + h];
                    v[j] = a + b;  v[j + h] = a - b;
                }
        for (int i = 0; i < kLines; ++i) v[i] *= 0.35355339f;   // 1/sqrt(8) : matrice orthonormée
    }

    void updateCoefficients ()
    {
        // gain par ligne : -60 dB après RT60 secondes => g = 10^(-3 * len / (RT60 * fs))
        for (int i = 0; i < kLines; ++i)
            gain_[i] = std::exp (-6.907755f * len_[i] / (decay_ * sr_));

        // Damping : 0 -> 12 kHz (clair) ... 1 -> 2 kHz (sombre), interpolation logarithmique
        const float fc = 12000.0f * std::pow (2000.0f / 12000.0f, damp_);
        dampCoeff_ = std::exp (-kTwoPi * fc / sr_);

        // Gain de la boucle shimmer : plus le decay est long, plus la boucle est "résonante" ->
        // on compense (en 1/decay) pour garder un gain de boucle < 1 même à Shimmer 100 % / decay 30 s.
        shimGain_ = shim_ * kShimmerMax * clampf (3.0f / decay_, 0.1f, 1.0f);

        // Cloud Depth : la modulation interne augmente avec le shimmer
        modDepth_ = (3.0f + 7.0f * shim_) * (sr_ / 48000.0f);
    }

    Allpass     apL_[3], apR_[3];
    DelayLine   lines_[kLines];
    PitchShifter shL_, shR_;
    Smoother    decaySm_, dampSm_, shimSm_;

    float len_[kLines]      = {};
    float gain_[kLines]     = {};
    float z_[kLines]        = {};
    float lfoPhase_[kLines] = {};
    float lfoInc_[kLines]   = {};

    float sr_ = 48000.0f, decay_ = 8.0f, damp_ = 0.5f, shim_ = 0.0f;
    float dampCoeff_ = 0.5f, modDepth_ = 4.0f, shimLpA_ = 0.5f, shimGain_ = 0.0f;
    float sL_ = 0, sR_ = 0, shLpL_ = 0, shLpR_ = 0;
    int   counter_ = 0;
};

} // namespace ca
