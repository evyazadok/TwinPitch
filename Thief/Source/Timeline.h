#pragma once
// THIEF timeline: everything the plugin has heard, laid out on the song's own beat grid (host ppq).
//   chords: the notes heard in every beat are added up; a chord is chosen for a bar (or half bar) only when it is read
//   melody: one slot per 16th note (midi, loudness, "a new note starts here")
// Nothing here needs JUCE, so it can be tested on its own.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <map>
#include <mutex>
#include <string>
#include <vector>

namespace thief
{
inline const char* pcName (int pc) { static const char* n[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }; return n[((pc % 12) + 12) % 12]; }

struct ChordType { const char* name; int n; int iv[5]; int level; float pen; };
inline const ChordType* chordTypes (int& count)
{
    static const ChordType t[] = {
        { "",     3, { 0, 4, 7 },        0, 0.00f },
        { "m",    3, { 0, 3, 7 },        0, 0.00f },
        { "maj7", 4, { 0, 4, 7, 11 },    1, 0.035f },
        { "m7",   4, { 0, 3, 7, 10 },    1, 0.030f },
        { "7",    4, { 0, 4, 7, 10 },    1, 0.030f },
        { "sus2", 3, { 0, 2, 7 },        2, 0.060f },
        { "sus4", 3, { 0, 5, 7 },        2, 0.060f },
        { "dim",  3, { 0, 3, 6 },        2, 0.070f },
        { "aug",  3, { 0, 4, 8 },        2, 0.080f },
        { "m7b5", 4, { 0, 3, 6, 10 },    2, 0.060f },
        { "6",    4, { 0, 4, 7, 9 },     2, 0.060f },
        { "add9", 4, { 0, 2, 4, 7 },     2, 0.060f },
    };
    count = (int) (sizeof t / sizeof t[0]); return t;
}

struct Alt { int root = -1, type = -1; float score = 0.0f; };

struct BeatCell { std::array<float, 12> chroma {}; std::array<float, 12> bass {}; float weight = 0.0f; };

struct ChordCell { int startBeat = 0, lenBeats = 4; bool has = false, forced = false; std::array<Alt, 4> alt {}; int nAlt = 0; };

struct NoteOut { int startStep, lenSteps, midi, vel; };

class Timeline
{
public:
    std::mutex lock;
    int beatsPerBar = 4;

    void clear()
    {
        std::lock_guard<std::mutex> g (lock);
        beats.clear(); mel.clear(); vel.clear(); onset.clear(); stamp.clear(); edited.clear(); forced.clear();
        pass = 1; cleanedTo = -1; lastPpq = -1.0;
    }

    // ---- writers (analysis thread) ----
    void addHop (double ppq, const std::array<double, 12>& chroma, int bassPc, double bassW)
    {
        if (ppq < 0.0) return;
        std::lock_guard<std::mutex> g (lock);
        const size_t b = (size_t) std::floor (ppq);
        if (b > 200000) return;
        if (beats.size() <= b) beats.resize (b + 1);
        for (int k = 0; k < 12; ++k) beats[b].chroma[(size_t) k] += (float) chroma[(size_t) k];
        if (bassPc >= 0) beats[b].bass[(size_t) bassPc] += (float) bassW;
        beats[b].weight += 1.0f;
    }

    void heartbeat (double ppq, double bpm)
    {
        if (ppq < 0.0) return;
        std::lock_guard<std::mutex> g (lock);
        if (lastPpq >= 0.0 && ppq < lastPpq - 0.25) { ++pass; if (pass == 0) pass = 1; cleanedTo = (int) std::floor ((ppq - 0.35 * bpm / 60.0) * 4.0); }   // the song looped or jumped back
        lastPpq = ppq;
        const int playStep = (int) std::floor ((ppq - 0.35 * bpm / 60.0) * 4.0);             // anything older than this has been heard again
        if (cleanedTo < 0) cleanedTo = std::max (0, playStep);
        for (int s = std::max (0, cleanedTo); s < playStep && s < (int) mel.size(); ++s)
            if (stamp[(size_t) s] != pass && ! edited[(size_t) s]) { mel[(size_t) s] = 0; onset[(size_t) s] = 0; }
        if (playStep > cleanedTo) cleanedTo = playStep;
    }

