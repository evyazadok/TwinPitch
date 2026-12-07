#include "PluginEditor.h"
#if MU_HAS_FONT
 #include "BinaryData.h"
#endif

using namespace juce;

Font muui::mono (float size, bool bold)
{
   #if MU_HAS_FONT
    static auto reg = Typeface::createSystemTypefaceFor (BinaryData::SpaceMonoRegular_ttf, BinaryData::SpaceMonoRegular_ttfSize);
    static auto bld = Typeface::createSystemTypefaceFor (BinaryData::SpaceMonoBold_ttf, BinaryData::SpaceMonoBold_ttfSize);
    return Font (FontOptions (bold ? bld : reg).withHeight (size));
   #else
    return Font (FontOptions ("Menlo", size, bold ? Font::bold : Font::plain));
   #endif
}

//==============================================================================
MULookAndFeel::MULookAndFeel()
{
    setColour (PopupMenu::backgroundColourId, muui::ink);
    setColour (PopupMenu::textColourId, muui::ground);
    setColour (PopupMenu::headerTextColourId, muui::ground.withAlpha (0.55f));
    setColour (PopupMenu::highlightedBackgroundColourId, muui::ground);
    setColour (PopupMenu::highlightedTextColourId, muui::ink);
}

void MULookAndFeel::drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos, float, float, Slider& s)
{
    const float labelH = 22.0f;
    auto area = Rectangle<float> ((float) x, (float) y, (float) w, (float) h);
    auto labelArea = area.removeFromBottom (labelH);
    const float size = jmin (area.getWidth(), area.getHeight());
    const auto c = area.withSizeKeepingCentre (size, size).getCentre();
    const float r = size * 0.5f - 8.0f;
    const int n = r > 70.0f ? 41 : r > 50.0f ? 31 : 21;

    for (int i = 0; i < n; ++i)
    {
        const float t = (float) i / (float) (n - 1), a = degreesToRadians (-225.0f + 270.0f * t);
        const bool lit = t <= pos + 1.0e-4f && pos > 0.001f;
        const float sz = lit ? jmax (5.0f, r * 0.17f) : jmax (2.5f, r * 0.08f);
        g.setColour (lit ? muui::ink : muui::ink.withAlpha (0.3f));
        g.fillRect (c.x + r * std::cos (a) - sz * 0.5f, c.y + r * std::sin (a) - sz * 0.5f, sz, sz);
    }
    g.setColour (muui::ink);
    g.setFont (muui::mono (jmax (12.0f, r * 0.42f), true));
    g.drawFittedText (s.getTextFromValue (s.getValue()), Rectangle<float> (c.x - r * 0.8f, c.y - r * 0.3f, r * 1.6f, r * 0.6f).toNearestInt(), Justification::centred, 1);
    g.setFont (muui::mono (11.0f));
    g.drawText (s.getProperties()["label"].toString(), labelArea, Justification::centred);
}

void MULookAndFeel::drawButtonBackground (Graphics& g, Button& b, const Colour&, bool over, bool)
{
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    const String seg = b.getProperties()["seg"].toString();
    if (seg.isNotEmpty())
    {
        auto half = r.withWidth (r.getWidth() * 0.5f);
        if (b.getToggleState()) half.setX (r.getCentreX());
        g.setColour (muui::ink); g.fillRect (half);
        g.setColour (muui::ink.withAlpha (0.85f)); g.drawRect (r, 1.0f);
        return;
    }
    if (b.getToggleState()) { g.setColour (muui::ink); g.fillRect (r); }
    else
    {
        if (over) { g.setColour (muui::ink.withAlpha (0.12f)); g.fillRect (r); }
        g.setColour (muui::ink.withAlpha (0.85f)); g.drawRect (r, 1.0f);
    }
}

