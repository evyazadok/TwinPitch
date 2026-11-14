#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"

namespace thui
{
    inline const juce::Colour ground { 0xffd7f23a };   // acid lime
    inline const juce::Colour ink    { 0xff1d2400 };   // dark olive
    juce::Font mono (float size, bool bold = false);
}

class THLookAndFeel : public juce::LookAndFeel_V4
{
public:
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool, bool) override;
};

// a box you grab and drop into the DAW: the .mid file is written when you press on it
class DragHandle : public juce::Component
{
public:
    std::function<juce::File()> makeFile;
    juce::String text;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseEnter (const juce::MouseEvent&) override { over = true; repaint(); }
    void mouseExit (const juce::MouseEvent&) override { over = false; repaint(); }
private:
    juce::File file; bool over = false, empty = false, started = false;
};

class ThiefEditor : public juce::AudioProcessorEditor, public juce::DragAndDropContainer, private juce::Timer
{
public:
    explicit ThiefEditor (ThiefProcessor&);
    ~ThiefEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;

private:
    using ButtonAtt = juce::AudioProcessorValueTreeState::ButtonAttachment;
    struct Toggle { juce::TextButton button; std::unique_ptr<ButtonAtt> att; };

    void setupToggle (Toggle&, const char* id, const juce::String& text);
    void choice (juce::TextButton&, const char* id, int value, const juce::String& text);
    void timerCallback() override;
    void drawDotText (juce::Graphics&, const juce::String&, int x, int y, int d, int adv = 0);
    void drawChordLane (juce::Graphics&);
    void drawMelodyLane (juce::Graphics&);
    int pageStartBar() const { return page * 8; }

    ThiefProcessor& proc;
    THLookAndFeel lnf;
    Toggle keyBtn, listenBtn, followBtn;
    juce::TextButton levelBtn[3], gridBtn[2], voiceBtn[2], noteBtn[2], clearBtn, prevBtn, nextBtn;
    DragHandle dragChords, dragMelody, dragBoth;
    int page = 0, inDoubt = 0, barsHeard = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ThiefEditor)
};
