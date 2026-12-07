// MUTANT: every stab gets its own sound.
// Header-only DSP (no JUCE), so it can be tested offline.
//
//  in ──▶ detector (finds the start of every stab)
//   │
//   └──▶ 2 ms lookahead ──┬────────────────────────────────────────── dry ──┐
//                         └▶ [pitch: ±semitones per stab] ▶ [flanger | phaser] ─▶ auto gain ─▶ mix ─▶ out
//
//  * Detector: a fast and a slow envelope follower; a hit is when the fast one jumps over the slow one by
//    some dB (a ratio, so level does not matter). The audio is delayed 2 ms so the new sound is ready
//    before the attack arrives.
//  * Every hit moves to a new "state" (centre, depth, feedback, LFO start, pitch, scale degree). CYCLE walks a
//    table of 2..8 states that repeats (a groove). RANDOM draws a new one every time. VARIETY is how far the
//    states move away from the base sound; at 0 every stab is identical.
//  * The LFO is synced to the tempo and restarts on every hit, so each stab sweeps from its own starting point.
//  * Flanger: a feedback comb with a soft limiter and a damping filter in the loop; negative feedback gives the
//    hollow, metallic "through zero" colour. Phaser: six allpass stages with feedback.
//  * TUNED: the flanger delay becomes the period of a note of the song's scale (read from SNITCH), so the comb
//    rings as a pitch and each stab can ring a different scale note.
//  * SPEED: each stab's wet copy is also re-pitched (a few semitones either way, with a bias).
//  * No noise is ever added.

#pragma once
#include <cmath>
#include <cstdint>
#include <vector>
#include <algorithm>
#include <atomic>