void MULookAndFeel::drawButtonText (Graphics& g, TextButton& b, bool, bool)
{
    g.setFont (muui::mono ((float) b.getProperties().getWithDefault ("fontSize", 12.0), true));
    const String seg = b.getProperties()["seg"].toString();
    if (seg.isNotEmpty())
    {
        auto r = b.getLocalBounds();
        auto left = r.removeFromLeft (r.getWidth() / 2);
        g.setColour (b.getToggleState() ? muui::ink : muui::ground);
        g.drawFittedText (seg.upToFirstOccurrenceOf ("|", false, false), left, Justification::centred, 1);
        g.setColour (b.getToggleState() ? muui::ground : muui::ink);
        g.drawFittedText (seg.fromFirstOccurrenceOf ("|", false, false), r, Justification::centred, 1);
        return;
    }
    g.setColour (b.getToggleState() ? muui::ground : muui::ink);
    g.drawFittedText (b.getButtonText(), b.getLocalBounds().reduced (4, 0), Justification::centred, 1);
}

//==============================================================================
MutantEditor::MutantEditor (MutantProcessor& p) : AudioProcessorEditor (&p), proc (p)
{
    setLookAndFeel (&lnf);
    setupKnob (alien,   IDs::alien,   "ALIEN");
    setupKnob (variety, IDs::variety, "VARIETY");
    setupKnob (speed,   IDs::speed,   "SPEED");
    setupKnob (mix,     IDs::mix,     "MIX");
    setupKnob (sens,    IDs::sens,    "SENSE");
    setupToggle (phaser,   IDs::phaser,   "FLANGE|PHASE");
    setupToggle (random,   IDs::random,   "CYCLE|RANDOM");
    setupToggle (tuned,    IDs::tuned,    "TUNED");
    setupToggle (autoGain, IDs::autoGain, "AUTO GAIN");

    presetButton.getProperties().set ("fontSize", 12.0);
    presetButton.onClick = [this] { showPresetMenu(); };
    prevButton.onClick = [this] { stepPreset (-1); };
    nextButton.onClick = [this] { stepPreset (1); };
    for (auto* b : { &presetButton, &prevButton, &nextButton }) addAndMakeVisible (*b);

    setSize (600, 392);
    setScaleFactor (0.75f);
    lastHits = proc.engine.hitCounter.load();
    timerCallback();
    startTimerHz (20);
}

MutantEditor::~MutantEditor() { setLookAndFeel (nullptr); }

void MutantEditor::setupKnob (Knob& k, const char* id, const String& label)
{
    k.slider.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
    k.slider.setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
    k.slider.setRotaryParameters (MathConstants<float>::pi * 1.25f, MathConstants<float>::pi * 2.75f, true);
    k.slider.getProperties().set ("label", label);
    k.slider.setMouseDragSensitivity (220);
    k.att = std::make_unique<SliderAtt> (proc.apvts, id, k.slider);
    if (auto* prm = proc.apvts.getParameter (id))
        k.slider.setDoubleClickReturnValue (true, (double) dynamic_cast<RangedAudioParameter*> (prm)->convertFrom0to1 (prm->getDefaultValue()));
    addAndMakeVisible (k.slider);
}

void MutantEditor::setupToggle (Toggle& t, const char* id, const String& text)
{
    t.button.setButtonText (text);
    if (text.contains ("|")) t.button.getProperties().set ("seg", text);
    t.button.setClickingTogglesState (true);
    t.att = std::make_unique<ButtonAtt> (proc.apvts, id, t.button);
    addAndMakeVisible (t.button);
}

void MutantEditor::timerCallback()
{
    int n = 0; const auto* t = mutant::getPresetTable (n);
    const int cur = jlimit (0, n - 1, proc.currentPreset);
    const String mark = String (t[cur].category) == "WEIRD" ? "~" : "*";
    presetButton.setButtonText (String (t[cur].name) + " " + mark);

    const int h = proc.engine.hitCounter.load();
    if (h != lastHits) { lastHits = h; ledFrames = 3; repaint (480, 20, 100, 50); }
    else if (ledFrames > 0 && --ledFrames == 0) repaint (480, 20, 100, 50);
}

