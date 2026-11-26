// =============================================================================
//  Ducker.h — ducking dynamique piloté par le signal d'entrée (Dry)
//   détecteur de crête (attaque 5 ms / relâchement 60 ms)
//   -> réduction de gain cible (smoothstep entre le seuil et seuil+12 dB, plafonnée à depthDb)
//   -> lissage asymétrique : descente 20 ms, remontée douce 700 ms (queue qui "respire" dans les blancs)
// =============================================================================
#pragma once
#include "DspCommon.h"

namespace ca {

class Ducker
{
public:
    void prepare (double sampleRate)
    {
        const float sr = static_cast<float> (sampleRate);
        detAtk_ = std::exp (-1.0f / (0.005f * sr));
        detRel_ = std::exp (-1.0f / (0.060f * sr));
        grAtk_  = 1.0f - std::exp (-1.0f / (0.020f * sr));
        grRel_  = 1.0f - std::exp (-1.0f / (0.700f * sr));
        reset ();
    }
    void reset () { env_ = 0.0f; gr_ = 0.0f; }

    /// @return gain linéaire (<= 1) à appliquer à la partie "queue" (échos + reverb)
    inline float process (float inL, float inR, float thresholdDb, float depthDb)
    {
        const float level = std::max (std::fabs (inL), std::fabs (inR));
        const float c = (level > env_) ? detAtk_ : detRel_;
        env_ = level + c * (env_ - level);

        const float over = linToDb (env_) - thresholdDb;
        const float x    = clampf (over / 12.0f, 0.0f, 1.0f);
        const float target = x * x * (3.0f - 2.0f * x) * depthDb;

        gr_ += (target > gr_ ? grAtk_ : grRel_) * (target - gr_);
        return dbToLin (-gr_);
    }

private:
    float detAtk_ = 0, detRel_ = 0, grAtk_ = 0, grRel_ = 0, env_ = 0, gr_ = 0;
};

} // namespace ca
