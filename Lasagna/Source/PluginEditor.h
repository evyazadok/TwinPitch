#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"

namespace lsui
{
    inline const juce::Colour ground { 0xffc8371e };   // tomato: the main colour
    inline const juce::Colour ink    { 0xfffff3d6 };   // cream
    juce::Font mono (float size, bool bold = false);
}

class LSLookAndFeel : public juce::LookAndFeel_V4
{
public:
    void drawRotarySlider (juce::Graphics&, int, int, int, int, float, float, float, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool, bool) override;
};

class LasagnaEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit LasagnaEditor (LasagnaProcessor&);
    ~LasagnaEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;

    LasagnaProcessor& proc;
    LSLookAndFeel lnf;
    juce::Slider mix;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> mixAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> autoAtt;
    juce::TextButton autoButton { "AUTO GAIN" }, four { "4" }, eight { "8" };
    juce::TextButton desk[3] { juce::TextButton { "SSL" }, juce::TextButton { "NEVE" }, juce::TextButton { "EMI" } };
    bool showingEight = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LasagnaEditor)
};
