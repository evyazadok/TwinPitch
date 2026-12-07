// usage: render in.raw out.raw sampleRate key=value ...      (stereo interleaved float32 raw)
// keys: alien variety speed mix (0..100)  phaser random tuned retrig (0/1)  centre depth tone stereo tight sens (0..100)
//       feedback (-95..95)  bias (-100..100)  shape division steps seed  bpm  keymask  preset=N
#include "../Source/MutantDSP.h"
#include "../Source/MutantPresets.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
static void apply (mutant::Params& p, const std::string& k, double v)
{
    if (k == "alien") p.alien = v / 100; else if (k == "variety") p.variety = v / 100; else if (k == "speed") p.speed = v / 100;
    else if (k == "mix") p.mix = v / 100; else if (k == "phaser") p.phaser = v > 0.5; else if (k == "random") p.random = v > 0.5;
    else if (k == "tuned") p.tuned = v > 0.5; else if (k == "retrig") p.retrig = v > 0.5; else if (k == "centre") p.centre = v / 100;
    else if (k == "depth") p.depth = v / 100; else if (k == "feedback") p.feedback = v / 100; else if (k == "tone") p.tone = v / 100;
    else if (k == "stereo") p.stereo = v / 100; else if (k == "tight") p.tight = v / 100; else if (k == "sens") p.sens = v / 100;
    else if (k == "bias") p.bias = v / 100; else if (k == "shape") p.shape = (int) v; else if (k == "division") p.division = (int) v;
    else if (k == "steps") p.steps = (int) v; else if (k == "seed") p.seed = (int) v; else if (k == "bpm") p.bpm = v;
    else if (k == "keymask") p.keyMask = (unsigned) v; else if (k == "autogain") p.autoGain = v > 0.5;
}
int main (int argc, char** argv)
{
    if (argc < 4) return 1;
    std::vector<float> raw; FILE* f = std::fopen (argv[1], "rb"); float v;
    while (std::fread (&v, 4, 1, f) == 1) raw.push_back (v);
    std::fclose (f);
    const double sr = std::atof (argv[3]);
    mutant::Params p; p.bpm = 136; p.playing = true;
    for (int i = 4; i < argc; ++i)
    {
        std::string a = argv[i]; const auto eq = a.find ('=');
        if (eq == std::string::npos) continue;
        const std::string k = a.substr (0, eq); const double val = std::atof (a.c_str() + eq + 1);
        if (k == "preset") { int n = 0; const auto* t = mutant::getPresetTable (n); mutant::applyPreset (p, t[(int) val]); }
        else apply (p, k, val);
    }
    mutant::Engine e; e.setParams (p); e.prepare (sr);
    const int lat = e.getLatencySamples(), frames = (int) (raw.size() / 2);
    std::vector<float> L ((size_t) frames + (size_t) lat + 2048, 0.0f), R = L;
    for (int i = 0; i < frames; ++i) { L[(size_t) i] = raw[(size_t) i * 2]; R[(size_t) i] = raw[(size_t) i * 2 + 1]; }
    const bool logHits = std::getenv ("MUT_LOG") != nullptr; int lastHits = 0;
    for (size_t pos = 0; pos < L.size(); pos += 64)
    {
        const int len = (int) std::min<size_t> (64, L.size() - pos);
        e.setParams (p); e.process (L.data() + pos, R.data() + pos, len);
        if (logHits && e.hitCounter.load() != lastHits) { lastHits = e.hitCounter.load(); std::printf ("hit %.3f step %d ratio %.1f\n", (double) pos / sr, e.stepNow.load(), (double) e.lastRatio.load()); }
    }
    std::vector<float> out ((size_t) frames * 2);
    for (int i = 0; i < frames; ++i) { out[(size_t) i * 2] = L[(size_t) (i + lat)]; out[(size_t) i * 2 + 1] = R[(size_t) (i + lat)]; }
    f = std::fopen (argv[2], "wb"); std::fwrite (out.data(), 4, out.size(), f); std::fclose (f);
    std::fprintf (stderr, "latency %d, hits %d\n", lat, e.hitCounter.load());
}
