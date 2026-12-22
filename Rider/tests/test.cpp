// offline check of the rider: phrases at different levels over a noisy room
#include "../Source/RiderDSP.h"
#include <cstdio>
#include <random>
using namespace rider;
static double rmsDb (const std::vector<float>& x, int a, int b) { double s = 0; for (int i = a; i < b; ++i) s += (double) x[i] * x[i]; return 10 * std::log10 (s / (b - a) + 1e-14); }
int main()
{
    const double sr = 48000; const int N = (int) (sr * 14);
    std::vector<float> in (N, 0.f); std::mt19937 rng (7); std::normal_distribution<double> nd (0, 1);
    const double noiseAmp = std::pow (10.0, -56.0 / 20);
    double lp = 0; for (int i = 0; i < N; ++i) { lp = 0.97 * lp + 0.03 * nd (rng); in[i] = (float) (lp * noiseAmp * 5.0); }
    struct Ph { double t0, len, db; } ph[] = { { 0.8, 1.6, -30 }, { 3.2, 1.6, -18 }, { 5.6, 1.6, -9 }, { 8.0, 1.6, -26 }, { 10.4, 1.6, -14 } };
    for (auto& p : ph)
        for (int i = (int) (p.t0 * sr); i < (int) ((p.t0 + p.len) * sr); ++i)
        {
            const double t = i / sr, syl = 0.55 + 0.45 * std::fabs (std::sin (2 * 3.14159 * 2.8 * t));
            double v = 0; for (int h = 1; h <= 12; ++h) v += std::sin (2 * 3.14159 * 170 * h * t) / h;
            in[i] += (float) (v * syl * std::pow (10.0, p.db / 20) * 0.9);
        }
    // normalise phrase rms so that "db" means rms
    for (auto& p : ph) { int a = (int) ((p.t0 + .2) * sr), b = (int) ((p.t0 + p.len - .2) * sr); double cur = rmsDb (in, a, b); double k = std::pow (10.0, (p.db - cur) / 20); for (int i = (int) (p.t0 * sr); i < (int) ((p.t0 + p.len) * sr); ++i) in[i] = (float) (in[i] * k); }

    Engine e; e.prepare (sr); Params P; P.targetDb = -18; P.ride = 1.0; P.rangeDb = 12; P.speed = 0.5; e.setParams (P);
    std::vector<float> L = in, R = in; double maxStep = 0; double prevG = 0;
    for (int pos = 0; pos < N; pos += 64) { int n = std::min (64, N - pos); e.process (L.data() + pos, R.data() + pos, n); double gd = e.gainDbNow.load(); maxStep = std::max (maxStep, std::fabs (gd - prevG)); prevG = gd; }
    std::printf ("latency %d samples\n", e.getLatencySamples());
    std::printf ("phrase   in(dB)  out(dB)\n");
    for (auto& p : ph) { int a = (int) ((p.t0 + .3) * sr), b = (int) ((p.t0 + p.len - .1) * sr); std::printf ("%5.1fs  %7.1f %7.1f\n", p.t0, rmsDb (in, a, b), rmsDb (L, a + e.getLatencySamples(), b + e.getLatencySamples())); }
    std::printf ("room noise in the gaps (in -> out):\n");
    for (int k = 0; k < 5; ++k) { double g0 = ph[k].t0 + ph[k].len + 0.3, g1 = ph[k].t0 + ph[k].len + 0.75; if (k == 4) { g0 = 12.6; g1 = 13.6; } int a = (int) (g0 * sr), b = (int) (g1 * sr); std::printf (" gap after phrase %d: %6.1f -> %6.1f dB\n", k + 1, rmsDb (in, a, b), rmsDb (L, a + e.getLatencySamples(), b + e.getLatencySamples())); }
    double peak = 0; bool nan = false; for (float v : L) { if (!(v == v)) nan = true; peak = std::max (peak, (double) std::fabs (v)); }
    std::printf ("peak out %.3f  nan %d  max gain step per 64 samples %.3f dB\n", peak, nan, maxStep);
    // clip test: loud phrase with gain boost must not exceed 0.98
    std::vector<float> c (N, 0.f); for (int i = 0; i < N; ++i) c[i] = (float) (0.9 * std::sin (2 * 3.14159 * 220 * i / sr) * ((i / (int) sr) % 2 ? 0.05 : 1.0));
    Engine e2; e2.prepare (sr); P.targetDb = -3; P.rangeDb = 18; e2.setParams (P); std::vector<float> c2 = c, c3 = c;
    for (int pos = 0; pos < N; pos += 128) e2.process (c2.data() + pos, c3.data() + pos, std::min (128, N - pos));
    double pk = 0; for (float v : c2) pk = std::max (pk, (double) std::fabs (v)); std::printf ("peak guard: out peak %.3f (must be <= 0.98)\n", pk);
}
