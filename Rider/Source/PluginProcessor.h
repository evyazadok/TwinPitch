#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "RiderDSP.h"

namespace IDs
{
    inline constexpr const char* target = "target";
    inline constexpr const char* ride   = "ride";
    inline constexpr const char* speed  = "speed";
    inline constexpr const char* range  = "range";
    inline constexpr const char* out    = "out";
    inline constexpr const char* tight  = "tight";
    inline constexpr const char* guard  = "guard";
}

class RiderProcessor : public juce::AudioProcessor
{
public:
    RiderProcessor();
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState apvts;
    rider::Engine engine;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    std::vector<float> scratch;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RiderProcessor)
};
