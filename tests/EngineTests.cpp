// Engine unit tests (plain C++, no framework)
#include "../src/engine/Engine.h"
#include "../src/engine/Serializer.h"
#include "../src/engine/Scales.h"
#include <cstdio>
#include <memory>
#include <vector>
#include <string>

using namespace orbit;

static int failures = 0, checks = 0;
#define CHECK(cond) do { ++checks; if (!(cond)) { ++failures; std::printf ("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)
#define CHECK_EQ(a, b) do { ++checks; auto _a = (a); auto _b = (b); if (!(_a == _b)) { ++failures; std::printf ("FAIL %s:%d: %s == %s (%lld vs %lld)\n", __FILE__, __LINE__, #a, #b, (long long) _a, (long long) _b); } } while (0)

struct Ev { int64_t tick; int inst; uint8_t b0, b1, b2; };

// Sink that records events with their engine tick (tests run the engine tick-by-tick)
struct RecSink : MidiSink
{
    std::vector<Ev> evs;
    int64_t* tickRef = nullptr;
    void midi (int, int inst, uint8_t b0, uint8_t b1, uint8_t b2, int) override { evs.push_back ({ *tickRef, inst, b0, b1, b2 }); }
    std::vector<Ev> ons() const { std::vector<Ev> r; for (auto& e : evs) if ((e.b0 & 0xF0) == 0x90) r.push_back (e); return r; }
    std::vector<Ev> offs() const { std::vector<Ev> r; for (auto& e : evs) if ((e.b0 & 0xF0) == 0x80) r.push_back (e); return r; }
};

struct Rig
{
    std::unique_ptr<Song> song = std::make_unique<Song>();
    Engine engine;
    RecSink sink;
    int64_t tick = 0;
    Rig() { sink.tickRef = &tick; }
    void run (int64_t t0, int64_t t1) { for (tick = t0; tick < t1; ++tick) engine.runTicks (*song, tick, tick + 1, &sink); }
    void start() { engine.relocate (*song, 0); }
};

static P3Pattern& makeP3 (Song& s, int track, int inst)
{
    auto& tr = s.tracks[track];
    tr.instrument = inst;
    tr.pattern = 0;
    tr.patterns[0].type = PatternType::P3;
    return tr.patterns[0].p3;
}

static void testForwardBasic()
{
    Rig r;
    int i = r.song->addInstrument ("synth", 3);
    auto& p = makeP3 (*r.song, 0, i);
    for (int s : { 0, 4, 8, 12 }) { p.bars[0].steps[s].gate = true; p.bars[0].steps[s].note = (uint8_t) (60 + s); }
    r.start();
    r.run (0, 768 * 2);
    auto ons = r.sink.ons();
    CHECK_EQ ((int) ons.size(), 8);
    CHECK_EQ (ons[0].tick, 0);
    CHECK_EQ (ons[1].tick, 192);
    CHECK_EQ ((int) ons[1].b1, 64);
    CHECK_EQ ((int) (ons[0].b0 & 0x0F), 2); // channel 3
    CHECK_EQ (ons[4].tick, 768);
    // default length 24/48 of a 16th step = 24 ticks
    auto offs = r.sink.offs();
    CHECK (! offs.empty());
    CHECK_EQ (offs[0].tick, 24);
}

static void testLastStepAndSkip()
{
    Rig r;
    int i = r.song->addInstrument ("synth", 1);
    auto& p = makeP3 (*r.song, 0, i);
    for (int s = 0; s < 16; ++s) { p.bars[0].steps[s].gate = true; p.bars[0].steps[s].note = (uint8_t) (40 + s); }
    p.bars[0].lastStep = 5;
    p.bars[0].steps[2].skip = true; // 4 playable steps: 0,1,3,4
    r.start();
    r.run (0, 48 * 8);
    auto ons = r.sink.ons();
    CHECK_EQ ((int) ons.size(), 8);
    int expect[] = { 40, 41, 43, 44, 40, 41, 43, 44 };
    for (int k = 0; k < 8 && k < (int) ons.size(); ++k) CHECK_EQ ((int) ons[k].b1, expect[k]);
}

