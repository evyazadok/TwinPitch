#include "PluginEditor.h"
#if TH_HAS_FONT
 #include "BinaryData.h"
#endif

using namespace juce;

namespace { constexpr int X0 = 96, LANE_W = 784, BARS = 8, BAR_W = LANE_W / BARS, CH_Y = 190, CH_H = 88, ML_Y = 330, ML_H = 220; }

Font thui::mono (float size, bool bold)
{
   #if TH_HAS_FONT
    static auto reg = Typeface::createSystemTypefaceFor (BinaryData::SpaceMonoRegular_ttf, BinaryData::SpaceMonoRegular_ttfSize);
    static auto bld = Typeface::createSystemTypefaceFor (BinaryData::SpaceMonoBold_ttf, BinaryData::SpaceMonoBold_ttfSize);
    return Font (FontOptions (bold ? bld : reg).withHeight (size));
   #else
    return Font (FontOptions ("Menlo", size, bold ? Font::bold : Font::plain));
   #endif
}

// 5 x 7 dot letters
static const char* glyph (juce::juce_wchar c)
{
    switch (c)
    {
        case 'A': return "01110100011000111111100011000110001"; case 'B': return "11110100011000111110100011000111110";
        case 'C': return "01110100011000010000100001000101110"; case 'D': return "11110100011000110001100011000111110";
        case 'E': return "11111100001000011110100001000011111"; case 'F': return "11111100001000011110100001000010000";
        case 'G': return "01110100011000010111100011000101111"; case 'H': return "10001100011000111111100011000110001";
        case 'I': return "11111001000010000100001000010011111"; case 'J': return "00111000100001000010100101001001100";
        case 'K': return "10001100101010011000101001001010001"; case 'L': return "10000100001000010000100001000011111";
        case 'M': return "10001110111010110101100011000110001"; case 'N': return "10001110011010110101100111000110001";
        case 'O': return "01110100011000110001100011000101110"; case 'P': return "11110100011000111110100001000010000";
        case 'Q': return "01110100011000110001101011001001101"; case 'R': return "11110100011000111110101001001010001";
        case 'S': return "01111100001000001110000010000111110"; case 'T': return "11111001000010000100001000010000100";
        case 'U': return "10001100011000110001100011000101110"; case 'V': return "10001100011000110001100010101000100";
        case 'W': return "10001100011000110101101011101110001"; case 'X': return "10001100010101000100010101000110001";
        case 'Y': return "10001100010101000100001000010000100"; case 'Z': return "11111000010001000100010001000011111";
        case '#': return "01010010101111101010111110101001010"; case '.': return "00000000000000000000000000001100011";
        default:  return nullptr;
    }
}

void THLookAndFeel::drawButtonBackground (Graphics& g, Button& b, const Colour&, bool over, bool)
{
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    if (b.getToggleState()) { g.setColour (thui::ink); g.fillRect (r); }
    else
    {
        if (over) { g.setColour (thui::ink.withAlpha (0.12f)); g.fillRect (r); }
        g.setColour (thui::ink.withAlpha (0.85f)); g.drawRect (r, 1.0f);
    }
}

void THLookAndFeel::drawButtonText (Graphics& g, TextButton& b, bool, bool)
{
    g.setColour (b.getToggleState() ? thui::ground : thui::ink);
    g.setFont (thui::mono (12.0f, true));
    g.drawFittedText (b.getButtonText(), b.getLocalBounds().reduced (3, 0), Justification::centred, 1);
}

//==============================================================================
void DragHandle::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (thui::ink.withAlpha (over ? 0.18f : 0.0f)); g.fillRect (r);
    g.setColour (thui::ink.withAlpha (0.85f)); g.drawRect (r, 1.0f);
    g.setFont (thui::mono (11.0f, true)); g.setColour (thui::ink);
    // a grip made of dots on the left
    for (int i = 0; i < 2; ++i) for (int j = 0; j < 3; ++j) g.fillRect (7.0f + i * 5.0f, (float) getHeight() * 0.5f - 7.0f + j * 5.0f, 3.0f, 3.0f);
    g.drawFittedText (empty ? "NOTHING YET" : text, getLocalBounds().withTrimmedLeft (22).withTrimmedRight (4), Justification::centred, 1);
    setMouseCursor (MouseCursor::DraggingHandCursor);
}