void MutantEditor::stepPreset (int delta)
{
    int n = 0; mutant::getPresetTable (n);
    proc.setCurrentProgram ((proc.currentPreset + delta + n) % n);
    timerCallback();
}

void MutantEditor::showPresetMenu()
{
    PopupMenu menu;
    int n = 0; const auto* t = mutant::getPresetTable (n);
    for (const char* cat : { "READY", "WEIRD" })
    {
        menu.addSectionHeader (String (cat) == "WEIRD" ? "WEIRD  -  every stab a stranger" : "READY  -  put it on, it works");
        for (int i = 0; i < n; ++i)
            if (String (t[i].category) == cat)
                menu.addItem (i + 1, t[i].name, true, i == proc.currentPreset);
    }
    menu.showMenuAsync (PopupMenu::Options().withTargetComponent (&presetButton).withMinimumWidth (presetButton.getWidth()),
                        [this] (int r) { if (r > 0) { proc.setCurrentProgram (r - 1); timerCallback(); } });
}

//==============================================================================
static const char* kFont[6][7] = {
    { "10001", "11011", "10101", "10101", "10001", "10001", "10001" },   // M
    { "10001", "10001", "10001", "10001", "10001", "10001", "01110" },   // U
    { "11111", "00100", "00100", "00100", "00100", "00100", "00100" },   // T
    { "01110", "10001", "10001", "11111", "10001", "10001", "10001" },   // A
    { "10001", "11001", "10101", "10011", "10001", "10001", "10001" },   // N
    { "11111", "00100", "00100", "00100", "00100", "00100", "00100" } }; // T

void MutantEditor::paint (Graphics& g)
{
    g.fillAll (muui::ground);
    g.setColour (muui::ink.withAlpha (0.5f));
    g.fillRect (0, 80, getWidth(), 1);
    for (int x : { 14, 586 }) g.fillRect (x, 0, 1, getHeight());

    g.setColour (muui::ink);
    for (int li = 0; li < 6; ++li)
        for (int ry = 0; ry < 7; ++ry)
            for (int rx = 0; rx < 5; ++rx)
                if (kFont[li][ry][rx] == '1') g.fillRect (28 + li * 35 + rx * 6, 26 + ry * 6, 5, 5);

    // hit LED
    const bool on = ledFrames > 0;
    g.setColour (on ? muui::ink : muui::ink.withAlpha (0.25f));
    g.fillRect (506, 34, 24, 24);
    g.setColour (muui::ink);
    g.setFont (muui::mono (11.0f));
    g.drawText ("HIT", Rectangle<int> (536, 34, 40, 24), Justification::centredLeft);

    struct Speck { int x, y; bool dark; };
    for (auto s : { Speck { 8, 100, true }, { 240, 66, false }, { 590, 120, false }, { 6, 250, false }, { 592, 330, true }, { 262, 330, true }, { 400, 96, false } })
    { g.setColour (s.dark ? muui::ink : muui::pale); g.fillRect (s.x, s.y, 4, 4); }
}

void MutantEditor::resized()
{
    prevButton.setBounds (256, 26, 28, 40);
    presetButton.setBounds (288, 26, 140, 40);
    nextButton.setBounds (432, 26, 28, 40);

    alien.slider.setBounds (32, 96, 200, 224);
    variety.slider.setBounds (248, 100, 144, 168);
    speed.slider.setBounds (410, 88, 100, 124);
    sens.slider.setBounds (398, 240, 88, 104);
    mix.slider.setBounds (490, 214, 100, 124);

    phaser.button.setBounds (28, 344, 130, 36);
    random.button.setBounds (166, 344, 130, 36);
    tuned.button.setBounds (304, 344, 130, 36);
    autoGain.button.setBounds (442, 344, 130, 36);
}
