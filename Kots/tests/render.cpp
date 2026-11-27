// usage: render in.raw out.raw sampleRate presetIndex            (mono float32 raw)
//        render in.raw out.raw sampleRate -1 attack sustain warm mix [speed jitter ghost ring bias]   (values as in the preset table)
#include "../Source/KotsDSP.h"
#include "../Source/KotsPresets.h"
#include <cstdio>
#include <cstdlib>
int main (int argc, char** argv)
{
    if (argc < 5) return 1;
    std::vector<float> x; FILE* f = std::fopen (argv[1], "rb"); float v;
    while (std::fread (&v, 4, 1, f) == 1) x.push_back (v); std::fclose (f);
    const double sr = std::atof (argv[3]); const int idx = std::atoi (argv[4]);
    kots::Params p;
    if (idx >= 0)
    {
        int n = 0; const auto* t = kots::getPresetTable (n); const auto& d = t[idx];
        p.attack = d.attack / 100.0; p.sustain = d.sustain / 100.0; p.warm = d.warm / 100.0; p.mix = d.mix / 100.0;
        p.speed = d.speed / 100.0; p.jitter = d.jitter / 100.0; p.ghost = d.ghost / 100.0; p.ring = d.ring / 100.0; p.bias = d.bias / 100.0;
    }
    else
    {
        auto a = [&] (int i, double def) { return argc > i ? std::atof (argv[i]) : def; };
        p.attack = a (5, 0) / 100.0; p.sustain = a (6, 0) / 100.0; p.warm = a (7, 0) / 100.0; p.mix = a (8, 100) / 100.0;
        p.speed = a (9, 100) / 100.0; p.jitter = a (10, 0) / 100.0; p.ghost = a (11, 0) / 100.0; p.ring = a (12, 0) / 100.0; p.bias = a (13, 0) / 100.0;
    }
    if (std::getenv ("KOTS_NOAG")) p.autoGain = false;
    kots::Engine e; e.setParams (p); e.prepare (sr);
    const int lat = e.getLatencySamples();
    std::vector<float> in = x; in.resize (x.size() + (size_t) lat + 1024, 0.0f);      // flush the lookahead
    std::vector<float> r = in;
    for (size_t pos = 0; pos < in.size(); pos += 512)
    {
        const int len = (int) std::min<size_t> (512, in.size() - pos);
        e.process (in.data() + pos, r.data() + pos, len);
    }
    std::vector<float> out (r.begin() + lat, r.begin() + lat + (long) x.size());
    f = std::fopen (argv[2], "wb"); std::fwrite (out.data(), 4, out.size(), f); std::fclose (f);
    std::fprintf (stderr, "latency %d samples, hits %d\n", lat, e.hitCounter.load());
}
