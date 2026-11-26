#pragma once

#include <cmath>

namespace kuzko
{
// Filtre biquad (forme transposée directe II) avec les formules de l'"Audio EQ Cookbook" (R. Bristow-Johnson).
class Biquad
{
public:
    void reset() { z1 = z2 = 0.0; }

    // Passe-haut du 2e ordre (12 dB/octave)
    void setHighPass (double sampleRate, double freq, double q)
    {
        const double w0 = 2.0 * kPi * freq / sampleRate;
        const double cw = std::cos (w0), alpha = std::sin (w0) / (2.0 * q);
        setCoeffs ((1.0 + cw) * 0.5, -(1.0 + cw), (1.0 + cw) * 0.5, 1.0 + alpha, -2.0 * cw, 1.0 - alpha);
    }

    // Plateau haute fréquence ("high shelf") : gainDb < 0 = atténuation douce des aigus
    void setHighShelf (double sampleRate, double freq, double gainDb, double slope = 1.0)
    {
        const double A = std::pow (10.0, gainDb / 40.0);
        const double w0 = 2.0 * kPi * freq / sampleRate;
        const double cw = std::cos (w0), sw = std::sin (w0);
        const double alpha = sw * 0.5 * std::sqrt ((A + 1.0 / A) * (1.0 / slope - 1.0) + 2.0);
        const double tsa = 2.0 * std::sqrt (A) * alpha;

        setCoeffs (A * ((A + 1.0) + (A - 1.0) * cw + tsa),
                   -2.0 * A * ((A - 1.0) + (A + 1.0) * cw),
                   A * ((A + 1.0) + (A - 1.0) * cw - tsa),
                   (A + 1.0) - (A - 1.0) * cw + tsa,
                   2.0 * ((A - 1.0) - (A + 1.0) * cw),
                   (A + 1.0) - (A - 1.0) * cw - tsa);
    }

    inline float process (float x)
    {
        const double in = (double) x;
        const double out = b0 * in + z1;
        z1 = b1 * in - a1 * out + z2;
        z2 = b2 * in - a2 * out;
        return (float) out;
    }

private:
    static constexpr double kPi = 3.14159265358979323846;

    void setCoeffs (double B0, double B1, double B2, double A0, double A1, double A2)
    {
        b0 = B0 / A0; b1 = B1 / A0; b2 = B2 / A0;
        a1 = A1 / A0; a2 = A2 / A0;
    }

    double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;
    double z1 = 0.0, z2 = 0.0;
};
} // namespace kuzko
