#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace juce;

ThiefProcessor::ThiefProcessor()
    : AudioProcessor (BusesProperties()
                        .withInput  ("Input",  AudioChannelSet::stereo(), true)
                        .withOutput ("Output", AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "Thief", createLayout())
{
    engine.setOptions (0.55, 1, false);

    // every analysed hop adds its notes to the beat it belongs to
    engine.onHop = [this] (const snitch::Engine::HopInfo& h)
    {
        drainAnchors();
        const double p = ppqAt (h.endIdx - (size_t) (snitch::kN / 2));              // the middle of the 0.74 s window
        if (p >= 0.0) timeline.addHop (p, h.chroma, h.bassPc, h.bassW);
    };
    engine.onFrame = [this] (const float* frame, size_t endIdx, double tune)
    {
        drainAnchors();
        tracker.process (frame, endIdx, tune);
    };
    tracker.onBeat = [this] (size_t idx) { double bpm = 120.0; const double p = ppqAt (idx, &bpm); if (p >= 0.0) timeline.heartbeat (p, bpm); };
    tracker.onNote = [this] (size_t s, size_t e, int midi, int vel)
    {
        const double ps = ppqAt (s), pe = ppqAt (e);
        if (ps >= 0.0 && pe >= 0.0) timeline.addNote (ps, pe, midi, vel);
    };

    running = true;
    thread = std::thread ([this] { worker(); });
}

ThiefProcessor::~ThiefProcessor()
{
    running = false;
    if (thread.joinable()) thread.join();
}

AudioProcessorValueTreeState::ParameterLayout ThiefProcessor::createLayout()
{
    std::vector<std::unique_ptr<RangedAudioParameter>> p;
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { IDs::level, 1 }, "Level", StringArray { "Simple", "Jazzy", "Full" }, 0));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { IDs::grid, 1 }, "Chord Grid", StringArray { "Bar", "Half bar" }, 0));
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { IDs::keyLock, 1 }, "Key Lock", true));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { IDs::voicing, 1 }, "Voicing", StringArray { "Block", "Open" }, 0));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { IDs::noteGrid, 1 }, "Note Grid", StringArray { "1/16", "1/8" }, 0));
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { IDs::listen, 1 }, "Listen", true));
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { IDs::follow, 1 }, "Follow", true));
    return { p.begin(), p.end() };
}

void ThiefProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    {
        std::lock_guard<std::mutex> g (engineLock);
        engine.prepare (sampleRate); tracker.reset();
        localAnchors.clear(); ar = aw.load();
    }
    hostRate = sampleRate;
    mono.assign ((size_t) jmax (samplesPerBlock, 4096), 0.0f);
}

bool ThiefProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
    if (in != out) return false;
    return in == AudioChannelSet::mono() || in == AudioChannelSet::stereo();
}

void ThiefProcessor::drainAnchors()
{
    const size_t w = aw.load (std::memory_order_acquire);
    if (w - ar > aring.size()) ar = w - aring.size() / 2;
    while (ar < w) { localAnchors.push_back (aring[ar % aring.size()]); ++ar; }
    if (localAnchors.size() > 600) localAnchors.erase (localAnchors.begin(), localAnchors.begin() + (long) (localAnchors.size() - 400));
}

double ThiefProcessor::ppqAt (size_t idx, double* bpmOut) const
{
    if (localAnchors.empty()) return -1.0;
    const Anchor* a = &localAnchors.front();
    for (size_t i = localAnchors.size(); i-- > 0;) if (localAnchors[i].idx <= idx) { a = &localAnchors[i]; break; }
    if (bpmOut != nullptr) *bpmOut = a->ppqPerRs * snitch::kRate * 60.0;
    return a->ppq + ((double) idx - (double) a->idx) * a->ppqPerRs;
}

void ThiefProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer& midi)
{
    ScopedNoDenormals noDenormals;
    midi.clear();
    const int n = buffer.getNumSamples(), chans = buffer.getNumChannels();
    const bool listen = getParam (IDs::listen) > 0.5f;

    // where are we in the song?
    bool isPlaying = false, haveHostPpq = false; double ppq = 0.0, bpm = 120.0;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            isPlaying = pos->getIsPlaying();
            if (auto b = pos->getBpm()) bpm = *b;
            if (auto q = pos->getPpqPosition()) { ppq = *q; haveHostPpq = true; }
            if (auto ts = pos->getTimeSignature()) beatsPerBar.store (jlimit (1, 16, ts->numerator * 4 / jmax (1, ts->denominator)));
        }
    if (! haveHostPpq) { isPlaying = listen; ppq = internalPpq; if (listen) internalPpq += (double) n / hostRate * 120.0 / 60.0; bpm = 120.0; }
    internalClock.store (! haveHostPpq);
    playing.store (isPlaying && listen); playPpq.store (ppq);

    if (listen && isPlaying && chans > 0)
    {
        if ((int) mono.size() < n) mono.resize ((size_t) n);
        const float* l = buffer.getReadPointer (0); const float* r = chans > 1 ? buffer.getReadPointer (1) : l;
        for (int i = 0; i < n; ++i) mono[(size_t) i] = 0.5f * (l[i] + r[i]);
        const size_t w = aw.load (std::memory_order_relaxed);
        aring[w % aring.size()] = { engine.writeIndex(), ppq, std::max (bpm, 1.0) / 60.0 / snitch::kRate };
        aw.store (w + 1, std::memory_order_release);
        engine.feed (mono.data(), n);
    }
}

void ThiefProcessor::worker()
{
    while (running)
    {
        bool did = false;
        { std::lock_guard<std::mutex> g (engineLock); did = engine.pump(); }
        if (! did) std::this_thread::sleep_for (std::chrono::milliseconds (25));
    }
}

