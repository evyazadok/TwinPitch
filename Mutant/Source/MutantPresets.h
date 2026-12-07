#pragma once
#include "MutantDSP.h"

// MUTANT presets. Plain numbers, so the offline render tool and the plugin read the same table.
// alien / variety / speed / mix / centre / depth / tone / stereo / tight: 0..100, feedback / bias: -100..100,
// shape: 0 sine, 1 triangle, 2 saw down, 3 saw up, 4 smooth random. division: index into mutant::divisions().
namespace mutant
{
    struct PresetDef
    {
        const char* name;
        const char* category;      // "READY" or "WEIRD"
        const char* note;
        float alien, variety, speed, mix;
        int phaser, random, tuned;
        float centre, depth, feedback, tone, stereo;
        int shape, division, retrig, steps;
        float tight, bias;
        int seed;
    };

    inline const PresetDef* getPresetTable (int& count)
    {
        static const PresetDef t[] = {
            // READY: put it on the stabs and it works
            { "Jet Stabs",      "READY", "A soft jet sweep, a little different on every stab.",        75, 40,  0, 100, 0, 0, 0, 35, 55,  45, 65, 30, 0, 4, 1, 4,   0,    0,  3 },
            { "Glass Phase",    "READY", "A clear phaser that moves a bit with every hit.",           75, 35,  0, 100, 1, 0, 0, 45, 65,  55, 65, 50, 1, 4, 1, 4,   0,    0,  5 },
            { "House Swirl",    "READY", "Four sweeps that repeat. Gives the loop a groove.",         80, 60,  0, 100, 0, 0, 0, 30, 70,  35, 70, 40, 1, 5, 1, 4,   0,    0,  8 },
            { "Metal Hands",    "READY", "Hollow and metallic. The guitar stops sounding like wood.", 80, 50,  0, 100, 0, 0, 0, 20, 40, -80, 60, 30, 2, 5, 1, 4,  40,    0, 11 },
            { "Chord Ring",     "READY", "Rings the notes of your scale. Needs SNITCH in the project.", 85, 55, 0, 100, 0, 0, 1, 40, 60,  85, 70, 30, 0, 4, 1, 4,   0,    0, 14 },

            // WEIRD: every stab a stranger
            { "Strangers",      "WEIRD", "Every hit gets a brand new random sound.",                  90, 100, 0, 100, 0, 1, 0, 40, 75,  50, 60, 60, 0, 4, 1, 4,   0,    0, 21 },
            { "Wrong Speed",    "WEIRD", "Every stab plays a few semitones off, in a loop of six.",   85, 80, 55, 100, 0, 0, 0, 35, 40,  30, 60, 40, 0, 4, 1, 6,   0,    0, 27 },
            { "Slowed Down",    "WEIRD", "A copy pitched down under every stab. Heavy.",              85, 30, 40, 100, 0, 0, 0, 30, 35,  25, 55, 30, 0, 4, 1, 4,   0,  -80, 31 },
            { "Reverse Sweep",  "WEIRD", "The sweep climbs on every stab. A rising whoosh.",          85, 40,  0, 100, 0, 0, 0, 25, 90,  60, 60, 50, 3, 4, 1, 4,  30,    0, 35 },
            { "Sci-Fi Door",    "WEIRD", "A phaser that falls fast and screams. Opens on every hit.", 95, 50,  0, 100, 1, 0, 0, 20, 100, -90, 70, 70, 2, 2, 1, 4,   0,    0, 40 },
            { "Choir Strings",  "WEIRD", "Pitched copies ring as notes. Guitar turns into a choir.",  90, 80, 70, 100, 0, 0, 1, 40, 40,  90, 55, 40, 0, 4, 1, 6,   0,    0, 44 },
            { "Laser Snap",     "WEIRD", "The effect only lives on the attack. A laser in front of the stab.", 90, 60, 0, 100, 0, 0, 0, 10, 100, 92, 80, 30, 2, 5, 1, 4, 100, 0, 52 },
            { "Slow Mutation",  "WEIRD", "Eight different stabs, then it starts again.",              85, 100, 0, 100, 0, 0, 0, 40, 80,  50, 60, 70, 4, 1, 1, 8,   0,    0, 58 },
            { "Robot Arpeggio", "WEIRD", "Each stab rings a different note of the scale (needs SNITCH).", 90, 100, 0, 100, 0, 0, 1, 40, 30, 95, 80, 30, 0, 4, 1, 8, 0, 0, 63 },
            { "Total Alien",    "WEIRD", "Everything up. Not for the faint-hearted.",                100, 100, 60, 100, 0, 1, 0, 40, 90,  70, 70, 80, 1, 5, 1, 4,   0,    0, 77 },
        };
        count = (int) (sizeof (t) / sizeof (t[0]));
        return t;
    }

    // the same mapping the plugin uses, for the offline tool
    inline void applyPreset (Params& p, const PresetDef& d)
    {
        p.alien = d.alien / 100.0; p.variety = d.variety / 100.0; p.speed = d.speed / 100.0; p.mix = d.mix / 100.0;
        p.phaser = d.phaser != 0; p.random = d.random != 0; p.tuned = d.tuned != 0;
        p.centre = d.centre / 100.0; p.depth = d.depth / 100.0; p.feedback = d.feedback / 100.0; p.tone = d.tone / 100.0; p.stereo = d.stereo / 100.0;
        p.shape = d.shape; p.division = d.division; p.retrig = d.retrig != 0; p.steps = d.steps;
        p.tight = d.tight / 100.0; p.bias = d.bias / 100.0; p.seed = d.seed;
    }
}
