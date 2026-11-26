// Test autonome du moteur DSP (sans JUCE) :
//   g++ -std=c++17 -O2 -I Source/DSP tests/engine_test.cpp -o engine_test && ./engine_test
#include "DoublerEngine.h"
#include <cstdio>
#include <cstdlib>
#include <vector>

using namespace kuzko;
static int failures = 0;
static void check (bool ok, const char* what, double value)
{
    std::printf ("[%s] %s (%.4g)\n", ok ? "OK " : "ERR", what, value);
    if (! ok) ++failures;
}

static void run (double sr, const std::vector<float>& in, DoublerEngine::Params p,
                 std::vector<float>& outL, std::vector<float>& outR, int block = 256)
{
    DoublerEngine e; e.prepare (sr);
    outL = in; outR = in;
    for (size_t s = 0; s < in.size(); s += (size_t) block)
    {
        const int n = (int) std::min<size_t> ((size_t) block, in.size() - s);
        e.process (outL.data() + s, outR.data() + s, n, p);
    }
}

// fréquence instantanée par passages à zéro -> écart en cents par rapport à f0
static double peakCents (const std::vector<float>& y, double sr, double f0, double fromSec)
{
    double peak = 0.0, prevT = -1.0;
    for (size_t i = (size_t) (fromSec * sr); i + 1 < y.size(); ++i)
        if (y[i] < 0.f && y[i + 1] >= 0.f)
        {
            const double t = (double) i + (double) (-y[i]) / (double) (y[i + 1] - y[i]);
            if (prevT > 0) peak = std::max (peak, std::abs (1200.0 * std::log2 ((sr / (t - prevT)) / f0)));
            prevT = t;
        }
    return peak;
}

static double rmsDb (const std::vector<float>& y, size_t from)
{
    double s = 0; for (size_t i = from; i < y.size(); ++i) s += (double) y[i] * y[i];
    return 10.0 * std::log10 (s / (double) (y.size() - from) + 1e-30);
}

