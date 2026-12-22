#pragma once
// RIDER: automatic gain rider for vocals. One gain for both channels, looks 10 ms ahead,
// only moves while someone is actually singing or speaking, never lifts the room noise.
#include <cmath>
#include <algorithm>
#include <atomic>
#include <vector>

namespace rider
{
    struct Params
    {
        double targetDb = -18.0;   // where the vocal should sit (RMS, dBFS)
        double ride = 0.85;        // 0..1 how much of the correction is applied
        double speed = 0.5;        // 0..1 slow .. fast
        double rangeDb = 9.0;      // max boost / cut
        double outDb = 0.0;        // output trim
        bool tight = false;        // false = smooth, true = tight (follows syllables)
        bool guard = true;         // noise guard: hold still between phrases
    };

    class Engine
    {
    public:
        void prepare (double sampleRate)
        {
            sr = sampleRate;
            la = (int) std::lround (0.010 * sr);
            for (auto& d : dl) d.assign (kRing, 0.0f);
            wr = 0;
            qIdx.assign (kRing, 0); qVal.assign (kRing, 0.0f); qHead = qTail = 0; sampleCount = 0;
            hpA = std::exp (-2.0 * 3.14159265358979 * 100.0 / sr);
            reset();
        }
        void reset()
        {
            hpX = hpY = 0; eFast = eSlow = 0; floorDb = -70; g = 0; ceilS = 1.0; gate = false; holdLeft = 0; onsetLeft = 0;
            gainDbNow.store (0); activeNow.store (0);
        }
        int getLatencySamples() const { return la; }
        void setParams (const Params& p) { P = p; }

        void process (float* L, float* R, int n)
        {
            const double tightK = P.tight ? 0.55 : 1.0;
            const double tauUp = lerp (380.0, 70.0, P.speed) * tightK;
            const double tauDown = lerp (140.0, 18.0, P.speed) * tightK;
            const double cUp = coef (tauUp), cDown = coef (tauDown);
            const double cOnUp = coef (14.0), cOnDown = coef (6.0);
            const double cFastE = coef (P.tight ? 12.0 : 30.0), cSlowE = coef (150.0);
            const double cFloorDown = coef (250.0), floorRise = 3.0 / sr;      // dB per sample
            const double cRelUp = coef (260.0), cRelDown = coef (60.0);        // back to 0 dB when nothing is sung
            const double cCeilRel = coef (80.0), cCeilAtt = coef (0.5);
            const int holdSamples = (int) (0.18 * sr), onsetSamples = (int) (0.12 * sr);
            const double outLin = std::pow (10.0, P.outDb / 20.0);

            for (int i = 0; i < n; ++i)
            {
                const float l = L[i], r = R[i];
                // ---- detector (high-passed mono sum, sees the signal before it is heard)
                const double m = 0.5 * (l + r);
                hpY = hpA * (hpY + m - hpX); hpX = m;
                const double pw = hpY * hpY;
                eFast += (pw - eFast) * cFastE;
                eSlow += (pw - eSlow) * cSlowE;
                const double fastDb = 10.0 * std::log10 (eFast + 1.0e-12);
                const double slowDb = 10.0 * std::log10 (eSlow + 1.0e-12);

                // ---- noise floor: falls fast, rises slowly, never above -42 dB
                if (slowDb < floorDb) floorDb += (slowDb - floorDb) * cFloorDown; else floorDb += floorRise;
                floorDb = std::clamp (floorDb, -80.0, -42.0);

                // ---- is somebody singing?
                const bool wasGate = gate;
                if (P.guard)
                {
                    if (fastDb > floorDb + 9.0) { gate = true; holdLeft = holdSamples; }
                    else if (gate && fastDb < floorDb + 5.0) { if (--holdLeft <= 0) gate = false; }
                    else if (gate) holdLeft = std::max (holdLeft, holdSamples / 2);
                }
                else gate = fastDb > -66.0;
                if (gate && ! wasGate) onsetLeft = onsetSamples;

                // ---- wanted gain
                double gt; double cu = cUp, cd = cDown;
                if (gate)
                {
                    double want = std::clamp (P.targetDb - fastDb, -P.rangeDb, P.rangeDb);
                    if (want > 0.0 && P.guard)
                        want *= std::clamp ((fastDb - floorDb - 6.0) / 10.0, 0.0, 1.0);   // no boost right above the noise
                    gt = want * P.ride;
                    if (onsetLeft > 0) { --onsetLeft; cu = cOnUp; cd = cOnDown; }
                }
                else { gt = 0.0; cu = cRelUp; cd = cRelDown; }
                g += (gt - g) * (gt > g ? cu : cd);

                // ---- peak guard: the loudest sample inside the look-ahead window sets a ceiling
                const float a = std::max (std::fabs (l), std::fabs (r));
                while (qTail != qHead && qVal[(qTail - 1) & (kRing - 1)] <= a) --qTail;
                qIdx[qTail & (kRing - 1)] = sampleCount; qVal[qTail & (kRing - 1)] = a; ++qTail;
                while (qIdx[qHead & (kRing - 1)] < sampleCount - la) ++qHead;
                const double peak = qVal[qHead & (kRing - 1)];
                const double ceilWant = peak > 1.0e-6 ? 0.98 / peak : 1.0e6;
                ceilS += (ceilWant - ceilS) * (ceilWant < ceilS ? cCeilAtt : cCeilRel);
                ++sampleCount;

                // ---- apply to the delayed signal
                dl[0][wr] = l; dl[1][wr] = r;
                const int rd = (wr - la) & (kRing - 1);
                const double gl = std::min (std::pow (10.0, g / 20.0) * outLin, ceilS);
                L[i] = (float) (dl[0][rd] * gl); R[i] = (float) (dl[1][rd] * gl);
                wr = (wr + 1) & (kRing - 1);
            }
            gainDbNow.store ((float) g, std::memory_order_relaxed);
            activeNow.store (gate ? 1 : 0, std::memory_order_relaxed);
        }

        std::atomic<float> gainDbNow { 0.0f };
        std::atomic<int> activeNow { 0 };

    private:
        static double lerp (double a, double b, double t) { return a + (b - a) * std::clamp (t, 0.0, 1.0); }
        double coef (double ms) const { return 1.0 - std::exp (-1.0 / (ms * 0.001 * sr)); }

        static constexpr int kRing = 8192;
        Params P;
        double sr = 48000.0; int la = 480;
        std::vector<float> dl[2]; int wr = 0;
        std::vector<long long> qIdx; std::vector<float> qVal; long long qHead = 0, qTail = 0, sampleCount = 0;
        double hpA = 0, hpX = 0, hpY = 0, eFast = 0, eSlow = 0, floorDb = -70, g = 0, ceilS = 1.0;
        bool gate = false; int holdLeft = 0, onsetLeft = 0;
    };
}