void ThiefProcessor::clearAll()
{
    std::lock_guard<std::mutex> g (engineLock);
    timeline.clear(); tracker.reset(); internalPpq = 0.0;
}

void ThiefProcessor::setParam (const char* id, float plain)
{
    if (auto* prm = dynamic_cast<RangedAudioParameter*> (apvts.getParameter (id)))
    {
        prm->beginChangeGesture();
        prm->setValueNotifyingHost (prm->convertTo0to1 (plain));
        prm->endChangeGesture();
    }
}

//==============================================================================
File ThiefProcessor::exportMidi (int what)
{
    const int bpb = beatsPerBar.load(), cb = cellBeats(), level = (int) getParam (IDs::level);
    const bool lockKey = getParam (IDs::keyLock) > 0.5f, open = getParam (IDs::voicing) > 0.5f;
    const int step = getParam (IDs::noteGrid) > 0.5f ? 2 : 1;
    const unsigned mask = lockKey ? keyMask() : 0u;
    int nT; const auto* types = thief::chordTypes (nT);

    const int beats = timeline.usedBeats(), steps = timeline.usedSteps();
    auto chords = timeline.chordsRange (0, beats, cb, level, lockKey, mask, engine.root.load());
    int firstBeat = -1, lastBeat = 0;
    for (auto& c : chords) if (c.has) { if (firstBeat < 0) firstBeat = c.startBeat; lastBeat = c.startBeat + c.lenBeats; }
    auto notes = timeline.notesRange (0, steps, lockKey, mask, step);
    const bool doChords = (what == 0 || what == 2) && firstBeat >= 0, doMel = (what == 1 || what == 2) && ! notes.empty();
    if (! doChords && ! doMel) return {};

    double first = 1.0e9, last = 0.0;
    if (doChords) { first = std::min (first, (double) firstBeat); last = std::max (last, (double) lastBeat); }
    if (doMel) { first = std::min (first, notes.front().startStep / 4.0); last = std::max (last, (notes.back().startStep + notes.back().lenSteps) / 4.0); }
    const double origin = std::floor (first / bpb) * bpb;                  // the file starts on the bar where the music starts
    const int tpq = 480;
    auto tick = [&] (double beat) { return (int) std::lround ((beat - origin) * tpq); };

    MidiFile mf; mf.setTicksPerQuarterNote (tpq);
    if (doChords)
    {
        MidiMessageSequence seq; seq.addEvent (MidiMessage::textMetaEvent (3, "THIEF chords"));
        for (size_t i = 0; i < chords.size(); ++i)
        {
            auto& c = chords[i]; if (! c.has) continue;
            int len = c.lenBeats;                                          // the same chord in the next bars is one long chord
            while (i + 1 < chords.size() && chords[i + 1].has && chords[i + 1].alt[0].root == c.alt[0].root && chords[i + 1].alt[0].type == c.alt[0].type) { len += chords[i + 1].lenBeats; ++i; }
            const auto& t = types[c.alt[0].type]; const int root = c.alt[0].root;
            std::vector<int> ns;
            if (! open) { for (int k = 0; k < t.n; ++k) ns.push_back (48 + root + t.iv[k]); }
            else { ns.push_back (36 + root); for (int k = 1; k < t.n; ++k) ns.push_back (60 + root + t.iv[k]); }
            for (int m : ns) { seq.addEvent (MidiMessage::noteOn (1, m, (uint8) 90), tick (c.startBeat)); seq.addEvent (MidiMessage::noteOff (1, m), tick (c.startBeat + len) - 6); }
        }
        seq.updateMatchedPairs(); mf.addTrack (seq);
    }
    if (doMel)
    {
        MidiMessageSequence seq; seq.addEvent (MidiMessage::textMetaEvent (3, "THIEF melody"));
        for (auto& nt : notes)
        {
            seq.addEvent (MidiMessage::noteOn (what == 2 ? 2 : 1, nt.midi, (uint8) nt.vel), tick (nt.startStep / 4.0));
            seq.addEvent (MidiMessage::noteOff (what == 2 ? 2 : 1, nt.midi), tick ((nt.startStep + nt.lenSteps) / 4.0) - 4);
        }
        seq.updateMatchedPairs(); mf.addTrack (seq);
    }
    auto dir = File::getSpecialLocation (File::tempDirectory).getChildFile ("THIEF");
    dir.createDirectory();
    auto f = dir.getChildFile (what == 0 ? "THIEF chords.mid" : (what == 1 ? "THIEF melody.mid" : "THIEF chords + melody.mid"));
    f.deleteFile();
    FileOutputStream os (f);
    if (os.openedOk()) mf.writeTo (os);
    return f;
}

//==============================================================================
void ThiefProcessor::getStateInformation (MemoryBlock& dest)
{
    auto st = apvts.copyState();
    timeline.beatsPerBar = beatsPerBar.load();
    auto data = timeline.serialise();
    MemoryBlock mb (data.data(), data.size());
    st.setProperty ("timeline", mb.toBase64Encoding(), nullptr);
    if (auto xml = st.createXml()) copyXmlToBinary (*xml, dest);
}

void ThiefProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto st = ValueTree::fromXml (*xml);
            const String tl = st.getProperty ("timeline").toString();
            st.removeProperty ("timeline", nullptr);
            apvts.replaceState (st);
            MemoryBlock mb;
            if (tl.isNotEmpty() && mb.fromBase64Encoding (tl))
            {
                timeline.deserialise (static_cast<const uint8_t*> (mb.getData()), mb.getSize());
                beatsPerBar.store (timeline.beatsPerBar);
            }
        }
}

AudioProcessorEditor* ThiefProcessor::createEditor() { return new ThiefEditor (*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new ThiefProcessor(); }
