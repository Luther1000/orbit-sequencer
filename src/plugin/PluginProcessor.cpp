#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Serializer.h"

using namespace orbit;

OrbitProcessor::OrbitProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    songPtr = std::make_unique<Song>();
    makeDemoSong (*songPtr);
    for (auto& s : instPortSlot) s.store (-2);
    updateInstrumentPorts();
}

OrbitProcessor::~OrbitProcessor() { cancelPendingUpdate(); }

void OrbitProcessor::makeDemoSong (Song& s)
{
    copyName (s.name, "first song");
    int synth = s.addInstrument ("Synth 1", 1);
    int drums = s.addInstrument ("Drums", 10);
    s.instruments[drums].noXpose = true;
    s.instruments[drums].noFts = true;
    s.instruments[drums].defaultType = PatternType::CK;
    s.addInstrument ("Synth 2", 2);

    auto& t1 = s.tracks[0];
    t1.instrument = synth;
    t1.pattern = 0;
    auto& p = t1.patterns[0];
    p.type = PatternType::P3;
    copyName (p.name, "bassline");
    p.p3.setDefaultNote (48);
    const int notes[16] = { 48, 48, 60, 48, 51, 48, 55, 48, 48, 60, 48, 58, 48, 55, 51, 53 };
    for (int i = 0; i < 16; ++i)
    {
        auto& st = p.p3.bars[0].steps[i];
        st.note = (uint8_t) notes[i];
        st.gate = (i % 2 == 0) || i == 7 || i == 13;
        st.velo = (uint8_t) (i % 4 == 0 ? 120 : 90);
    }

    auto& t2 = s.tracks[1];
    t2.instrument = drums;
    t2.pattern = 0;
    auto& d = t2.patterns[0];
    d.type = PatternType::CK;
    copyName (d.name, "beat");
    d.ck.addRow (36); d.ck.addRow (38); d.ck.addRow (42);
    for (int i = 0; i < 16; ++i)
    {
        if (i % 4 == 0) d.ck.addEvent ({ i * 48, 24, 36, 120, false });
        if (i % 8 == 4) d.ck.addEvent ({ i * 48, 24, 38, 110, false });
        if (i % 2 == 0) d.ck.addEvent ({ i * 48, 12, 42, (uint8_t) (i % 4 == 2 ? 100 : 70), false });
    }

    t2.active = true;
    for (int i = 2; i < kNumTracks; ++i)
        s.tracks[i].instrument = -1;
}

void OrbitProcessor::edit (const std::function<void (Song&)>& fn)
{
    const juce::SpinLock::ScopedLockType sl (songLock);
    fn (*songPtr);
}

bool OrbitProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

void OrbitProcessor::prepareToPlay (double sampleRate, int)
{
    sr = sampleRate;
    eng.prepare (sampleRate);
}

//==============================================================================
struct OrbitProcessor::Sink : MidiSink
{
    OrbitProcessor& p;
    juce::MidiBuffer& host;
    double blockStartMs;
    double sampleRate;

    Sink (OrbitProcessor& proc, juce::MidiBuffer& h, double ms, double rate) : p (proc), host (h), blockStartMs (ms), sampleRate (rate) {}

    void midi (int offset, int inst, uint8_t b0, uint8_t b1, uint8_t b2, int len) override
    {
        if (inst < 0 || inst >= kMaxInstruments) return;
        const int slot = p.instPortSlot[inst].load (std::memory_order_relaxed);
        if (slot == -2)
        {
            if (len == 3) host.addEvent (juce::MidiMessage (b0, b1, b2), offset);
            else if (len == 2) host.addEvent (juce::MidiMessage (b0, b1), offset);
            else host.addEvent (juce::MidiMessage (b0), offset);
        }
        else if (slot >= 0)
        {
            const double t = blockStartMs + p.directLatencyMs.load() + offset * 1000.0 / sampleRate;
            p.pool->push (slot, t, b0, b1, b2, len);
        }
    }
};

void OrbitProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();
    midi.clear(); // incoming MIDI is not passed through

    const int n = buffer.getNumSamples();
    Transport tp;
    bool gotHost = false;

    if (auto* ph = getPlayHead())
    {
        if (auto pos = ph->getPosition())
        {
            if (auto bpm = pos->getBpm()) tp.bpm = *bpm;
            if (auto ppq = pos->getPpqPosition())
            {
                tp.ppqPosition = *ppq;
                tp.playing = pos->getIsPlaying();
                gotHost = true;
            }
        }
    }

    if (! gotHost || wrapperType == wrapperType_Standalone)
    {
        // internal clock
        const bool play = internalPlay.load();
        if (play && ! lastInternalPlay) internalPpq = 0.0;
        lastInternalPlay = play;
        tp.bpm = internalBpm.load();
        tp.playing = play;
        tp.ppqPosition = internalPpq;
        if (play) internalPpq += n / sr * tp.bpm / 60.0;
        gotHost = false;
    }
    hostHasTransport.store (gotHost);
    displayBpm.store (tp.bpm);

    const double nowMs = juce::Time::getMillisecondCounterHiRes();
    Sink sink (*this, midi, nowMs, sr);

    {
        const juce::SpinLock::ScopedLockType sl (songLock);
        eng.process (*songPtr, tp, n, sink);
    }

    // audition requests + their note-offs
    for (int i = 0; i < numAuditionOffs;)
    {
        auto& o = auditionOffs[i];
        o.samplesLeft -= n;
        if (o.samplesLeft <= 0)
        {
            sink.midi (0, o.inst, (uint8_t) (0x80 | o.chan), o.note, 0, 3);
            auditionOffs[i] = auditionOffs[--numAuditionOffs];
        }
        else ++i;
    }
    int s1, n1, s2, n2;
    auditionFifo.prepareToRead (auditionFifo.getNumReady(), s1, n1, s2, n2);
    auto handle = [&] (const AuditionReq& r) {
        if (r.inst < 0 || r.inst >= kMaxInstruments || ! songPtr->instruments[r.inst].used) return;
        auto chan = (uint8_t) (juce::jlimit (1, 16, (int) songPtr->instruments[r.inst].channel) - 1);
        sink.midi (0, r.inst, (uint8_t) (0x90 | chan), (uint8_t) r.note, (uint8_t) r.velo, 3);
        if (numAuditionOffs < 16)
            auditionOffs[numAuditionOffs++] = { r.inst, chan, (uint8_t) r.note, (int) (sr * 0.3) };
    };
    for (int i = 0; i < n1; ++i) handle (auditionBuf[s1 + i]);
    for (int i = 0; i < n2; ++i) handle (auditionBuf[s2 + i]);
    auditionFifo.finishedRead (n1 + n2);
}

void OrbitProcessor::audition (int instrument, int note, int velocity)
{
    int s1, n1, s2, n2;
    auditionFifo.prepareToWrite (1, s1, n1, s2, n2);
    if (n1 + n2 < 1) return;
    auditionBuf[n1 > 0 ? s1 : s2] = { instrument, juce::jlimit (0, 127, note), juce::jlimit (1, 127, velocity) };
    auditionFifo.finishedWrite (1);
}

//==============================================================================
void OrbitProcessor::updateInstrumentPorts()
{
    for (int i = 0; i < kMaxInstruments; ++i)
    {
        const auto& in = songPtr->instruments[i];
        juce::String port = juce::String::fromUTF8 (in.port);
        portErrors[i].clear();
        if (! in.used || port.isEmpty())
        {
            instPortSlot[i].store (-2);
            continue;
        }
        juce::String err;
        int slot = pool->acquire (port, err);
        instPortSlot[i].store (slot >= 0 ? slot : -1);
        portErrors[i] = err;
    }
}

juce::String OrbitProcessor::portStatus (int instrument) const
{
    if (instrument < 0 || instrument >= kMaxInstruments) return {};
    auto s = instPortSlot[instrument].load();
    if (s == -2) return "to Ableton";
    if (s >= 0) return "direct: ok";
    return "direct: " + portErrors[instrument];
}

//==============================================================================
void OrbitProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    std::vector<uint8_t> data;
    {
        const juce::SpinLock::ScopedLockType sl (songLock);
        data = serializeSong (*songPtr);
    }
    juce::MemoryOutputStream out (destData, false);
    out.writeInt (0x4F524253); // 'ORBS'
    out.writeInt (1);
    out.writeFloat (directLatencyMs.load());
    out.writeDouble (internalBpm.load());
    out.writeInt ((int) data.size());
    out.write (data.data(), data.size());
}

void OrbitProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    juce::MemoryInputStream in (data, (size_t) sizeInBytes, false);
    if (in.readInt() != 0x4F524253) return;
    if (in.readInt() != 1) return;
    directLatencyMs.store (in.readFloat());
    internalBpm.store (in.readDouble());
    int size = in.readInt();
    if (size <= 0 || size > sizeInBytes) return;
    std::vector<uint8_t> buf ((size_t) size);
    if (in.read (buf.data(), size) != size) return;

    auto tmp = std::make_unique<Song>();
    if (! deserializeSong (buf.data(), buf.size(), *tmp)) return;
    {
        const juce::SpinLock::ScopedLockType sl (songLock);
        std::swap (songPtr, tmp);
    }
    triggerAsyncUpdate();
}

juce::AudioProcessorEditor* OrbitProcessor::createEditor()
{
    return new OrbitEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new OrbitProcessor();
}
