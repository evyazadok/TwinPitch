#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"

namespace ktui
{
    inline const juce::Colour ground { 0xffd3d4d6 };   // silver
    inline const juce::Colour ink    { 0xff1c1d20 };   // near black
    inline const juce::Colour pale   { 0xffffffff };
    juce::Font mono (float size, bool bold = false);
}

class KTLookAndFeel : public juce::LookAndFeel_V4
{
public:
    KTLookAndFeel();
    void drawRotarySlider (juce::Graphics&, int, int, int, int, float, float, float, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool, bool) override;
    juce::Font getPopupMenuFont() override { return ktui::mono (13.0f); }
};

class KotsEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit KotsEditor (KotsProcessor&);
    ~KotsEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    using SliderAtt = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAtt = juce::AudioProcessorValueTreeState::ButtonAttachment;
    struct Knob { juce::Slider slider; std::unique_ptr<SliderAtt> att; };

    void setupKnob (Knob&, const char* id, const juce::String& label);
    void timerCallback() override;
    void showPresetMenu();
    void stepPreset (int delta);

    KotsProcessor& proc;
    KTLookAndFeel lnf;
    Knob attack, sustain, warm, mix;
    juce::TextButton autoButton { "AUTO GAIN" };
    std::unique_ptr<ButtonAtt> autoAtt;
    juce::TextButton presetButton, prevButton { "<" }, nextButton { ">" };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KotsEditor)
};
