#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_devices/juce_audio_devices.h>
#include "Model.h"
#include "Engine.h"
#include "DirectMidiOut.h"
#include <atomic>
#include <functional>

class OrbitProcessor : public juce::AudioProcessor, private juce::AsyncUpdater
{
public:
    OrbitProcessor();
    ~OrbitProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Orbit Sequencer"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    //==============================================================================
    // Song access. Reads from the UI may happen without the lock (plain data);
    // every modification must go through edit() so the audio thread never sees a half-done change.
    const orbit::Song& song() const { return *songPtr; }
    void edit (const std::function<void (orbit::Song&)>& fn);

    orbit::Engine& engine() { return eng; }

    // Instrument -> port routing (message thread)
    void updateInstrumentPorts();
    juce::String portStatus (int instrument) const;
    juce::StringArray midiDeviceNames() const { return pool->deviceNames(); }
    void refreshMidiDevices() { pool->refreshDevices(); updateInstrumentPorts(); }

    // Settings
    std::atomic<float> directLatencyMs { 0.0f };

    // Internal transport, used when the host gives no position (e.g. standalone app)
    std::atomic<bool> internalPlay { false };
    std::atomic<double> internalBpm { 120.0 };
    std::atomic<bool> hostHasTransport { false };
    std::atomic<double> displayBpm { 120.0 };

    // Audition a note from the editor (sent on the next block)
    void audition (int instrument, int note, int velocity);

private:
    struct Sink;
    void handleAsyncUpdate() override { updateInstrumentPorts(); }
    void makeDemoSong (orbit::Song& s);

    std::unique_ptr<orbit::Song> songPtr;
    juce::SpinLock songLock;
    orbit::Engine eng;
    juce::SharedResourcePointer<DirectMidiPool> pool;

    std::atomic<int> instPortSlot[orbit::kMaxInstruments]; // -2 host, -1 unavailable, >= 0 pool slot
    juce::String portErrors[orbit::kMaxInstruments];

    double sr = 44100.0;
    double internalPpq = 0.0;
    bool lastInternalPlay = false;

    struct AuditionReq { int inst, note, velo; };
    juce::AbstractFifo auditionFifo { 64 };
    AuditionReq auditionBuf[64];
    struct PendingOff { int inst; uint8_t chan, note; int samplesLeft; };
    PendingOff auditionOffs[16];
    int numAuditionOffs = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (OrbitProcessor)
};
