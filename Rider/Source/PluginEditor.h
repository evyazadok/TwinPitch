#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"

namespace rdui
{
    inline const juce::Colour ground { 0xff5cc8ff };   // sky
    inline const juce::Colour ink    { 0xff0a2a5e };
    inline const juce::Colour spark  { 0xffffe14d };
    juce::Font mono (float size, bool bold = false);
}

class RDLookAndFeel : public juce::LookAndFeel_V4
{
public:
    void drawRotarySlider (juce::Graphics&, int, int, int, int, float, float, float, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool, bool) override;
};

class RiderEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit RiderEditor (RiderProcessor&);
    ~RiderEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    using SliderAtt = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAtt = juce::AudioProcessorValueTreeState::ButtonAttachment;
    struct Knob { juce::Slider slider; std::unique_ptr<SliderAtt> att; };
    struct Toggle { juce::TextButton button; std::unique_ptr<ButtonAtt> att; };

    void setupKnob (Knob&, const char* id, const juce::String& label);
    void setupToggle (Toggle&, const char* id, const juce::String& text, bool seg);
    void timerCallback() override;

    static constexpr int kCols = 48;
    RiderProcessor& proc;
    RDLookAndFeel lnf;
    Knob target, ride, speed, range, out;
    Toggle tight, guard;
    float history[kCols] {};
    bool activeHist[kCols] {};

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RiderEditor)
};
