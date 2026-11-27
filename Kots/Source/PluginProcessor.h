#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "KotsDSP.h"
#include "KotsPresets.h"

namespace IDs
{
    #define KO_ID(x) inline constexpr const char* x = #x;
    KO_ID (attack) KO_ID (sustain) KO_ID (warm) KO_ID (mix) KO_ID (autoGain)
    KO_ID (speed) KO_ID (jitter) KO_ID (ghost) KO_ID (ring) KO_ID (bias)
    #undef KO_ID
}

class KotsProcessor : public juce::AudioProcessor
{
public:
    KotsProcessor();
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

    int getNumPrograms() override;
    int getCurrentProgram() override { return currentPreset; }
    void setCurrentProgram (int) override;
    const juce::String getProgramName (int) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    void setParam (const char* id, float plainValue);
    float getParam (const char* id) const { return apvts.getRawParameterValue (id)->load(); }

    juce::AudioProcessorValueTreeState apvts;
    kots::Engine engine;
    int currentPreset = 0;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KotsProcessor)
};
