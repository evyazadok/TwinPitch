#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace juce;

LasagnaProcessor::LasagnaProcessor()
    : AudioProcessor (BusesProperties()
                        .withInput  ("Input",  AudioChannelSet::stereo(), true)
                        .withOutput ("Output", AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "Lasagna", createLayout())
{
}

AudioProcessorValueTreeState::ParameterLayout LasagnaProcessor::createLayout()
{
    std::vector<std::unique_ptr<RangedAudioParameter>> p;
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { IDs::eight, 1 }, "Busses", StringArray { "4", "8" }, 0));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { IDs::console, 1 }, "Console", StringArray { "SSL", "NEVE", "EMI" }, 0));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { IDs::mix, 1 }, "Mix", NormalisableRange<float> (0.0f, 100.0f, 0.1f), 60.0f,
                 AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v)) + "%"; })));
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { IDs::autoGain, 1 }, "Auto Gain", true));
    return { p.begin(), p.end() };
}

lsg::Params LasagnaProcessor::readParams() const
{
    lsg::Params q;
    q.eight = getParam (IDs::eight) > 0.5f;
    q.console = roundToInt (getParam (IDs::console));
    q.mix = getParam (IDs::mix) / 100.0;
    q.autoGain = getParam (IDs::autoGain) > 0.5f;
    return q;
}

void LasagnaProcessor::prepareToPlay (double sampleRate, int)
{
    engine.setParams (readParams());
    engine.prepare (sampleRate);
    setLatencySamples (engine.getLatencySamples());
}

bool LasagnaProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    if (out != AudioChannelSet::stereo()) return false;
    return in == AudioChannelSet::mono() || in == AudioChannelSet::stereo();
}

void LasagnaProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer&)
{
    ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    if (getTotalNumInputChannels() == 1) buffer.copyFrom (1, 0, buffer, 0, 0, n);
    engine.setParams (readParams());
    engine.process (buffer.getWritePointer (0), buffer.getWritePointer (1), n);
}

void LasagnaProcessor::processBlockBypassed (AudioBuffer<float>& buffer, MidiBuffer&)
{
    const int n = buffer.getNumSamples();
    if (getTotalNumInputChannels() == 1) buffer.copyFrom (1, 0, buffer, 0, 0, n);
    engine.processBypassed (buffer.getWritePointer (0), buffer.getWritePointer (1), n);
}

void LasagnaProcessor::setParam (const char* id, float plain)
{
    if (auto* prm = dynamic_cast<RangedAudioParameter*> (apvts.getParameter (id)))
    {
        prm->beginChangeGesture();
        prm->setValueNotifyingHost (prm->convertTo0to1 (plain));
        prm->endChangeGesture();
    }
}

void LasagnaProcessor::getStateInformation (MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, dest);
}

void LasagnaProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (ValueTree::fromXml (*xml));
}

AudioProcessorEditor* LasagnaProcessor::createEditor() { return new LasagnaEditor (*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new LasagnaProcessor(); }