static std::vector<int> stepOrder (Direction d, int count, int last = 4)
{
    Rig r;
    int i = r.song->addInstrument ("synth", 1);
    auto& p = makeP3 (*r.song, 0, i);
    p.direction = d;
    p.bars[0].lastStep = (uint8_t) last;
    for (int s = 0; s < 16; ++s) { p.bars[0].steps[s].gate = true; p.bars[0].steps[s].note = (uint8_t) s; p.bars[0].steps[s].length = 12; }
    r.start();
    r.run (0, 48 * count);
    std::vector<int> out;
    for (auto& e : r.sink.ons()) out.push_back (e.b1);
    return out;
}

static void testDirections()
{
    CHECK ((stepOrder (Direction::Forward, 6) == std::vector<int> { 0, 1, 2, 3, 0, 1 }));
    CHECK ((stepOrder (Direction::ReverseA, 6) == std::vector<int> { 0, 3, 2, 1, 0, 3 }));
    CHECK ((stepOrder (Direction::ReverseB, 6) == std::vector<int> { 3, 2, 1, 0, 3, 2 }));
    CHECK ((stepOrder (Direction::Alternate, 10) == std::vector<int> { 0, 1, 2, 3, 3, 2, 1, 0, 0, 1 }));
    CHECK ((stepOrder (Direction::Pendulum, 8) == std::vector<int> { 0, 1, 2, 3, 2, 1, 0, 1 }));
    auto rnd = stepOrder (Direction::Random, 64);
    CHECK_EQ ((int) rnd.size(), 64);
    for (int v : rnd) CHECK (v >= 0 && v < 4);
    auto br = stepOrder (Direction::Brownian, 64);
    for (size_t k = 1; k < br.size(); ++k) { int d = (br[k] - br[k - 1] + 4) % 4; CHECK (d == 0 || d == 1 || d == 3); }
    // deterministic after relocate
    CHECK (stepOrder (Direction::Random, 32) == stepOrder (Direction::Random, 32));
}

static void testTimebases()
{
    Rig r;
    int i = r.song->addInstrument ("synth", 1);
    auto& p = makeP3 (*r.song, 0, i);
    p.timebase = Timebase::T8T;
    p.bars[0].steps[0].gate = p.bars[0].steps[1].gate = true;
    r.start();
    r.run (0, 200);
    auto ons = r.sink.ons();
    CHECK (ons.size() >= 2);
    CHECK_EQ (ons[1].tick, 64);

    // Polyrhythm: 3 playable steps spread across a whole note
    Rig q;
    i = q.song->addInstrument ("synth", 1);
    auto& pp = makeP3 (*q.song, 0, i);
    pp.timebase = Timebase::Prh;
    pp.bars[0].lastStep = 3;
    for (int s = 0; s < 3; ++s) pp.bars[0].steps[s].gate = true;
    q.start();
    q.run (0, 768 * 2);
    auto o = q.sink.ons();
    CHECK_EQ ((int) o.size(), 6);
    if (o.size() >= 4) { CHECK_EQ (o[1].tick, 256); CHECK_EQ (o[2].tick, 512); CHECK_EQ (o[3].tick, 768); }
}

static void testMultiBarRepsLoopXpose()
{
    Rig r;
    int i = r.song->addInstrument ("synth", 1);
    auto& p = makeP3 (*r.song, 0, i);
    p.numBars = 3;
    for (int b = 0; b < 3; ++b) { p.bars[b].steps[0].gate = true; p.bars[b].steps[0].note = (uint8_t) (60 + b); }
    p.bars[0].reps = 2;
    p.bars[2].xpose = 12;
    p.loopStart = 1; p.loopEnd = 2;
    r.start();
    r.run (0, 768 * 7);
    std::vector<int> notes;
    for (auto& e : r.sink.ons()) notes.push_back (e.b1);
    // bar1 x2, bar2, bar3(+12), then loop bars 2-3
    CHECK ((notes == std::vector<int> { 60, 60, 61, 74, 61, 74, 61 }));
}