namespace mutant
{
static constexpr double kPi = 3.14159265358979323846;

struct Smoother
{
    double c = 0, v = 0, t = 0;
    void prepare (double sr, double ms) { c = std::exp (-1.0 / (0.001 * ms * sr)); }
    void reset (double x) { v = t = x; }
    inline double next() { v = t + c * (v - t); return v; }
};

struct Rng
{
    uint32_t s = 0x9E3779B9u;
    inline uint32_t u32() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    inline double uni() { return (u32() & 0xFFFFFF) / double (0xFFFFFF); }
    inline double bi() { return uni() * 2.0 - 1.0; }
};

class DelayLine
{
public:
    void prepare (int maxSamples)
    {
        int size = 1; while (size < maxSamples + 8) size <<= 1;
        buf.assign ((size_t) size, 0.0f); mask = size - 1; w = 0;
    }
    void reset() { std::fill (buf.begin(), buf.end(), 0.0f); w = 0; }
    int maxDelay() const { return mask + 1 - 8; }
    inline void write (float x) { buf[(size_t) w] = x; w = (w + 1) & mask; }
    inline double read (double d) const      // 1 = the previous write
    {
        const double rp = (double) w - d, fl = std::floor (rp), f = rp - fl;
        const int i = (int) fl;
        const double xm1 = buf[(size_t) ((i - 1) & mask)], x0 = buf[(size_t) (i & mask)];
        const double x1 = buf[(size_t) ((i + 1) & mask)], x2 = buf[(size_t) ((i + 2) & mask)];
        const double c1 = 0.5 * (x1 - xm1), c2 = xm1 - 2.5 * x0 + 2.0 * x1 - 0.5 * x2, c3 = 0.5 * (x2 - xm1) + 1.5 * (x0 - x1);
        return ((c3 * f + c2) * f + c1) * f + x0;
    }
private:
    std::vector<float> buf; int mask = 0, w = 0;
};

// rotating-heads pitch shifter (same idea as TwinPitch)
class MicroShifter
{
public:
    void prepare (double sampleRate) { sr = sampleRate; line.prepare ((int) (0.2 * sr)); phase = 0; }
    void reset() { line.reset(); phase = 0; }
    inline double process (double x, double ratio, double baseMs, double windowMs)
    {
        line.write ((float) x);
        const double win = windowMs * 0.001 * sr, base = baseMs * 0.001 * sr;
        phase += (1.0 - ratio) / win; phase -= std::floor (phase);
        double p2 = phase + 0.5; if (p2 >= 1.0) p2 -= 1.0;
        const double s = std::sin (kPi * phase), g1 = s * s;
        return g1 * line.read (base + phase * win + 1.0) + (1.0 - g1) * line.read (base + p2 * win + 1.0);
    }
private:
    DelayLine line; double sr = 48000, phase = 0;
};

struct Division { const char* name; double beats; };
inline const Division* divisions (int& n)
{
    static const Division d[] = { { "1/1", 4.0 }, { "1/2", 2.0 }, { "1/4", 1.0 }, { "1/8.", 0.75 }, { "1/8", 0.5 }, { "1/16", 0.25 }, { "1/32", 0.125 } };
    n = (int) (sizeof (d) / sizeof (d[0])); return d;
}

struct Params
{
    double alien = 0.7;        // 0..1   how far into the effect (also scales depth and feedback; the top 20% goes past the preset)
    double variety = 0.5;      // 0..1   how different every stab is
    double speed = 0.0;        // 0..1   range of the per-stab re-pitch (1 = +-12 semitones)
    double mix = 1.0;          // 0..1
    bool   phaser = false;     // false = flanger
    bool   random = false;     // false = cycle
    bool   tuned = false;
    bool   autoGain = true;
    bool   retrig = true;      // the LFO restarts on every hit
    double centre = 0.4;       // 0..1
    double depth = 0.6;        // 0..1
    double feedback = 0.4;     // -0.95 .. 0.95
    double tone = 0.6;         // 0..1   damping inside the feedback loop
    double stereo = 0.3;       // 0..1
    int    shape = 0;          // 0 sine, 1 triangle, 2 saw down, 3 saw up, 4 smooth random
    int    division = 4;       // index into divisions()
    int    steps = 4;          // 2..8 states in CYCLE
    double tight = 0.0;        // 0..1   the effect lives mostly on the attack and fades into the dry tail
    double bias = 0.0;         // -1..1  pitch bias of the per-stab re-pitch
    int    seed = 1;
    double sens = 0.5;         // 0..1   detector sensitivity
    // from the host / SNITCH
    double bpm = 120.0;
    bool   playing = false;
    unsigned keyMask = 0;      // bit n = pitch class n is in the scale (0 = unknown)
};

class Engine
{
public:
    static constexpr int kStates = 8;
    static constexpr int kCtrl = 8;

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        la = std::max (16, (int) std::lround (0.002 * sr));
        size = 1; while (size < la + 8) size <<= 1;
        mask = size - 1; bufL.assign ((size_t) size, 0.0f); bufR = bufL; wpos = 0;
        for (auto& l : comb) l.prepare ((int) (0.04 * sr));
        for (auto& s : shifter) s.prepare (sr);
        for (auto* s : { &depS, &fbS, &stS, &pwS, &toneS, &wetS, &dS })
            s->prepare (sr, 6.0);
        stS.prepare (sr, 18.0);
        dS.prepare (sr, 10.0);
        hpD.set (sr, 150.0);
        const double a = 1.0 / sr;
        fa = 1.0 - std::exp (-a / 0.0003); fr = 1.0 - std::exp (-a / 0.006);
        sa = 1.0 - std::exp (-a / 0.015);  sr_ = 1.0 - std::exp (-a / 0.035);
        agCoef = 1.0 - std::exp (-a / 0.4);
        tightDecay = std::exp (-a / 0.09);
        cur = target;
        buildStates (cur.seed);
        resetState();
    }

    int getLatencySamples() const { return la; }
    void setParams (const Params& p)
    {
        const bool replay = p.playing && ! target.playing;
        const int oldSeed = target.seed;
        target = p;
        if (p.seed != oldSeed) buildStates (p.seed);
        if (replay) idx = -1;                      // CYCLE starts from the first state when the transport starts
    }

    void resetState()
    {
        for (auto& l : comb) l.reset();
        for (auto& s : shifter) s.reset();
        for (auto& a : ap) for (auto& z : a) z = 0;
        fbLp[0] = fbLp[1] = 0; lastY[0] = lastY[1] = 0;
        idx = -1; lfoPhase = 0; shVal = 0; shNext = 0;
        curState = stateNeutral();
        applyState (curState, true);
        for (auto* s : { &depS, &fbS, &stS, &pwS, &toneS, &dS }) s->v = s->t;
        wetS.reset (0.0);
    }