    void addNote (double startPpq, double endPpq, int midi, int velocity)
    {
        if (startPpq < 0.0) return;
        std::lock_guard<std::mutex> g (lock);
        const int s0 = (int) std::lround (startPpq * 4.0);
        int s1 = (int) std::lround (endPpq * 4.0); if (s1 <= s0) s1 = s0 + 1;
        if (s1 > 800000) return;
        grow ((size_t) s1 + 1);
        for (int s = s0; s < s1; ++s)
        {
            if (edited[(size_t) s]) continue;
            mel[(size_t) s] = (uint8_t) std::clamp (midi, 1, 127); vel[(size_t) s] = (uint8_t) velocity; stamp[(size_t) s] = pass; onset[(size_t) s] = 0;
        }
        if (! edited[(size_t) s0]) onset[(size_t) s0] = 1;
    }

    // ---- edits (UI thread) ----
    void deleteNoteAt (int step)
    {
        std::lock_guard<std::mutex> g (lock);
        if (step < 0 || step >= (int) mel.size() || mel[(size_t) step] == 0) return;
        int a = step; while (a > 0 && mel[(size_t) a - 1] == mel[(size_t) step] && ! onset[(size_t) a]) --a;
        int b = step + 1; while (b < (int) mel.size() && mel[(size_t) b] == mel[(size_t) step] && ! onset[(size_t) b]) ++b;
        for (int s = a; s < b; ++s) { mel[(size_t) s] = 0; onset[(size_t) s] = 0; edited[(size_t) s] = 1; }
    }

    void cycleChord (int startBeat, int lenBeats, int level, bool keyLock, unsigned keyMask, int keyRoot)
    {
        std::lock_guard<std::mutex> g (lock);
        int fk = -1; auto f = forced.find (startBeat);
        if (f != forced.end()) { fk = f->second; forced.erase (f); }
        ChordCell c = chordForLocked (startBeat, lenBeats, level, keyLock, keyMask, keyRoot);      // the natural order, without the old pick
        if (! c.has) return;
        int cur = 0; for (int i = 0; i < c.nAlt; ++i) if (fk >= 0 && key (c.alt[(size_t) i]) == fk) cur = i;
        const int next = cur + 1;
        if (next < c.nAlt) forced[startBeat] = key (c.alt[(size_t) next]);                          // past the last one: back to automatic
    }

    void clearForced() { std::lock_guard<std::mutex> g (lock); forced.clear(); }

    // ---- readers ----
    int usedBeats() { std::lock_guard<std::mutex> g (lock); return (int) beats.size(); }
    int usedSteps() { std::lock_guard<std::mutex> g (lock); int n = (int) mel.size(); while (n > 0 && mel[(size_t) n - 1] == 0) --n; return n; }

    ChordCell chordFor (int startBeat, int lenBeats, int level, bool keyLock, unsigned keyMask, int keyRoot)
    {
        std::lock_guard<std::mutex> g (lock);
        return chordForLocked (startBeat, lenBeats, level, keyLock, keyMask, keyRoot);
    }

    std::vector<ChordCell> chordsRange (int firstBeat, int lastBeat, int cellBeats, int level, bool keyLock, unsigned keyMask, int keyRoot)
    {
        std::vector<ChordCell> v; std::lock_guard<std::mutex> g (lock);
        for (int b = firstBeat; b < lastBeat; b += cellBeats) v.push_back (chordForLocked (b, cellBeats, level, keyLock, keyMask, keyRoot));
        return v;
    }