static void testDelayLengthTieHold()
{
    Rig r;
    int i = r.song->addInstrument ("synth", 1);
    auto& p = makeP3 (*r.song, 0, i);
    auto& s = p.bars[0].steps;
    s[0].gate = true; s[0].delay = 10; s[0].length = 48 * 2; // 2 steps
    r.start();
    r.run (0, 300);
    auto ons = r.sink.ons(); auto offs = r.sink.offs();
    CHECK_EQ (ons[0].tick, 10);
    CHECK_EQ (offs[0].tick, 10 + 96);

    // tie: step 0 tied into step 1 with a different note -> off just after step 1 start
    Rig t;
    i = t.song->addInstrument ("synth", 1);
    auto& tp = makeP3 (*t.song, 0, i);
    tp.bars[0].lastStep = 4;
    tp.bars[0].steps[0].gate = true; tp.bars[0].steps[0].tie = true; tp.bars[0].steps[0].note = 60;
    tp.bars[0].steps[1].gate = true; tp.bars[0].steps[1].note = 62; tp.bars[0].steps[1].length = 12;
    t.start();
    t.run (0, 150);
    auto tOffs = t.sink.offs();
    bool found = false;
    for (auto& e : tOffs) if (e.b1 == 60) { CHECK_EQ (e.tick, 49); found = true; }
    CHECK (found);

    // tie into the same note: legato, no retrigger
    Rig l;
    i = l.song->addInstrument ("synth", 1);
    auto& lp = makeP3 (*l.song, 0, i);
    lp.bars[0].lastStep = 4;
    lp.bars[0].steps[0].gate = true; lp.bars[0].steps[0].tie = true;
    lp.bars[0].steps[1].gate = true; lp.bars[0].steps[1].length = 24;
    l.start();
    l.run (0, 150);
    CHECK_EQ ((int) l.sink.ons().size(), 1);
    CHECK_EQ (l.sink.offs()[0].tick, 48 + 24);

    // hold: held until next active step
    Rig h;
    i = h.song->addInstrument ("synth", 1);
    auto& hp = makeP3 (*h.song, 0, i);
    hp.bars[0].steps[0].gate = true; hp.bars[0].steps[0].length = kLenHold; hp.bars[0].steps[0].note = 50;
    hp.bars[0].steps[5].gate = true; hp.bars[0].steps[5].note = 55;
    h.start();
    h.run (0, 400);
    found = false;
    for (auto& e : h.sink.offs()) if (e.b1 == 50) { CHECK_EQ (e.tick, 5 * 48); found = true; break; }
    CHECK (found);
}

static void testRetrigger()
{
    Rig r;
    int i = r.song->addInstrument ("synth", 1);
    auto& p = makeP3 (*r.song, 0, i);
    p.bars[0].steps[0].gate = true; p.bars[0].steps[0].length = 48 * 4;
    p.bars[0].steps[1].gate = true; p.bars[0].steps[1].length = 12;
    r.start();
    r.run (0, 400);
    // step 1 retriggers same note: off at 48, then on, then off at 60, no stale off later
    auto offs = r.sink.offs();
    CHECK_EQ ((int) offs.size(), 2);
    CHECK_EQ (offs[0].tick, 48);
    CHECK_EQ (offs[1].tick, 60);
}

static void testScaleXposeAndX()
{
    CHECK_EQ (forceToScale (61, 0, 1), 60);
    CHECK_EQ (forceToScale (63, 0, 1), 62);
    CHECK_EQ (forceToScale (66, 0, 1), 65);
    CHECK_EQ (forceToScale (70, 0, 1), 69);
    CHECK_EQ (forceToScale (64, 0, 1), 64);

    Rig r;
    int i = r.song->addInstrument ("synth", 1);
    auto& p = makeP3 (*r.song, 0, i);
    p.bars[0].lastStep = 2;
    p.bars[0].steps[0].gate = true; p.bars[0].steps[0].note = 61;
    p.bars[0].steps[1].gate = true; p.bars[0].steps[1].note = 61; p.bars[0].steps[1].x = true;
    r.song->work.ftsScale = 1; r.song->work.xpose = 2;
    r.start();
    r.run (0, 96);
    auto ons = r.sink.ons();
    CHECK_EQ ((int) ons[0].b1, 62); // FTS 61->60, then +2
    CHECK_EQ ((int) ons[1].b1, 61); // X flag defeats transpose and FTS

    r.song->instruments[i].noXpose = true;
    r.song->instruments[i].noFts = true;
    r.sink.evs.clear();
    r.start();
    r.run (0, 48);
    CHECK_EQ ((int) r.sink.ons()[0].b1, 61);
}

