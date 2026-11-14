#include "../../Source/PluginProcessor.h"
#include "../../Source/PluginEditor.h"
#include <juce_audio_formats/juce_audio_formats.h>
using namespace juce;
// usage: thsnap out.png [bars]  plays Am F C G with a melody on top at 120 bpm through the plugin with a fake playhead, then snapshots the editor
struct FakeHead : AudioPlayHead
{
    double ppq = 0.0; bool playing = true;
    Optional<PositionInfo> getPosition() const override
    {
        PositionInfo p; p.setPpqPosition (ppq); p.setBpm (120.0); p.setIsPlaying (playing); p.setTimeSignature (TimeSignature { 4, 4 }); return p;
    }
};
static double hz (int midi) { return 440.0 * std::pow (2.0, (midi - 69) / 12.0); }
int main (int argc, char** argv)
{
    ScopedJuceInitialiser_GUI init;
    ThiefProcessor proc; FakeHead head; proc.setPlayHead (&head);
    const double sr = 44100.0; proc.prepareToPlay (sr, 512);
    std::unique_ptr<AudioProcessorEditor> ed (proc.createEditor());
    const int bars = argc > 2 ? atoi (argv[2]) : 8; const bool solo = argc > 3;
    const float mixAmt = solo ? 0.0f : 1.0f;
    const int chords[4][3] = { { 57, 60, 64 }, { 53, 57, 60 }, { 48, 52, 55 }, { 55, 59, 62 } };
    const int bass[4] = { 33, 29, 36, 31 };
    // melody: 8th notes per bar (steps of 0.25 s at 120 bpm), -1 is a rest
    const int mel[4][8] = { { 69, 72, 71, 69, 64, 64, 66, 64 }, { 65, 69, 67, 65, 69, 72, -1, 69 }, { 67, 67, 72, 71, 72, 76, 74, 72 }, { 71, 74, 72, 71, 67, -1, 71, 74 } };
    AudioBuffer<float> b (2, 512); double t = 0; const double total = bars * 2.0;
    for (int blk = 0; blk < (int) (total * sr / 512); ++blk)
    {
        head.ppq = t * 2.0;
        for (int i = 0; i < 512; ++i)
        {
            const double tt = t + i / sr; const int bar = (int) (tt / 2.0) % 4, st = (int) std::fmod (tt, 2.0) * 4 % 8; float s = 0.0f;
            for (int c = 0; c < 3; ++c) for (int h = 1; h <= 4; ++h) s += mixAmt * (float) (0.04 * std::sin (2 * MathConstants<double>::pi * hz (chords[bar][c]) * h * tt) / h);
            s += mixAmt * (float) (0.12 * std::tanh (2.0 * std::sin (2 * MathConstants<double>::pi * hz (bass[bar]) * tt)));
            const int m = mel[bar][(int) (std::fmod (tt, 2.0) / 0.25)]; (void) st;
            if (m > 0) { const double ph = std::fmod (tt, 0.25); const double env = std::min (1.0, ph * 80.0) * (1.0 - 0.3 * ph / 0.25);
                for (int h = 1; h <= 5; ++h) s += (float) (env * 0.10 * std::sin (2 * MathConstants<double>::pi * hz (m) * h * tt) / h); }
            b.setSample (0, i, s); b.setSample (1, i, s);
        }
        t += 512 / sr; MidiBuffer mb; proc.processBlock (b, mb);
        MessageManager::getInstance()->runDispatchLoopUntil (blk % 4 == 0 ? 8 : 0);
    }
    head.playing = false; proc.processBlock (b, *new MidiBuffer());
    MessageManager::getInstance()->runDispatchLoopUntil (500);
    // what did it hear?
    auto cells = proc.timeline.chordsRange (0, bars * 4, 4, 0, true, proc.keyMask(), proc.engine.root.load());
    int nT; const auto* types = thief::chordTypes (nT);
    printf ("chords:"); for (auto& c : cells) printf (" %s", c.has ? (String (thief::pcName (c.alt[0].root)) + types[c.alt[0].type].name).toRawUTF8() : "-"); printf ("\n");
    auto notes = proc.timeline.notesRange (0, bars * 16, false, 0, 1);
    printf ("melody notes: %d (expected about %d)\n", (int) notes.size(), bars * 7);
    printf ("first notes:"); for (int i = 0; i < 16 && i < (int) notes.size(); ++i) printf (" %d@%d+%d", notes[(size_t) i].midi, notes[(size_t) i].startStep, notes[(size_t) i].lenSteps); printf ("\n");
    printf ("expected   : 69@0+2 72@2+2 71@4+2 69@6+2 64@8+2 64@10+2 66@12+2 64@14+2\n");
    int ok = 0, tot = 0;
    for (int bar = 0; bar < bars; ++bar) for (int k = 0; k < 8; ++k) { const int want = mel[bar % 4][k]; if (want < 0) continue; ++tot; for (auto& n : notes) if (n.startStep == (bar * 8 + k) * 2 && n.midi == want) { ++ok; break; } }
    printf ("melody notes exactly right (pitch + 16th position): %d / %d\n", ok, tot);
    auto f = proc.exportMidi (2); printf ("midi file: %s (%d bytes)\n", f.getFullPathName().toRawUTF8(), (int) f.getSize());
    auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.5f);
    File png (argv[1]); png.deleteFile(); FileOutputStream os (png); PNGImageFormat().writeImageToStream (img, os);
    return 0;
}
