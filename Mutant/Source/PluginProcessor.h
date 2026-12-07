#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "MutantDSP.h"
#include "MutantPresets.h"

namespace IDs
{
    #define MU_ID(x) inline constexpr const char* x = #x;
    MU_ID (alien) MU_ID (variety) MU_ID (speed) MU_ID (mix) MU_ID (sens)
    MU_ID (phaser) MU_ID (random) MU_ID (tuned) MU_ID (autoGain)
    MU_ID (centre) MU_ID (depth) MU_ID (feedback) MU_ID (tone) MU_ID (stereo)
    MU_ID (shape) MU_ID (division) MU_ID (steps) MU_ID (tight) MU_ID (bias) MU_ID (seed)
    #undef MU_ID
}

class MutantProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    MutantProcessor();
    ~MutantProcessor() override { stopTimer(); }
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
    double getTailLengthSeconds() const override { return 1.0; }

    int getNumPrograms() override;
    int getCurrentProgram() override { return currentPreset; }
    void setCurrentProgram (int) override;
    const juce::String getProgramName (int) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    void setParam (const char* id, float plainValue);

    juce::AudioProcessorValueTreeState apvts;
    mutant::Engine engine;
    int currentPreset = 0;

private:
    void timerCallback() override;      // message thread: reads SNITCH's key.json
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    std::atomic<unsigned> keyMask { 0 };
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MutantProcessor)
};