static void testSwing()
{
    Rig r;
    int i = r.song->addInstrument ("synth", 1);
    auto& p = makeP3 (*r.song, 0, i);
    p.bars[0].steps[0].gate = p.bars[0].steps[1].gate = true;
    r.song->swing = 10;
    r.start();
    r.run (0, 120);
    auto ons = r.sink.ons();
    CHECK_EQ (ons[1].tick, 58);
}

static void testAux()
{
    Rig r;
    int i = r.song->addInstrument ("synth", 2);
    auto& p = makeP3 (*r.song, 0, i);
    p.bars[0].steps[0].auxOn[0] = true; p.bars[0].steps[0].aux[0] = 99;
    p.aux[1].type = AuxType::PitchBend;
    p.bars[0].steps[1].auxOn[1] = true; p.bars[0].steps[1].aux[1] = 127;
    r.start();
    r.run (0, 96);
    CHECK_EQ ((int) r.sink.evs.size(), 2);
    CHECK_EQ ((int) r.sink.evs[0].b0, 0xB1);
    CHECK_EQ ((int) r.sink.evs[0].b1, 1);
    CHECK_EQ ((int) r.sink.evs[0].b2, 99);
    CHECK_EQ ((int) r.sink.evs[1].b0, 0xE1);
    CHECK_EQ ((int) r.sink.evs[1].b2, 127);
}

static void testMuteSolo()
{
    Rig r;
    int i = r.song->addInstrument ("synth", 1);
    auto& p0 = makeP3 (*r.song, 0, i);
    auto& p1 = makeP3 (*r.song, 1, i);
    p0.bars[0].steps[0].gate = true; p0.bars[0].steps[0].note = 10;
    p1.bars[0].steps[0].gate = true; p1.bars[0].steps[0].note = 20;
    r.song->tracks[1].active = false;
    r.start();
    r.run (0, 10);
    CHECK_EQ ((int) r.sink.ons().size(), 1);
    r.sink.evs.clear();
    r.song->tracks[1].active = true;
    r.song->soloMode = true; r.song->tracks[1].solo = true;
    r.start();
    r.run (0, 10);
    CHECK_EQ ((int) r.sink.ons().size(), 1);
    CHECK_EQ ((int) r.sink.ons()[0].b1, 20);
}

static void testPatternQueueAndScene()
{
    Rig r;
    int i = r.song->addInstrument ("synth", 1);
    auto& tr = r.song->tracks[0];
    tr.instrument = i;
    tr.pattern = 0;
    tr.patterns[0].type = PatternType::P3;
    tr.patterns[0].p3.bars[0].steps[0].gate = true; tr.patterns[0].p3.bars[0].steps[0].note = 30;
    tr.patterns[1].type = PatternType::P3;
    tr.patterns[1].p3.bars[0].steps[0].gate = true; tr.patterns[1].p3.bars[0].steps[0].note = 31;
    r.start();
    r.run (0, 100);
    tr.pendingPattern = 1; // queued mid-bar
    r.run (100, 768 * 2);
    auto ons = r.sink.ons();
    CHECK_EQ ((int) ons.size(), 2);
    CHECK_EQ ((int) ons[1].b1, 31);
    CHECK_EQ (ons[1].tick, 768);

    auto& sc = r.song->scenes[0];
    sc.used = true; sc.pattern[0] = 0;
    r.song->pendingScene = 0;
    r.run (768 * 2, 768 * 3);
    CHECK_EQ ((int) r.sink.ons().back().b1, 30);
    CHECK_EQ (r.song->currentScene, 0);
}

