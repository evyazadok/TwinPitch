#include "PluginEditor.h"
#if LS_HAS_FONT
 #include "BinaryData.h"
#endif

using namespace juce;

Font lsui::mono (float size, bool bold)
{
   #if LS_HAS_FONT
    static auto reg = Typeface::createSystemTypefaceFor (BinaryData::SpaceMonoRegular_ttf, BinaryData::SpaceMonoRegular_ttfSize);
    static auto bld = Typeface::createSystemTypefaceFor (BinaryData::SpaceMonoBold_ttf, BinaryData::SpaceMonoBold_ttfSize);
    return Font (FontOptions (bold ? bld : reg).withHeight (size));
   #else
    return Font (FontOptions ("Menlo", size, bold ? Font::bold : Font::plain));
   #endif
}

namespace
{
    // 5x7 dot matrix
    const char* const* glyph (juce_wchar c)
    {
        static const char* L[] = { "10000","10000","10000","10000","10000","10000","11111" };
        static const char* A[] = { "01110","10001","10001","11111","10001","10001","10001" };
        static const char* S[] = { "01111","10000","10000","01110","00001","00001","11110" };
        static const char* G[] = { "01110","10001","10000","10111","10001","10001","01110" };
        static const char* N[] = { "10001","11001","10101","10011","10001","10001","10001" };
        static const char* n4[] = { "00010","00110","01010","10010","11111","00010","00010" };
        static const char* n8[] = { "01110","10001","10001","01110","10001","10001","01110" };
        switch (c)
        {
            case 'L': return L; case 'A': return A; case 'S': return S; case 'G': return G;
            case 'N': return N; case '4': return n4; default: return n8;
        }
    }
    void dots (Graphics& g, juce_wchar c, float x, float y, float step, float size)
    {
        const auto* rows = glyph (c);
        for (int r = 0; r < 7; ++r)
            for (int k = 0; k < 5; ++k)
                if (rows[r][k] == '1') g.fillRect (x + (float) k * step, y + (float) r * step, size, size);
    }
}

void LSLookAndFeel::drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos, float, float, Slider& s)
{
    const float k = (float) w / 248.0f;
    const Point<float> c ((float) x + 124.0f * k, (float) y + 124.0f * (float) h / 248.0f);
    for (int i = 0; i < 41; ++i)
    {
        const float t = (float) i / 40.0f, a = degreesToRadians (-225.0f + 270.0f * t);
        const bool lit = pos > 0.001f && t <= pos + 1.0e-4f;
        const float sz = (lit ? 17.0f : 8.0f) * k;
        g.setColour (lsui::ink.withAlpha (lit ? 1.0f : 0.3f));
        g.fillRect (c.x + 104.0f * k * std::cos (a) - sz * 0.5f, c.y + 104.0f * k * std::sin (a) - sz * 0.5f, sz, sz);
    }
    g.setColour (lsui::ink);
    g.setFont (lsui::mono (44.0f * k, true));
    g.drawText (String (roundToInt (s.getValue())) + "%", Rectangle<float> (c.x - 80.0f * k, c.y - 30.0f * k, 160.0f * k, 60.0f * k), Justification::centred);
    g.setFont (lsui::mono (19.0f * k));
    g.drawText ("MIX", Rectangle<float> (c.x - 60.0f * k, c.y + 100.0f * k, 120.0f * k, 24.0f * k), Justification::centred);
}

void LSLookAndFeel::drawButtonBackground (Graphics& g, Button& b, const Colour&, bool over, bool)
{
    auto r = b.getLocalBounds().toFloat();
    if (b.getToggleState()) { g.setColour (lsui::ink); g.fillRect (r); return; }
    if (over) { g.setColour (lsui::ink.withAlpha (0.14f)); g.fillRect (r); }
    g.setColour (lsui::ink);
    g.drawRect (r, 1.0f);
}

