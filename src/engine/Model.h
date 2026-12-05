// Orbit Sequencer - data model
// An original step / event sequencer inspired by classic hardware workflow:
// tracks play patterns on instruments; P3-style step patterns and CK-style event patterns.
#pragma once

#include <cstdint>
#include <cstring>
#include <string>

namespace orbit
{
constexpr int kPPQN = 192;                 // engine resolution, ticks per quarter note
constexpr int kWholeNoteTicks = kPPQN * 4; // 768
constexpr int kTicksPer16th = kPPQN / 4;   // 48
constexpr int kNumTracks = 16;
constexpr int kPatternsPerTrack = 16;
constexpr int kMaxInstruments = 32;
constexpr int kNumScenes = 16;
constexpr int kStepsPerBar = 16;
constexpr int kMaxBars = 16;
constexpr int kMaxCkEvents = 512;
constexpr int kMaxCkRows = 32;
constexpr int kNumAux = 4;
constexpr int kNameLen = 24;
constexpr int kLenHold = -1;      // P3 length value meaning "hold until next active step"
constexpr int kMaxLength = 96 * 48; // 96 steps, in 48ths of a step

//==============================================================================
enum class Timebase : uint8_t
{
    T1, T2, T4, T8, T16, T32, T64, T2T, T4T, T8T, T16T, T32T, T64T, Prh, Count
};

inline int timebaseTicks (Timebase tb)
{
    switch (tb)
    {
        case Timebase::T1:   return 768;
        case Timebase::T2:   return 384;
        case Timebase::T4:   return 192;
        case Timebase::T8:   return 96;
        case Timebase::T16:  return 48;
        case Timebase::T32:  return 24;
        case Timebase::T64:  return 12;
        case Timebase::T2T:  return 256;
        case Timebase::T4T:  return 128;
        case Timebase::T8T:  return 64;
        case Timebase::T16T: return 32;
        case Timebase::T32T: return 16;
        case Timebase::T64T: return 8;
        case Timebase::Prh:  return 48; // nominal; real duration depends on last step
        default:             return 48;
    }
}

inline const char* timebaseName (Timebase tb)
{
    static const char* names[] = { "1", "2", "4", "8", "16", "32", "64", "2T", "4T", "8T", "16T", "32T", "64T", "Prh" };
    auto i = (int) tb;
    return (i >= 0 && i < (int) Timebase::Count) ? names[i] : "?";
}

enum class Direction : uint8_t
{
    Forward, ReverseA, ReverseB, Alternate, Pendulum, Random, Brownian, EitherWay, Count
};

inline const char* directionName (Direction d)
{
    static const char* names[] = { "forward", "reverse A", "reverse B", "alternate", "pendulum", "random", "brownian", "eitherway" };
    auto i = (int) d;
    return (i >= 0 && i < (int) Direction::Count) ? names[i] : "?";
}

enum class AuxType : uint8_t
{
    Off, CC, PitchBend, Aftertouch, ProgramChange, Count
};

inline const char* auxTypeName (AuxType t)
{
    static const char* names[] = { "off", "CC", "pitch bend", "aftertouch", "program" };
    auto i = (int) t;
    return (i >= 0 && i < (int) AuxType::Count) ? names[i] : "?";
}

struct AuxConfig
{
    AuxType type = AuxType::CC;
    uint8_t cc = 1;
};

//==============================================================================
struct P3Step
{
    uint8_t note = 60;
    uint8_t velo = 100;
    int16_t length = 24;   // in 48ths of a step, or kLenHold
    uint8_t delay = 0;     // ticks at 192 ppqn, 0..47
    uint8_t aux[kNumAux] = { 0, 0, 0, 0 };
    bool gate = false, tie = false, skip = false, x = false;
    bool auxOn[kNumAux] = { false, false, false, false };
};

struct P3Bar
{
    P3Step steps[kStepsPerBar];
    uint8_t lastStep = 16; // 1..16
    int8_t xpose = 0;      // -60..60
    uint8_t reps = 1;      // 1..99
    bool gbar = false;
};

struct P3Pattern
{
    P3Bar bars[kMaxBars];
    uint8_t numBars = 1;
    Direction direction = Direction::Forward;
    Timebase timebase = Timebase::T16;
    AuxConfig aux[kNumAux];
    int8_t loopStart = -1, loopEnd = -1; // bar loop, -1 = none

    P3Pattern()
    {
        aux[0] = { AuxType::CC, 1 };
        aux[1] = { AuxType::CC, 74 };
        aux[2] = { AuxType::CC, 71 };
        aux[3] = { AuxType::CC, 10 };
    }

    void setDefaultNote (int n)
    {
        for (auto& b : bars)
            for (auto& s : b.steps)
                s.note = (uint8_t) n;
    }
};

//==============================================================================
struct CkEvent
{
    int32_t tick = 0;     // position within pattern (ticks at 192ppqn), may include delay offset
    int32_t length = 24;  // ticks
    uint8_t note = 60;
    uint8_t velo = 100;
    bool muted = false;
};

struct CkPattern
{
    CkEvent events[kMaxCkEvents];
    int numEvents = 0;
    uint8_t rows[kMaxCkRows];
    int numRows = 0;
    uint8_t stepsPerBar = 16;            // "last step", 1..16
    Timebase sigTimebase = Timebase::T16; // signature timebase (bar duration)
    Timebase viewTimebase = Timebase::T16; // editing grid
    int numBars = 1;                     // 0 = infinite (play once)

