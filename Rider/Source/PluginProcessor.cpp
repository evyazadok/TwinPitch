#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace juce;

RiderProcessor::RiderProcessor()
    : AudioProcessor (BusesProperties()
                        .withInput  ("Input",  AudioChannelSet::stereo(), true)
                        .withOutput ("Output", AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "Rider", createLayout())
{
}

AudioProcessorValueTreeState::ParameterLayout RiderProcessor::createLayout()
{
    std::vector<std::unique_ptr<RangedAudioParameter>> p;
    auto num = [] (float v, int) { return String (roundToInt (v)); };
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { IDs::target, 1 }, "Target", NormalisableRange<float> (0.0f, 100.0f, 0.1f), 50.0f,
                     AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int)
                     { return v < 33.0f ? String ("TUCKED") : v < 67.0f ? String ("IN IT") : String ("UP FRONT"); })));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { IDs::ride, 1 }, "Ride", NormalisableRange<float> (0.0f, 100.0f, 0.1f), 85.0f,
                     AudioParameterFloatAttributes().withStringFromValueFunction (num)));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { IDs::speed, 1 }, "Speed", NormalisableRange<float> (0.0f, 100.0f, 0.1f), 50.0f,
                     AudioParameterFloatAttributes().withStringFromValueFunction (num)));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { IDs::range, 1 }, "Range", NormalisableRange<float> (3.0f, 18.0f, 0.1f), 9.0f,
                     AudioParameterFloatAttributes().withStringFromValueFunction (num)));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { IDs::out, 1 }, "Output", NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f,
                     AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int)
                     { const int r = roundToInt (v); return r > 0 ? "+" + String (r) : String (r); })));
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { IDs::tight, 1 }, "Tight", false));
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { IDs::guard, 1 }, "Noise Guard", true));
    return { p.begin(), p.end() };
}

void RiderProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.prepare (sampleRate);
    scratch.assign ((size_t) jmax (samplesPerBlock, 8192), 0.0f);
    setLatencySamples (engine.getLatencySamples());
}

bool RiderProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    return (in == AudioChannelSet::mono() || in == AudioChannelSet::stereo()) && in == out;
}

void RiderProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer&)
{
    ScopedNoDenormals noDenormals;
    auto g = [this] (const char* id) { return (double) apvts.getRawParameterValue (id)->load(); };
    rider::Params q;
    q.targetDb = -30.0 + 24.0 * g (IDs::target) / 100.0;
    q.ride = g (IDs::ride) / 100.0;
    q.speed = g (IDs::speed) / 100.0;
    q.rangeDb = g (IDs::range);
    q.outDb = g (IDs::out);
    q.tight = g (IDs::tight) > 0.5;
    q.guard = g (IDs::guard) > 0.5;
    engine.setParams (q);

    const int n = buffer.getNumSamples();
    if (buffer.getNumChannels() >= 2)
        engine.process (buffer.getWritePointer (0), buffer.getWritePointer (1), n);
    else
    {
        if ((int) scratch.size() < n) scratch.resize ((size_t) n);
        std::copy (buffer.getReadPointer (0), buffer.getReadPointer (0) + n, scratch.begin());
        engine.process (buffer.getWritePointer (0), scratch.data(), n);
    }
}

void RiderProcessor::getStateInformation (MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, dest);
}

void RiderProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType())) apvts.replaceState (ValueTree::fromXml (*xml));
}

AudioProcessorEditor* RiderProcessor::createEditor() { return new RiderEditor (*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new RiderProcessor(); }
