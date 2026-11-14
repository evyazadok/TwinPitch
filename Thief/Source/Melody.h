#pragma once
// THIEF melody: follows ONE line (a voice, a lead, a pluck) and cuts it into notes.
//
// Pitch comes from the McLeod method (normalised autocorrelation), 1024-sample windows at 11.025 kHz every 256 samples
// (23 ms). A note starts when the same semitone has been there for 3 windows in a row (70 ms), ends when the pitch moves
// to another semitone or the voice goes away, and a repeated note is told apart by a fresh jump in loudness.
#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <vector>

namespace thief
{
static constexpr int kMelN = 8192;              // frame size handed over by the engine
static constexpr double kMelRate = 11025.0;

class MelodyTracker
{
public:
    // start index, end index (both in engine samples), midi note, velocity.  Called while a note is held too (end grows).
    std::function<void (size_t, size_t, int, int)> onNote;
    // one call per window with its centre index
    std::function<void (size_t)> onBeat;

    void reset() { cur = -1; cand = -1; candCount = 0; unvoiced = 0; smoothRms = 0.0; peakRms = 1.0e-4; lastRms.fill (0.0); lastIdx = 0; }

    void process (const float* frame, size_t endIdx, double tuneSemis)
    {
        for (int k = 0; k < 4; ++k)
        {
            const int end = kMelN - 768 + 256 * k;                                   // the 4 newest windows of this hop
            const size_t endAbs = endIdx - (size_t) (kMelN - end);
            window (frame + end - kW, endAbs, tuneSemis);
        }
    }

private:
    static constexpr int kW = 1024, kMinLag = 12, kMaxLag = 147;      // 900 Hz .. 75 Hz

    void window (const float* x, size_t endAbs, double tune)
    {
        const size_t centre = endAbs >= kW / 2 ? endAbs - kW / 2 : 0;
        double e = 0.0; for (int i = 0; i < kW; ++i) e += (double) x[i] * x[i];
        const double rms = std::sqrt (e / kW);
        if (onBeat) onBeat (centre);
        peakRms = std::max (peakRms * 0.9995, rms);
        double midiF = 0.0, clarity = 0.0;
        const bool pitched = rms > 1.5e-3 && rms > 0.03 * peakRms && nsdfPitch (x, midiF, clarity) && clarity > 0.82;
        const double db = 20.0 * std::log10 (rms + 1.0e-9);
        const int vel = std::clamp ((int) std::lround (55.0 + (db + 40.0) * 2.0), 40, 120);
        lastRms[(size_t) (hist++ % 6)] = rms;

        if (! pitched)
        {
            if (cur >= 0 && ++unvoiced >= 3) { finish(); }
            cand = -1; candCount = 0;
            return;
        }
        unvoiced = 0;
        midiF -= tune;
        const int m = (int) std::lround (midiF);

        // a fresh attack on the same pitch: the level jumps well above what it was a moment ago
        bool attack = false;
        if (cur >= 0 && m == cur && hist > 6)
        {
            double lo = 1.0e9; for (int i = 0; i < 4; ++i) lo = std::min (lo, lastRms[(size_t) ((hist - 2 - i + 12) % 6)]);
            if (lo > 0.0 && rms > 1.45 * lo && rms > 0.15 * peakRms) attack = true;
        }

        if (cur >= 0 && std::abs (midiF - cur) < 0.7 && ! attack)
        {
            curEnd = centre + 128; curVel = std::max (curVel, vel);
            if (onNote) onNote (curStart, curEnd, cur, curVel);
            cand = -1; candCount = 0;
            return;
        }
        if (cand == m && ! attack) ++candCount; else { cand = m; candCount = 1; candStart = back (centre, 128); candVel = vel; }
        if (attack) candCount = 3;
        if (candCount >= 3)
        {
            if (cur >= 0) finish();
            cur = m; curStart = attack ? back (centre, 128) : candStart; curEnd = centre + 128; curVel = std::max (candVel, vel);
            cand = -1; candCount = 0;
            if (onNote) onNote (curStart, curEnd, cur, curVel);
        }
    }

    static size_t back (size_t a, size_t b) { return a > b ? a - b : 0; }

    void finish()
    {
        if (cur >= 0 && onNote) onNote (curStart, curEnd, cur, curVel);
        cur = -1;
    }

    // McLeod pitch method on one window; false when nothing periodic is there
    bool nsdfPitch (const float* x, double& midi, double& clarity)
    {
        static thread_local std::array<float, kMaxLag + 3> nsdf;
        double m = 0.0; for (int i = 0; i < kW; ++i) m += 2.0 * (double) x[i] * x[i];
        // m(tau) = sum over j < W - tau of x[j]^2 + x[j+tau]^2
        std::array<double, kMaxLag + 3> mm; mm[0] = m;
        for (int t = 1; t <= kMaxLag + 1; ++t) mm[(size_t) t] = mm[(size_t) t - 1] - (double) x[t - 1] * x[t - 1] - (double) x[kW - t] * x[kW - t];
        for (int t = 0; t <= kMaxLag + 1; ++t)
        {
            double r = 0.0; for (int j = 0; j < kW - t; ++j) r += (double) x[j] * x[j + t];
            nsdf[(size_t) t] = mm[(size_t) t] > 1.0e-12 ? (float) (2.0 * r / mm[(size_t) t]) : 0.0f;
        }
        // positive peaks between zero crossings
        int bestPos = -1; float bestVal = 0.0f; std::array<int, 16> pos; std::array<float, 16> val; int np = 0;
        int t = 1; while (t < kMaxLag && nsdf[(size_t) t] > 0.0f) ++t;                    // skip the first lobe around lag 0
        while (t < kMaxLag)
        {
            while (t < kMaxLag && nsdf[(size_t) t] <= 0.0f) ++t;
            int pk = -1; float pv = 0.0f;
            while (t < kMaxLag && nsdf[(size_t) t] > 0.0f) { if (nsdf[(size_t) t] > pv) { pv = nsdf[(size_t) t]; pk = t; } ++t; }
            if (pk >= kMinLag && np < 16) { pos[(size_t) np] = pk; val[(size_t) np] = pv; ++np; if (pv > bestVal) { bestVal = pv; bestPos = pk; } }
        }
        if (bestPos < 0) return false;
        int pick = -1; for (int i = 0; i < np; ++i) if (val[(size_t) i] >= 0.9f * bestVal) { pick = i; break; }
        const int p = pos[(size_t) pick]; double lag = p; double v = val[(size_t) pick];
        if (p > 0 && p < kMaxLag)
        {
            const double a = nsdf[(size_t) p - 1], b = nsdf[(size_t) p], c = nsdf[(size_t) p + 1], den = a - 2 * b + c;
            if (den < -1.0e-9) { const double d = 0.5 * (a - c) / den; lag = p + d; v = b - 0.25 * (a - c) * d; }
        }
        clarity = v;
        midi = 69.0 + 12.0 * std::log2 ((kMelRate / lag) / 440.0);
        return midi > 38.0 && midi < 96.0;
    }

    int cur = -1, cand = -1, candCount = 0, unvoiced = 0, curVel = 80, candVel = 80;
    size_t curStart = 0, curEnd = 0, candStart = 0, lastIdx = 0;
    double smoothRms = 0.0, peakRms = 1.0e-4; std::array<double, 6> lastRms {}; int hist = 0;
};
}
