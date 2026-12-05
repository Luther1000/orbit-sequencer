// Orbit Sequencer - playback engine (no JUCE dependency, unit-testable)
#pragma once

#include "Model.h"
#include <cstdint>

namespace orbit
{
struct MidiSink
{
    virtual ~MidiSink() = default;
    // instrument = index into Song::instruments; len = 1..3 bytes
    virtual void midi (int sampleOffset, int instrument, uint8_t b0, uint8_t b1, uint8_t b2, int len) = 0;
};

struct Transport
{
    bool playing = false;
    double ppqPosition = 0.0; // quarter notes since song start, at block start
    double bpm = 120.0;
};

struct TrackStatus
{
    int bar = 0;
    int step = -1;  // step index in bar currently playing (-1 none)
    bool running = false;
};

class Engine
{
public:
    Engine();

    void prepare (double sampleRate);
    void process (Song& song, const Transport& tp, int numSamples, MidiSink& sink);

    // Release all sounding notes (sent at given sample offset) and clear scheduled events.
    void stopAll (MidiSink& sink, int sampleOffset = 0);

    // Re-start playback state at an absolute tick, simulating silently from a nearby
    // aligned point so patterns are in the right place.
    void relocate (Song& song, int64_t tick);

    // Run the engine over [t0, t1) ticks. Used by process() and by tests.
    void runTicks (Song& song, int64_t t0, int64_t t1, MidiSink* sink);

    // UI feedback (written by audio thread, read by UI; values are plain ints).
    TrackStatus status[kNumTracks];
    volatile int64_t currentTick = 0;
    volatile bool playing = false;

private:
    struct Carry { bool active = false; bool isHold = false; int inst = -1; uint8_t chan = 0; uint8_t note = 0; uint32_t id = 0; };

    struct TrackRt
    {
        bool started = false;
        int slot = -1;
        int64_t startTick = 0;
        int64_t nextStepTick = 0;
        int bar = 0, rep = 0, pos = -1, dirState = 1, passCount = 0;
        int64_t prhBarStart = 0;
        int prhIndex = 0;
        Carry carry;
        uint32_t rng = 1;
    };

    struct Sched
    {
        int64_t tick;
        uint8_t prio;  // 0 off, 1 control, 2 on
        int8_t track;
        int16_t inst;
        uint8_t b0, b1, b2, len;
        uint32_t id;
    };

    struct ActiveNote { int16_t inst; uint8_t chan, note; uint32_t id; int8_t track; };

    static constexpr int kQueueSize = 4096;
    static constexpr int kMaxActive = 256;

    void resetTrack (Song& song, int t, int64_t tick);
    void onGlobalBar (Song& song, int64_t tick);
    void tickP3 (Song& song, int t, int64_t tick);
    void tickCk (Song& song, int t, int64_t tick);
    void playP3Step (Song& song, int t, int64_t tick, const P3Pattern& p, const P3Step& step, int barXpose, int stepTicks);
    void advanceP3Bar (const P3Pattern& p, TrackRt& rt);
    int nextPos (TrackRt& rt, Direction d, int n);
    int computeNote (const Song& song, const Instrument* inst, int raw, bool xDefeat) const;
    int swingOffset (const Song& song, int64_t tick) const;
    const Instrument* instrumentFor (const Song& song, int t) const;
    int instrumentIndex (const Song& song, int t) const;

    void schedule (const Sched& s);
    uint32_t scheduleNote (int t, int inst, uint8_t chan, uint8_t note, uint8_t velo, int64_t onTick, int64_t offTick);
    void scheduleOff (int t, int inst, uint8_t chan, uint8_t note, uint32_t id, int64_t tick);
    void flush (int64_t tick, MidiSink* sink);
    void emit (MidiSink* sink, int inst, uint8_t b0, uint8_t b1, uint8_t b2, int len);

    uint32_t rand (TrackRt& rt);

    double sampleRate = 44100.0;
    TrackRt rt[kNumTracks];
    Sched queue[kQueueSize];
    int queueCount = 0;
    ActiveNote active[kMaxActive];
    int activeCount = 0;
    uint32_t nextId = 1;

    // tick -> sample mapping for the current block
    double blockStartTickF = 0.0, ticksPerSample = 0.0;
    int blockSamples = 0;
    int64_t currentEmitTick = 0;

    bool wasPlaying = false;
    double expectedTickF = 0.0;
};

} // namespace orbit