static void testGbar()
{
    // 3-step bar with gbar flag and global bar of 16: plays 0,1,2,0,1,2,... then resets at 16
    Rig r;
    int i = r.song->addInstrument ("synth", 1);
    auto& p = makeP3 (*r.song, 0, i);
    p.bars[0].lastStep = 3;
    p.bars[0].gbar = true;
    for (int s = 0; s < 3; ++s) { p.bars[0].steps[s].gate = true; p.bars[0].steps[s].note = (uint8_t) s; p.bars[0].steps[s].length = 12; }
    r.start();
    r.run (0, 768 + 48 * 2);
    auto ons = r.sink.ons();
    CHECK_EQ ((int) ons.size(), 18);
    CHECK_EQ ((int) ons[15].b1, 0);   // step 16 (index 15): 15 % 3 == 0
    CHECK_EQ ((int) ons[16].b1, 0);   // reset at global bar
    CHECK_EQ (ons[16].tick, 768);
}

static void testCk()
{
    Rig r;
    int i = r.song->addInstrument ("drums", 10);
    auto& tr = r.song->tracks[0];
    tr.instrument = i; tr.pattern = 0;
    auto& slot = tr.patterns[0];
    slot.type = PatternType::CK;
    auto& ck = slot.ck;
    ck.numBars = 1;
    ck.addEvent ({ 0, 20, 36, 120, false });
    ck.addEvent ({ 0, 20, 42, 80, false });   // chord: same tick
    ck.addEvent ({ 192, 20, 38, 100, false });
    ck.addEvent ({ 384, 20, 38, 100, true });  // muted
    ck.addEvent ({ -6, 10, 42, 70, false });   // negative delay -> end of loop
    CHECK_EQ (ck.numRows, 3);
    r.start();
    r.run (0, 768 * 2);
    auto ons = r.sink.ons();
    // per loop: 2 at 0, 1 at 192, 1 at 762 => 4 per loop
    CHECK_EQ ((int) ons.size(), 8);
    CHECK_EQ ((int) (ons[0].b0 & 0x0F), 9);
    bool lateFound = false;
    for (auto& e : ons) if (e.tick == 762) lateFound = true;
    CHECK (lateFound);
    CHECK_EQ ((int) r.sink.offs().size(), 7); // last off falls after the run window

    // infinite pattern plays only once
    ck.numBars = 0;
    r.sink.evs.clear();
    r.start();
    r.run (0, 768 * 3);
    CHECK_EQ ((int) r.sink.ons().size(), 3);

    // shorter bars via steps-per-bar
    ck.numBars = 1; ck.stepsPerBar = 8; // 384-tick loop
    r.sink.evs.clear();
    r.start();
    r.run (0, 768);
    int count36 = 0;
    for (auto& e : r.sink.ons()) if (e.b1 == 36) ++count36;
    CHECK_EQ (count36, 2);
}

static void testRelocateSimulation()
{
    Rig r;
    int i = r.song->addInstrument ("synth", 1);
    auto& p = makeP3 (*r.song, 0, i);
    p.numBars = 2;
    p.bars[0].steps[0].gate = true; p.bars[0].steps[0].note = 1;
    p.bars[1].steps[0].gate = true; p.bars[1].steps[0].note = 2;
    r.engine.relocate (*r.song, 768 * 3); // starting at bar 4 -> second bar of pattern
    r.run (768 * 3, 768 * 3 + 10);
    auto ons = r.sink.ons();
    CHECK_EQ ((int) ons.size(), 1);
    CHECK_EQ ((int) ons[0].b1, 2);
}

static void testProcessSampleOffsets()
{
    auto song = std::make_unique<Song>();
    int i = song->addInstrument ("synth", 1);
    auto& p = makeP3 (*song, 0, i);
    p.bars[0].steps[1].gate = true; // tick 48 = 1/16 note
    Engine e;
    e.prepare (48000.0);
    struct S : MidiSink { std::vector<int> offs; void midi (int o, int, uint8_t b0, uint8_t, uint8_t, int) override { if ((b0 & 0xF0) == 0x90) offs.push_back (o); } } sink;
    Transport tp; tp.playing = true; tp.bpm = 120.0;
    // 1/16 at 120bpm = 125 ms = 6000 samples; blocks of 512
    double ppq = 0.0;
    for (int b = 0; b < 20; ++b)
    {
        tp.ppqPosition = ppq;
        e.process (*song, tp, 512, sink);
        ppq += 512.0 / 48000.0 * 2.0;
    }
    CHECK_EQ ((int) sink.offs.size(), 1);
    if (! sink.offs.empty()) CHECK_EQ (sink.offs[0], 6000 - 11 * 512);
}