    // notes in [firstStep, lastStep): key lock moves every note to the nearest note of the scale; grid 1 = 16th, 2 = 8th
    std::vector<NoteOut> notesRange (int firstStep, int lastStep, bool keyLock, unsigned keyMask, int grid)
    {
        std::vector<NoteOut> out; std::lock_guard<std::mutex> g (lock);
        const int n = (int) mel.size();
        int s = std::max (0, firstStep);
        while (s < std::min (lastStep, n))
        {
            if (mel[(size_t) s] == 0) { ++s; continue; }
            const int raw = mel[(size_t) s]; int e = s + 1;
            while (e < std::min (lastStep, n) && mel[(size_t) e] == raw && ! onset[(size_t) e]) ++e;
            int a = s, b = e;
            if (grid > 1) { a = (a / grid) * grid + ((a % grid) * 2 >= grid ? grid : 0); b = (b / grid) * grid + ((b % grid) * 2 >= grid ? grid : 0); }
            if (b <= a) b = a + grid;
            int m = raw;
            if (keyLock && keyMask != 0) m = snap (raw, keyMask);
            out.push_back ({ a, b - a, m, (int) vel[(size_t) s] });
            s = e;
        }
        // notes that now touch or overlap after the grid are trimmed so they never overlap
        for (size_t i = 0; i + 1 < out.size(); ++i) if (out[i].startStep + out[i].lenSteps > out[i + 1].startStep) out[i].lenSteps = std::max (1, out[i + 1].startStep - out[i].startStep);
        return out;
    }

    static int snap (int midi, unsigned mask)
    {
        for (int d = 0; d <= 6; ++d)
        {
            if (mask & (1u << (((midi - d) % 12 + 12) % 12))) return midi - d;
            if (mask & (1u << (((midi + d) % 12 + 12) % 12))) return midi + d;
        }
        return midi;
    }

    // ---- save / load ----
    std::vector<uint8_t> serialise()
    {
        std::lock_guard<std::mutex> g (lock);
        std::vector<uint8_t> o; auto put32 = [&] (uint32_t v) { for (int i = 0; i < 4; ++i) o.push_back ((uint8_t) (v >> (8 * i))); };
        put32 (1u); put32 ((uint32_t) beatsPerBar);
        int nb = (int) beats.size(); while (nb > 0 && beats[(size_t) nb - 1].weight == 0.0f) --nb;
        put32 ((uint32_t) nb);
        for (int b = 0; b < nb; ++b)
        {
            const auto& c = beats[(size_t) b];
            o.push_back ((uint8_t) std::min (255.0f, c.weight * 8.0f));
            for (int k = 0; k < 12; ++k) o.push_back ((uint8_t) std::min (255.0f, c.chroma[(size_t) k] * 40.0f));
            for (int k = 0; k < 12; ++k) o.push_back ((uint8_t) std::min (255.0f, c.bass[(size_t) k] * 40.0f));
        }
        int ns = (int) mel.size(); while (ns > 0 && mel[(size_t) ns - 1] == 0) --ns;
        put32 ((uint32_t) ns);
        for (int s = 0; s < ns; ++s) { o.push_back (mel[(size_t) s]); o.push_back (vel[(size_t) s]); o.push_back (onset[(size_t) s]); }
        return o;
    }

    void deserialise (const uint8_t* d, size_t n)
    {
        size_t p = 0; auto get32 = [&] () -> uint32_t { uint32_t v = 0; if (p + 4 > n) { p = n; return 0; } for (int i = 0; i < 4; ++i) v |= (uint32_t) d[p++] << (8 * i); return v; };
        clear();
        std::lock_guard<std::mutex> g (lock);
        if (get32() != 1u) return;
        beatsPerBar = (int) std::clamp<uint32_t> (get32(), 1u, 16u);
        const uint32_t nb = std::min<uint32_t> (get32(), 200000u);
        for (uint32_t b = 0; b < nb && p + 25 <= n; ++b)
        {
            BeatCell c; c.weight = d[p++] / 8.0f;
            for (int k = 0; k < 12; ++k) c.chroma[(size_t) k] = d[p++] / 40.0f;
            for (int k = 0; k < 12; ++k) c.bass[(size_t) k] = d[p++] / 40.0f;
            beats.push_back (c);
        }
        const uint32_t ns = std::min<uint32_t> (get32(), 800000u);
        grow (ns + 1);
        for (uint32_t s = 0; s < ns && p + 3 <= n; ++s) { mel[s] = d[p++]; vel[s] = d[p++]; onset[s] = d[p++]; }
    }

private:
    static int key (const Alt& a) { return a.root * 32 + a.type; }