    int barTicks() const        { return stepsPerBar * timebaseTicks (sigTimebase == Timebase::Prh ? Timebase::T16 : sigTimebase); }
    int64_t lengthTicks() const { return numBars <= 0 ? INT64_MAX : (int64_t) numBars * barTicks(); }

    int findEvent (int tick, int note) const
    {
        for (int i = 0; i < numEvents; ++i)
            if (events[i].tick == tick && events[i].note == note)
                return i;
        return -1;
    }

    // find an event whose nominal grid position (within +-half a step) matches
    int findEventNear (int gridTick, int note, int halfWindow) const
    {
        for (int i = 0; i < numEvents; ++i)
            if (events[i].note == note && events[i].tick >= gridTick - halfWindow && events[i].tick < gridTick + halfWindow)
                return i;
        return -1;
    }

    bool addEvent (const CkEvent& e)
    {
        if (numEvents >= kMaxCkEvents) return false;
        events[numEvents++] = e;
        addRow (e.note);
        return true;
    }

    void removeEvent (int idx)
    {
        if (idx < 0 || idx >= numEvents) return;
        for (int i = idx; i < numEvents - 1; ++i)
            events[i] = events[i + 1];
        --numEvents;
    }

    bool hasRow (int note) const
    {
        for (int i = 0; i < numRows; ++i)
            if (rows[i] == note) return true;
        return false;
    }

    void addRow (int note)
    {
        if (hasRow (note) || numRows >= kMaxCkRows) return;
        int pos = numRows;
        while (pos > 0 && rows[pos - 1] > note) { rows[pos] = rows[pos - 1]; --pos; }
        rows[pos] = (uint8_t) note;
        ++numRows;
    }

    void removeRow (int note)
    {
        for (int i = numEvents; --i >= 0;)
            if (events[i].note == note) removeEvent (i);
        int w = 0;
        for (int i = 0; i < numRows; ++i)
            if (rows[i] != note) rows[w++] = rows[i];
        numRows = w;
    }

    void purgeMuted()
    {
        for (int i = numEvents; --i >= 0;)
            if (events[i].muted) removeEvent (i);
    }
};

//==============================================================================
enum class PatternType : uint8_t { Empty, P3, CK };

struct PatternSlot
{
    PatternType type = PatternType::Empty;
    char name[kNameLen] = {};
    P3Pattern p3;
    CkPattern ck;

    void clear() { *this = PatternSlot(); }
};

struct Instrument
{
    bool used = false;
    char name[kNameLen] = {};
    char port[64] = {};     // "" = host (DAW) output, otherwise MIDI output device name
    uint8_t channel = 1;    // 1..16
    bool noXpose = false;
    bool noFts = false;
    int defaultNote = 60;   // -1 = scene root
    PatternType defaultType = PatternType::P3;
};

struct Track
{
    int instrument = -1;   // index into Song::instruments
    int pattern = -1;      // current pattern slot, -1 none
    int pendingPattern = -2; // queued change applied at next global bar (-2 = none)
    bool active = true;    // un-muted
    bool solo = false;
    bool resyncRequest = false; // set by editor after edits that change pattern length; applied at next global bar
    PatternSlot patterns[kPatternsPerTrack];
};

struct Scene
{
    bool used = false;
    char name[kNameLen] = {};
    int8_t pattern[kNumTracks];
    bool active[kNumTracks];
    Scene() { for (int i = 0; i < kNumTracks; ++i) { pattern[i] = -1; active[i] = true; } }
};

struct SceneValues
{
    int gbar = 16;       // global bar length in 16th steps (1..64)
    int xpose = 0;       // -24..24
    int ftsRoot = 0;     // 0 = C
    int ftsScale = 0;    // 0 = off
    bool ftsPost = true; // post: FTS applied before scene transpose (key moves with transpose)
};

struct Song
{
    char name[kNameLen] = "new song";
    Track tracks[kNumTracks];
    Instrument instruments[kMaxInstruments];
    Scene scenes[kNumScenes];
    SceneValues work;
    int swing = 0;          // 0..16
    bool soloMode = false;
    int pendingScene = -1;  // recalled at next global bar
    int currentScene = -1;  // last recalled scene, for display

    bool trackAudible (int t) const
    {
        auto& tr = tracks[t];
        if (! tr.active) return false;
        if (soloMode) return tr.solo;
        return true;
    }

    int addInstrument (const char* name, int channel)
    {
        for (int i = 0; i < kMaxInstruments; ++i)
        {
            if (! instruments[i].used)
            {
                instruments[i] = Instrument();
                instruments[i].used = true;
                std::strncpy (instruments[i].name, name, kNameLen - 1);
                instruments[i].channel = (uint8_t) channel;
                return i;
            }
        }
        return -1;
    }
};

inline void copyName (char* dst, const std::string& s)
{
    std::memset (dst, 0, kNameLen);
    std::strncpy (dst, s.c_str(), kNameLen - 1);
}

} // namespace orbit
