#include "PluginEditor.h"
#if KO_HAS_FONT
 #include "BinaryData.h"
#endif

using namespace juce;

Font ktui::mono (float size, bool bold)
{
   #if KO_HAS_FONT
    static auto reg = Typeface::createSystemTypefaceFor (BinaryData::SpaceMonoRegular_ttf, BinaryData::SpaceMonoRegular_ttfSize);
    static auto bld = Typeface::createSystemTypefaceFor (BinaryData::SpaceMonoBold_ttf, BinaryData::SpaceMonoBold_ttfSize);
    return Font (FontOptions (bold ? bld : reg).withHeight (size));
   #else
    return Font (FontOptions ("Menlo", size, bold ? Font::bold : Font::plain));
   #endif
}

//==============================================================================
KTLookAndFeel::KTLookAndFeel()
{
    setColour (PopupMenu::backgroundColourId, ktui::ink);
    setColour (PopupMenu::textColourId, ktui::ground);
    setColour (PopupMenu::headerTextColourId, ktui::ground.withAlpha (0.55f));
    setColour (PopupMenu::highlightedBackgroundColourId, ktui::ground);
    setColour (PopupMenu::highlightedTextColourId, ktui::ink);
}

// every knob is drawn from the size of its own bounds, so big and small ones share one routine
void KTLookAndFeel::drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos, float, float, Slider& s)
{
    const float labelH = 22.0f;
    auto area = Rectangle<float> ((float) x, (float) y, (float) w, (float) h);
    auto labelArea = area.removeFromBottom (labelH);
    const float size = jmin (area.getWidth(), area.getHeight());
    const auto c = area.withSizeKeepingCentre (size, size).getCentre();
    const float r = size * 0.5f - 8.0f;
    const int n = r > 70.0f ? 41 : r > 50.0f ? 31 : 21;
    const bool bipolar = s.getMinimum() < 0.0 && s.getMaximum() > 0.0;
    const float zero = bipolar ? (float) ((0.0 - s.getMinimum()) / (s.getMaximum() - s.getMinimum())) : 0.0f;

    for (int i = 0; i < n; ++i)
    {
        const float t = (float) i / (float) (n - 1), a = degreesToRadians (-225.0f + 270.0f * t);
        const bool lit = bipolar ? (pos >= zero ? (t >= zero - 1.0e-4f && t <= pos + 1.0e-4f) : (t <= zero + 1.0e-4f && t >= pos - 1.0e-4f))
                                 : (t <= pos + 1.0e-4f && pos > 0.001f);
        const float sz = lit ? jmax (5.0f, r * 0.17f) : jmax (2.5f, r * 0.08f);
        g.setColour (lit ? ktui::ink : ktui::ink.withAlpha (0.3f));
        g.fillRect (c.x + r * std::cos (a) - sz * 0.5f, c.y + r * std::sin (a) - sz * 0.5f, sz, sz);
    }

    g.setColour (ktui::ink);
    g.setFont (ktui::mono (jmax (12.0f, r * 0.42f), true));
    g.drawFittedText (s.getTextFromValue (s.getValue()), Rectangle<float> (c.x - r * 0.75f, c.y - r * 0.3f, r * 1.5f, r * 0.6f).toNearestInt(), Justification::centred, 1);
    g.setFont (ktui::mono (11.0f));
    g.drawText (s.getProperties()["label"].toString(), labelArea, Justification::centred);
}

void KTLookAndFeel::drawButtonBackground (Graphics& g, Button& b, const Colour&, bool over, bool)
{
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    if (b.getToggleState()) { g.setColour (ktui::ink); g.fillRect (r); }
    else
    {
        if (over) { g.setColour (ktui::ink.withAlpha (0.12f)); g.fillRect (r); }
        g.setColour (ktui::ink.withAlpha (0.85f)); g.drawRect (r, 1.0f);
    }
}

void KTLookAndFeel::drawButtonText (Graphics& g, TextButton& b, bool, bool)
{
    g.setColour (b.getToggleState() ? ktui::ground : ktui::ink);
    g.setFont (ktui::mono ((float) b.getProperties().getWithDefault ("fontSize", 12.0), true));
    g.drawFittedText (b.getButtonText(), b.getLocalBounds().reduced (4, 0), Justification::centred, 1);
}