void LSLookAndFeel::drawButtonText (Graphics& g, TextButton& b, bool, bool)
{
    g.setColour (b.getToggleState() ? lsui::ground : lsui::ink);
    const auto t = b.getButtonText();
    if (t == "4" || t == "8")
    {
        dots (g, t[0], (float) b.getWidth() * 0.5f - 22.0f, (float) b.getHeight() * 0.5f - 31.0f, 9.0f, 8.0f);
        return;
    }
    g.setFont (lsui::mono (t == "AUTO GAIN" ? 12.0f : 15.0f, true));
    g.drawText (t, b.getLocalBounds(), Justification::centred);
}

//==============================================================================
LasagnaEditor::LasagnaEditor (LasagnaProcessor& p) : AudioProcessorEditor (&p), proc (p)
{
    setLookAndFeel (&lnf);

    mix.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
    mix.setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
    mix.setRotaryParameters (MathConstants<float>::pi * 1.25f, MathConstants<float>::pi * 2.75f, true);
    mix.setMouseDragSensitivity (220);
    mixAtt = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, IDs::mix, mix);
    mix.setDoubleClickReturnValue (true, 60.0);
    mix.setTitle ("Mix");
    addAndMakeVisible (mix);

    autoButton.setClickingTogglesState (true);
    autoAtt = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, IDs::autoGain, autoButton);
    addAndMakeVisible (autoButton);

    four.onClick  = [this] { proc.setParam (IDs::eight, 0.0f); timerCallback(); };
    eight.onClick = [this] { proc.setParam (IDs::eight, 1.0f); timerCallback(); };
    addAndMakeVisible (four);
    addAndMakeVisible (eight);
    for (int i = 0; i < 3; ++i)
    {
        desk[i].onClick = [this, i] { proc.setParam (IDs::console, (float) i); timerCallback(); };
        addAndMakeVisible (desk[i]);
    }

    setSize (600, 360);
    setScaleFactor (0.75f);     // the plugin window is 450 x 270
    timerCallback();
    startTimerHz (15);
}

LasagnaEditor::~LasagnaEditor() { setLookAndFeel (nullptr); }

void LasagnaEditor::timerCallback()
{
    const bool isEight = proc.getParam (IDs::eight) > 0.5f;
    const int c = roundToInt (proc.getParam (IDs::console));
    four.setToggleState (! isEight, dontSendNotification);
    eight.setToggleState (isEight, dontSendNotification);
    for (int i = 0; i < 3; ++i) desk[i].setToggleState (i == c, dontSendNotification);
    if (isEight != showingEight) { showingEight = isEight; repaint(); }
}

void LasagnaEditor::paint (Graphics& g)
{
    g.fillAll (lsui::ground);
    g.setColour (lsui::ink.withAlpha (0.5f));
    g.fillRect (0, 80, getWidth(), 1);
    g.fillRect (14, 0, 1, getHeight());
    g.fillRect (586, 0, 1, getHeight());

    g.setColour (lsui::ink);
    const String name ("LASAGNA");
    for (int i = 0; i < name.length(); ++i) dots (g, name[i], 28.0f + (float) i * 40.0f, 26.0f, 6.0f, 5.0f);
    for (auto s : { Point<int> (8, 100), { 330, 66 }, { 590, 120 }, { 6, 250 }, { 592, 330 }, { 262, 346 }, { 350, 96 } })
        g.fillRect (s.x, s.y, 4, 4);

    // the busses
    static const char* bus[] = { "_############_", "##############", "#__#__#__#__##", "#__#__#__#__##",
                                 "##############", "##############", "##############", "__##______##__" };
    const int count = showingEight ? 8 : 4, u = showingEight ? 4 : 7, pitch = 536 / count;
    for (int i = 0; i < count; ++i)
    {
        const int x = 32 + i * pitch + (pitch - 14 * u) / 2, y = 130 - 4 * u;
        for (int r = 0; r < 8; ++r)
            for (int k = 0; k < 14; ++k)
                if (bus[r][k] == '#') g.fillRect (x + k * u, y + r * u, u, u);
    }
}

void LasagnaEditor::resized()
{
    autoButton.setBounds (440, 28, 132, 38);
    four.setBounds (32, 208, 84, 108);
    eight.setBounds (126, 208, 84, 108);
    for (int i = 0; i < 3; ++i) desk[i].setBounds (232, 208 + i * 38, 124, 32);
    mix.setBounds (376, 156, 190, 190);
}
