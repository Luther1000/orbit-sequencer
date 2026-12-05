#include "DirectMidiOut.h"

DirectMidiPool::DirectMidiPool() : juce::Thread ("Orbit direct MIDI")
{
    ring.resize ((size_t) fifo.getTotalSize());
    pending.reserve (8192);
    refreshDevices();
    startThread (juce::Thread::Priority::highest);
}

DirectMidiPool::~DirectMidiPool()
{
    stopThread (2000);
    const juce::ScopedLock sl (portLock);
    for (auto& p : ports)
    {
        if (p.out != nullptr)
            for (int ch = 1; ch <= 16; ++ch)
                p.out->sendMessageNow (juce::MidiMessage::allNotesOff (ch));
        p.out.reset();
    }
}

void DirectMidiPool::refreshDevices()
{
    auto list = juce::MidiOutput::getAvailableDevices();
    const juce::ScopedLock sl (portLock);
    devices = list;
}

juce::StringArray DirectMidiPool::deviceNames() const
{
    const juce::ScopedLock sl (portLock);
    juce::StringArray names;
    for (auto& d : devices) names.add (d.name);
    return names;
}

int DirectMidiPool::acquire (const juce::String& deviceName, juce::String& errorOut)
{
    errorOut.clear();
    if (deviceName.isEmpty()) return -1;

    const juce::ScopedLock sl (portLock);
    for (int i = 0; i < kMaxPorts; ++i)
        if (ports[i].out != nullptr && ports[i].name == deviceName)
            return i;

    juce::String id;
    for (auto& d : devices)
        if (d.name == deviceName) id = d.identifier;

    if (id.isEmpty())
    {
        errorOut = "not found";
        return -1;
    }

    for (int i = 0; i < kMaxPorts; ++i)
    {
        if (ports[i].out == nullptr)
        {
            auto out = juce::MidiOutput::openDevice (id);
            if (out == nullptr)
            {
                errorOut = "busy (in use by another app?)";
                return -1;
            }
            ports[i].name = deviceName;
            ports[i].out = std::move (out);
            return i;
        }
    }
    errorOut = "too many ports";
    return -1;
}

void DirectMidiPool::push (int slot, double timeMs, uint8_t b0, uint8_t b1, uint8_t b2, int len)
{
    const juce::SpinLock::ScopedLockType sl (pushLock);
    int s1, n1, s2, n2;
    fifo.prepareToWrite (1, s1, n1, s2, n2);
    if (n1 + n2 < 1) return;
    auto& m = ring[(size_t) (n1 > 0 ? s1 : s2)];
    m.time = timeMs; m.slot = slot; m.b[0] = b0; m.b[1] = b1; m.b[2] = b2; m.len = len;
    fifo.finishedWrite (1);
}

void DirectMidiPool::run()
{
    while (! threadShouldExit())
    {
        // drain fifo into pending list
        int s1, n1, s2, n2;
        fifo.prepareToRead (fifo.getNumReady(), s1, n1, s2, n2);
        for (int i = 0; i < n1; ++i) pending.push_back (ring[(size_t) (s1 + i)]);
        for (int i = 0; i < n2; ++i) pending.push_back (ring[(size_t) (s2 + i)]);
        fifo.finishedRead (n1 + n2);

        if (! pending.empty())
        {
            const double now = juce::Time::getMillisecondCounterHiRes();
            std::stable_sort (pending.begin(), pending.end(), [] (const Msg& a, const Msg& b) { return a.time < b.time; });
            size_t sent = 0;
            {
                const juce::ScopedLock sl (portLock);
                for (; sent < pending.size() && pending[sent].time <= now; ++sent)
                {
                    const auto& m = pending[sent];
                    if (m.slot < 0 || m.slot >= kMaxPorts || ports[m.slot].out == nullptr) continue;
                    juce::MidiMessage msg = m.len == 3 ? juce::MidiMessage (m.b[0], m.b[1], m.b[2])
                                          : m.len == 2 ? juce::MidiMessage (m.b[0], m.b[1])
                                                       : juce::MidiMessage (m.b[0]);
                    ports[m.slot].out->sendMessageNow (msg);
                }
            }
            if (sent > 0) pending.erase (pending.begin(), pending.begin() + (long) sent);
        }

        wait (1);
    }
}
