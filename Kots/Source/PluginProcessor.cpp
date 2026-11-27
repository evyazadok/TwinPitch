#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace juce;

KotsProcessor::KotsProcessor()
    : AudioProcessor (BusesProperties()
                        .withInput  ("Input",  AudioChannelSet::stereo(), true)
                        .withOutput ("Output", AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "Kots", createLayout())
{
    setCurrentProgram (0);
}

AudioProcessorValueTreeState::ParameterLayout KotsProcessor::createLayout()
{
    std::vector<std::unique_ptr<RangedAudioParameter>> p;
    auto signedPct = [] (float v, int)
    {
        const int r = roundToInt (v);
        return r > 0 ? "+" + String (r) : String (r);
    };
    auto plainPct = [] (float v, int) { return String (roundToInt (v)); };
    auto addSigned = [&] (const char* id, const char* name)
    {
        p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, NormalisableRange<float> (-100.0f, 100.0f, 0.1f), 0.0f,
                         AudioParameterFloatAttributes().withStringFromValueFunction (signedPct)));
    };
    auto addPct = [&] (const char* id, const char* name, float lo, float hi, float def)
    {
        p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, NormalisableRange<float> (lo, hi, 0.1f), def,
                         AudioParameterFloatAttributes().withStringFromValueFunction (plainPct)));
    };
    addSigned (IDs::attack, "Attack");
    addSigned (IDs::sustain, "Sustain");
    addPct (IDs::warm, "Warm", 0.0f, 100.0f, 20.0f);
    addPct (IDs::mix, "Mix", 0.0f, 100.0f, 100.0f);
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { IDs::autoGain, 1 }, "Auto Gain", true));
    // the good mistakes: no knob on the front, only presets move them
    addPct (IDs::speed, "Speed", 50.0f, 200.0f, 100.0f);
    addPct (IDs::jitter, "Jitter", 0.0f, 100.0f, 0.0f);
    addPct (IDs::ghost, "Ghost", 0.0f, 100.0f, 0.0f);
    addPct (IDs::ring, "Ring", 0.0f, 100.0f, 0.0f);
    addPct (IDs::bias, "Bias", 0.0f, 100.0f, 0.0f);
    return { p.begin(), p.end() };
}

void KotsProcessor::prepareToPlay (double sampleRate, int)
{
    engine.prepare (sampleRate);
    setLatencySamples (engine.getLatencySamples());
}

bool KotsProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    if (out != AudioChannelSet::stereo()) return false;
    return in == AudioChannelSet::mono() || in == AudioChannelSet::stereo();
}

void KotsProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer&)
{
    ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    if (getTotalNumInputChannels() == 1) buffer.copyFrom (1, 0, buffer, 0, 0, n);

    auto g = [this] (const char* id) { return (double) apvts.getRawParameterValue (id)->load(); };
    kots::Params q;
    q.attack = g (IDs::attack) / 100.0;
    q.sustain = g (IDs::sustain) / 100.0;
    q.warm = g (IDs::warm) / 100.0;
    q.mix = g (IDs::mix) / 100.0;
    q.autoGain = g (IDs::autoGain) > 0.5;
    q.speed = g (IDs::speed) / 100.0;
    q.jitter = g (IDs::jitter) / 100.0;
    q.ghost = g (IDs::ghost) / 100.0;
    q.ring = g (IDs::ring) / 100.0;
    q.bias = g (IDs::bias) / 100.0;
    engine.setParams (q);
    engine.process (buffer.getWritePointer (0), buffer.getWritePointer (1), n);
}

//==============================================================================
int KotsProcessor::getNumPrograms()
{
    int n = 0; kots::getPresetTable (n); return n;
}

const String KotsProcessor::getProgramName (int i)
{
    int n = 0; const auto* t = kots::getPresetTable (n);
    return i >= 0 && i < n ? String (t[i].name) : String();
}

void KotsProcessor::setParam (const char* id, float plain)
{
    if (auto* prm = dynamic_cast<RangedAudioParameter*> (apvts.getParameter (id)))
    {
        prm->beginChangeGesture();
        prm->setValueNotifyingHost (prm->convertTo0to1 (plain));
        prm->endChangeGesture();
    }
}

void KotsProcessor::setCurrentProgram (int index)
{
    int n = 0; const auto* t = kots::getPresetTable (n);
    if (index < 0 || index >= n) return;
    currentPreset = index;
    const auto& d = t[index];
    setParam (IDs::attack, d.attack);
    setParam (IDs::sustain, d.sustain);
    setParam (IDs::warm, d.warm);
    setParam (IDs::mix, d.mix);
    setParam (IDs::speed, d.speed);
    setParam (IDs::jitter, d.jitter);
    setParam (IDs::ghost, d.ghost);
    setParam (IDs::ring, d.ring);
    setParam (IDs::bias, d.bias);
}

void KotsProcessor::getStateInformation (MemoryBlock& dest)
{
    auto state = apvts.copyState();
    state.setProperty ("preset", currentPreset, nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, dest);
}

void KotsProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto vt = ValueTree::fromXml (*xml);
            currentPreset = vt.getProperty ("preset", 0);
            apvts.replaceState (vt);
        }
}

AudioProcessorEditor* KotsProcessor::createEditor() { return new KotsEditor (*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new KotsProcessor(); }