    void grow (size_t n)
    {
        if (mel.size() < n) { mel.resize (n, 0); vel.resize (n, 0); onset.resize (n, 0); stamp.resize (n, 0); edited.resize (n, 0); }
    }

    ChordCell chordForLocked (int startBeat, int lenBeats, int level, bool keyLock, unsigned keyMask, int keyRoot)
    {
        ChordCell cell; cell.startBeat = startBeat; cell.lenBeats = lenBeats;
        std::array<double, 12> x {}, bs {}; double w = 0.0;
        for (int b = startBeat; b < startBeat + lenBeats && b < (int) beats.size(); ++b)
        {
            if (b < 0) continue;
            for (int k = 0; k < 12; ++k) { x[(size_t) k] += beats[(size_t) b].chroma[(size_t) k]; bs[(size_t) k] += beats[(size_t) b].bass[(size_t) k]; }
            w += beats[(size_t) b].weight;
        }
        double sx = 0.0, sb = 0.0; for (int k = 0; k < 12; ++k) { sx += x[(size_t) k]; sb += bs[(size_t) k]; }
        if (w < 1.5 || sx <= 1.0e-6) return cell;
        for (auto& v : x) v /= sx;
        int nT; const ChordType* types = chordTypes (nT);

        struct Sc { int r, t; float s; }; std::vector<Sc> all;
        for (int r = 0; r < 12; ++r)
            for (int t = 0; t < nT; ++t)
            {
                if (types[t].level > level) continue;
                double tv[12] = {}; double tn = 0.0;
                for (int i = 0; i < types[t].n; ++i)
                {
                    const int iv = types[t].iv[i]; const double wt = iv == 0 ? 1.0 : (iv == 7 ? 0.8 : ((iv == 3 || iv == 4) ? 0.9 : 0.6));
                    tv[(r + iv) % 12] = wt;
                }
                double dot = 0.0, xn = 0.0; for (int k = 0; k < 12; ++k) { dot += x[(size_t) k] * tv[k]; xn += x[(size_t) k] * x[(size_t) k]; tn += tv[k] * tv[k]; }
                double sc = dot / std::sqrt (xn * tn + 1.0e-12);
                if (sb > 0.0) sc += 0.10 * (bs[(size_t) r] / sb);                                    // the bass note usually names the chord
                if (keyLock && keyMask != 0)
                {
                    bool all_in = true; for (int i = 0; i < types[t].n; ++i) if (! (keyMask & (1u << ((r + types[t].iv[i]) % 12)))) all_in = false;
                    if (all_in) sc += 0.06; else if (keyMask & (1u << r)) sc += 0.02;
                }
                (void) keyRoot;
                sc -= types[t].pen;
                all.push_back ({ r, t, (float) sc });
            }
        std::sort (all.begin(), all.end(), [] (const Sc& a, const Sc& b) { return a.s > b.s; });
        cell.has = true;
        for (int i = 0; i < 4 && i < (int) all.size(); ++i) { cell.alt[(size_t) i] = { all[(size_t) i].r, all[(size_t) i].t, all[(size_t) i].s }; cell.nAlt = i + 1; }
        auto f = forced.find (startBeat);
        if (f != forced.end())
        {
            // the user's pick moves to the front; the rest keep their order
            const int k = f->second; int pos = -1; for (int i = 0; i < cell.nAlt; ++i) if (key (cell.alt[(size_t) i]) == k) pos = i;
            if (pos < 0) { cell.alt[3] = cell.alt[2]; cell.alt[2] = cell.alt[1]; cell.alt[1] = cell.alt[0]; cell.alt[0] = { k / 32, k % 32, 0.0f }; cell.nAlt = std::min (4, cell.nAlt + 1); }
            else std::rotate (cell.alt.begin(), cell.alt.begin() + pos, cell.alt.begin() + pos + 1);
            cell.forced = true;
        }
        return cell;
    }

    std::vector<BeatCell> beats;
    std::vector<uint8_t> mel, vel, onset, stamp, edited;
    std::map<int, int> forced;
    uint8_t pass = 1; int cleanedTo = -1; double lastPpq = -1.0;
};
}
