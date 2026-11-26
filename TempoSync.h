// =============================================================================
//  TempoSync.h — conversions BPM -> durées musicales (delay en ms, decay en s)
//  Pur calcul, aucune dépendance au SDK : alimenté par la couche VST3 (ProcessContext).
// =============================================================================
#pragma once
#include <algorithm>

namespace ca {

struct TempoInfo
{
    double bpm    = 120.0;  // dernier tempo VALIDE connu (conservé si l'hôte n'en fournit pas)
    int    sigNum = 4;      // signature rythmique (numérateur)
    int    sigDen = 4;      // signature rythmique (dénominateur)
};

// ---- Subdivisions du delay (ordre = ordre de la liste exposée à l'hôte) -----------------
constexpr int kNumDelayDivisions = 9;
inline const char* const kDelayDivisionNames[kNumDelayDivisions] = {
    "1/16", "1/8T", "1/8", "1/8D", "1/4T", "1/4", "1/4D", "1/2", "1 Bar"
};
// Durée en noires (1.0 = une noire). La dernière entrée (Bar) est calculée via la signature.
inline constexpr double kDelayDivisionBeats[kNumDelayDivisions] = {
    0.25, 1.0 / 3.0, 0.5, 0.75, 2.0 / 3.0, 1.0, 1.5, 2.0, -1.0
};

// ---- Longueurs musicales de la reverb ---------------------------------------------------
constexpr int kNumReverbBars = 4;
inline const char* const kReverbBarsNames[kNumReverbBars] = { "1 Bar", "2 Bars", "4 Bars", "8 Bars" };
inline constexpr double kReverbBarsValues[kNumReverbBars] = { 1.0, 2.0, 4.0, 8.0 };

inline double sanitizeBpm (double bpm)
{
    if (!(bpm > 0.0)) return 120.0;                 // NaN / <=0
    return std::min (std::max (bpm, 20.0), 400.0);
}

/// Durée d'une mesure en noires (4/4 -> 4.0 ; 6/8 -> 3.0 ; 3/4 -> 3.0)
inline double barBeats (const TempoInfo& t)
{
    const int den = t.sigDen > 0 ? t.sigDen : 4;
    const int num = t.sigNum > 0 ? t.sigNum : 4;
    return 4.0 * static_cast<double>(num) / static_cast<double>(den);
}

/// BPM + subdivision -> temps de delay en millisecondes.
/// Si le résultat dépasse maxMs (tempos lents, "1 Bar"), on divise par 2 : le rythme reste musical.
inline double delayMsFromTempo (const TempoInfo& t, int divisionIndex, double maxMs)
{
    divisionIndex = std::min (std::max (divisionIndex, 0), kNumDelayDivisions - 1);
    const double beatMs = 60000.0 / sanitizeBpm (t.bpm);
    double beats = kDelayDivisionBeats[divisionIndex];
    if (beats < 0.0) beats = barBeats (t);
    double ms = beatMs * beats;
    while (ms > maxMs) ms *= 0.5;
    return ms;
}

/// BPM + nombre de mesures -> temps de decay (RT60) en secondes, replié par puissances de 2
/// dans [minSec, maxSec] pour rester utilisable (ex. 8 bars à 60 BPM = 32 s -> 16 s).
inline double reverbDecayFromTempo (const TempoInfo& t, int barsIndex, double minSec, double maxSec)
{
    barsIndex = std::min (std::max (barsIndex, 0), kNumReverbBars - 1);
    double s = kReverbBarsValues[barsIndex] * barBeats (t) * 60.0 / sanitizeBpm (t.bpm);
    while (s > maxSec) s *= 0.5;
    while (s < minSec) s *= 2.0;
    return s;
}

} // namespace ca
