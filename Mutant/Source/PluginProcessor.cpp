#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace juce;

MutantProcessor::MutantProcessor()
    : AudioProcessor (BusesProperties()
                        .withInput  ("Input",  AudioChannelSet::stereo(), true)
                        .withOutput ("Output", AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "Mutant", createLayout())
{
    setCurrentProgram (0);
    startTimer (1000);
}

AudioProcessorValueTreeState::ParameterLayout MutantProcessor::createLayout()
{
    std::vector<std::unique_ptr<RangedAudioParameter>> p;
    auto plain = [] (float v, int) { return String (roundToInt (v)); };
    auto add = [&] (const char* id, const char* name, float lo, float hi, float def, float step = 0.1f)
    {
        p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, NormalisableRange<float> (lo, hi, step), def,
                         AudioParameterFloatAttributes().withStringFromValueFunction (plain)));
    };
    add (IDs::alien, "Alien", 0.0f, 100.0f, 70.0f);
    add (IDs::variety, "Variety", 0.0f, 100.0f, 55.0f);
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { IDs::speed, 1 }, "Speed", NormalisableRange<float> (0.0f, 100.0f, 0.1f), 0.0f,
                     AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int)
                     { const int st = roundToInt (v * 0.12f); return st == 0 ? String ("OFF") : String (CharPointer_UTF8 ("\xc2\xb1")) + String (st) + "st"; })));
    add (IDs::mix, "Mix", 0.0f, 100.0f, 100.0f);
    add (IDs::sens, "Sense", 0.0f, 100.0f, 50.0f);
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { IDs::phaser, 1 }, "Phaser", false));
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { IDs::random, 1 }, "Random", false));
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { IDs::tuned, 1 }, "Tuned", false));
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { IDs::autoGain, 1 }, "Auto Gain", true));
    // hidden: only the presets move these
    add (IDs::centre, "Centre", 0.0f, 100.0f, 40.0f);
    add (IDs::depth, "Depth", 0.0f, 100.0f, 60.0f);
    add (IDs::feedback, "Feedback", -100.0f, 100.0f, 40.0f);
    add (IDs::tone, "Tone", 0.0f, 100.0f, 60.0f);
    add (IDs::stereo, "Stereo", 0.0f, 100.0f, 30.0f);
    add (IDs::shape, "Shape", 0.0f, 4.0f, 0.0f, 1.0f);
    add (IDs::division, "Division", 0.0f, 6.0f, 4.0f, 1.0f);
    add (IDs::steps, "Steps", 2.0f, 8.0f, 4.0f, 1.0f);
    add (IDs::tight, "Tight", 0.0f, 100.0f, 0.0f);
    add (IDs::bias, "Bias", -100.0f, 100.0f, 0.0f);
    add (IDs::seed, "Seed", 1.0f, 999.0f, 1.0f, 1.0f);
    return { p.begin(), p.end() };
}

void MutantProcessor::prepareToPlay (double sampleRate, int)
{
    engine.prepare (sampleRate);
    setLatencySamples (engine.getLatencySamples());
}

bool MutantProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    if (out != AudioChannelSet::stereo()) return false;
    return in == AudioChannelSet::mono() || in == AudioChannelSet::stereo();
}

void MutantProcessor::timerCallback()
{
    if (apvts.getRawParameterValue (IDs::tuned)->load() < 0.5f) return;
    const auto f = File::getSpecialLocation (File::userApplicationDataDirectory).getChildFile ("DrorAudio").getChildFile ("key.json");
    if (! f.existsAsFile()) { keyMask.store (0); return; }
    const auto v = JSON::parse (f);
    unsigned m = 0;
    if (auto* arr = v.getProperty ("notes", {}).getArray())
        for (auto& n : *arr) { const int pc = ((int) n % 12 + 12) % 12; m |= 1u << pc; }
    keyMask.store (m);
}

void MutantProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer&)
{
    ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    if (getTotalNumInputChannels() == 1) buffer.copyFrom (1, 0, buffer, 0, 0, n);

    auto g = [this] (const char* id) { return (double) apvts.getRawParameterValue (id)->load(); };
    mutant::Params q;
    q.alien = g (IDs::alien) / 100.0;
    q.variety = g (IDs::variety) / 100.0;
    q.speed = g (IDs::speed) / 100.0;
    q.mix = g (IDs::mix) / 100.0;
    q.sens = g (IDs::sens) / 100.0;
    q.phaser = g (IDs::phaser) > 0.5;
    q.random = g (IDs::random) > 0.5;
    q.tuned = g (IDs::tuned) > 0.5;
    q.autoGain = g (IDs::autoGain) > 0.5;
    q.centre = g (IDs::centre) / 100.0;
    q.depth = g (IDs::depth) / 100.0;
    q.feedback = g (IDs::feedback) / 100.0;
    q.tone = g (IDs::tone) / 100.0;
    q.stereo = g (IDs::stereo) / 100.0;
    q.shape = (int) std::lround (g (IDs::shape));
    q.division = (int) std::lround (g (IDs::division));
    q.steps = (int) std::lround (g (IDs::steps));
    q.tight = g (IDs::tight) / 100.0;
    q.bias = g (IDs::bias) / 100.0;
    q.seed = (int) std::lround (g (IDs::seed));
    q.keyMask = keyMask.load();
    q.bpm = 120.0; q.playing = false;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto b = pos->getBpm()) q.bpm = *b;
            q.playing = pos->getIsPlaying();
        }
    engine.setParams (q);
    engine.process (buffer.getWritePointer (0), buffer.getWritePointer (1), n);
}

//==============================================================================
int MutantProcessor::getNumPrograms() { int n = 0; mutant::getPresetTable (n); return n; }

const String MutantProcessor::getProgramName (int i)
{
    int n = 0; const auto* t = mutant::getPresetTable (n);
    return i >= 0 && i < n ? String (t[i].name) : String();
}

void MutantProcessor::setParam (const char* id, float plain)
{
    if (auto* prm = dynamic_cast<RangedAudioParameter*> (apvts.getParameter (id)))
    {
        prm->beginChangeGesture();
        prm->setValueNotifyingHost (prm->convertTo0to1 (plain));
        prm->endChangeGesture();
    }
}

void MutantProcessor::setCurrentProgram (int index)
{
    int n = 0; const auto* t = mutant::getPresetTable (n);
    if (index < 0 || index >= n) return;
    currentPreset = index;
    const auto& d = t[index];
    setParam (IDs::alien, d.alien);   setParam (IDs::variety, d.variety); setParam (IDs::speed, d.speed); setParam (IDs::mix, d.mix);
    setParam (IDs::phaser, (float) d.phaser); setParam (IDs::random, (float) d.random); setParam (IDs::tuned, (float) d.tuned);
    setParam (IDs::centre, d.centre); setParam (IDs::depth, d.depth); setParam (IDs::feedback, d.feedback);
    setParam (IDs::tone, d.tone);     setParam (IDs::stereo, d.stereo);
    setParam (IDs::shape, (float) d.shape); setParam (IDs::division, (float) d.division); setParam (IDs::steps, (float) d.steps);
    setParam (IDs::tight, d.tight);   setParam (IDs::bias, d.bias);     setParam (IDs::seed, (float) d.seed);
}

void MutantProcessor::getStateInformation (MemoryBlock& dest)
{
    auto state = apvts.copyState();
    state.setProperty ("preset", currentPreset, nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, dest);
}

void MutantProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto vt = ValueTree::fromXml (*xml);
            currentPreset = vt.getProperty ("preset", 0);
            apvts.replaceState (vt);
        }
}

AudioProcessorEditor* MutantProcessor::createEditor() { return new MutantEditor (*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new MutantProcessor(); }
