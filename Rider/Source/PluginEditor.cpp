#include "PluginEditor.h"
#if RD_HAS_FONT
 #include "BinaryData.h"
#endif

using namespace juce;

Font rdui::mono (float size, bool bold)
{
   #if RD_HAS_FONT
    static auto reg = Typeface::createSystemTypefaceFor (BinaryData::SpaceMonoRegular_ttf, BinaryData::SpaceMonoRegular_ttfSize);
    static auto bld = Typeface::createSystemTypefaceFor (BinaryData::SpaceMonoBold_ttf, BinaryData::SpaceMonoBold_ttfSize);
    return Font (FontOptions (bold ? bld : reg).withHeight (size));
   #else
    return Font (FontOptions ("Menlo", size, bold ? Font::bold : Font::plain));
   #endif
}

//==============================================================================
void RDLookAndFeel::drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos, float, float, Slider& s)
{
    const float labelH = 22.0f;
    auto area = Rectangle<float> ((float) x, (float) y, (float) w, (float) h);
    auto labelArea = area.removeFromBottom (labelH);
    const float size = jmin (area.getWidth(), area.getHeight());
    const auto c = area.withSizeKeepingCentre (size, size).getCentre();
    const float r = size * 0.5f - 8.0f;
    const int n = r > 70.0f ? 41 : r > 40.0f ? 31 : 21;

    for (int i = 0; i < n; ++i)
    {
        const float t = (float) i / (float) (n - 1), a = degreesToRadians (-225.0f + 270.0f * t);
        const bool lit = t <= pos + 1.0e-4f && pos > 0.001f;
        const float sz = lit ? jmax (4.0f, r * 0.17f) : jmax (2.5f, r * 0.08f);
        g.setColour (lit ? rdui::ink : rdui::ink.withAlpha (0.3f));
        g.fillRect (c.x + r * std::cos (a) - sz * 0.5f, c.y + r * std::sin (a) - sz * 0.5f, sz, sz);
    }
    g.setColour (rdui::ink);
    g.setFont (rdui::mono (jmax (12.0f, r * (r > 70.0f ? 0.26f : 0.42f)), true));
    g.drawFittedText (s.getTextFromValue (s.getValue()), Rectangle<float> (c.x - r * 0.85f, c.y - r * 0.3f, r * 1.7f, r * 0.6f).toNearestInt(), Justification::centred, 1);
    g.setFont (rdui::mono (11.0f));
    g.drawText (s.getProperties()["label"].toString(), labelArea, Justification::centred);
}

void RDLookAndFeel::drawButtonBackground (Graphics& g, Button& b, const Colour&, bool over, bool)
{
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    const String seg = b.getProperties()["seg"].toString();
    if (seg.isNotEmpty())
    {
        auto half = r.withWidth (r.getWidth() * 0.5f);
        if (b.getToggleState()) half.setX (r.getCentreX());
        g.setColour (rdui::ink); g.fillRect (half);
        g.setColour (rdui::ink.withAlpha (0.85f)); g.drawRect (r, 1.0f);
        return;
    }
    if (b.getToggleState()) { g.setColour (rdui::ink); g.fillRect (r); }
    else
    {
        if (over) { g.setColour (rdui::ink.withAlpha (0.12f)); g.fillRect (r); }
        g.setColour (rdui::ink.withAlpha (0.85f)); g.drawRect (r, 1.0f);
    }
}

void RDLookAndFeel::drawButtonText (Graphics& g, TextButton& b, bool, bool)
{
    g.setFont (rdui::mono (12.0f, true));
    const String seg = b.getProperties()["seg"].toString();
    if (seg.isNotEmpty())
    {
        auto r = b.getLocalBounds();
        auto left = r.removeFromLeft (r.getWidth() / 2);
        g.setColour (b.getToggleState() ? rdui::ink : rdui::ground);
        g.drawFittedText (seg.upToFirstOccurrenceOf ("|", false, false), left, Justification::centred, 1);
        g.setColour (b.getToggleState() ? rdui::ground : rdui::ink);
        g.drawFittedText (seg.fromFirstOccurrenceOf ("|", false, false), r, Justification::centred, 1);
        return;
    }
    g.setColour (b.getToggleState() ? rdui::ground : rdui::ink);
    g.drawFittedText (b.getButtonText(), b.getLocalBounds().reduced (4, 0), Justification::centred, 1);
}

//==============================================================================
RiderEditor::RiderEditor (RiderProcessor& p) : AudioProcessorEditor (&p), proc (p)
{
    setLookAndFeel (&lnf);
    setupKnob (target, IDs::target, "TARGET");
    setupKnob (ride,   IDs::ride,   "RIDE");
    setupKnob (speed,  IDs::speed,  "SPEED");
    setupKnob (range,  IDs::range,  "RANGE");
    setupKnob (out,    IDs::out,    "OUT");
    setupToggle (tight, IDs::tight, "SMOOTH|TIGHT", true);
    setupToggle (guard, IDs::guard, "NOISE GUARD", false);
    setSize (600, 392);
    setScaleFactor (0.75f);
    startTimerHz (30);
}

