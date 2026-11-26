#pragma once

// KUZKO PANE : moteur DSP du doubleur vocal / Haas spreader.
// Aucune dépendance à JUCE : ce fichier peut être testé et réutilisé seul.
//
//   entrée stéréo --> somme mono ("voix centrée")
//        |--> dry (gain centre) ------------------------------> L et R (signal d'origine)
//        |--> ligne à retard --> lecture L (10-25 ms + dérive) --> passe-haut --> plateau aigus --> sortie L uniquement
//                           \--> lecture R (20-40 ms + dérive) --> passe-haut --> plateau aigus --> sortie R uniquement
//
// Anti filtre en peigne :
//   - retards différents à gauche et à droite (asymétriques), de 10 à 40 ms (zone de l'effet Haas) ;
//   - légère dérive de hauteur différente sur chaque voix (deux "prises" distinctes) ;
//   - doubles filtrées (graves coupés, aigus adoucis) pour ne pas encombrer le centre ni les sibilantes.

#include "DelayLine.h"
#include "Biquad.h"
#include "Smoother.h"
#include <algorithm>
#include <cmath>

namespace kuzko
{
class DoublerEngine
{
public:
    struct Params
    {
        float delayMsL = 17.0f;       // retard de la double gauche (10 - 25 ms)
        float delayMsR = 29.0f;       // retard de la double droite (20 - 40 ms)
        float driftCentsL = 6.0f;     // amplitude de la dérive de hauteur gauche, en cents (crête)
        float driftCentsR = 7.0f;     // amplitude de la dérive de hauteur droite, en cents (crête)
        float dryGain = 1.0f;         // gain linéaire du signal central (voix sèche)
        float wetGain = 0.67f;        // gain linéaire des doubles latérales
    };

    static constexpr double kMaxDelayMs   = 40.0;
    static constexpr double kHighPassHz   = 120.0;    // les doubles ne descendent pas sous ~120 Hz
    static constexpr double kShelfHz      = 8500.0;   // atténuation douce au-dessus de ~8,5 kHz
    static constexpr double kShelfGainDb  = -4.0;

    // À appeler à chaque changement de fréquence d'échantillonnage (et avant la lecture).
    // C'est ici, et seulement ici, qu'on alloue de la mémoire.
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        line.prepare ((int) std::ceil (0.060 * sr) + 8);    // 40 ms + marge pour la dérive

        for (int i = 0; i < 2; ++i)
        {
            hp[i].setHighPass (sr, kHighPassHz, 0.7071);
            hs[i].setHighShelf (sr, kShelfHz, kShelfGainDb);
        }

        sDelayL.prepare (sr, 0.080);   // un changement de retard glisse doucement (80 ms)
        sDelayR.prepare (sr, 0.080);
        sDriftL.prepare (sr, 0.050);
        sDriftR.prepare (sr, 0.050);
        sDry.prepare (sr, 0.030);
        sWet.prepare (sr, 0.030);

        reset();
    }

    void reset()
    {
        line.reset();
        for (int i = 0; i < 2; ++i) { hp[i].reset(); hs[i].reset(); }
        // phases de départ différentes : les deux voix ne bougent jamais ensemble
        phL[0] = 0.5; phL[1] = 2.0;
        phR[0] = 3.1; phR[1] = 4.4;
    }

    // Traitement sur place d'un bloc stéréo. Aucune allocation ici.
    void process (float* left, float* right, int numSamples, const Params& p)
    {
        constexpr double twoPi = 6.283185307179586;
        constexpr double centsToRatio = 1.0 / 1731.234;   // 1 cent = ln(2)/1200
        const double fL[2] = { 0.31, 0.77 };               // Hz : lentes, différentes à gauche...
        const double fR[2] = { 0.43, 0.91 };               // ... et à droite
        const double msToSamples = 0.001 * sr;

        const float dlTarget = std::min (std::max (p.delayMsL, 1.0f), (float) kMaxDelayMs);
        const float drTarget = std::min (std::max (p.delayMsR, 1.0f), (float) kMaxDelayMs);

        for (int i = 0; i < numSamples; ++i)
        {
            const float dl = sDelayL.next (dlTarget);
            const float dr = sDelayR.next (drTarget);
            const float cl = sDriftL.next (p.driftCentsL);
            const float cr = sDriftR.next (p.driftCentsR);
            const float dryG = sDry.next (p.dryGain);
            const float wetG = sWet.next (p.wetGain);

            const float inL = left[i], inR = right[i];
            line.push (0.5f * (inL + inR));

            // Dérive de hauteur : le retard varie lentement => la hauteur varie de quelques cents.
            //   variation de hauteur (rapport) = - d(retard)/dt   ;   retard m(t) = a * sin(2*pi*f*t)
            //   => crête en cents = 1731 * a * 2*pi*f   =>   a = (cents / 1731) / (2*pi*f)
            double modL = 0.0, modR = 0.0;
            for (int k = 0; k < 2; ++k)
            {
                modL += (0.5 * cl * centsToRatio) / (twoPi * fL[k]) * std::sin (phL[k]);
                modR += (0.5 * cr * centsToRatio) / (twoPi * fR[k]) * std::sin (phR[k]);
                phL[k] += twoPi * fL[k] / sr; if (phL[k] > twoPi) phL[k] -= twoPi;
                phR[k] += twoPi * fR[k] / sr; if (phR[k] > twoPi) phR[k] -= twoPi;
            }

            float wetL = line.read ((double) dl * msToSamples + modL * sr);
            float wetR = line.read ((double) dr * msToSamples + modR * sr);

            wetL = hs[0].process (hp[0].process (wetL));
            wetR = hs[1].process (hp[1].process (wetR));

            // doubles 100 % à gauche / 100 % à droite ; voix sèche conservée telle quelle
            left[i]  = dryG * inL + wetG * wetL;
            right[i] = dryG * inR + wetG * wetR;
        }
    }

private:
    double sr = 48000.0;
    DelayLine line;
    Biquad hp[2], hs[2];
    Smoother sDelayL, sDelayR, sDriftL, sDriftR, sDry, sWet;
    double phL[2] { 0.5, 2.0 }, phR[2] { 3.1, 4.4 };
};
} // namespace kuzko
