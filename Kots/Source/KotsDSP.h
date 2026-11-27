#pragma once
#include <cmath>
#include <cstdint>
#include <vector>
#include <algorithm>
#include <atomic>

// KOTS: a transient shaper that works on any source.
//
//  - Two envelope followers (fast and medium) on the signal. How far the fast one runs ahead of
//    the medium one, in dB, says "a hit is happening" and how hard. It is a ratio, so it works the
//    same on a quiet loop and a loud one (no threshold to set).
//  - The detector is split in two, above and below 150 Hz, and takes the stronger of the two.
//    Bass notes therefore don't ripple the detector cycle by cycle (the classic transient-shaper
//    distortion on 808s and bass). The audio itself is never split: the gain is applied to the whole signal.
//  - ATTACK adds or removes gain while a hit is rising. SUSTAIN adds or removes gain by how far the
//    signal has fallen below the peak of the last hit (the tail), reset by every new hit.
//  - The audio is delayed 1.5 ms so the gain arrives before the hit does.
//  - WARM is a tube-like saturation that leans on the hits (it follows the attack), only on the part
//    of the signal under 4.5 kHz so it never turns hats into fizz. No noise is ever added.
//  - Hidden "good mistakes" (set only by presets): speed, jitter (every hit gets a different amount),
//    ghost (quiet hits get more), ring (a short pitched ping on each hit), bias (asymmetric, more even harmonics).
namespace kots
{
    static constexpr double kPi = 3.14159265358979323846;

    struct Params
    {
        double attack = 0.0;     // -1 .. +1
        double sustain = 0.0;    // -1 .. +1
        double warm = 0.0;       // 0 .. 1
        double mix = 1.0;        // 0 .. 1
        bool   autoGain = true;
        double speed = 1.0;      // 0.5 .. 2   (detector speed: smaller = faster)
        double jitter = 0.0;     // 0 .. 1
        double ghost = 0.0;      // 0 .. 1
        double ring = 0.0;       // 0 .. 1
        double bias = 0.0;       // 0 .. 1
    };

