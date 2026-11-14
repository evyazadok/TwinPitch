#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <mutex>
#include "KeyEngine.h"
#include "Melody.h"
#include "Timeline.h"

namespace IDs
{
    #define TH_ID(x) inline constexpr const char* x = #x;
    TH_ID (level) TH_ID (grid) TH_ID (keyLock) TH_ID (voicing) TH_ID (noteGrid) TH_ID (listen) TH_ID (follow)
    #undef TH_ID
}

class ThiefProcessor : public juce::AudioProcessor
{
public:
    ThiefProcessor();
    ~ThiefProcessor() override;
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

    void setParam (const char* id, float plainValue);
    float getParam (const char* id) const { return apvts.getRawParameterValue (id)->load(); }

    void clearAll();
    unsigned keyMask() const { return engine.state.load() == 2 ? engine.notesMask.load() : 0u; }
    int cellBeats() const { const int b = beatsPerBar.load(); return getParam (IDs::grid) > 0.5f ? std::max (1, b / 2) : b; }
    // what = 0 chords, 1 melody, 2 both. Returns an empty File when there is nothing to export.
    juce::File exportMidi (int what);

    juce::AudioProcessorValueTreeState apvts;
    snitch::Engine engine;
    thief::Timeline timeline;
    std::atomic<double> playPpq { 0.0 };
    std::atomic<bool> playing { false }, internalClock { false };
    std::atomic<int> beatsPerBar { 4 };

private:
    struct Anchor { size_t idx; double ppq; double ppqPerRs; };
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void worker();
    void drainAnchors();
    double ppqAt (size_t idx, double* bpmOut = nullptr) const;

    std::thread thread; std::atomic<bool> running { false }; std::mutex engineLock;
    thief::MelodyTracker tracker;
    std::vector<float> mono;
    std::array<Anchor, 1024> aring {}; std::atomic<size_t> aw { 0 }; size_t ar = 0; std::vector<Anchor> localAnchors;
    double hostRate = 48000.0, internalPpq = 0.0;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ThiefProcessor)
};