void DragHandle::mouseDown (const MouseEvent&)
{
    started = false; empty = false;
    if (makeFile) file = makeFile();
    if (file == File()) { empty = true;  }
    repaint();
    if (empty) Timer::callAfterDelay (1200, [safe = SafePointer<Component> (this)] { if (safe != nullptr) { static_cast<DragHandle*> (safe.getComponent())->empty = false; safe->repaint(); } });
}

void DragHandle::mouseDrag (const MouseEvent& e)
{
    if (started || empty || e.getDistanceFromDragStart() < 6 || ! file.existsAsFile()) return;
    started = true;
    DragAndDropContainer::performExternalDragDropOfFiles (StringArray { file.getFullPathName() }, false, this, nullptr);
}

//==============================================================================
ThiefEditor::ThiefEditor (ThiefProcessor& p) : AudioProcessorEditor (&p), proc (p)
{
    setLookAndFeel (&lnf);
    setupToggle (keyBtn, IDs::keyLock, "KEY LOCK");
    setupToggle (listenBtn, IDs::listen, "LISTENING");
    setupToggle (followBtn, IDs::follow, "FOLLOW");

    const char* lv[3] = { "SIMPLE", "JAZZY", "FULL" };
    for (int i = 0; i < 3; ++i) choice (levelBtn[i], IDs::level, i, lv[i]);
    choice (gridBtn[0], IDs::grid, 0, "BAR");   choice (gridBtn[1], IDs::grid, 1, "1/2 BAR");
    choice (voiceBtn[0], IDs::voicing, 0, "BLOCK"); choice (voiceBtn[1], IDs::voicing, 1, "OPEN");
    choice (noteBtn[0], IDs::noteGrid, 0, "1/16"); choice (noteBtn[1], IDs::noteGrid, 1, "1/8");

    clearBtn.setButtonText ("CLEAR"); clearBtn.onClick = [this] { proc.clearAll(); page = 0; };
    prevBtn.setButtonText ("<"); nextBtn.setButtonText (">");
    prevBtn.onClick = [this] { proc.setParam (IDs::follow, 0.0f); page = std::max (0, page - 1); };
    nextBtn.onClick = [this] { proc.setParam (IDs::follow, 0.0f); ++page; };
    addAndMakeVisible (clearBtn); addAndMakeVisible (prevBtn); addAndMakeVisible (nextBtn);

    dragChords.text = "DRAG MIDI"; dragMelody.text = "DRAG MIDI"; dragBoth.text = "BOTH";
    dragChords.makeFile = [this] { return proc.exportMidi (0); };
    dragMelody.makeFile = [this] { return proc.exportMidi (1); };
    dragBoth.makeFile   = [this] { return proc.exportMidi (2); };
    addAndMakeVisible (dragChords); addAndMakeVisible (dragMelody); addAndMakeVisible (dragBoth);

    setSize (960, 780);
    startTimerHz (30);
}

ThiefEditor::~ThiefEditor() { setLookAndFeel (nullptr); }

void ThiefEditor::setupToggle (Toggle& t, const char* id, const String& text)
{
    t.button.setButtonText (text); t.button.setClickingTogglesState (true);
    t.att = std::make_unique<ButtonAtt> (proc.apvts, id, t.button); addAndMakeVisible (t.button);
}

void ThiefEditor::choice (TextButton& b, const char* id, int value, const String& text)
{
    b.setButtonText (text);
    b.onClick = [this, id, value, &b] { proc.setParam (id, (float) value); if (String (id) == IDs::grid) proc.timeline.clearForced(); (void) b; };
    addAndMakeVisible (b);
}

void ThiefEditor::timerCallback()
{
    const int lv = (int) proc.getParam (IDs::level), gr = (int) proc.getParam (IDs::grid), vo = (int) proc.getParam (IDs::voicing), ng = (int) proc.getParam (IDs::noteGrid);
    for (int i = 0; i < 3; ++i) levelBtn[i].setToggleState (lv == i, dontSendNotification);
    for (int i = 0; i < 2; ++i) { gridBtn[i].setToggleState (gr == i, dontSendNotification); voiceBtn[i].setToggleState (vo == i, dontSendNotification); noteBtn[i].setToggleState (ng == i, dontSendNotification); }
    listenBtn.button.setButtonText (proc.getParam (IDs::listen) > 0.5f ? "LISTENING" : "PAUSED");
    if (proc.getParam (IDs::follow) > 0.5f && proc.playing.load())
    {
        const int bpb = proc.beatsPerBar.load();
        const int bar = (int) std::floor (proc.playPpq.load() / bpb);
        if (bar >= 0) page = bar / BARS;
    }
    repaint();
}

