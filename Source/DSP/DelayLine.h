#pragma once

#include <algorithm>
#include <vector>

namespace kuzko
{
// Ligne à retard circulaire (ring buffer) avec lecture fractionnaire par interpolation cubique (Hermite).
// La mémoire est allouée UNIQUEMENT dans prepare() ; push() et read() n'allouent rien.
class DelayLine
{
public:
    // maxDelaySamples : plus grand retard qu'on pourra demander à read()
    void prepare (int maxDelaySamples)
    {
        maxDelay = std::max (4, maxDelaySamples);
        int n = 1;
        while (n < maxDelay + 8) n <<= 1;            // taille = puissance de 2 -> masque rapide
        buffer.assign ((size_t) n, 0.0f);
        mask = n - 1;
        writePos = 0;
    }

    void reset()
    {
        std::fill (buffer.begin(), buffer.end(), 0.0f);
        writePos = 0;
    }

    // Écrit un échantillon (le plus récent).
    inline void push (float x)
    {
        buffer[(size_t) writePos] = x;
        writePos = (writePos + 1) & mask;
    }

    // Lit le signal retardé de "delaySamples" échantillons (fractionnaire autorisé).
    // 0 = l'échantillon qu'on vient d'écrire. Le retard est borné à [2, maxDelay].
    inline float read (double delaySamples) const
    {
        const double d = std::min (std::max (delaySamples, 2.0), (double) maxDelay);
        const int di = (int) d;
        const float frac = (float) (d - (double) di);

        // Position réelle = (writePos - 1) - d ; on interpole entre i0 et i0 + 1 avec t = 1 - frac
        const int i0 = writePos - 1 - di - 1;
        const float t = 1.0f - frac;

        const float xm1 = at (i0 - 1), x0 = at (i0), x1 = at (i0 + 1), x2 = at (i0 + 2);

        const float c1 = 0.5f * (x1 - xm1);
        const float c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2;
        const float c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
        return ((c3 * t + c2) * t + c1) * t + x0;
    }

    int getMaxDelay() const { return maxDelay; }

private:
    inline float at (int i) const { return buffer[(size_t) ((unsigned) i & (unsigned) mask)]; }

    std::vector<float> buffer;
    int mask = 0, writePos = 0, maxDelay = 4;
};
} // namespace kuzko
