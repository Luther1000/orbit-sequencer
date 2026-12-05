// Direct hardware MIDI output, shared by all plugin instances in the process.
// Lets an instrument send straight to a MIDI interface port on its own channel,
// bypassing the DAW's MIDI routing (Ableton merges channels between tracks).
#pragma once

#include <juce_audio_devices/juce_audio_devices.h>
#include <atomic>
#include <vector>

class DirectMidiPool : private juce::Thread
{
public:
    DirectMidiPool();
    ~DirectMidiPool() override;

    static constexpr int kMaxPorts = 32;

    // Message thread: returns a port slot for the device name (opening it if needed), or -1 on failure.
    int acquire (const juce::String& deviceName, juce::String& errorOut);
    juce::StringArray deviceNames() const;
    void refreshDevices();

    // Audio thread (any instance): queue a message for a port slot at an absolute time
    // (juce::Time::getMillisecondCounterHiRes timescale).
    void push (int slot, double timeMs, uint8_t b0, uint8_t b1, uint8_t b2, int len);

private:
    void run() override;

    struct Msg { double time; int slot; uint8_t b[3]; int len; };
    struct Port { juce::String name; std::unique_ptr<juce::MidiOutput> out; };

    juce::SpinLock pushLock;
    juce::AbstractFifo fifo { 8192 };
    std::vector<Msg> ring;
    std::vector<Msg> pending; // sender thread only

    mutable juce::CriticalSection portLock;
    Port ports[kMaxPorts];
    juce::Array<juce::MidiDeviceInfo> devices;
};
