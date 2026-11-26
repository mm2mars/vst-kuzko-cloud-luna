// =============================================================================
//  TapePingPongDelay.h — delay stéréo "tape" avec mode ping-pong
//   - temps de retard lissé par un SLEW limité (glissando type bande lors d'un
//     changement de BPM / de subdivision : jamais de saut ni de clic)
//   - léger wow (modulation lente du temps de retard)
//   - feedback filtré (passe-haut ~160 Hz + passe-bas ~3.5 kHz) puis saturé (soft-clip)
//     => répétitions de plus en plus sombres, aucun emballement possible (gain boucle < 1)
// =============================================================================
#pragma once
#include "DspCommon.h"

namespace ca {

class TapePingPongDelay
{
public:
    static constexpr float kMaxFeedback = 0.95f;

    void prepare (double sampleRate, float maxDelaySeconds)
    {
        sr_ = static_cast<float> (sampleRate);
        const int maxSamples = static_cast<int> (maxDelaySeconds * sr_) + 16;
        lineL_.allocate (maxSamples);
        lineR_.allocate (maxSamples);

        slewCoeff_ = 1.0f - std::exp (-1.0f / (0.12f * sr_));
        lpA_       = 1.0f - std::exp (-kTwoPi * 3500.0f / sr_);
        hpA_       = 1.0f - std::exp (-kTwoPi * 160.0f / sr_);
        wowInc_    = 0.55f / sr_;
        fbSm_.prepare (sampleRate, 0.030f);
        ppSm_.prepare (sampleRate, 0.050f);
        reset ();
    }

    void reset ()
    {
        lineL_.clear ();
        lineR_.clear ();
        lpL_ = lpR_ = hpL_ = hpR_ = 0.0f;
        wowPhase_ = 0.0f;
        curDelay_ = -1.0f;   // "non initialisé" : le premier setTarget saute directement à la cible
    }

    void snapToTargets ()
    {
        if (target_ > 0.0f) curDelay_ = target_;
        fbSm_.snapToTarget ();
        ppSm_.snapToTarget ();
    }

    void setTargetDelaySamples (float s)
    {
        target_ = std::max (s, 2.0f);
        if (curDelay_ < 0.0f) curDelay_ = target_;
    }
    void setFeedback (float fb)        { fbSm_.setTarget (clampf (fb, 0.0f, kMaxFeedback)); }
    void setPingPong (bool on)         { ppSm_.setTarget (on ? 1.0f : 0.0f); }

    /// Entrée stéréo -> échos seuls (wet) stéréo. Sûr si les pointeurs d'E/S sont confondus.
    inline void process (float inL, float inR, float& echoL, float& echoR)
    {
        // --- Glissement du temps de retard (slew limité => pitch-bend de bande borné à ±30 %)
        const float diff = target_ - curDelay_;
        if (std::fabs (diff) < 0.01f) curDelay_ = target_;
        else curDelay_ += clampf (diff * slewCoeff_, -kMaxSlew, kMaxSlew);

        // --- Wow lent (±0.06 % du temps de retard)
        wowPhase_ += wowInc_;
        wowPhase_ -= std::floor (wowPhase_);
        const float d = curDelay_ * (1.0f + 0.0006f * std::sin (kTwoPi * wowPhase_)) - 1.0f; // -1 : lecture avant écriture

        const float tapL = lineL_.read (d);
        const float tapR = lineR_.read (d);

        // --- Filtre des répétitions : passe-bas puis passe-haut (HP = x - LP)
        lpL_ += lpA_ * (tapL - lpL_);   lpR_ += lpA_ * (tapR - lpR_);
        hpL_ += hpA_ * (lpL_ - hpL_);   hpR_ += hpA_ * (lpR_ - hpR_);
        const float fL = lpL_ - hpL_;
        const float fR = lpR_ - hpR_;

        // --- Feedback saturé
        const float g  = fbSm_.next ();
        const float pp = ppSm_.next ();
        const float cL = softClip (g * fL);
        const float cR = softClip (g * fR);

        // Normal : L->L, R->R.   Ping-pong : entrée mono dans L, puis L->R->L->R...
        const float mono = 0.5f * (inL + inR);
        const float wL = (inL + cL) * (1.0f - pp) + (mono + cR) * pp;
        const float wR = (inR + cR) * (1.0f - pp) + (cL)        * pp;
        lineL_.write (wL);
        lineR_.write (wR);

        echoL = fL;
        echoR = fR;
    }

private:
    static constexpr float kMaxSlew = 0.3f;   // vitesse max de variation du retard (échantillons / échantillon)

    DelayLine lineL_, lineR_;
    Smoother  fbSm_, ppSm_;
    float sr_ = 48000.0f, slewCoeff_ = 0.0f, lpA_ = 0.0f, hpA_ = 0.0f, wowInc_ = 0.0f, wowPhase_ = 0.0f;
    float curDelay_ = -1.0f, target_ = 0.0f;
    float lpL_ = 0, lpR_ = 0, hpL_ = 0, hpR_ = 0;
};

} // namespace ca