int main()
{
    const double sr = 48000.0; const size_t N = (size_t) (sr * 6);
    std::vector<float> L, R;

    // 1) wet = 0, dry = 1 : le signal d'origine passe inchangé
    {
        std::vector<float> x (N); for (size_t i = 0; i < N; ++i) x[i] = 0.3f * (float) std::sin (6.2831853 * 440.0 * (double) i / sr);
        DoublerEngine::Params p; p.wetGain = 0.f; p.dryGain = 1.f;
        run (sr, x, p, L, R);
        double d = 0; for (size_t i = 0; i < N; ++i) d = std::max (d, (double) std::abs (L[i] - x[i]));
        check (d < 1e-6, "dry seul = signal d'origine", d);
    }

    // 2) retards et séparation gauche / droite : une impulsion
    {
        std::vector<float> x (N, 0.f); x[4800] = 1.f;
        DoublerEngine::Params p; p.dryGain = 0.f; p.wetGain = 1.f; p.driftCentsL = p.driftCentsR = 0.f;
        run (sr, x, p, L, R);
        auto peakPos = [&] (const std::vector<float>& y) { size_t b = 0; for (size_t i = 0; i < y.size(); ++i) if (std::abs (y[i]) > std::abs (y[b])) b = i; return b; };
        const double msL = ((double) peakPos (L) - 4800.0) / sr * 1000.0, msR = ((double) peakPos (R) - 4800.0) / sr * 1000.0;
        check (std::abs (msL - 17.0) < 1.0, "retard gauche ~ 17 ms", msL);
        check (std::abs (msR - 29.0) < 1.0, "retard droit  ~ 29 ms", msR);
        // la voix gauche n'apparaît pas à 29 ms dans le canal gauche (et inversement)
        const size_t iL29 = 4800 + (size_t) (0.029 * sr), iR17 = 4800 + (size_t) (0.017 * sr);
        double eL29 = 0, eR17 = 0; for (int k = -20; k <= 20; ++k) { eL29 += std::abs (L[iL29 + (size_t) (k + 20) - 20]); eR17 += std::abs (R[iR17 + (size_t) (k + 20) - 20]); }
        check (eL29 < 0.05 && eR17 < 0.05, "chaque double reste dans son canal", std::max (eL29, eR17));
    }

    // 3) dérive de hauteur : ~ la valeur demandée, nulle si 0
    {
        std::vector<float> x (N); for (size_t i = 0; i < N; ++i) x[i] = 0.3f * (float) std::sin (6.2831853 * 1000.0 * (double) i / sr);
        DoublerEngine::Params p; p.dryGain = 0.f; p.wetGain = 1.f; p.driftCentsL = 6.f; p.driftCentsR = 8.f;
        run (sr, x, p, L, R);
        const double cl = peakCents (L, sr, 1000.0, 1.0), cr = peakCents (R, sr, 1000.0, 1.0);
        check (cl > 4.0 && cl < 8.0, "dérive gauche demandée 6 cents", cl);
        check (cr > 5.5 && cr < 10.5, "dérive droite demandée 8 cents", cr);
        p.driftCentsL = p.driftCentsR = 0.f; run (sr, x, p, L, R);
        const double c0 = peakCents (L, sr, 1000.0, 1.0);
        check (c0 < 0.7, "dérive 0 = pas de variation de hauteur", c0);
    }

    // 4) filtrage des doubles : graves coupés, aigus adoucis, médiums intacts
    {
        auto gain = [&] (double f)
        {
            std::vector<float> x (N); for (size_t i = 0; i < N; ++i) x[i] = 0.3f * (float) std::sin (6.2831853 * f * (double) i / sr);
            DoublerEngine::Params p; p.dryGain = 0.f; p.wetGain = 1.f; p.driftCentsL = p.driftCentsR = 0.f;
            run (sr, x, p, L, R);
            return rmsDb (L, N / 2) - rmsDb (x, N / 2);
        };
        const double g50 = gain (50.0), g1k = gain (1000.0), g12k = gain (12000.0);
        check (g50 < -10.0, "50 Hz atténué (> 10 dB)", g50);
        check (std::abs (g1k) < 0.5, "1 kHz inchangé", g1k);
        check (g12k < -2.5 && g12k > -6.0, "12 kHz adouci (~ -4 dB)", g12k);
    }

    // 5) pas de clic quand on tourne les potards brutalement
    {
        std::vector<float> x (N); for (size_t i = 0; i < N; ++i) x[i] = 0.3f * (float) std::sin (6.2831853 * 220.0 * (double) i / sr);
        DoublerEngine e; e.prepare (sr);
        std::vector<float> a = x, b = x;
        DoublerEngine::Params p, q = p; q.dryGain = 0.f; q.wetGain = 1.5f; q.delayMsL = 24.f; q.delayMsR = 38.f; q.driftCentsL = 10.f;
        for (size_t s = 0; s < N; s += 256)
            e.process (a.data() + s, b.data() + s, (int) std::min<size_t> (256, N - s), s >= N / 2 ? q : p);
        double jump = 0, ref = 0;
        for (size_t i = N / 2 - 100; i < N / 2 + 6000; ++i) jump = std::max (jump, (double) std::abs (a[i + 1] - a[i]));
        for (size_t i = 1; i < N / 2 - 200; ++i) ref = std::max (ref, (double) std::abs (a[i + 1] - a[i]));
        check (jump < 2.0 * ref + 0.01, "pas de saut brutal lors d'un changement de réglages", jump / ref);
    }

    // 6) changements de fréquence d'échantillonnage + silence + bruit
    for (double r : { 44100.0, 48000.0, 88200.0, 96000.0, 192000.0 })
    {
        std::vector<float> x ((size_t) r); for (auto& v : x) v = (float) (std::rand() / (double) RAND_MAX - 0.5);
        DoublerEngine::Params p; run (r, x, p, L, R, 333);
        bool finite = true; for (float v : L) if (! std::isfinite (v)) finite = false; for (float v : R) if (! std::isfinite (v)) finite = false;
        char msg[64]; std::snprintf (msg, sizeof msg, "sample rate %.0f Hz : sortie finie", r);
        check (finite, msg, r);
    }

    std::printf (failures == 0 ? "\nTOUS LES TESTS PASSENT\n" : "\n%d TEST(S) EN ECHEC\n", failures);
    return failures;
}