RiderEditor::~RiderEditor() { setLookAndFeel (nullptr); }

void RiderEditor::setupKnob (Knob& k, const char* id, const String& label)
{
    k.slider.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
    k.slider.setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
    k.slider.setRotaryParameters (MathConstants<float>::pi * 1.25f, MathConstants<float>::pi * 2.75f, true);
    k.slider.getProperties().set ("label", label);
    k.slider.setMouseDragSensitivity (220);
    k.att = std::make_unique<SliderAtt> (proc.apvts, id, k.slider);
    if (auto* prm = dynamic_cast<RangedAudioParameter*> (proc.apvts.getParameter (id)))
        k.slider.setDoubleClickReturnValue (true, (double) prm->convertFrom0to1 (prm->getDefaultValue()));
    addAndMakeVisible (k.slider);
}

void RiderEditor::setupToggle (Toggle& t, const char* id, const String& text, bool seg)
{
    t.button.setButtonText (text);
    if (seg) t.button.getProperties().set ("seg", text);
    t.button.setClickingTogglesState (true);
    t.att = std::make_unique<ButtonAtt> (proc.apvts, id, t.button);
    addAndMakeVisible (t.button);
}

void RiderEditor::timerCallback()
{
    for (int i = 0; i < kCols - 1; ++i) { history[i] = history[i + 1]; activeHist[i] = activeHist[i + 1]; }
    history[kCols - 1] = proc.engine.gainDbNow.load();
    activeHist[kCols - 1] = proc.engine.activeNow.load() != 0;
    repaint (276, 96, 300, 124);
}

//==============================================================================
static const char* kFont[5][7] = {
    { "11110", "10001", "10001", "11110", "10100", "10010", "10001" },   // R
    { "01110", "00100", "00100", "00100", "00100", "00100", "01110" },   // I
    { "11110", "10001", "10001", "10001", "10001", "10001", "11110" },   // D
    { "11111", "10000", "10000", "11110", "10000", "10000", "11111" },   // E
    { "11110", "10001", "10001", "11110", "10100", "10010", "10001" } }; // R

void RiderEditor::paint (Graphics& g)
{
    g.fillAll (rdui::ground);
    g.setColour (rdui::ink.withAlpha (0.5f));
    g.fillRect (0, 80, getWidth(), 1);
    for (int x : { 14, 586 }) g.fillRect (x, 0, 1, getHeight());

    g.setColour (rdui::ink);
    for (int li = 0; li < 5; ++li)
        for (int ry = 0; ry < 7; ++ry)
            for (int rx = 0; rx < 5; ++rx)
                if (kFont[li][ry][rx] == '1') g.fillRect (28 + li * 35 + rx * 6, 26 + ry * 6, 5, 5);

    // the riding strip: dots grow up when RIDER lifts a word, down when it pulls one back
    const float range = jmax (3.0f, (float) proc.apvts.getRawParameterValue (IDs::range)->load());
    const Rectangle<float> box (276.0f, 100.0f, 296.0f, 112.0f);
    g.setColour (rdui::ink.withAlpha (0.6f)); g.drawRect (box, 1.0f);
    const float mid = box.getCentreY();
    g.setColour (rdui::ink.withAlpha (0.35f)); g.fillRect (box.getX() + 6.0f, mid - 0.5f, box.getWidth() - 12.0f, 1.0f);
    const float step = (box.getWidth() - 16.0f) / (float) kCols;
    for (int i = 0; i < kCols; ++i)
    {
        const float v = jlimit (-1.0f, 1.0f, history[i] / range);
        const int dots = (int) std::lround (std::fabs (v) * 6.0f);
        const float x = box.getX() + 8.0f + (float) i * step;
        const float alpha = activeHist[i] ? 1.0f : 0.35f;
        g.setColour (rdui::ink.withAlpha (alpha));
        g.fillRect (x, mid - 2.0f, 3.5f, 3.5f);
        for (int k = 1; k <= dots; ++k)
            g.fillRect (x, mid - 2.0f + (v > 0 ? -1.0f : 1.0f) * (float) k * 7.5f, 3.5f, 3.5f);
    }
    g.setColour (rdui::spark); g.fillRect (box.getRight() - 14.0f, box.getY() + 6.0f, 6.0f, 6.0f);

    struct Speck { int x, y; bool dark; };
    for (auto s : { Speck { 8, 100, true }, { 262, 66, false }, { 590, 120, false }, { 6, 250, false }, { 592, 330, true }, { 262, 346, true }, { 400, 94, false } })
    { g.setColour (s.dark ? rdui::ink : Colours::white); g.fillRect (s.x, s.y, 4, 4); }
}

void RiderEditor::resized()
{
    target.slider.setBounds (32, 96, 220, 244);
    ride.slider.setBounds   (276, 232, 72, 100);
    speed.slider.setBounds  (352, 232, 72, 100);
    range.slider.setBounds  (428, 232, 72, 100);
    out.slider.setBounds    (504, 232, 72, 100);
    tight.button.setBounds  (28, 348, 150, 34);
    guard.button.setBounds  (186, 348, 150, 34);
}