    struct Biquad
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
        inline double process (double x) { const double y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
        void reset() { z1 = z2 = 0; }
        void set (double B0, double B1, double B2, double A0, double A1, double A2)
        { b0 = B0 / A0; b1 = B1 / A0; b2 = B2 / A0; a1 = A1 / A0; a2 = A2 / A0; }
        void lowPass (double fs, double f, double Q = 0.7071)
        {
            f = std::min (f, fs * 0.45);
            const double w = 2 * kPi * f / fs, c = std::cos (w), al = std::sin (w) / (2 * Q);
            set ((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + al, -2 * c, 1 - al);
        }
        void highPass (double fs, double f, double Q = 0.7071)
        {
            const double w = 2 * kPi * f / fs, c = std::cos (w), al = std::sin (w) / (2 * Q);
            set ((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al);
        }
        void lowShelf (double fs, double f, double dB, double S = 0.8)
        {
            const double A = std::pow (10.0, dB / 40.0), w = 2 * kPi * f / fs, c = std::cos (w), sn = std::sin (w);
            const double al = sn / 2 * std::sqrt ((A + 1 / A) * (1 / S - 1) + 2), r = 2 * std::sqrt (A) * al;
            set (A * ((A + 1) - (A - 1) * c + r), 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - r),
                 (A + 1) + (A - 1) * c + r, -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - r);
        }
    };

    struct Env
    {
        double v = 0, ca = 0.1, cr = 0.01;
        void set (double sr, double attMs, double relMs)
        {
            ca = 1.0 - std::exp (-1.0 / (0.001 * attMs * sr));
            cr = 1.0 - std::exp (-1.0 / (0.001 * relMs * sr));
        }
        inline void process (double x) { const double a = std::fabs (x); v += (a > v ? ca : cr) * (a - v); }
        void reset() { v = 0; }
    };

    class Engine
    {
    public:
        static constexpr int kCtrl = 8;                 // the decisions are taken every 8 samples
        static constexpr double kLookaheadMs = 1.5;

        void prepare (double sampleRate)
        {
            sr = sampleRate;
            la = std::max (8, (int) std::lround (kLookaheadMs * 0.001 * sr));
            size = 1; while (size < la * 4 + 64) size <<= 1;
            mask = size - 1;
            bufL.assign ((size_t) size, 0.0f); bufR.assign ((size_t) size, 0.0f);
            hpD.highPass (sr, 150.0); lpD.lowPass (sr, 150.0);
            lpSatL.lowPass (sr, 4500.0); lpSatR.lowPass (sr, 4500.0);
            cg = 1.0 - std::exp (-1.0 / (0.0004 * sr));
            aPow = 1.0 - std::exp (-1.0 / (0.4 * sr));
            aGain = 1.0 - std::exp (-1.0 / (0.7 * sr));
            ringDecay = std::exp (-1.0 / (0.02 * sr));
            peakDecayStep = std::pow (10.0, -6.0 * ((double) kCtrl / sr) / 20.0);
            longAtt = 1.0 - std::exp (-(double) kCtrl / (0.08 * sr));
            longRel = 1.0 - std::exp (-(double) kCtrl / (1.2 * sr));
            cur = target;
            setSpeed (cur.speed);
            reset();
        }

        void reset()
        {
            std::fill (bufL.begin(), bufL.end(), 0.0f); std::fill (bufR.begin(), bufR.end(), 0.0f);
            wpos = 0; ctrlCount = 0;
            hpD.reset(); lpD.reset(); lpSatL.reset(); lpSatR.reset(); ironL.reset(); ironR.reset();
            Fh.reset(); Mh.reset(); Fl.reset(); Ml.reset(); Sh.reset(); Sl.reset();
            gLin = 1.0; tgtLin = 1.0; trW = 0; P = 0; longEnv = 0;
            inOnset = false; cooldown = 0; hitAtt = cur.attack; hitSus = cur.sustain;
            ringAmp = 0; ringPhase = 0; ringInc = 0;
            dcL = dcR = 0; dxL = dxR = 0;
            pIn = pOut = 0; agGain = 1.0; ironDbApplied = -100;
            rng = 0x9e3779b9u;
        }

        int getLatencySamples() const { return la; }
        void setParams (const Params& p) { target = p; }

        // in place, stereo
        void process (float* left, float* right, int n)
        {
            double sumHit = 0;
            for (int i = 0; i < n; ++i)
            {
                const double xl = left[i], xr = right[i];
                const double m = 0.5 * (xl + xr);
                const double hi = hpD.process (m), lo = lpD.process (m);
                Fh.process (hi); Mh.process (hi); Fl.process (lo); Ml.process (lo); Sh.process (hi); Sl.process (lo);
                if (++ctrlCount >= kCtrl) { ctrlCount = 0; control(); }

                bufL[(size_t) (wpos & mask)] = (float) xl; bufR[(size_t) (wpos & mask)] = (float) xr;
                const size_t rp = (size_t) ((wpos - la) & mask);
                const double dl = bufL[rp], dr = bufR[rp];
                ++wpos;

                gLin += cg * (tgtLin - gLin);
                double wl = dl * gLin, wr = dr * gLin;

                // warm: tube-ish saturation under 4.5 kHz, harder on the hits
                const double wAmt = cur.warm * (0.4 + 0.6 * trW);
                if (wAmt > 1.0e-4)
                {
                    const double g = 1.0 + wAmt * (4.0 + 8.0 * cur.bias), b = 0.08 + 0.5 * cur.bias, t0 = std::tanh (b);
                    const double lowL = lpSatL.process (wl), lowR = lpSatR.process (wr);
                    double dL = (std::tanh (g * lowL + b) - t0) / g - lowL;
                    double dR = (std::tanh (g * lowR + b) - t0) / g - lowR;
                    const double oL = dL - dxL + 0.9985 * dcL; dxL = dL; dcL = oL;
                    const double oR = dR - dxR + 0.9985 * dcR; dxR = dR; dcR = oR;
                    wl += oL; wr += oR;
                    wl = ironL.process (wl); wr = ironR.process (wr);
                }
                else { lpSatL.process (wl); lpSatR.process (wr); }

                // ring: a short pitched knock that follows the hit
                if (ringAmp > 1.0e-6)
                {
                    const double rv = ringAmp * std::sin (ringPhase);
                    ringPhase += ringInc; if (ringPhase > 2 * kPi) ringPhase -= 2 * kPi;
                    ringAmp *= ringDecay;
                    wl += rv; wr += rv;
                }

                // auto gain: match the loudness of the shaped signal to the delayed input, slowly
                const double si = 0.5 * (dl + dr), so = 0.5 * (wl + wr);
                pIn += aPow * (si * si - pIn); pOut += aPow * (so * so - pOut);
                double tg = 1.0;
                if (cur.autoGain && pIn > 1.0e-9 && pOut > 1.0e-10) tg = std::min (2.0, std::max (0.5, std::sqrt (pIn / pOut)));
                agGain += aGain * (tg - agGain);
                wl *= agGain; wr *= agGain;

                const double ol = dl + cur.mix * (wl - dl), orr = dr + cur.mix * (wr - dr);
                left[i] = (float) ol; right[i] = (float) orr;
                sumHit += gLin;
            }
            gainDb.store ((float) (20.0 * std::log10 (std::max (1.0e-4, sumHit / std::max (1, n)))));
        }

        std::atomic<float> gainDb { 0 };
        std::atomic<int> hitCounter { 0 };

    private:
        static double ratioDb (double f, double mdm) { return f > mdm ? 20.0 * std::log10 ((f + 1.0e-9) / (mdm + 1.0e-9)) : 0.0; }
        double rnd01() { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return (double) (rng & 0xffffff) / 16777216.0; }

        void setSpeed (double s)
        {
            s = std::clamp (s, 0.5, 2.0);
            Fh.set (sr, 0.25 * s, 6.0 * s);  Mh.set (sr, 5.0 * s, 40.0 * s);
            Fl.set (sr, 2.0 * s, 30.0 * s);  Ml.set (sr, 20.0 * s, 120.0 * s);
            Sh.set (sr, 0.5 * s, 15.0 * s);  Sl.set (sr, 4.0 * s, 60.0 * s);
            speedApplied = s;
        }

        void newHit (double eFt)
        {
            const double jit = cur.jitter;
            double a = cur.attack + jit * (rnd01() * 2.0 - 1.0) * 1.3;
            double s = cur.sustain + jit * (rnd01() * 2.0 - 1.0) * 0.9;
            if (cur.ghost > 0.001)
            {
                const double rel = 20.0 * std::log10 (eFt + 1.0e-9) - 20.0 * std::log10 (longEnv + 1.0e-9);
                a *= 1.0 + cur.ghost * std::clamp (-rel / 9.0, -0.8, 1.2);
            }
            hitAtt = std::clamp (a, -1.2, 1.2); hitSus = std::clamp (s, -1.2, 1.2);
            if (cur.ring > 0.001 && rnd01() < 0.85)
            {
                static const double f[6] = { 880.0, 1175.0, 1568.0, 2093.0, 2637.0, 3136.0 };
                ringInc = 2 * kPi * f[(int) (rnd01() * 5.999)] / sr; ringPhase = 0;
            }
            hitCounter.fetch_add (1, std::memory_order_relaxed);
        }

        void control()
        {
            // follow the knobs gently so they never zipper
            const double k = 0.02;
            cur.attack += k * (target.attack - cur.attack);  cur.sustain += k * (target.sustain - cur.sustain);
            cur.warm += k * (target.warm - cur.warm);        cur.mix += k * (target.mix - cur.mix);
            cur.jitter = target.jitter; cur.ghost = target.ghost; cur.ring = target.ring; cur.bias = target.bias;
            cur.autoGain = target.autoGain;
            cur.speed += 0.002 * (target.speed - cur.speed);
            if (std::abs (std::clamp (cur.speed, 0.5, 2.0) - speedApplied) > 0.01) setSpeed (cur.speed);
            const double ironDb = 1.1 * cur.warm;
            if (std::abs (ironDb - ironDbApplied) > 0.03) { ironL.lowShelf (sr, 90.0, ironDb); ironR.lowShelf (sr, 90.0, ironDb); ironDbApplied = ironDb; }

            const double eFt = Fh.v + Fl.v, eMt = Mh.v + Ml.v;
            const double a = std::max (ratioDb (Fh.v, Mh.v), ratioDb (Fl.v, Ml.v));          // how hard a hit is rising, in dB
            const double lvDb = 20.0 * std::log10 (eMt + 1.0e-9);
            const double floorW = std::clamp ((lvDb + 70.0) / 12.0, 0.0, 1.0);               // nothing happens in the noise floor

            // slow level, for the ghost option
            longEnv += (eFt > longEnv ? longAtt : longRel) * (eFt - longEnv);

            bool started = false;
            if (cooldown > 0) --cooldown;
            if (! inOnset && a > 4.0 && cooldown == 0 && floorW > 0.2)
            { inOnset = true; started = true; cooldown = (int) (0.02 * sr / kCtrl); newHit (eFt); }
            else if (inOnset && a < 1.5) inOnset = false;

            // the tail: how far the signal has fallen under the peak of the last hit
            const double eSt = Sh.v + Sl.v;
            if (started) P = eSt;
            P = std::max (P * peakDecayStep, eSt);
            const double depth = std::clamp (20.0 * std::log10 ((P + 1.0e-9) / (eSt + 1.0e-9)), 0.0, 40.0);

            const double aMod = std::max (0.0, a - 1.5) * floorW;
            const double gA = std::clamp (hitAtt * aMod * (hitAtt < 0.0 ? 1.2 : 1.5), -24.0, 18.0);
            const double gS = std::clamp (hitSus * depth * (hitSus < 0.0 ? 1.0 : 0.7) * floorW, -36.0, 15.0);
            tgtLin = std::pow (10.0, (gA + gS) / 20.0);

            trW += (std::clamp (aMod / 10.0, 0.0, 1.0) > trW ? 0.6 : 0.1) * (std::clamp (aMod / 10.0, 0.0, 1.0) - trW);
            if (inOnset && cur.ring > 0.001) ringAmp = std::max (ringAmp, cur.ring * 0.8 * eFt);
        }

        double sr = 48000;
        int la = 72, size = 256, mask = 255, ctrlCount = 0;
        int64_t wpos = 0;
        std::vector<float> bufL, bufR;
        Biquad hpD, lpD, lpSatL, lpSatR, ironL, ironR;
        Env Fh, Mh, Fl, Ml, Sh, Sl;
        Params target, cur;
        double cg = 0.05, aPow = 1e-5, aGain = 1e-5, ringDecay = 0.999, peakDecayStep = 0.9999, longAtt = 0.1, longRel = 0.01;
        double gLin = 1.0, tgtLin = 1.0, trW = 0, P = 0, longEnv = 0, speedApplied = 1.0;
        bool inOnset = false; int cooldown = 0;
        double hitAtt = 0, hitSus = 0;
        double ringAmp = 0, ringPhase = 0, ringInc = 0;
        double dcL = 0, dcR = 0, dxL = 0, dxR = 0;
        double pIn = 0, pOut = 0, agGain = 1.0, ironDbApplied = -100;
        uint32_t rng = 0x9e3779b9u;
    };
}
