// Screenshot + measurements.  usage: lssnap out.png
#include "../../Source/PluginProcessor.h"
#include "../../Source/PluginEditor.h"
#include <cstdio>
using namespace juce;

static double amp (const std::vector<float>& v, double f, double sr)
{
    double re = 0, im = 0;
    for (size_t i = 0; i < v.size(); ++i) { const double a = 2 * MathConstants<double>::pi * f * (double) i / sr; re += v[i] * std::cos (a); im += v[i] * std::sin (a); }
    return 2 * std::sqrt (re * re + im * im) / (double) v.size();
}

int main (int argc, char** argv)
{
    ScopedJuceInitialiser_GUI init;
    const double sr = 48000;
    const char* names[] = { "SSL ", "NEVE", "EMI " };
    for (int con = 0; con < 3; ++con)
        for (int eight = 0; eight < 2; ++eight)
            for (double level : { 0.25, 0.89 })
            {
                lsg::Engine e; lsg::Params p; p.console = con; p.eight = eight != 0; p.mix = 1.0; p.autoGain = false;
                e.setParams (p); e.prepare (sr);
                std::vector<float> l (96000), r (96000);
                for (size_t i = 0; i < l.size(); ++i) l[i] = r[i] = (float) (level * std::sin (2 * MathConstants<double>::pi * 1000.0 * (double) i / sr));
                e.process (l.data(), r.data(), (int) l.size());
                std::vector<float> t (l.begin() + 48000, l.end());
                const double h1 = amp (t, 1000, sr);
                printf ("%s x%d in %.2f: gain %+.2f dB  H2 %.1f dB  H3 %.1f dB\n", names[con], eight ? 8 : 4, level,
                        Decibels::gainToDecibels (h1 / level), Decibels::gainToDecibels (amp (t, 2000, sr) / h1), Decibels::gainToDecibels (amp (t, 3000, sr) / h1));
            }
    {   // mix at 0 must be the input, delayed by exactly the reported latency
        lsg::Engine e; lsg::Params p; p.mix = 0; e.setParams (p); e.prepare (sr);
        Random rnd (1); std::vector<float> in (4096), l, r;
        for (auto& s : in) s = rnd.nextFloat() - 0.5f;
        l = r = in; e.process (l.data(), r.data(), 4096);
        double err = 0; const int d = e.getLatencySamples();
        for (int i = d; i < 4096; ++i) err = std::max (err, (double) std::abs (l[(size_t) i] - in[(size_t) (i - d)]));
        printf ("mix 0 null error %g, latency %d\n", err, d);
    }
    {   // wet path must line up with dry (for parallel use): find the impulse peak
        lsg::Engine e; lsg::Params p; p.mix = 1; p.autoGain = false; p.eight = true; e.setParams (p); e.prepare (sr);
        std::vector<float> l (4096, 0.0f), r (4096, 0.0f); l[100] = r[100] = 0.5f; e.process (l.data(), r.data(), 4096);
        int best = 0; for (int i = 1; i < 4096; ++i) if (std::abs (l[(size_t) i]) > std::abs (l[(size_t) best])) best = i;
        printf ("wet impulse peak offset %d, latency %d\n", best - 100, e.getLatencySamples());
    }
    LasagnaProcessor proc;
    proc.prepareToPlay (sr, 512);
    for (int eight = 0; eight < 2; ++eight)
    {
        proc.setParam (IDs::eight, (float) eight);
        std::unique_ptr<AudioProcessorEditor> ed (proc.createEditor());
        auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.5f);
        File png = File::getCurrentWorkingDirectory().getChildFile (String (argc > 1 ? argv[1] : "shot") + (eight ? "8.png" : "4.png"));
        png.deleteFile(); FileOutputStream os (png); PNGImageFormat().writeImageToStream (img, os);
    }
    return 0;
}
