#pragma once

// KOTS presets. Plain numbers, so the offline render tool and the plugin read the same table.
// attack / sustain: -100..+100, warm / mix: 0..100, speed: 50..200 (100 = normal),
// jitter / ghost / ring / bias: 0..100 (the "good mistakes", only presets set them).
namespace kots
{
    struct PresetDef
    {
        const char* name;
        const char* category;   // "READY" or "TIPSY"
        const char* note;
        float attack, sustain, warm, mix, speed, jitter, ghost, ring, bias;
    };

    inline const PresetDef* getPresetTable (int& count)
    {
        static const PresetDef t[] = {
            // READY: put it on and it works
            { "Tight Kit",       "READY", "Snappier hits, shorter tails.",                      45, -35, 20, 100, 100,   0,   0,   0,   0 },
            { "Snap Back",       "READY", "All attack, nearly untouched tail.",                 75, -10, 10, 100, 100,   0,   0,   0,   0 },
            { "Room Please",     "READY", "Softer hits, the room blooms after them.",          -20,  55, 15, 100, 100,   0,   0,   0,   0 },
            { "Pluck",           "READY", "Bass and guitars: a bite, then gone.",               50, -50, 35, 100, 150,   0,   0,   0,  20 },
            { "Loop Glue",       "READY", "Hits and tails both a bit bigger, warm, 70% wet.",   20,  20, 30,  70, 100,   0,   0,   0,   0 },

            // TIPSY: good mistakes
            { "Drunk Drummer",   "TIPSY", "Every hit lands a different amount.",                40,   0, 25, 100, 100,  75,   0,   0,   0 },
            { "Ghost Notes Up",  "TIPSY", "The quiet hits jump out, the loud ones sit back.",   60, -20, 20, 100, 100,   0,  90,   0,   0 },
            { "Wood Block",      "TIPSY", "A short pitched knock rings on every hit.",          30, -60, 20, 100, 100,   0,   0,  70,   0 },
            { "Choke Hold",      "TIPSY", "The tail is cut dead right after the hit.",          30,-100, 25, 100,  60,   0,   0,   0,   0 },
            { "Lazy Hits",       "TIPSY", "Soft, smeared attack and a long lean-back.",        -60,  40, 30, 100, 200,   0,   0,   0,   0 },
            { "Burnt Toast",     "TIPSY", "Too hot on purpose. Harmonics on every hit.",        50, -30, 90, 100, 100,   0,   0,   0,  80 },
            { "Pinball",         "TIPSY", "Random accents with little pings.",                  80, -40, 15, 100, 100, 100,   0,  40,   0 },
            { "Everything Up",   "TIPSY", "Hits and tails both pushed, half wet.",             100, 100, 40,  50, 100,   0,   0,   0,   0 },
            { "Wet Floor",       "TIPSY", "Dull and dead, then warm. Sample-pack in a puddle.",-100, -60, 60, 100, 100,   0,   0,   0,  40 },
            { "Rim Ghost",       "TIPSY", "Quiet hits ring like rim clicks.",                   35, -45, 20, 100, 100,  30,  70,  60,   0 },
        };
        count = (int) (sizeof (t) / sizeof (t[0]));
        return t;
    }
}
