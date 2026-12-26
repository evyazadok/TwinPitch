#pragma once
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <cmath>

// LASAGNA: 4 or 8 console buss stages stacked in series, with a parallel mix.
// Each stage is deliberately gentle: emphasis EQ -> asymmetric soft saturation -> inverse EQ -> a hair of console tone.
// No noise generator anywhere.
namespace lsg
{
    enum Console { SSL = 0, NEVE, EMI };

    struct Biquad
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
        void reset() { z1 = z2 = 0; }
        double tick (double x)
        {
            const double y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return y;
        }
        void set (double n0, double n1, double n2, double d0, double d1, double d2)
        { b0 = n0 / d0; b1 = n1 / d0; b2 = n2 / d0; a1 = d1 / d0; a2 = d2 / d0; }

        // RBJ cookbook. A shelf or peak with -dB is the exact inverse of the same one with +dB.
        void shelf (bool high, double sr, double f, double dB)
        {
            const double A = std::pow (10.0, dB / 40.0), w = 2.0 * 3.14159265358979323846 * f / sr, c = std::cos (w);
            const double al = std::sin (w) / std::sqrt (2.0), k = 2.0 * std::sqrt (A) * al, s = high ? -1.0 : 1.0;
            set (A * ((A + 1) - s * (A - 1) * c + k), s * 2 * A * ((A - 1) - s * (A + 1) * c), A * ((A + 1) - s * (A - 1) * c - k),
                 (A + 1) + s * (A - 1) * c + k, -s * 2 * ((A - 1) + s * (A + 1) * c), (A + 1) + s * (A - 1) * c - k);
        }
        void peak (double sr, double f, double q, double dB)
        {
            const double A = std::pow (10.0, dB / 40.0), w = 2.0 * 3.14159265358979323846 * f / sr, c = std::cos (w);
            const double al = std::sin (w) / (2.0 * q);
            set (1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A);
        }
    };

    // soft clipper with a bias (bias = even harmonics). Slope is exactly 1 around zero.
    struct Shaper
    {
        double g = 0.3, b = 0.2, tb = 0, norm = 1;
        void set (double drive, double bias)
        {
            g = drive; b = bias; tb = std::tanh (g * b);
            norm = 1.0 / (g * (1.0 - tb * tb));
        }
        double tick (double x) const { return (std::tanh (g * (x + b)) - tb) * norm; }
    };

    struct Stage
    {
        Biquad pre, de, toneA, toneB;
        Shaper sat;
        void reset() { pre.reset(); de.reset(); toneA.reset(); toneB.reset(); }
        double tick (double x) { return toneB.tick (toneA.tick (de.tick (sat.tick (pre.tick (x))))); }
        void set (int console, int index, double sr)
        {
            // every "desk channel" is a little different from the next one
            const double v = 1.0 + 0.05 * std::sin (2.3 * index + 0.7);
            if (console == NEVE)
            {
                sat.set (0.32 * v, 0.30 * v);
                pre.shelf (false, sr, 160.0, 3.0);  de.shelf (false, sr, 160.0, -3.0);
                toneA.shelf (false, sr, 110.0, 0.12); toneB.shelf (true, sr, 11000.0, 0.14);
            }
            else if (console == EMI)
            {
                sat.set (0.34 * v, 0.36 * v);
                pre.peak (sr, 350.0, 0.6, 2.5);     de.peak (sr, 350.0, 0.6, -2.5);
                toneA.peak (sr, 240.0, 0.7, 0.12);  toneB.shelf (true, sr, 9000.0, -0.09);
            }
            else // SSL
            {
                sat.set (0.36 * v, 0.18 * v);
                pre.shelf (true, sr, 4500.0, 2.5);  de.shelf (true, sr, 4500.0, -2.5);
                toneA.peak (sr, 75.0, 0.8, 0.11);   toneB.peak (sr, 3800.0, 0.6, 0.08);
            }
        }
    };

    struct Params { int console = SSL; bool eight = false; double mix = 0.6; bool autoGain = true; };

    class Engine
    {
    public:
        static constexpr int kChunk = 256;

        void prepare (double sampleRate)
        {
            sr = sampleRate;
            const size_t stagesOf2 = sr > 100000.0 ? 1 : 2;      // 4x (2x at 176/192k)
            os = std::make_unique<juce::dsp::Oversampling<float>> (2, stagesOf2,
                     juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple, true, true);
            os->initProcessing (kChunk);
            osRate = sr * (double) os->getOversamplingFactor();
            latency = (int) std::lround (os->getLatencyInSamples());
            dry.setMaximumDelayInSamples (latency + 8);
            dry.prepare ({ sr, (juce::uint32) kChunk, 2 });
            dry.setDelay ((float) latency);
            console = p.console;
            build();
            reset();
        }

        void reset()
        {
            if (os) os->reset();
            dry.reset();
            for (auto& ch : chain) for (auto& s : ch) s.reset();
            for (int c = 0; c < 2; ++c) { dcX[c] = dcY[c] = 0; }
            dryPow = wetPow = 0; gain = 1; fade = 1;
            tap = p.eight ? 1.0 : 0.0;
            mixNow = p.mix; autoNow = p.autoGain ? 1.0 : 0.0;
        }

        void setParams (const Params& q) { p = q; }
        int getLatencySamples() const { return latency; }

        void process (float* l, float* r, int n)
        {
            for (int at = 0; at < n; at += kChunk)
                chunk (l + at, r + at, std::min (kChunk, n - at));
        }

        // keeps the reported latency honest when the host bypasses us
        void processBypassed (float* l, float* r, int n)
        {
            float* ch[2] = { l, r };
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < n; ++i)
                {
                    dry.pushSample (c, ch[c][i]);
                    ch[c][i] = dry.popSample (c);
                }
        }

    private:
        void build()
        {
            for (auto& ch : chain)
                for (int i = 0; i < 8; ++i)
                    ch[(size_t) i].set (console, i, osRate);
        }

        void chunk (float* l, float* r, int n)
        {
            float* io[2] = { l, r };
            float dryBuf[2][kChunk];
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < n; ++i)
                {
                    dry.pushSample (c, io[c][i]);
                    dryBuf[c][i] = dry.popSample (c);
                }

            juce::dsp::AudioBlock<float> block (io, 2, (size_t) n);
            auto up = os->processSamplesUp (block);
            const int m = (int) up.getNumSamples();
            const double tapStep = 1.0 / (0.02 * osRate), tapTarget = p.eight ? 1.0 : 0.0;
            const double tapStart = tap;
            const double dcR = 1.0 - 2.0 * 3.14159265358979323846 * 5.0 / osRate;

            for (int c = 0; c < 2; ++c)
            {
                float* d = up.getChannelPointer ((size_t) c);
                double t = tapStart;
                for (int i = 0; i < m; ++i)
                {
                    double x = d[i], four = 0;
                    for (int s = 0; s < 8; ++s)
                    {
                        x = chain[c][(size_t) s].tick (x);
                        if (s == 3) four = x;
                    }
                    t = tapTarget > t ? std::min (tapTarget, t + tapStep) : std::max (tapTarget, t - tapStep);
                    const double v = four + (x - four) * t;
                    const double y = v - dcX[c] + dcR * dcY[c];
                    dcX[c] = v; dcY[c] = y;
                    d[i] = (float) y;
                }
                if (c == 1) tap = t;
            }
            os->processSamplesDown (block);

            // changing desk: dip to dry for a moment, swap, come back
            const double fadeStep = 1.0 / (0.012 * sr);
            const double smooth = 1.0 - std::exp (-1.0 / (0.02 * sr));
            const double follow = 1.0 - std::exp (-1.0 / (0.3 * sr));
            for (int i = 0; i < n; ++i)
            {
                const double dp = 0.5 * (dryBuf[0][i] * dryBuf[0][i] + dryBuf[1][i] * dryBuf[1][i]);
                const double wp = 0.5 * (l[i] * l[i] + r[i] * r[i]);
                if (dp > 1.0e-6) { dryPow += (dp - dryPow) * follow; wetPow += (wp - wetPow) * follow; }
                const double want = wetPow > 1.0e-9 ? juce::jlimit (0.5, 2.0, std::sqrt (dryPow / wetPow)) : 1.0;
                gain += (want - gain) * smooth;
                mixNow += (p.mix - mixNow) * smooth;
                autoNow += ((p.autoGain ? 1.0 : 0.0) - autoNow) * smooth;
                fade = console != p.console ? std::max (0.0, fade - fadeStep) : std::min (1.0, fade + fadeStep);

                const double wetGain = 1.0 + (gain - 1.0) * autoNow;
                const double wet = mixNow * fade;
                for (int c = 0; c < 2; ++c)
                    io[c][i] = (float) (dryBuf[c][i] + wet * (io[c][i] * wetGain - dryBuf[c][i]));
            }
            if (console != p.console && fade <= 0.0)
            {
                console = p.console;
                build();
            }
        }

        Params p;
        double sr = 48000, osRate = 192000;
        int latency = 0, console = SSL;
        std::unique_ptr<juce::dsp::Oversampling<float>> os;
        juce::dsp::DelayLine<float, juce::dsp::DelayLineInterpolationTypes::None> dry;
        std::array<Stage, 8> chain[2];
        double dcX[2] {}, dcY[2] {}, dryPow = 0, wetPow = 0, gain = 1, fade = 1, tap = 0, mixNow = 0.6, autoNow = 1;
    };
}