void ThiefEditor::resized()
{
    clearBtn.setBounds (500, 44, 80, 40); prevBtn.setBounds (588, 44, 36, 40); nextBtn.setBounds (628, 44, 36, 40);
    followBtn.button.setBounds (672, 44, 60, 40); listenBtn.button.setBounds (740, 44, 140, 40);
    dragChords.setBounds (X0 + LANE_W - 120, CH_Y - 30, 120, 22);
    dragMelody.setBounds (X0 + LANE_W - 120, ML_Y - 30, 120, 22);
    noteBtn[0].setBounds (X0 + LANE_W - 120 - 130, ML_Y - 30, 60, 22); noteBtn[1].setBounds (X0 + LANE_W - 120 - 66, ML_Y - 30, 60, 22);
    for (int i = 0; i < 3; ++i) levelBtn[i].setBounds (96 + i * 90, 628, i == 2 ? 70 : 84, 40);
    gridBtn[0].setBounds (392, 628, 56, 40); gridBtn[1].setBounds (454, 628, 72, 40);
    voiceBtn[0].setBounds (556, 628, 60, 40); voiceBtn[1].setBounds (622, 628, 56, 40);
    keyBtn.button.setBounds (702, 628, 90, 40);
    dragBoth.setBounds (800, 628, 80, 40);
}

void ThiefEditor::drawDotText (Graphics& g, const String& text, int x, int y, int d, int adv)
{
    if (adv == 0) adv = 6 * d;
    for (int i = 0; i < text.length(); ++i)
    {
        const char* gl = glyph (text[i]); if (gl == nullptr) continue;
        for (int ry = 0; ry < 7; ++ry) for (int rx = 0; rx < 5; ++rx)
            if (gl[ry * 5 + rx] == '1') g.fillRect (x + i * adv + rx * d, y + ry * d, d - 1, d - 1);
    }
}

//==============================================================================
void ThiefEditor::drawChordLane (Graphics& g)
{
    const int bpb = proc.beatsPerBar.load(), cb = proc.cellBeats(), level = (int) proc.getParam (IDs::level);
    const bool lockKey = proc.getParam (IDs::keyLock) > 0.5f; const unsigned mask = lockKey ? proc.keyMask() : 0u;
    int nT; const auto* types = thief::chordTypes (nT);
    const int first = pageStartBar() * bpb;
    auto cells = proc.timeline.chordsRange (first, first + BARS * bpb, cb, level, lockKey, mask, proc.engine.root.load());
    const double cellW = (double) BAR_W * cb / bpb;
    inDoubt = 0; barsHeard = 0;
    const int playBeat = proc.playing.load() ? (int) std::floor (proc.playPpq.load()) : -1;
    for (size_t i = 0; i < cells.size(); ++i)
    {
        const auto& c = cells[i];
        const int x = X0 + (int) std::lround (i * cellW) + 3, w = (int) std::lround (cellW) - 6;
        const bool live = playBeat >= c.startBeat && playBeat < c.startBeat + c.lenBeats;
        if (! c.has)
        {
            g.setColour (thui::ink.withAlpha (live ? 0.7f : 0.25f)); g.drawRect (x, CH_Y, w, CH_H, 1);
            continue;
        }
        ++barsHeard;
        const bool doubt = ! c.forced && c.nAlt > 1 && c.alt[0].score - c.alt[1].score < 0.05f;
        if (doubt) ++inDoubt;
        g.setColour (thui::ink); if (live) g.fillRect (x, CH_Y, w, CH_H); else g.drawRect (x, CH_Y, w, CH_H, 1);
        g.setColour (live ? thui::ground : thui::ink);
        const auto& a = c.alt[0];
        drawDotText (g, thief::pcName (a.root)[0] == 0 ? String() : String::charToString (thief::pcName (a.root)[0]), x + 10, CH_Y + 10, 5);
        if (std::strlen (thief::pcName (a.root)) > 1) drawDotText (g, "#", x + 10 + 27, CH_Y + 8, 3);
        g.setFont (thui::mono (14.0f, true)); g.drawText (types[a.type].name, x + 8, CH_Y + 50, w - 12, 18, Justification::centredLeft);
        g.setFont (thui::mono (10.0f));
        if (c.forced) g.drawText ("set by you", x + 8, CH_Y + 68, w - 10, 14, Justification::centredLeft);
        else if (doubt) g.drawText ("or " + String (thief::pcName (c.alt[1].root)) + types[c.alt[1].type].name, x + 8, CH_Y + 68, w - 10, 14, Justification::centredLeft);
    }
}

