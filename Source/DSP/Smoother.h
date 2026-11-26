#pragma once

#include <cmath>

namespace kuzko
{
// Lissage d'un paramètre par filtre passe-bas à un pôle : évite les clics quand on tourne un potard.
class Smoother
{
public:
    void prepare (double sampleRate, double timeSeconds)
    {
        coef = (float) (1.0 - std::exp (-1.0 / (timeSeconds * sampleRate)));
        initialised = false;
    }

    // Au premier appel, la valeur démarre directement à la cible (pas de glissement parasite au chargement).
    inline float next (float target)
    {
        if (! initialised) { value = target; initialised = true; }
        value += (target - value) * coef;
        return value;
    }

private:
    float value = 0.0f, coef = 1.0f;
    bool initialised = false;
};
} // namespace kuzko
