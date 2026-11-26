// =============================================================================
//  DspCommon.h — utilitaires DSP partagés (aucune dépendance au SDK VST3)
// =============================================================================
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace ca {

constexpr float kPi    = 3.14159265358979323846f;
constexpr float kTwoPi = 6.28318530717958647692f;

inline float clampf (float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline float dbToLin (float db) { return std::pow (10.0f, db * 0.05f); }
inline float linToDb (float lin) { return 20.0f * std::log10 (std::max (lin, 1.0e-9f)); }

/// Approximation rationnelle de tanh, bornée à ±1, pente 1 en zéro (saturation "tape").
inline float softClip (float x)
{
    x = clampf (x, -3.0f, 3.0f);
    return x * (27.0f + x * x) / (27.0f + 9.0f * x * x);
}

inline uint32_t nextPow2 (uint32_t v)
{
    uint32_t p = 1;
    while (p < v) p <<= 1;
    return p;
}

// -----------------------------------------------------------------------------
//  Smoother : lissage exponentiel (1 pôle) d'un paramètre, appelé échantillon par échantillon.
// -----------------------------------------------------------------------------
class Smoother
{
public:
    void prepare (double sampleRate, float tauSeconds)
    {
        coeff_ = 1.0f - std::exp (-1.0f / (tauSeconds * static_cast<float> (sampleRate)));
    }
    void  setTarget (float t) { target_ = t; }
    void  snap (float v)      { cur_ = target_ = v; }
    void  snapToTarget ()     { cur_ = target_; }
    float next ()
    {
        cur_ += coeff_ * (target_ - cur_);
        if (std::fabs (target_ - cur_) < 1.0e-7f) cur_ = target_;   // évite les queues denormales
        return cur_;
    }
    float current () const { return cur_; }
    float target  () const { return target_; }

private:
    float cur_ = 0.0f, target_ = 0.0f, coeff_ = 1.0f;
};

// -----------------------------------------------------------------------------
//  DelayLine : tampon circulaire (puissance de 2) avec lecture interpolée linéairement.
//  Allocation UNIQUEMENT dans allocate() (appelé hors thread audio).
//  Convention : après write(), read(0) renvoie l'échantillon qui vient d'être écrit.
//  => si on lit AVANT d'écrire (boucle de feedback), le retard réel est (d + 1).
// -----------------------------------------------------------------------------
class DelayLine
{
public:
    void allocate (int maxDelaySamples)
    {
        const uint32_t size = nextPow2 (static_cast<uint32_t> (std::max (maxDelaySamples, 1)) + 8u);
        buf_.assign (size, 0.0f);
        mask_ = size - 1;
        w_    = 0;
        maxD_ = static_cast<float> (size - 4);
    }
    void clear ()
    {
        std::fill (buf_.begin (), buf_.end (), 0.0f);
        w_ = 0;
    }
    inline void write (float x)
    {
        w_ = (w_ + 1) & mask_;
        buf_[w_] = x;
    }
    inline float read (float d) const
    {
        d = clampf (d, 0.0f, maxD_);
        const int      di = static_cast<int> (d);
        const float    fr = d - static_cast<float> (di);
        const uint32_t i0 = (w_ - static_cast<uint32_t> (di)) & mask_;
        const uint32_t i1 = (i0 - 1u) & mask_;
        return buf_[i0] + fr * (buf_[i1] - buf_[i0]);
    }

private:
    std::vector<float> buf_;
    uint32_t           mask_ = 0, w_ = 0;
    float              maxD_ = 0.0f;
};

// -----------------------------------------------------------------------------
//  Svf : filtre à variables d'état TPT (Zavalishin) — stable sous modulation de fréquence.
// -----------------------------------------------------------------------------
class Svf
{
public:
    void setup (float fc, double sampleRate, float q)
    {
        fc  = clampf (fc, 10.0f, 0.45f * static_cast<float> (sampleRate));
        g_  = std::tan (kPi * fc / static_cast<float> (sampleRate));
        k_  = 1.0f / q;
        a1_ = 1.0f / (1.0f + g_ * (g_ + k_));
        a2_ = g_ * a1_;
        a3_ = g_ * a2_;
    }
    void reset () { ic1_ = ic2_ = 0.0f; }

    inline float lowpass (float x)
    {
        float v1, v2;
        tick (x, v1, v2);
        return v2;
    }
    inline float highpass (float x)
    {
        float v1, v2;
        tick (x, v1, v2);
        return x - k_ * v1 - v2;
    }

private:
    inline void tick (float x, float& v1, float& v2)
    {
        const float v3 = x - ic2_;
        v1  = a1_ * ic1_ + a2_ * v3;
        v2  = ic2_ + a2_ * ic1_ + a3_ * v3;
        ic1_ = 2.0f * v1 - ic1_;
        ic2_ = 2.0f * v2 - ic2_;
    }
    float g_ = 0, k_ = 1.414f, a1_ = 0, a2_ = 0, a3_ = 0, ic1_ = 0, ic2_ = 0;
};

} // namespace ca