void ThiefEditor::drawMelodyLane (Graphics& g)
{
    const int bpb = proc.beatsPerBar.load(), spb = bpb * 4;
    const bool lockKey = proc.getParam (IDs::keyLock) > 0.5f; const unsigned mask = lockKey ? proc.keyMask() : 0u;
    const int grid = proc.getParam (IDs::noteGrid) > 0.5f ? 2 : 1;
    const int s0 = pageStartBar() * spb, s1 = s0 + BARS * spb;
    auto notes = proc.timeline.notesRange (s0, s1 + spb, lockKey, mask, grid);
    int lo = 127, hi = 0; for (auto& n : notes) { lo = std::min (lo, n.midi); hi = std::max (hi, n.midi); }
    if (notes.empty()) { lo = 57; hi = 76; }
    lo -= 1; hi += 1; while (hi - lo < 15) { --lo; if (hi - lo < 15) ++hi; }
    const int rows = hi - lo + 1; const double rowH = (double) ML_H / rows, stepW = (double) LANE_W / (BARS * spb);

    // the scale as faint bands, and C lines with their names
    for (int m = lo; m <= hi; ++m)
    {
        const double y = ML_Y + (hi - m) * rowH;
        if (mask != 0 && (mask & (1u << (m % 12)))) { g.setColour (thui::ink.withAlpha (0.08f)); g.fillRect ((float) X0, (float) y, (float) LANE_W, (float) rowH); }
        if (m % 12 == 0) { g.setColour (thui::ink.withAlpha (0.4f)); g.fillRect ((float) X0, (float) (y + rowH - 1), (float) LANE_W, 1.0f); g.setFont (thui::mono (10.0f)); g.drawText ("C" + String (m / 12 - 1), X0 + 3, (int) y + 1, 40, 12, Justification::centredLeft); }
    }
    for (int b = 0; b <= BARS; ++b) { g.setColour (thui::ink.withAlpha (b % 1 == 0 ? 0.3f : 0.1f)); g.fillRect (X0 + b * BAR_W, ML_Y, 1, ML_H); }
    if (notes.empty() && proc.timeline.usedBeats() > 0)
    {
        g.setColour (thui::ink.withAlpha (0.7f)); g.setFont (thui::mono (12.0f));
        g.drawFittedText ("no single melody line heard yet.\nMELODY follows ONE voice: put THIEF on a vocal or lead channel.\n(chords work on anything)", Rectangle<int> (X0 + 100, ML_Y + 70, LANE_W - 200, 80), Justification::centred, 3);
    }
    g.setColour (thui::ink);
    const float dw = (float) std::max (2.0, stepW - 1.2), dh = (float) std::max (3.0, std::min (rowH - 2.0, 8.0));
    for (auto& n : notes)
        for (int s = n.startStep; s < n.startStep + n.lenSteps; ++s)
        {
            if (s < s0 || s >= s1) continue;
            const float x = (float) (X0 + (s - s0) * stepW), y = (float) (ML_Y + (hi - n.midi) * rowH);
            g.fillRect (x + (float) (stepW - dw) * 0.5f, y + (float) (rowH - dh) * 0.5f, dw, dh);
        }
}

