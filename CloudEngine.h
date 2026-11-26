// =============================================================================
//  CloudEngine.h — chaîne DSP complète (indépendante du SDK VST3)
//
//   in ─► [1 Bandpass vocal : HP 150-400 Hz / LP 8k-3k Hz (4e ordre)]
//      ─► [2 Pitch / Formant drift : pitch -12..0 st + détune LFO, mélangé au signal direct]
//      ─► [3 Tape / Ping-Pong Delay (sync BPM ou ms)]   x ──┬─────────────► direct
//      ─► [4 Cloud / Shimmer Reverb (decay sync BPM ou s)]  ├─ échos ────┐
//                                                           └─ reverb ───┤ × gain de ducking
//      ◄─ [5 Ducking : détecteur sur l'entrée DRY]                      ▼
//                                          wet = direct + ducking × (échos + reverb)
//   out = dry·cos(m·π/2) + wet·sin(m·π/2)       (crossfade à puissance constante)
//
//  Contraintes : stéréo, aucune allocation dans process(), tous les paramètres lissés.
// =============================================================================
#pragma once
#include "CloudReverb.h"
#include "Ducker.h"
#include "PitchShifter.h"
#include "TapePingPongDelay.h"
#include "TempoSync.h"

namespace ca {

/// Paramètres en valeurs "réelles" (déjà dénormalisées), remplis par la couche VST3.
struct EngineParams
{
    float distance      = 0.35f;   // 0..1  (HP 150->400 Hz, LP 8k->3 kHz)
    float pitchSemis    = -5.0f;   // -12..0 demi-tons
    bool  delaySync     = true;
    int   delayDivision = 3;       // index dans kDelayDivisionNames
    float delayTimeMs   = 375.0f;  // 50..1500 ms (mode manuel)
    float feedback      = 0.45f;   // 0..1
    bool  pingPong      = true;
    bool  reverbSync    = true;
    int   reverbBars    = 1;       // index dans kReverbBarsNames
    float reverbDecaySec = 8.0f;   // 2..20 s (mode manuel)
    float shimmer       = 0.25f;   // 0..1
    float damping       = 0.5f;    // 0..1
    float duckThresholdDb = -30.0f; // seuil de détection (plus bas = plus sensible)
    float duckDepthDb   = 9.0f;    // réduction maximale
    float dryWet        = 0.5f;    // 0..1
};

class CloudEngine
{
public:
    static constexpr float  kMaxDelayMs = 3900.0f;
    static constexpr double kMinDecay   = 2.0;
    static constexpr double kMaxDecay   = 30.0;

    /// À appeler hors thread audio (setActive) : c'est ici que toute la mémoire est allouée.
    void prepare (double sampleRate)
    {
        sr_ = sampleRate;
        distSm_.prepare (sr_, 0.050f);   pitchSm_.prepare (sr_, 0.050f);
        mixSm_.prepare (sr_, 0.030f);    duckThrSm_.prepare (sr_, 0.050f);
        duckDepthSm_.prepare (sr_, 0.050f);

        shL_.prepare (sr_);  shR_.prepare (sr_);
        delay_.prepare (sr_, kMaxDelayMs / 1000.0f + 0.2f);
        reverb_.prepare (sr_);
        ducker_.prepare (sr_);
        reset ();
    }

    void reset ()
    {
        hpL_.reset (); hpR_.reset (); lp1L_.reset (); lp1R_.reset (); lp2L_.reset (); lp2R_.reset ();
        shL_.reset (); shR_.reset ();
        delay_.reset (); reverb_.reset (); ducker_.reset ();
        lfoPhaseL_ = 0.0f; lfoPhaseR_ = 0.37f;
        sub_ = 0;
    }

    /// Saute directement aux valeurs cibles (initialisation / chargement d'état) : pas de glissement parasite.
    void snapToTargets ()
    {
        distSm_.snapToTarget (); pitchSm_.snapToTarget (); mixSm_.snapToTarget ();
        duckThrSm_.snapToTarget (); duckDepthSm_.snapToTarget ();
        delay_.snapToTargets (); reverb_.snapToTargets ();
        dist_ = distSm_.current ();
        updateFilters ();
    }

    /// Appelé une fois par bloc : convertit BPM -> temps réels, programme les cibles des smoothers.
    void setParams (const EngineParams& p, const TempoInfo& tempo)
    {
        distSm_.setTarget (p.distance);
        pitchSm_.setTarget (p.pitchSemis);
        mixSm_.setTarget (p.dryWet);
        duckThrSm_.setTarget (p.duckThresholdDb);
        duckDepthSm_.setTarget (p.duckDepthDb);

        // ---- Delay : sync (BPM -> ms) ou manuel
        const double delayMs = p.delaySync ? delayMsFromTempo (tempo, p.delayDivision, kMaxDelayMs)
                                           : static_cast<double> (p.delayTimeMs);
        const double dms = std::min (std::max (delayMs, 20.0), static_cast<double> (kMaxDelayMs));
        delay_.setTargetDelaySamples (static_cast<float> (dms * 0.001 * sr_));
        delay_.setFeedback (p.feedback * TapePingPongDelay::kMaxFeedback);
        delay_.setPingPong (p.pingPong);

        // ---- Reverb : sync (BPM -> secondes) ou manuel
        const double decay = p.reverbSync ? reverbDecayFromTempo (tempo, p.reverbBars, kMinDecay, kMaxDecay)
                                          : static_cast<double> (p.reverbDecaySec);
        reverb_.setDecaySeconds (static_cast<float> (decay));
        reverb_.setDamping (p.damping);
        reverb_.setShimmer (p.shimmer);

        lastDelayMs_ = dms;
        lastDecaySec_ = decay;
    }