static void testSerializer()
{
    auto song = std::make_unique<Song>();
    int i = song->addInstrument ("bass", 5);
    std::strcpy (song->instruments[i].port, "USB MIDI 2");
    auto& p = makeP3 (*song, 3, i);
    p.numBars = 2; p.direction = Direction::Pendulum; p.timebase = Timebase::T16T;
    p.bars[1].steps[7].gate = true; p.bars[1].steps[7].note = 77; p.bars[1].steps[7].auxOn[2] = true; p.bars[1].steps[7].length = kLenHold;
    p.aux[2] = { AuxType::ProgramChange, 0 };
    auto& ck = song->tracks[5].patterns[2];
    ck.type = PatternType::CK;
    ck.ck.addEvent ({ 100, 30, 40, 90, true });
    song->tracks[5].pattern = 2;
    song->scenes[3].used = true; song->scenes[3].pattern[5] = 2;
    song->swing = 7; song->work.ftsScale = 4; song->work.gbar = 12;
    copyName (song->name, "my song");

    auto data = serializeSong (*song);
    auto back = std::make_unique<Song>();
    CHECK (deserializeSong (data.data(), data.size(), *back));
    CHECK (std::string (back->name) == std::string ("my song"));
    CHECK (std::string (back->instruments[i].port) == std::string ("USB MIDI 2"));
    CHECK_EQ ((int) back->instruments[i].channel, 5);
    auto& bp = back->tracks[3].patterns[0].p3;
    CHECK (back->tracks[3].patterns[0].type == PatternType::P3);
    CHECK_EQ ((int) bp.numBars, 2);
    CHECK (bp.direction == Direction::Pendulum);
    CHECK (bp.timebase == Timebase::T16T);
    CHECK (bp.bars[1].steps[7].gate);
    CHECK_EQ ((int) bp.bars[1].steps[7].note, 77);
    CHECK_EQ ((int) bp.bars[1].steps[7].length, kLenHold);
    CHECK (bp.bars[1].steps[7].auxOn[2]);
    CHECK (bp.aux[2].type == AuxType::ProgramChange);
    CHECK_EQ (back->tracks[5].patterns[2].ck.numEvents, 1);
    CHECK (back->tracks[5].patterns[2].ck.events[0].muted);
    CHECK_EQ (back->tracks[5].pattern, 2);
    CHECK (back->scenes[3].used);
    CHECK_EQ ((int) back->scenes[3].pattern[5], 2);
    CHECK_EQ (back->swing, 7);
    CHECK_EQ (back->work.gbar, 12);

    // corrupt / truncated data must be rejected without crashing
    CHECK (! deserializeSong (data.data(), data.size() / 2, *back));
    std::vector<uint8_t> junk (100, 0xAB);
    CHECK (! deserializeSong (junk.data(), junk.size(), *back));

    auto pd = serializePattern (song->tracks[3].patterns[0]);
    PatternSlot ps;
    CHECK (deserializePattern (pd.data(), pd.size(), ps));
    CHECK_EQ ((int) ps.p3.bars[1].steps[7].note, 77);
}

int main()
{
    testForwardBasic();
    testLastStepAndSkip();
    testDirections();
    testTimebases();
    testMultiBarRepsLoopXpose();
    testDelayLengthTieHold();
    testRetrigger();
    testScaleXposeAndX();
    testSwing();
    testAux();
    testMuteSolo();
    testPatternQueueAndScene();
    testGbar();
    testCk();
    testRelocateSimulation();
    testProcessSampleOffsets();
    testSerializer();
    std::printf ("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
