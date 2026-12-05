#include "Serializer.h"
#include <cstring>

namespace orbit
{
namespace
{
constexpr uint32_t kMagic = 0x4F524254; // 'ORBT'
constexpr uint32_t kVersion = 1;

struct W
{
    std::vector<uint8_t> d;
    void u8 (uint32_t v)  { d.push_back ((uint8_t) v); }
    void i8 (int v)       { d.push_back ((uint8_t) (int8_t) v); }
    void u16 (uint32_t v) { u8 (v & 0xFF); u8 ((v >> 8) & 0xFF); }
    void i16 (int v)      { u16 ((uint16_t) (int16_t) v); }
    void u32 (uint32_t v) { u16 (v & 0xFFFF); u16 (v >> 16); }
    void i32 (int v)      { u32 ((uint32_t) v); }
    void b (bool v)       { u8 (v ? 1 : 0); }
    void str (const char* s, int maxLen)
    {
        int n = (int) strnlen (s, (size_t) maxLen);
        u8 ((uint32_t) n);
        for (int i = 0; i < n; ++i) u8 ((uint8_t) s[i]);
    }
};

struct R
{
    const uint8_t* p; size_t n; size_t i = 0; bool ok = true;
    uint32_t u8()  { if (i >= n) { ok = false; return 0; } return p[i++]; }
    int i8()       { return (int8_t) u8(); }
    uint32_t u16() { auto a = u8(); auto b = u8(); return a | (b << 8); }
    int i16()      { return (int16_t) u16(); }
    uint32_t u32() { auto a = u16(); auto b = u16(); return a | (b << 16); }
    int i32()      { return (int) u32(); }
    bool b()       { return u8() != 0; }
    void str (char* dst, int maxLen)
    {
        int len = (int) u8();
        std::memset (dst, 0, (size_t) maxLen);
        for (int k = 0; k < len; ++k)
        {
            auto c = (char) u8();
            if (k < maxLen - 1) dst[k] = c;
        }
    }
};

template <typename T> T clampEnum (uint32_t v, T count, T fallback)
{
    return v < (uint32_t) count ? (T) v : fallback;
}

void writeSlot (W& w, const PatternSlot& s)
{
    w.u8 ((uint32_t) s.type);
    w.str (s.name, kNameLen);
    if (s.type == PatternType::P3)
    {
        const auto& p = s.p3;
        w.u8 (p.numBars); w.u8 ((uint32_t) p.direction); w.u8 ((uint32_t) p.timebase);
        w.i8 (p.loopStart); w.i8 (p.loopEnd);
        for (auto& a : p.aux) { w.u8 ((uint32_t) a.type); w.u8 (a.cc); }
        for (int b = 0; b < p.numBars && b < kMaxBars; ++b)
        {
            const auto& bar = p.bars[b];
            w.u8 (bar.lastStep); w.i8 (bar.xpose); w.u8 (bar.reps); w.b (bar.gbar);
            for (auto& st : bar.steps)
            {
                w.u8 (st.note); w.u8 (st.velo); w.i16 (st.length); w.u8 (st.delay);
                for (int a = 0; a < kNumAux; ++a) w.u8 (st.aux[a]);
                uint32_t flags = (st.gate ? 1u : 0u) | (st.tie ? 2u : 0u) | (st.skip ? 4u : 0u) | (st.x ? 8u : 0u);
                for (int a = 0; a < kNumAux; ++a) if (st.auxOn[a]) flags |= (16u << a);
                w.u16 (flags);
            }
        }
    }
    else if (s.type == PatternType::CK)
    {
        const auto& c = s.ck;
        w.u8 (c.stepsPerBar); w.u8 ((uint32_t) c.sigTimebase); w.u8 ((uint32_t) c.viewTimebase); w.i32 (c.numBars);
        w.u8 ((uint32_t) c.numRows);
        for (int i = 0; i < c.numRows; ++i) w.u8 (c.rows[i]);
        w.u16 ((uint32_t) c.numEvents);
        for (int i = 0; i < c.numEvents; ++i)
        {
            const auto& e = c.events[i];
            w.i32 (e.tick); w.i32 (e.length); w.u8 (e.note); w.u8 (e.velo); w.b (e.muted);
        }
    }
}

void readSlot (R& r, PatternSlot& s)
{
    s.clear();
    s.type = clampEnum (r.u8(), (PatternType) 3, PatternType::Empty);
    r.str (s.name, kNameLen);
    if (s.type == PatternType::P3)
    {
        auto& p = s.p3;
        p.numBars = (uint8_t) r.u8();
        if (p.numBars < 1 || p.numBars > kMaxBars) { p.numBars = 1; r.ok = false; }
        p.direction = clampEnum (r.u8(), Direction::Count, Direction::Forward);
        p.timebase = clampEnum (r.u8(), Timebase::Count, Timebase::T16);
        p.loopStart = (int8_t) r.i8(); p.loopEnd = (int8_t) r.i8();
        for (auto& a : p.aux) { a.type = clampEnum (r.u8(), AuxType::Count, AuxType::Off); a.cc = (uint8_t) (r.u8() & 0x7F); }
        for (int b = 0; b < p.numBars; ++b)
        {
            auto& bar = p.bars[b];
            bar.lastStep = (uint8_t) r.u8(); bar.xpose = (int8_t) r.i8(); bar.reps = (uint8_t) r.u8(); bar.gbar = r.b();
            if (bar.lastStep < 1 || bar.lastStep > 16) bar.lastStep = 16;
            for (auto& st : bar.steps)
            {
                st.note = (uint8_t) (r.u8() & 0x7F); st.velo = (uint8_t) (r.u8() & 0x7F); st.length = (int16_t) r.i16(); st.delay = (uint8_t) r.u8();
                for (int a = 0; a < kNumAux; ++a) st.aux[a] = (uint8_t) (r.u8() & 0x7F);
                auto f = r.u16();
                st.gate = f & 1; st.tie = f & 2; st.skip = f & 4; st.x = f & 8;
                for (int a = 0; a < kNumAux; ++a) st.auxOn[a] = (f >> (4 + a)) & 1;
            }
        }
    }
    else if (s.type == PatternType::CK)
    {
        auto& c = s.ck;
        c.stepsPerBar = (uint8_t) r.u8();
        if (c.stepsPerBar < 1 || c.stepsPerBar > 16) c.stepsPerBar = 16;
        c.sigTimebase = clampEnum (r.u8(), Timebase::Count, Timebase::T16);
        c.viewTimebase = clampEnum (r.u8(), Timebase::Count, Timebase::T16);
        c.numBars = r.i32();
        if (c.numBars < 0 || c.numBars > 999) c.numBars = 1;
        int nr = (int) r.u8();
        c.numRows = 0;
        for (int i = 0; i < nr; ++i) { auto v = (uint8_t) (r.u8() & 0x7F); if (c.numRows < kMaxCkRows) c.rows[c.numRows++] = v; }
        int ne = (int) r.u16();
        c.numEvents = 0;
        for (int i = 0; i < ne; ++i)
        {
            CkEvent e;
            e.tick = r.i32(); e.length = r.i32(); e.note = (uint8_t) (r.u8() & 0x7F); e.velo = (uint8_t) (r.u8() & 0x7F); e.muted = r.b();
            if (c.numEvents < kMaxCkEvents) c.events[c.numEvents++] = e;
        }
    }
}
} // namespace

std::vector<uint8_t> serializeSong (const Song& song)
{
    W w;
    w.u32 (kMagic); w.u32 (kVersion);
    w.str (song.name, kNameLen);
    w.u8 ((uint32_t) song.swing); w.b (song.soloMode);
    w.u8 ((uint32_t) song.work.gbar); w.i8 (song.work.xpose); w.u8 ((uint32_t) song.work.ftsRoot); w.u8 ((uint32_t) song.work.ftsScale); w.b (song.work.ftsPost);
    w.i8 (song.currentScene);

    for (auto& in : song.instruments)
    {
        w.b (in.used);
        if (! in.used) continue;
        w.str (in.name, kNameLen); w.str (in.port, 64); w.u8 (in.channel);
        w.b (in.noXpose); w.b (in.noFts); w.i8 (in.defaultNote); w.u8 ((uint32_t) in.defaultType);
    }

    for (auto& sc : song.scenes)
    {
        w.b (sc.used);
        if (! sc.used) continue;
        w.str (sc.name, kNameLen);
        for (int t = 0; t < kNumTracks; ++t) { w.i8 (sc.pattern[t]); w.b (sc.active[t]); }
    }

    for (auto& tr : song.tracks)
    {
        w.i8 (tr.instrument); w.i8 (tr.pattern); w.b (tr.active); w.b (tr.solo);
        for (auto& s : tr.patterns) writeSlot (w, s);
    }
    return w.d;
}

bool deserializeSong (const uint8_t* data, size_t size, Song& out)
{
    R r { data, size };
    if (r.u32() != kMagic) return false;
    auto ver = r.u32();
    if (ver < 1 || ver > kVersion) return false;

    auto* s = new Song(); // large object; avoid stack
    r.str (s->name, kNameLen);
    s->swing = (int) r.u8() % 17; s->soloMode = r.b();
    s->work.gbar = (int) r.u8(); if (s->work.gbar < 1 || s->work.gbar > 64) s->work.gbar = 16;
    s->work.xpose = r.i8(); s->work.ftsRoot = (int) r.u8() % 12; s->work.ftsScale = (int) r.u8(); s->work.ftsPost = r.b();
    s->currentScene = r.i8();

    for (auto& in : s->instruments)
    {
        in = Instrument();
        in.used = r.b();
        if (! in.used) continue;
        r.str (in.name, kNameLen); r.str (in.port, 64); in.channel = (uint8_t) r.u8();
        if (in.channel < 1 || in.channel > 16) in.channel = 1;
        in.noXpose = r.b(); in.noFts = r.b(); in.defaultNote = r.i8();
        in.defaultType = clampEnum (r.u8(), (PatternType) 3, PatternType::P3);
    }

    for (auto& sc : s->scenes)
    {
        sc = Scene();
        sc.used = r.b();
        if (! sc.used) continue;
        r.str (sc.name, kNameLen);
        for (int t = 0; t < kNumTracks; ++t) { sc.pattern[t] = (int8_t) r.i8(); sc.active[t] = r.b(); }
    }

    for (auto& tr : s->tracks)
    {
        tr.instrument = r.i8(); tr.pattern = r.i8(); tr.active = r.b(); tr.solo = r.b();
        if (tr.instrument >= kMaxInstruments) tr.instrument = -1;
        if (tr.pattern >= kPatternsPerTrack) tr.pattern = -1;
        for (auto& sl : tr.patterns) readSlot (r, sl);
    }

    bool ok = r.ok;
    if (ok) out = *s;
    delete s;
    return ok;
}

std::vector<uint8_t> serializePattern (const PatternSlot& slot)
{
    W w;
    w.u32 (kMagic + 1); w.u32 (kVersion);
    writeSlot (w, slot);
    return w.d;
}

bool deserializePattern (const uint8_t* data, size_t size, PatternSlot& out)
{
    R r { data, size };
    if (r.u32() != kMagic + 1) return false;
    if (r.u32() > kVersion) return false;
    auto* s = new PatternSlot();
    readSlot (r, *s);
    bool ok = r.ok;
    if (ok) out = *s;
    delete s;
    return ok;
}
} // namespace orbit
