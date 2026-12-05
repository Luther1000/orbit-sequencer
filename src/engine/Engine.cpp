#include "Engine.h"
#include "Scales.h"
#include <algorithm>
#include <cmath>

namespace orbit
{
static inline int clampi (int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

Engine::Engine()
{
    for (int i = 0; i < kNumTracks; ++i)
        rt[i].rng = 0x9E3779B9u * (uint32_t) (i + 1);
}

void Engine::prepare (double sr)
{
    sampleRate = sr > 0 ? sr : 44100.0;
}

uint32_t Engine::rand (TrackRt& r)
{
    // xorshift32
    uint32_t x = r.rng;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    r.rng = x ? x : 1u;
    return r.rng;
}

const Instrument* Engine::instrumentFor (const Song& song, int t) const
{
    int i = song.tracks[t].instrument;
    if (i < 0 || i >= kMaxInstruments || ! song.instruments[i].used) return nullptr;
    return &song.instruments[i];
}

int Engine::instrumentIndex (const Song& song, int t) const
{
    return instrumentFor (song, t) ? song.tracks[t].instrument : -1;
}

int Engine::swingOffset (const Song& song, int64_t tick) const
{
    return (tick % (2 * kTicksPer16th) == kTicksPer16th) ? clampi (song.swing, 0, 16) : 0;
}

int Engine::computeNote (const Song& song, const Instrument* inst, int raw, bool xDefeat) const
{
    int n = raw;
    if (! xDefeat)
    {
        const auto& w = song.work;
        int sx = (inst && inst->noXpose) ? 0 : w.xpose;
        bool fts = ! (inst && inst->noFts) && w.ftsScale > 0;
        if (w.ftsPost)
        {
            if (fts) n = forceToScale (n, w.ftsRoot, w.ftsScale);
            n += sx;
        }
        else
        {
            n += sx;
            if (fts) n = forceToScale (n, w.ftsRoot, w.ftsScale);
        }
    }
    return clampi (n, 0, 127);
}

//==============================================================================
void Engine::process (Song& song, const Transport& tp, int numSamples, MidiSink& sink)
{
    playing = tp.playing;

    if (! tp.playing)
    {
        // apply queued pattern / scene changes immediately while stopped
        if (song.pendingScene >= 0 && song.pendingScene < kNumScenes && song.scenes[song.pendingScene].used)
        {
            auto& sc = song.scenes[song.pendingScene];
            for (int t = 0; t < kNumTracks; ++t)
            {
                if (sc.pattern[t] >= 0) song.tracks[t].pattern = sc.pattern[t];
                song.tracks[t].active = sc.active[t];
            }
            song.currentScene = song.pendingScene;
        }
        song.pendingScene = -1;
        for (auto& tr : song.tracks)
        {
            if (tr.pendingPattern != -2) { tr.pattern = tr.pendingPattern; tr.pendingPattern = -2; }
            tr.resyncRequest = false;
        }

        if (wasPlaying)
            stopAll (sink, 0);
        wasPlaying = false;
        for (auto& s : status) s.running = false;
        return;
    }

    const double bpm = tp.bpm > 1.0 ? tp.bpm : 120.0;
    ticksPerSample = bpm / 60.0 * kPPQN / sampleRate;
    blockStartTickF = tp.ppqPosition * kPPQN;
    blockSamples = numSamples;
    const double endTickF = blockStartTickF + numSamples * ticksPerSample;

    if (! wasPlaying || std::fabs (blockStartTickF - expectedTickF) > 2.0)
    {
        stopAll (sink, 0);
        int64_t startTick = (int64_t) std::ceil (blockStartTickF - 1e-6);
        relocate (song, std::max<int64_t> (0, startTick));
    }

    wasPlaying = true;
    expectedTickF = endTickF;

    int64_t t0 = (int64_t) std::ceil (blockStartTickF - 1e-6);
    int64_t t1 = (int64_t) std::ceil (endTickF - 1e-6);
    if (t0 < 0) t0 = 0;
    if (t1 > t0)
        runTicks (song, t0, t1, &sink);
    currentTick = t1;
}

void Engine::relocate (Song& song, int64_t tick)
{
    queueCount = 0;
    activeCount = 0;

    const int gbarTicks = clampi (song.work.gbar, 1, 64) * kTicksPer16th;
    // simulate from song start when cheap enough, otherwise from the most recent global bar
    const int64_t kMaxSim = 200000;
    int64_t from = tick <= kMaxSim ? 0 : (tick / gbarTicks) * gbarTicks;

    for (int t = 0; t < kNumTracks; ++t)
    {
        rt[t] = TrackRt();
        rt[t].rng = 0x9E3779B9u * (uint32_t) (t + 1);
        auto& tr = song.tracks[t];
        if (tr.pendingPattern != -2) { tr.pattern = tr.pendingPattern; tr.pendingPattern = -2; }
        resetTrack (song, t, from);
    }

    if (tick > from)
        runTicks (song, from, tick, nullptr);

    // discard anything scheduled during silent simulation
    queueCount = 0;
    activeCount = 0;
    for (auto& r : rt) r.carry.active = false;
}

void Engine::resetTrack (Song& song, int t, int64_t tick)
{
    auto& r = rt[t];
    auto& tr = song.tracks[t];
    auto rng = r.rng;
    auto carry = r.carry;
    r = TrackRt();
    r.rng = rng;
    r.carry = carry; // let a sounding tie finish normally
    r.slot = tr.pattern;
    r.startTick = tick;
    r.nextStepTick = tick;
    r.prhBarStart = tick;
    r.started = tr.pattern >= 0 && tr.pattern < kPatternsPerTrack
                && tr.patterns[tr.pattern].type != PatternType::Empty;
    status[t].bar = 0;
    status[t].step = -1;
    status[t].running = r.started;
}

void Engine::onGlobalBar (Song& song, int64_t tick)
{
    if (song.pendingScene >= 0 && song.pendingScene < kNumScenes)
    {
        auto& sc = song.scenes[song.pendingScene];
        if (sc.used)
        {
            for (int t = 0; t < kNumTracks; ++t)
            {
                if (sc.pattern[t] >= 0) song.tracks[t].pendingPattern = sc.pattern[t];
                song.tracks[t].active = sc.active[t];
            }
            song.currentScene = song.pendingScene;
        }
        song.pendingScene = -1;
    }

    for (int t = 0; t < kNumTracks; ++t)
    {
        auto& tr = song.tracks[t];
        auto& r = rt[t];
        if (tr.pendingPattern != -2)
        {
            tr.pattern = tr.pendingPattern;
            tr.pendingPattern = -2;
            tr.resyncRequest = false;
            resetTrack (song, t, tick);
            continue;
        }
        if (tr.resyncRequest)
        {
            tr.resyncRequest = false;
            resetTrack (song, t, tick);
            continue;
        }
        // P3 bars with global-bar sync reset to their first step on each global bar
        if (r.started && r.startTick < tick && r.slot >= 0 && tr.patterns[r.slot].type == PatternType::P3)
        {
            const auto& p = tr.patterns[r.slot].p3;
            if (r.bar < p.numBars && p.bars[r.bar].gbar)
            {
                r.passCount = 0;
                r.pos = -1;
                r.dirState = 1;
                if (++r.rep >= std::max (1, (int) p.bars[r.bar].reps))
                {
                    r.rep = 0;
                    advanceP3Bar (p, r);
                }
                r.nextStepTick = tick;
                r.prhIndex = 0;
                r.prhBarStart = tick;
            }
        }
    }
}

void Engine::runTicks (Song& song, int64_t t0, int64_t t1, MidiSink* sink)
{
    const int gbarTicks = clampi (song.work.gbar, 1, 64) * kTicksPer16th;
    for (int64_t tick = t0; tick < t1; ++tick)
    {
        currentEmitTick = tick;
        if (tick % gbarTicks == 0)
            onGlobalBar (song, tick);

        for (int t = 0; t < kNumTracks; ++t)
        {
            auto& r = rt[t];
            if (! r.started) continue;
            auto& tr = song.tracks[t];
            if (r.slot != tr.pattern)
            {
                // pattern changed outside of the queue (e.g. cleared); stop the track cleanly
                if (tr.pattern < 0) { r.started = false; status[t].running = false; continue; }
            }
            if (r.slot < 0 || r.slot >= kPatternsPerTrack) continue;
            auto type = tr.patterns[r.slot].type;
            if (type == PatternType::P3) tickP3 (song, t, tick);
            else if (type == PatternType::CK) tickCk (song, t, tick);
        }
        flush (tick, sink);
    }
}

//==============================================================================
int Engine::nextPos (TrackRt& r, Direction d, int n)
{
    if (n <= 0) return -1;
    if (r.pos < 0 || r.pos >= n)
    {
        r.dirState = 1;
        switch (d)
        {
            case Direction::ReverseB: r.dirState = -1; return n - 1;
            case Direction::Random:   return (int) (rand (r) % (uint32_t) n);
            default:                  return 0;
        }
    }
    int p = r.pos;
    switch (d)
    {
        case Direction::Forward:  return (p + 1) % n;
        case Direction::ReverseA:
        case Direction::ReverseB: return (p - 1 + n) % n;
        case Direction::Alternate:
            if (n == 1) return 0;
            p += r.dirState;
            if (p >= n) { p = n - 1; r.dirState = -1; }
            else if (p < 0) { p = 0; r.dirState = 1; }
            return p;
        case Direction::Pendulum:
            if (n == 1) return 0;
            p += r.dirState;
            if (p >= n) { r.dirState = -1; p = std::max (0, n - 2); }
            else if (p < 0) { r.dirState = 1; p = std::min (n - 1, 1); }
            return p;
        case Direction::Random:
            return (int) (rand (r) % (uint32_t) n);
        case Direction::Brownian:
        {
            auto x = rand (r) % 4u;
            if (x < 2) return (p + 1) % n;
            if (x == 2) return (p - 1 + n) % n;
            return p;
        }
        case Direction::EitherWay:
            return (rand (r) & 1u) ? (p + 1) % n : (p - 1 + n) % n;
        default: return (p + 1) % n;
    }
}

void Engine::advanceP3Bar (const P3Pattern& p, TrackRt& r)
{
    const int nb = clampi (p.numBars, 1, kMaxBars);
    const bool loopValid = p.loopStart >= 0 && p.loopEnd >= p.loopStart && p.loopEnd < nb;
    int next;
    if (loopValid && r.bar == p.loopEnd) next = p.loopStart;
    else
    {
        next = r.bar + 1;
        if (next >= nb) next = loopValid ? p.loopStart : 0;
    }
    if (next != r.bar)
    {
        r.bar = next;
        r.pos = -1;
        r.dirState = 1;
    }
    r.passCount = 0;
}

void Engine::tickP3 (Song& song, int t, int64_t tick)
{
    auto& r = rt[t];
    if (tick < r.nextStepTick) return;

    const auto& p = song.tracks[t].patterns[r.slot].p3;
    const int nb = clampi (p.numBars, 1, kMaxBars);
    if (r.bar >= nb) { r.bar = 0; r.rep = 0; r.pos = -1; r.passCount = 0; }

    const auto& bar = p.bars[r.bar];
    const int last = clampi (bar.lastStep, 1, kStepsPerBar);
    int idx[kStepsPerBar];
    int n = 0;
    for (int i = 0; i < last; ++i)
        if (! bar.steps[i].skip) idx[n++] = i;

    const bool prh = p.timebase == Timebase::Prh;
    const int divisions = n > 0 ? n : 1;
    const int stepTicks = prh ? std::max (1, kWholeNoteTicks / divisions) : timebaseTicks (p.timebase);

    int stepIdx = -1;
    if (n > 0)
    {
        r.pos = nextPos (r, p.direction, n);
        stepIdx = idx[r.pos];
    }

    status[t].bar = r.bar;
    status[t].step = stepIdx;

    if (stepIdx >= 0)
        playP3Step (song, t, tick, p, bar.steps[stepIdx], bar.xpose, stepTicks);
    else if (r.carry.active && ! r.carry.isHold)
    {
        scheduleOff (t, r.carry.inst, r.carry.chan, r.carry.note, r.carry.id, tick + 1);
        r.carry.active = false;
    }

    // bar pass accounting
    ++r.passCount;
    if (prh) ++r.prhIndex;
    if (r.passCount >= divisions)
    {
        r.passCount = 0;
        if (prh) { r.prhIndex = 0; r.prhBarStart += kWholeNoteTicks; }
        if (bar.gbar)
        {
            // keep cycling inside the bar until the global bar resets it
        }
        else if (++r.rep >= std::max (1, (int) bar.reps))
        {
            r.rep = 0;
            advanceP3Bar (p, r);
        }
    }

    if (prh)
    {
        const auto& nbar = p.bars[std::min (r.bar, nb - 1)];
        int nn = 0;
        for (int i = 0; i < clampi (nbar.lastStep, 1, 16); ++i)
            if (! nbar.steps[i].skip) ++nn;
        nn = std::max (1, nn);
        r.nextStepTick = r.prhBarStart + (int64_t) r.prhIndex * kWholeNoteTicks / nn;
        if (r.nextStepTick <= tick) r.nextStepTick = tick + 1;
    }
    else
    {
        r.nextStepTick = tick + stepTicks;
    }
}

void Engine::playP3Step (Song& song, int t, int64_t tick, const P3Pattern& p, const P3Step& step, int barXpose, int stepTicks)
{
    auto& r = rt[t];
    const Instrument* inst = instrumentFor (song, t);
    const int ii = instrumentIndex (song, t);
    const bool audible = inst != nullptr && song.trackAudible (t);
    const uint8_t chan = inst ? (uint8_t) (clampi (inst->channel, 1, 16) - 1) : 0;
    const int64_t onTick = tick + clampi (step.delay, 0, 47) + swingOffset (song, tick);

    // aux row messages
    if (audible)
    {
        for (int a = 0; a < kNumAux; ++a)
        {
            if (! step.auxOn[a]) continue;
            const auto& cfg = p.aux[a];
            const uint8_t v = (uint8_t) clampi (step.aux[a], 0, 127);
            Sched s {};
            s.tick = onTick; s.prio = 1; s.track = (int8_t) t; s.inst = (int16_t) ii; s.id = 0;
            switch (cfg.type)
            {
                case AuxType::CC:            s.b0 = (uint8_t) (0xB0 | chan); s.b1 = (uint8_t) clampi (cfg.cc, 0, 127); s.b2 = v; s.len = 3; break;
                case AuxType::PitchBend:
                {
                    int bend = v >= 64 ? 8192 + (v - 64) * 8191 / 63 : v * 8192 / 64;
                    s.b0 = (uint8_t) (0xE0 | chan); s.b1 = (uint8_t) (bend & 0x7F); s.b2 = (uint8_t) ((bend >> 7) & 0x7F); s.len = 3; break;
                }
                case AuxType::Aftertouch:    s.b0 = (uint8_t) (0xD0 | chan); s.b1 = v; s.b2 = 0; s.len = 2; break;
                case AuxType::ProgramChange: s.b0 = (uint8_t) (0xC0 | chan); s.b1 = v; s.b2 = 0; s.len = 2; break;
                default: continue;
            }
            schedule (s);
        }
    }

    const int note = computeNote (song, inst, step.note + (step.x ? 0 : barXpose), step.x);
    bool continuing = false;

    if (r.carry.active)
    {
        if (r.carry.isHold)
        {
            if (step.gate)
            {
                scheduleOff (t, r.carry.inst, r.carry.chan, r.carry.note, r.carry.id, onTick);
                r.carry.active = false;
            }
        }
        else
        {
            if (step.gate && audible && note == r.carry.note && chan == r.carry.chan && ii == r.carry.inst)
                continuing = true;
            else
                scheduleOff (t, r.carry.inst, r.carry.chan, r.carry.note, r.carry.id, tick + 1);
            if (! continuing) r.carry.active = false;
        }
    }

    if (! step.gate || ! audible)
        return;

    uint32_t id;
    if (continuing)
    {
        id = r.carry.id;
        r.carry.active = false;
    }
    else
    {
        id = scheduleNote (t, ii, chan, (uint8_t) note, (uint8_t) clampi (step.velo, 1, 127), onTick, -1);
    }

    if (step.tie || step.length == kLenHold)
    {
        r.carry.active = true;
        r.carry.isHold = ! step.tie;
        r.carry.inst = ii;
        r.carry.chan = chan;
        r.carry.note = (uint8_t) note;
        r.carry.id = id;
    }
    else
    {
        const int len = clampi (step.length, 1, kMaxLength);
        const int64_t lenTicks = std::max<int64_t> (1, (int64_t) len * stepTicks / 48);
        scheduleOff (t, ii, chan, (uint8_t) note, id, (continuing ? tick : onTick) + lenTicks);
    }
}

void Engine::tickCk (Song& song, int t, int64_t tick)
{
    auto& r = rt[t];
    const auto& ck = song.tracks[t].patterns[r.slot].ck;
    const int64_t L = ck.lengthTicks();
    const int64_t rel = tick - r.startTick;
    if (rel < 0) return;
    if (ck.numBars <= 0 && rel > (int64_t) 1 << 40) return;
    const int64_t pos = ck.numBars <= 0 ? rel : rel % L;

    const int bt = std::max (1, ck.barTicks());
    status[t].bar = (int) (pos / bt);
    status[t].step = (int) ((pos % bt) / std::max (1, timebaseTicks (ck.sigTimebase == Timebase::Prh ? Timebase::T16 : ck.sigTimebase)));

    const Instrument* inst = instrumentFor (song, t);
    if (inst == nullptr || ! song.trackAudible (t)) return;
    const int ii = song.tracks[t].instrument;
    const uint8_t chan = (uint8_t) (clampi (inst->channel, 1, 16) - 1);

    for (int i = 0; i < ck.numEvents; ++i)
    {
        const auto& e = ck.events[i];
        if (e.muted) continue;
        int64_t ep = e.tick;
        if (ck.numBars > 0) ep = ((ep % L) + L) % L;
        if (ep != pos) continue;
        const int note = computeNote (song, inst, e.note, false);
        const int64_t on = tick + ((e.tick % (2 * kTicksPer16th) == kTicksPer16th) ? swingOffset (song, tick) : 0);
        scheduleNote (t, ii, chan, (uint8_t) note, (uint8_t) clampi (e.velo, 1, 127), on, on + std::max (1, e.length));
    }
}

//==============================================================================
void Engine::schedule (const Sched& s)
{
    if (queueCount < kQueueSize)
        queue[queueCount++] = s;
}

uint32_t Engine::scheduleNote (int t, int inst, uint8_t chan, uint8_t note, uint8_t velo, int64_t onTick, int64_t offTick)
{
    uint32_t id = nextId++;
    if (nextId == 0) nextId = 1;
    Sched s {};
    s.tick = onTick; s.prio = 2; s.track = (int8_t) t; s.inst = (int16_t) inst;
    s.b0 = (uint8_t) (0x90 | chan); s.b1 = note; s.b2 = velo; s.len = 3; s.id = id;
    schedule (s);
    if (offTick >= 0)
        scheduleOff (t, inst, chan, note, id, offTick);
    return id;
}

void Engine::scheduleOff (int t, int inst, uint8_t chan, uint8_t note, uint32_t id, int64_t tick)
{
    Sched s {};
    s.tick = tick; s.prio = 0; s.track = (int8_t) t; s.inst = (int16_t) inst;
    s.b0 = (uint8_t) (0x80 | chan); s.b1 = note; s.b2 = 0; s.len = 3; s.id = id;
    schedule (s);
}

void Engine::emit (MidiSink* sink, int inst, uint8_t b0, uint8_t b1, uint8_t b2, int len)
{
    if (sink == nullptr || inst < 0) return;
    int off = 0;
    if (ticksPerSample > 0)
        off = (int) std::floor (((double) currentEmitTick - blockStartTickF) / ticksPerSample + 1e-6);
    off = clampi (off, 0, std::max (0, blockSamples - 1));
    sink->midi (off, inst, b0, b1, b2, len);
}

void Engine::flush (int64_t tick, MidiSink* sink)
{
    // gather due events
    Sched due[256];
    int nd = 0;
    for (int i = 0; i < queueCount;)
    {
        if (queue[i].tick <= tick && nd < 256)
        {
            due[nd++] = queue[i];
            queue[i] = queue[--queueCount];
        }
        else ++i;
    }
    if (nd == 0) return;
    std::sort (due, due + nd, [] (const Sched& a, const Sched& b) {
        if (a.tick != b.tick) return a.tick < b.tick;
        return a.prio < b.prio;
    });

    for (int k = 0; k < nd; ++k)
    {
        const auto& s = due[k];
        if (s.prio == 0)
        {
            // note off: only if that exact note instance is still sounding
            for (int i = 0; i < activeCount; ++i)
            {
                if (active[i].id == s.id)
                {
                    emit (sink, s.inst, s.b0, s.b1, 0, 3);
                    active[i] = active[--activeCount];
                    break;
                }
            }
        }
        else if (s.prio == 2)
        {
            const uint8_t chan = s.b0 & 0x0F;
            for (int i = 0; i < activeCount; ++i)
            {
                if (active[i].inst == s.inst && active[i].chan == chan && active[i].note == s.b1)
                {
                    emit (sink, s.inst, (uint8_t) (0x80 | chan), s.b1, 0, 3); // retrigger: release first
                    active[i] = active[--activeCount];
                    break;
                }
            }
            if (activeCount < kMaxActive)
            {
                active[activeCount++] = { s.inst, chan, s.b1, s.id, s.track };
                emit (sink, s.inst, s.b0, s.b1, s.b2, 3);
            }
        }
        else
        {
            emit (sink, s.inst, s.b0, s.b1, s.b2, s.len);
        }
    }
}

void Engine::stopAll (MidiSink& sink, int sampleOffset)
{
    for (int i = 0; i < activeCount; ++i)
        sink.midi (sampleOffset, active[i].inst, (uint8_t) (0x80 | active[i].chan), active[i].note, 0, 3);
    activeCount = 0;
    queueCount = 0;
    for (auto& r : rt) r.carry.active = false;
}

} // namespace orbit