void ThiefEditor::paint (Graphics& g)
{
    g.fillAll (thui::ground);
    g.setColour (thui::ink.withAlpha (0.5f));
    for (int y : { 124, 600 }) g.fillRect (0, y, getWidth(), 1);
    for (int x : { 72, 888 }) g.fillRect (x, 0, 1, getHeight());

    g.setColour (thui::ink);
    drawDotText (g, "THIEF", 96, 34, 8, 56);

    // bar numbers
    g.setFont (thui::mono (11.0f));
    for (int b = 0; b < BARS; ++b) g.drawText (String (pageStartBar() + b + 1), X0 + b * BAR_W + 2, 136, 40, 14, Justification::centredLeft);
    g.setFont (thui::mono (12.0f, true)); g.drawText ("CHORDS", X0, CH_Y - 28, 90, 18, Justification::centredLeft);
    g.setFont (thui::mono (11.0f)); g.drawText ("click a chord to try the next one", X0 + 80, CH_Y - 28, 330, 18, Justification::centredLeft);
    g.setFont (thui::mono (12.0f, true)); g.drawText ("MELODY", X0, ML_Y - 28, 90, 18, Justification::centredLeft);
    g.setFont (thui::mono (11.0f)); g.drawText ("click a note to delete it", X0 + 80, ML_Y - 28, 250, 18, Justification::centredLeft);

    drawChordLane (g);
    drawMelodyLane (g);

    const bool nothing = proc.timeline.usedBeats() == 0 && proc.timeline.usedSteps() == 0;
    if (nothing)
    {
        g.setColour (thui::ground.withAlpha (0.88f)); g.fillRect (X0 + 1, CH_Y + 1, LANE_W - 2, CH_H - 2);
        g.setColour (thui::ink);
        const bool pl = proc.playing.load();
        drawDotText (g, pl ? "LISTENING" : "PLAY ME", X0 + 250, CH_Y + 22, 5);
    }

    // the playhead
    if (proc.playing.load())
    {
        const int bpb = proc.beatsPerBar.load();
        const double rel = proc.playPpq.load() / bpb - pageStartBar();
        if (rel >= 0.0 && rel < BARS) { g.setColour (thui::ink); g.fillRect (X0 + (int) (rel * BAR_W), 140, 2, ML_Y + ML_H - 140); }
    }

    // status line
    String s;
    const auto& e = proc.engine;
    if (e.state.load() == 2 && e.root.load() >= 0) { int n; s << "key " << snitch::noteName (e.root.load()) << " " << snitch::scaleDefs (n)[e.scaleIdx.load()].name << "   -   "; }
    s << barsHeard << " chords on this page";
    if (inDoubt > 0) s << "   -   " << inDoubt << " in doubt, click to change";
    if (proc.internalClock.load()) s << "   -   no host playhead, using its own clock (120 bpm)";
    g.setColour (thui::ink); g.setFont (thui::mono (12.0f)); g.drawText (s, 96, 566, 784, 20, Justification::centredLeft);

    g.setFont (thui::mono (11.0f));
    g.drawText ("LEVEL", 96, 608, 100, 16, Justification::centredLeft);
    g.drawText ("CHORD GRID", 392, 608, 130, 16, Justification::centredLeft);
    g.drawText ("VOICING", 556, 608, 100, 16, Justification::centredLeft);
    g.drawText ("DRAG", 800, 608, 80, 16, Justification::centredLeft);
    g.setFont (thui::mono (10.0f)); g.setColour (thui::ink.withAlpha (0.8f));
    g.drawText ("Drag a MIDI box onto a track in your DAW. The file starts on the bar where the music starts.", 96, 690, 784, 18, Justification::centredLeft);
}

void ThiefEditor::mouseDown (const MouseEvent& e)
{
    const int bpb = proc.beatsPerBar.load(), cb = proc.cellBeats();
    const auto p = e.getPosition();
    if (p.x < X0 || p.x >= X0 + LANE_W) return;
    if (p.y >= CH_Y && p.y < CH_Y + CH_H)
    {
        const double cellW = (double) BAR_W * cb / bpb;
        const int idx = (int) ((p.x - X0) / cellW);
        const bool lockKey = proc.getParam (IDs::keyLock) > 0.5f;
        proc.timeline.cycleChord (pageStartBar() * bpb + idx * cb, cb, (int) proc.getParam (IDs::level), lockKey, lockKey ? proc.keyMask() : 0u, proc.engine.root.load());
    }
    else if (p.y >= ML_Y && p.y < ML_Y + ML_H)
    {
        const int spb = bpb * 4; const double stepW = (double) LANE_W / (BARS * spb);
        proc.timeline.deleteNoteAt (pageStartBar() * spb + (int) ((p.x - X0) / stepW));
    }
}