//==============================================================================
KotsEditor::KotsEditor (KotsProcessor& p) : AudioProcessorEditor (&p), proc (p)
{
    setLookAndFeel (&lnf);
    setupKnob (attack,  IDs::attack,  "ATTACK");
    setupKnob (sustain, IDs::sustain, "SUSTAIN");
    setupKnob (warm,    IDs::warm,    "WARM");
    setupKnob (mix,     IDs::mix,     "MIX");

    autoButton.setClickingTogglesState (true);
    autoAtt = std::make_unique<ButtonAtt> (proc.apvts, IDs::autoGain, autoButton);
    addAndMakeVisible (autoButton);

    presetButton.getProperties().set ("fontSize", 12.0);
    presetButton.onClick = [this] { showPresetMenu(); };
    prevButton.onClick = [this] { stepPreset (-1); };
    nextButton.onClick = [this] { stepPreset (1); };
    for (auto* b : { &presetButton, &prevButton, &nextButton }) addAndMakeVisible (*b);

    setSize (600, 360);
    setScaleFactor (0.75f);     // the plugin window is 450 x 270
    timerCallback();
    startTimerHz (10);
}

KotsEditor::~KotsEditor() { setLookAndFeel (nullptr); }

void KotsEditor::setupKnob (Knob& k, const char* id, const String& label)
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

void KotsEditor::timerCallback()
{
    int n = 0; const auto* t = kots::getPresetTable (n);
    const int cur = jlimit (0, n - 1, proc.currentPreset);
    const String mark = String (t[cur].category) == "TIPSY" ? "~" : "*";
    presetButton.setButtonText (String (t[cur].name) + " " + mark);
}

void KotsEditor::stepPreset (int delta)
{
    int n = 0; kots::getPresetTable (n);
    proc.setCurrentProgram ((proc.currentPreset + delta + n) % n);
    timerCallback();
}

void KotsEditor::showPresetMenu()
{
    PopupMenu menu;
    int n = 0; const auto* t = kots::getPresetTable (n);
    for (const char* cat : { "READY", "TIPSY" })
    {
        menu.addSectionHeader (String (cat) == "TIPSY" ? "GOOD MISTAKES" : "READY  -  put it on, it works");
        for (int i = 0; i < n; ++i)
            if (String (t[i].category) == cat)
                menu.addItem (i + 1, t[i].name, true, i == proc.currentPreset);
    }
    menu.showMenuAsync (PopupMenu::Options().withTargetComponent (&presetButton).withMinimumWidth (presetButton.getWidth()),
                        [this] (int r) { if (r > 0) { proc.setCurrentProgram (r - 1); timerCallback(); } });
}

//==============================================================================
static const char* kFont[4][7] = {
    { "10001", "10010", "10100", "11000", "10100", "10010", "10001" },   // K
    { "01110", "10001", "10001", "10001", "10001", "10001", "01110" },   // O
    { "11111", "00100", "00100", "00100", "00100", "00100", "00100" },   // T
    { "01111", "10000", "10000", "01110", "00001", "00001", "11110" } }; // S

void KotsEditor::paint (Graphics& g)
{
    g.fillAll (ktui::ground);
    g.setColour (ktui::ink.withAlpha (0.5f));
    g.fillRect (0, 80, getWidth(), 1);
    for (int x : { 14, 586 }) g.fillRect (x, 0, 1, getHeight());

    g.setColour (ktui::ink);
    for (int li = 0; li < 4; ++li)
        for (int ry = 0; ry < 7; ++ry)
            for (int rx = 0; rx < 5; ++rx)
                if (kFont[li][ry][rx] == '1') g.fillRect (28 + li * 40 + rx * 6, 26 + ry * 6, 5, 5);

    struct Speck { int x, y; bool dark; };
    for (auto s : { Speck { 8, 100, true }, { 150, 66, false }, { 590, 120, false }, { 6, 250, false }, { 592, 330, true }, { 262, 346, true }, { 410, 96, false } })
    { g.setColour (s.dark ? ktui::ink : ktui::pale); g.fillRect (s.x, s.y, 4, 4); }
}

void KotsEditor::resized()
{
    prevButton.setBounds (196, 26, 30, 40);
    presetButton.setBounds (230, 26, 148, 40);
    nextButton.setBounds (382, 26, 30, 40);
    autoButton.setBounds (428, 26, 144, 40);

    // four knobs, four sizes, on purpose
    attack.slider.setBounds (32, 96, 200, 224);
    sustain.slider.setBounds (248, 112, 144, 168);
    warm.slider.setBounds (414, 88, 100, 124);
    mix.slider.setBounds (490, 214, 100, 124);
}