    // process in place; L and R are float arrays of length n
    void process (float* L, float* R, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            const double inL = L[i], inR = R[i];

            // ---- detector, on the undelayed signal
            const double hp = hpD.process (0.5 * (inL + inR)), a = std::abs (hp);
            fast += (a > fast ? fa : fr) * (a - fast);
            slow += (a > slow ? sa : sr_) * (a - slow);
            if (cooldown > 0) --cooldown;
            if (++ctrlCount >= kCtrl)
            {
                ctrlCount = 0;
                control();
            }

            // ---- lookahead
            bufL[(size_t) (wpos & mask)] = (float) inL; bufR[(size_t) (wpos & mask)] = (float) inR;
            const double dl = bufL[(size_t) ((wpos - la) & mask)], dr = bufR[(size_t) ((wpos - la) & mask)];
            ++wpos;

            // ---- smoothers
            const double dep = depS.next(), fb = fbS.next(), st = stS.next(), pw = pwS.next(), tn = toneS.next();
            const double dBase = dS.next();

            // ---- LFO (synced, restarts on every hit)
            int nd = 0; const auto* dv = divisions (nd);
            const double beats = dv[std::clamp (cur.division, 0, nd - 1)].beats;
            lfoPhase += std::max (20.0, cur.bpm) / (60.0 * beats * sr);
            if (lfoPhase >= 1.0) { lfoPhase -= std::floor (lfoPhase); shVal = shNext; shNext = rng.bi(); }
            const double lL = lfo (lfoPhase), lR = lfo (lfoPhase + cur.stereo * 0.5);

            // ---- effect intensity
            const double k = std::clamp (cur.alien * 1.25, 0.0, 1.25);
            const double depthE = std::clamp (dep * k * 0.6, 0.0, 1.2) * (cur.tuned && tunedActive ? 0.12 : 1.0);
            const double fbE = std::clamp (fb * k * 0.5, -0.96, 0.96);
            const double toneHz = 1500.0 * std::pow (14.0, tn);
            const double toneC = 1.0 - std::exp (-2.0 * kPi * std::min (toneHz, 0.45 * sr) / sr);

            // ---- re-pitch on the wet branch
            const double ratio = std::pow (2.0, st / 12.0);
            const double xs0 = shifter[0].process (dl, ratio, 2.0, 24.0), xs1 = shifter[1].process (dr, ratio, 2.0, 24.0);
            const double wi0 = dl + pw * (xs0 - dl), wi1 = dr + pw * (xs1 - dr);

            double w0, w1;
            if (! cur.phaser)
            {
                const double base0 = dBase, base1 = dBase * (1.0 + 0.25 * cur.stereo);
                const double d0 = std::clamp (base0 * std::exp2 (1.8 * depthE * lL), 8.0, (double) (comb[0].maxDelay()) - 4.0);
                const double d1 = std::clamp (base1 * std::exp2 (1.8 * depthE * lR), 8.0, (double) (comb[1].maxDelay()) - 4.0);
                w0 = combStep (0, wi0, d0, fbE, toneC);
                w1 = combStep (1, wi1, d1, fbE, toneC);
            }
            else
            {
                const double fc = dBase;      // for the phaser dS holds the centre frequency in Hz
                w0 = phaseStep (0, wi0, fc * std::exp2 (1.6 * depthE * lL), fbE, toneC);
                w1 = phaseStep (1, wi1, fc * std::exp2 (1.6 * depthE * lR), fbE, toneC);
            }

            // ---- how much effect (alien, and tight: the effect lives on the attack)
            tightEnv *= tightDecay;
            const double wetAmt = 0.42 * std::pow (std::clamp (cur.alien * 1.25, 0.0, 1.25), 1.0) * (1.0 - cur.tight + cur.tight * tightEnv);
            wetS.t = wetAmt; const double wa = wetS.next();
            double el = dl + wa * (w0 - dl), er = dr + wa * (w1 - dr);

            // ---- auto gain: slowly match the loudness of the effect to the dry
            const double pin = 0.5 * (dl * dl + dr * dr), pout = 0.5 * (el * el + er * er);
            agIn += agCoef * (pin - agIn); agOut += agCoef * (pout - agOut);
            double tg = 1.0;
            if (cur.autoGain && agIn > 1.0e-9 && agOut > 1.0e-10) tg = std::clamp (std::sqrt (agIn / agOut), 0.4, 2.2);
            agGain += 0.0004 * (tg - agGain);
            el *= agGain; er *= agGain;

            L[i] = (float) (dl + cur.mix * (el - dl));
            R[i] = (float) (dr + cur.mix * (er - dr));
        }
    }

    std::atomic<int> hitCounter { 0 };
    std::atomic<int> stepNow { 0 };
    std::atomic<float> lastRatio { 0 };