    double lastDelayMs () const   { return lastDelayMs_; }
    double lastDecaySec () const  { return lastDecaySec_; }

    /// Traitement stéréo. inL/inR peuvent être identiques à outL/outR (in-place).
    void process (const float* inL, const float* inR, float* outL, float* outR, int numSamples)
    {
        for (int i = 0; i < numSamples; ++i)
        {
            const float dryL = inL[i];
            const float dryR = inR[i];

            // ---- lissage des paramètres (par échantillon)
            dist_ = distSm_.next ();
            const float semis = pitchSm_.next ();
            const float mix   = mixSm_.next ();
            const float thr   = duckThrSm_.next ();
            const float depth = duckDepthSm_.next ();

            if (sub_ <= 0) { updateFilters (); sub_ = kSubBlock; }
            --sub_;

            // ---- 1. Bandpass vocal "lointain"
            float xL = lp2L_.lowpass (lp1L_.lowpass (hpL_.highpass (dryL)));
            float xR = lp2R_.lowpass (lp1R_.lowpass (hpR_.highpass (dryR)));

            // ---- 2. Pitch / formant drift : pitch fixe + détune lent (LFO ±7 cents, L et R désynchronisés)
            lfoPhaseL_ += 0.23f / static_cast<float> (sr_);  lfoPhaseL_ -= std::floor (lfoPhaseL_);
            lfoPhaseR_ += 0.31f / static_cast<float> (sr_);  lfoPhaseR_ -= std::floor (lfoPhaseR_);
            const float ratioL = std::exp2 ((semis + 0.07f * std::sin (kTwoPi * lfoPhaseL_)) / 12.0f);
            const float ratioR = std::exp2 ((semis - 0.07f * std::sin (kTwoPi * lfoPhaseR_)) / 12.0f);
            xL += kShiftBlend * (shL_.process (xL, ratioL) - xL);
            xR += kShiftBlend * (shR_.process (xR, ratioR) - xR);

            // ---- 3. Delay tape / ping-pong
            float eL, eR;
            delay_.process (xL, xR, eL, eR);

            // ---- 4. Reverb cloud/shimmer (alimentée par la voix + les échos)
            float rL, rR;
            reverb_.process (xL + kEchoLevel * eL, xR + kEchoLevel * eR, rL, rR);

            // ---- 5. Ducking : détection sur le DRY, appliqué aux queues uniquement
            const float duck = ducker_.process (dryL, dryR, thr, depth);

            const float wetL = kDirectLevel * xL + duck * (kEchoLevel * eL + kReverbLevel * rL);
            const float wetR = kDirectLevel * xR + duck * (kEchoLevel * eR + kReverbLevel * rR);

            // ---- Dry/Wet à puissance constante
            const float a = mix * (kPi * 0.5f);
            outL[i] = dryL * std::cos (a) + wetL * std::sin (a);
            outR[i] = dryR * std::cos (a) + wetR * std::sin (a);
        }
    }

private:
    static constexpr int   kSubBlock    = 32;
    static constexpr float kShiftBlend  = 0.6f;   // part du signal pitché vs direct
    static constexpr float kDirectLevel = 0.8f;
    static constexpr float kEchoLevel   = 0.65f;
    static constexpr float kReverbLevel = 0.9f;

    void updateFilters ()
    {
        const float fHp = 150.0f * std::pow (400.0f / 150.0f, dist_);
        const float fLp = 8000.0f * std::pow (3000.0f / 8000.0f, dist_);
        hpL_.setup (fHp, sr_, 0.7071f);  hpR_.setup (fHp, sr_, 0.7071f);
        // LP Butterworth 4e ordre = 2 biquads (Q 0.5412 et 1.3066) : pente 24 dB/oct, effet "brouillard"
        lp1L_.setup (fLp, sr_, 0.5412f); lp1R_.setup (fLp, sr_, 0.5412f);
        lp2L_.setup (fLp, sr_, 1.3066f); lp2R_.setup (fLp, sr_, 1.3066f);
    }

    double sr_ = 48000.0;
    double lastDelayMs_ = 0.0, lastDecaySec_ = 0.0;
    Smoother distSm_, pitchSm_, mixSm_, duckThrSm_, duckDepthSm_;
    Svf hpL_, hpR_, lp1L_, lp1R_, lp2L_, lp2R_;
    PitchShifter shL_, shR_;
    float lfoPhaseL_ = 0.0f, lfoPhaseR_ = 0.37f;
    TapePingPongDelay delay_;
    CloudReverb reverb_;
    Ducker ducker_;
    int   sub_  = 0;
    float dist_ = 0.35f;
};

} // namespace ca
