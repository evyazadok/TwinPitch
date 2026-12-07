#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"

namespace muui
{
    inline const juce::Colour ground { 0xffe8c32e };   // sunflower
    inline const juce::Colour ink    { 0xff1c1d20 };
    inline const juce::Colour pale   { 0xffffffff };
    juce::Font mono (float size, bool bold = false);
}

class MULookAndFeel : public juce::LookAndFeel_V4
{
public:
    MULookAndFeel();
    void drawRotarySlider (juce::Graphics&, int, int, int, int, float, float, float, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool, bool) override;
    juce::Font getPopupMenuFont() override { return muui::mono (13.0f); }
};

class MutantEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit MutantEditor (MutantProcessor&);
    ~MutantEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    using SliderAtt = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAtt = juce::AudioProcessorValueTreeState::ButtonAttachment;
    struct Knob { juce::Slider slider; std::unique_ptr<SliderAtt> att; };
    struct Toggle { juce::TextButton button; std::unique_ptr<ButtonAtt> att; };

    void setupKnob (Knob&, const char* id, const juce::String& label);
    void setupToggle (Toggle&, const char* id, const juce::String& text);
    void timerCallback() override;
    void showPresetMenu();
    void stepPreset (int delta);

    MutantProcessor& proc;
    MULookAndFeel lnf;
    Knob alien, variety, speed, mix, sens;
    Toggle phaser, random, tuned, autoGain;
    juce::TextButton presetButton, prevButton { "<" }, nextButton { ">" };
    int lastHits = 0, ledFrames = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MutantEditor)
};