private:
    struct State { double c, d, f, ph, st, deg, dir; };

    // ---------------------------------------------------------------- states
    State stateNeutral() const { return { 0, 0, 0, 0, 0, 0, 1 }; }

    void buildStates (int seed)
    {
        Rng r; r.s = 0x9E3779B9u ^ (uint32_t) (seed * 2654435761u); if (r.s == 0) r.s = 1;
        for (int i = 0; i < 4; ++i) r.u32();
        for (auto& s : table) s = drawState (r);
    }
    static State drawState (Rng& r) { return { r.bi(), r.bi(), r.bi(), r.bi(), r.bi(), r.uni(), r.bi() < 0 ? -1.0 : 1.0 }; }

    void newHit()
    {
        State s;
        if (cur.random) s = drawState (rng);
        else { idx = (idx + 1) % std::clamp (cur.steps, 2, kStates); s = table[(size_t) idx]; }
        stepNow.store (idx < 0 ? 0 : idx, std::memory_order_relaxed);
        curState = s;
        applyState (s, true);
        tightEnv = 1.0;
        hitCounter.fetch_add (1, std::memory_order_relaxed);
    }

    // turns the base sound plus a state into targets for the smoothers
    void applyState (const State& s, bool restartLfo)
    {
        const double v = cur.variety;
        const double c = std::clamp (cur.centre + 0.45 * v * s.c, 0.0, 1.0);
        depS.t = std::clamp (cur.depth * (1.0 + 0.7 * v * s.d), 0.0, 1.0);
        fbS.t = std::clamp (cur.feedback + 0.55 * v * s.f, -0.95, 0.95);
        toneS.t = cur.tone;
        if (restartLfo)
        {
            if (cur.retrig) lfoPhase = 0.0;
            lfoPhase += 0.5 * v * (s.ph * 0.5 + 0.5) * (cur.shape >= 2 ? 0.5 : 1.0); lfoPhase -= std::floor (lfoPhase);
        }
        lfoDir = (cur.shape >= 2 && v > 0.5) ? s.dir : 1.0;

        // pitch of the wet copy
        double stp = cur.speed * 12.0 * std::clamp (cur.bias + v * s.st * (1.0 - 0.5 * std::abs (cur.bias)), -1.0, 1.0);
        if (cur.tuned) stp = std::round (stp);
        stS.t = stp;
        pwS.t = std::abs (stp) > 0.02 ? 1.0 : 0.0;

        // the centre of the flanger / phaser
        tunedActive = false;
        double centreDelay = 0.00035 * std::pow (20.0, c) * sr;                  // 0.35 .. 7 ms
        double centreHz = 250.0 * std::pow (14.0, c);                             // 250 .. 3500 Hz
        if (cur.tuned && cur.keyMask != 0)
        {
            int notes[12], n = 0;
            for (int pc = 0; pc < 12; ++pc) if (cur.keyMask & (1u << pc)) notes[n++] = pc;
            if (n > 0)
            {
                const int pick = std::min (n - 1, (int) (s.deg * (0.25 + 0.75 * v) * n));
                const double f0 = 261.6256 * std::pow (2.0, notes[pick] / 12.0);   // C4 .. B4
                centreDelay = sr / f0; centreHz = f0 * 2.0; tunedActive = true;
            }
        }
        dS.t = cur.phaser ? centreHz : centreDelay;
    }

    // ---------------------------------------------------------------- the LFO
    double lfo (double p) const
    {
        p -= std::floor (p);
        switch (cur.shape)
        {
            case 1:  return p < 0.5 ? 4.0 * p - 1.0 : 3.0 - 4.0 * p;                 // triangle
            case 2:  return lfoDir * (1.0 - 2.0 * p);                                // saw down
            case 3:  return lfoDir * (2.0 * p - 1.0);                                // saw up
            case 4: { const double t = p * p * (3.0 - 2.0 * p); return shVal + (shNext - shVal) * t; }   // smooth random
            default: return std::sin (2.0 * kPi * p);
        }
    }

    // ---------------------------------------------------------------- flanger
    double combStep (int ch, double x, double d, double fb, double toneC)
    {
        const double del = comb[ch].read (d);
        fbLp[ch] += toneC * (del - fbLp[ch]);
        double v = x + fb * fbLp[ch];
        if (std::abs (v) > 1.0) v = std::tanh (v);                                  // soft limit, so it can never run away
        comb[ch].write ((float) v);
        return 0.7071 * (x + del);
    }

    // ---------------------------------------------------------------- phaser (six allpass stages)
    double phaseStep (int ch, double x, double f, double fb, double toneC)
    {
        f = std::clamp (f, 40.0, 0.45 * sr);
        const double t = std::tan (kPi * f / sr), a = (t - 1.0) / (t + 1.0);
        double y = x + fb * lastY[ch];
        if (std::abs (y) > 1.0) y = std::tanh (y);
        for (int s = 0; s < 6; ++s)
        {
            const double o = a * y + ap[ch][s];
            ap[ch][s] = y - a * o; y = o;
        }
        fbLp[ch] += toneC * (y - fbLp[ch]); lastY[ch] = fbLp[ch];
        return 0.7071 * (x + y);
    }

    // ---------------------------------------------------------------- detector control
    void control()
    {
        // follow the knobs gently
        const double kk = 0.03;
        cur.alien += kk * (target.alien - cur.alien); cur.variety = target.variety; cur.speed = target.speed;
        cur.mix += kk * (target.mix - cur.mix);
        cur.phaser = target.phaser; cur.random = target.random; cur.tuned = target.tuned; cur.autoGain = target.autoGain; cur.retrig = target.retrig;
        cur.centre = target.centre; cur.depth = target.depth; cur.feedback = target.feedback; cur.tone = target.tone; cur.stereo = target.stereo;
        cur.shape = target.shape; cur.division = target.division; cur.steps = target.steps; cur.tight = target.tight; cur.bias = target.bias;
        cur.seed = target.seed; cur.sens = target.sens; cur.bpm = target.bpm; cur.playing = target.playing; cur.keyMask = target.keyMask;

        // the base sound can change (a preset, a knob); keep the current stab's state moving with it
        if (paramsChanged()) applyState (curState, false);

        const double thr = 11.0 - 8.0 * cur.sens;                                   // dB the fast follower must run over the slow one
        const double ratioDb = 20.0 * std::log10 ((fast + 1.0e-9) / (slow + 1.0e-9));
        sinceHit += kCtrl;
        // a second jump right after a hit (the stab ringing up a second time) has to be clearly bigger to count
        const double thrNow = thr + (sinceHit < (int) (0.09 * sr) ? 4.5 : 0.0);
        if (! inHit && cooldown == 0 && ratioDb > thrNow && fast > 0.002)
        {
            inHit = true; cooldown = (int) (0.03 * sr); sinceHit = 0;
            lastRatio.store ((float) ratioDb, std::memory_order_relaxed);
            newHit();
        }
        else if (inHit && ratioDb < 0.4 * thr) inHit = false;
    }

    bool paramsChanged()
    {
        const double sig = cur.centre * 7 + cur.depth * 11 + cur.feedback * 13 + cur.tone * 17 + cur.variety * 19 + cur.speed * 23 + cur.bias * 29
                           + (cur.phaser ? 31 : 0) + (cur.tuned ? 37 : 0) + cur.shape * 41 + cur.keyMask * 0.001 + cur.stereo * 43;
        const bool ch = std::abs (sig - lastSig) > 1.0e-9; lastSig = sig; return ch;
    }

    // ---------------------------------------------------------------- data
    double sr = 48000;
    int la = 96, size = 256, mask = 255, ctrlCount = 0, idx = -1;
    int64_t wpos = 0;
    std::vector<float> bufL, bufR;
    struct Hp1 { double a = 0, z = 0, x1 = 0;
        void set (double sr, double f) { a = std::exp (-2.0 * kPi * f / sr); }
        inline double process (double x) { const double y = a * (z + x - x1); x1 = x; z = y; return y; } } hpD;
    DelayLine comb[2];
    MicroShifter shifter[2];
    double ap[2][6] = {}, fbLp[2] = {}, lastY[2] = {};
    Smoother depS, fbS, stS, pwS, toneS, wetS, dS;
    Params target, cur;
    State table[kStates], curState { 0, 0, 0, 0, 0, 0, 1 };
    Rng rng;
    double fast = 0, slow = 0, fa = 0.1, fr = 0.01, sa = 0.01, sr_ = 0.001;
    bool inHit = false; int cooldown = 0, sinceHit = 1 << 20;
    double lfoPhase = 0, lfoDir = 1, shVal = 0, shNext = 0;
    double tightEnv = 0, tightDecay = 0.9999;
    double agIn = 0, agOut = 0, agGain = 1.0, agCoef = 1e-5;
    double lastSig = -1;
    bool tunedActive = false;
};
}
