#include "EditorPanels.h"
#include "Scales.h"
#include "Serializer.h"

using namespace orbit;

namespace ui
{
//==============================================================================
juce::String noteName (int n)
{
    n = juce::jlimit (0, 127, n);
    return juce::String (noteNameOnly (n % 12)) + (juce::String (noteNameOnly (n % 12)).length() == 1 ? " " : "") + juce::String (n / 12);
}

juce::String lengthText (int len)
{
    if (len == kLenHold) return "hold";
    if (len < 48) return ":" + juce::String (len).paddedLeft ('0', 2);
    return juce::String (len / 48) + ":" + juce::String ((len % 48) / 12);
}

static int stepLength (int v, int d)
{
    int dir = d > 0 ? 1 : -1;
    for (int k = 0; k < std::abs (d); ++k)
    {
        if (v == kLenHold) { if (dir > 0) v = 1; continue; }
        if (dir > 0) v = v < 48 ? v + 1 : v + 12;
        else
        {
            if (v <= 1) { v = kLenHold; continue; }
            v = v <= 48 ? v - 1 : v - 12;
        }
        v = juce::jmin (v, kMaxLength);
    }
    return v;
}

void styleCombo (juce::ComboBox& c)
{
    c.setColour (juce::ComboBox::backgroundColourId, col::screen);
    c.setColour (juce::ComboBox::textColourId, col::lcd);
    c.setColour (juce::ComboBox::outlineColourId, col::screenLine);
    c.setColour (juce::ComboBox::arrowColourId, col::lcdDim);
}

void styleLabel (juce::Label& l, float size, juce::Colour c)
{
    l.setFont (juce::FontOptions (size));
    l.setColour (juce::Label::textColourId, c);
}

//==============================================================================
void StepEncoder::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    auto knobArea = b.removeFromTop (b.getWidth()).reduced (6.0f);
    auto c = knobArea.getCentre();
    float r = knobArea.getWidth() * 0.5f;

    g.setColour (juce::Colour (0xff111214));
    g.fillEllipse (knobArea.expanded (2.0f));
    juce::ColourGradient grad (juce::Colour (0xff4a4d53), c.x - r, c.y - r, juce::Colour (0xff23252a), c.x + r, c.y + r, false);
    g.setGradientFill (grad);
    g.fillEllipse (knobArea);
    // grip ridges
    g.setColour (juce::Colour (0x22ffffff));
    for (int i = 0; i < 12; ++i)
    {
        float a = angle + i * juce::MathConstants<float>::twoPi / 12.0f;
        g.drawLine (c.x + std::sin (a) * r * 0.78f, c.y - std::cos (a) * r * 0.78f, c.x + std::sin (a) * r * 0.98f, c.y - std::cos (a) * r * 0.98f, 1.0f);
    }
    g.setColour (juce::Colour (0xff2f3237));
    g.fillEllipse (knobArea.reduced (r * 0.35f));

    // LED
    auto ledR = juce::Rectangle<float> (6.0f, 6.0f).withCentre ({ b.getCentreX(), b.getY() + 4.0f });
    if (! led.isTransparent())
    {
        g.setColour (led.withAlpha (0.35f));
        g.fillEllipse (ledR.expanded (3.0f));
        g.setColour (led);
    }
    else g.setColour (juce::Colour (0xff3a3c40));
    g.fillEllipse (ledR);

    g.setColour (col::text);
    g.setFont (juce::FontOptions (12.0f));
    g.drawText (text, getLocalBounds().removeFromBottom (15), juce::Justification::centred, true);
}

void StepEncoder::mouseDown (const juce::MouseEvent& e)
{
    lastY = e.getPosition().y;
    accum = 0.0f;
    dragged = false;
}

void StepEncoder::mouseDrag (const juce::MouseEvent& e)
{
    int dy = lastY - e.getPosition().y;
    lastY = e.getPosition().y;
    accum += (float) dy / 6.0f;
    int steps = (int) accum;
    if (steps != 0)
    {
        accum -= (float) steps;
        dragged = true;
        angle += steps * 0.25f;
        if (onDelta) onDelta (steps, e.mods.isShiftDown());
        repaint();
    }
}

void StepEncoder::mouseUp (const juce::MouseEvent& e)
{
    if (! dragged && onClick) onClick (e.mods);
}

void StepEncoder::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    wheelAccum += w.deltaY * 8.0f;
    int steps = (int) wheelAccum;
    if (steps != 0)
    {
        wheelAccum -= (float) steps;
        angle += steps * 0.25f;
        if (onDelta) onDelta (steps, e.mods.isShiftDown());
        repaint();
    }
}

void StepKey::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat().reduced (3.0f);
    g.setColour (juce::Colour (0xff111214));
    g.fillRoundedRectangle (b.expanded (1.5f), 5.0f);
    juce::Colour base = state == 1 ? juce::Colour (0xffff5a46) : state == 2 ? juce::Colour (0xff8c3a30) : juce::Colour (0xffcfcfc9);
    juce::ColourGradient grad (base.brighter (0.15f), 0, b.getY(), base.darker (0.25f), 0, b.getBottom(), false);
    g.setGradientFill (grad);
    g.fillRoundedRectangle (b, 4.0f);
    if (state == 1)
    {
        g.setColour (juce::Colour (0x55ff5a46));
        g.drawRoundedRectangle (b.expanded (2.0f), 6.0f, 2.0f);
    }
    g.setColour (state == 0 ? juce::Colour (0xff3b3d42) : juce::Colours::white);
    g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
    g.drawText (caption, b, juce::Justification::centred);
}

void PanelButton::paintButton (juce::Graphics& g, bool over, bool down)
{
    auto b = getLocalBounds().toFloat().reduced (1.5f);
    g.setColour (juce::Colour (0xff111214));
    g.fillRoundedRectangle (b.expanded (1.0f), 4.0f);
    auto base = juce::Colour (0xff3a3d43);
    if (over) base = base.brighter (0.1f);
    if (down) base = base.darker (0.2f);
    g.setColour (base);
    g.fillRoundedRectangle (b, 3.5f);
    if (lit)
    {
        g.setColour (ledColour);
        g.fillRoundedRectangle (b.removeFromTop (4.0f).reduced (4.0f, 0.5f), 1.5f);
    }
    g.setColour (col::text);
    g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
    g.drawText (getButtonText(), getLocalBounds().reduced (2, 0), juce::Justification::centred, true);
}

//==============================================================================
void ValueBox::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour (col::screen.brighter (0.06f));
    g.fillRoundedRectangle (b, 3.0f);
    g.setColour (col::screenLine);
    g.drawRoundedRectangle (b.reduced (0.5f), 3.0f, 1.0f);
    auto area = getLocalBounds().reduced (4, 0);
    int v = get ? get() : 0;
    g.setFont (juce::FontOptions (10.0f));
    g.setColour (col::lcdDim);
    auto nameW = juce::GlyphArrangement::getStringWidthInt (juce::Font (juce::FontOptions (10.0f)), name) + 4;
    g.drawText (name, area.removeFromLeft (nameW), juce::Justification::centredLeft);
    g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
    g.setColour (isEnabled() ? col::lcd : col::lcdDim);
    g.drawText (format ? format (v) : juce::String (v), area, juce::Justification::centredRight, true);
}

void ValueBox::change (int d)
{
    if (! get || ! set) return;
    int v = juce::jlimit (minV, maxV, get() + d);
    if (v != get()) { set (v); repaint(); }
}

void ValueBox::mouseDown (const juce::MouseEvent& e) { lastY = e.getPosition().y; accum = 0.0f; }

void ValueBox::mouseDrag (const juce::MouseEvent& e)
{
    int dy = lastY - e.getPosition().y;
    lastY = e.getPosition().y;
    accum += (float) dy / (maxV - minV > 30 ? 3.0f : 8.0f);
    int s = (int) accum;
    if (s != 0) { accum -= (float) s; change (s * (e.mods.isShiftDown() ? 10 : 1)); }
}

void ValueBox::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    wheelAccum += w.deltaY * 8.0f;
    int s = (int) wheelAccum;
    if (s != 0) { wheelAccum -= (float) s; change (s * (e.mods.isShiftDown() ? 10 : 1)); }
}

void ValueBox::mouseDoubleClick (const juce::MouseEvent&)
{
    if (! get || ! set || maxV - minV > 128) return;
    juce::PopupMenu m;
    int cur = get();
    for (int v = minV; v <= maxV; ++v)
        m.addItem (v - minV + 1, format ? format (v) : juce::String (v), true, v == cur);
    juce::Component::SafePointer<ValueBox> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [safe] (int r) {
        if (safe != nullptr && r > 0) { safe->set (safe->minV + r - 1); safe->repaint(); }
    });
}

//==============================================================================
// Helpers shared by pages
static PatternSlot* currentSlot (OrbitProcessor& p, UiState& s)
{
    auto& tr = p.song().tracks[s.editTrack];
    if (tr.pattern < 0) return nullptr;
    return const_cast<PatternSlot*> (&tr.patterns[tr.pattern]);
}

static void createPattern (Song& s, int track, int slot, PatternType type)
{
    auto& tr = s.tracks[track];
    auto& p = tr.patterns[slot];
    p.clear();
    p.type = type;
    copyName (p.name, "P" + std::to_string (slot + 1));
    int defNote = 60;
    if (tr.instrument >= 0 && s.instruments[tr.instrument].used)
        defNote = s.instruments[tr.instrument].defaultNote >= 0 ? s.instruments[tr.instrument].defaultNote : 60 + s.work.ftsRoot;
    p.p3.setDefaultNote (defNote);
    if (type == PatternType::CK) p.ck.addRow (defNote);
}

static PatternType defaultTypeFor (const Song& s, int track)
{
    int i = s.tracks[track].instrument;
    if (i >= 0 && s.instruments[i].used && s.instruments[i].defaultType == PatternType::CK) return PatternType::CK;
    return PatternType::P3;
}

// Default mapping: encoders choose pattern per track, keys mute / solo (shift)
class TrackStepControls : public StepControls
{
public:
    TrackStepControls (OrbitProcessor& p, UiState& s) : proc (p), st (s) {}
    juce::String encoderText (int i) override
    {
        auto& tr = proc.song().tracks[i];
        int pat = tr.pendingPattern != -2 ? tr.pendingPattern : tr.pattern;
        return pat < 0 ? "--" : "P" + juce::String (pat + 1) + (tr.pendingPattern != -2 ? "*" : "");
    }
    void encoderDelta (int i, int d, bool) override
    {
        proc.edit ([&] (Song& s) {
            auto& tr = s.tracks[i];
            int cur = tr.pendingPattern != -2 ? tr.pendingPattern : tr.pattern;
            int next = juce::jlimit (-1, kPatternsPerTrack - 1, cur + (d > 0 ? 1 : -1));
            tr.pendingPattern = next;
        });
    }
    void encoderClick (int i, const juce::ModifierKeys&) override { st.editTrack = i; }
    int keyState (int i) override
    {
        auto& s = proc.song();
        auto& tr = s.tracks[i];
        bool hasPattern = tr.pattern >= 0 && tr.patterns[tr.pattern].type != PatternType::Empty;
        if (! s.trackAudible (i)) return 0;
        return hasPattern ? 1 : (tr.instrument >= 0 ? 2 : 0);
    }
    void keyPress (int i, const juce::ModifierKeys& m) override
    {
        proc.edit ([&] (Song& s) {
            if (m.isShiftDown() || s.soloMode)
            {
                if (! s.soloMode) { s.soloMode = true; s.tracks[i].solo = true; s.tracks[i].active = true; }
                else if (! s.tracks[i].active) { s.tracks[i].active = true; s.tracks[i].solo = true; }
                else s.tracks[i].solo = ! s.tracks[i].solo;
            }
            else s.tracks[i].active = ! s.tracks[i].active;
        });
    }
    juce::Colour ledColour (int i) override
    {
        if (i == st.editTrack) return col::green;
        auto& tr = proc.song().tracks[i];
        if (tr.pendingPattern != -2) return col::amber;
        return juce::Colours::transparentBlack;
    }
private:
    OrbitProcessor& proc;
    UiState& st;
};

//==============================================================================
// TRACKS page
class TracksPage : public PageBase
{
public:
    TracksPage (OrbitProcessor& p, UiState& s) : PageBase (p, s), ctl (p, s) {}

    juce::Rectangle<int> instRect (int track) const
    {
        int w = getWidth() / kNumTracks;
        return { track * w + 3, 30, w - 6, 22 };
    }

    void instrumentMenu (int track)
    {
        juce::PopupMenu m;
        int cur = song().tracks[track].instrument;
        m.addItem (1, "--- (none)", true, cur < 0);
        for (int k = 0; k < kMaxInstruments; ++k)
            if (song().instruments[k].used)
                m.addItem (k + 2, juce::String (k + 1) + "  " + juce::String::fromUTF8 (song().instruments[k].name)
                                      + "  (ch " + juce::String (song().instruments[k].channel) + ")", true, cur == k);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (localAreaToGlobal (instRect (track))), [this, track] (int r) {
            if (r <= 0) return;
            int inst = r == 1 ? -1 : r - 2;
            proc.edit ([&] (Song& s) { s.tracks[track].instrument = inst; });
        });
    }

    // StepControls
    juce::String encoderText (int i) override { return ctl.encoderText (i); }
    void encoderDelta (int i, int d, bool c) override { ctl.encoderDelta (i, d, c); }
    void encoderClick (int i, const juce::ModifierKeys& m) override { ctl.encoderClick (i, m); }
    int keyState (int i) override { return ctl.keyState (i); }
    void keyPress (int i, const juce::ModifierKeys& m) override { ctl.keyPress (i, m); }
    juce::Colour ledColour (int i) override { return ctl.ledColour (i); }

    void refresh() override { repaint(); }

    juce::Rectangle<int> slotRect (int track, int slot) const
    {
        int w = getWidth() / kNumTracks;
        int cw = (w - 8) / 2, ch = 22;
        int x0 = track * w + 4, y0 = 80;
        return { x0 + (slot % 2) * cw, y0 + (slot / 2) * ch, cw - 2, ch - 2 };
    }

    void paint (juce::Graphics& g) override
    {
        int w = getWidth() / kNumTracks;
        auto& s = song();
        for (int i = 0; i < kNumTracks; ++i)
        {
            auto& tr = s.tracks[i];
            auto strip = juce::Rectangle<int> (i * w + 1, 0, w - 2, getHeight());
            g.setColour (i == st.editTrack ? col::screenLine.brighter (0.2f) : col::screenLine.withAlpha (0.5f));
            g.drawRect (strip, i == st.editTrack ? 2 : 1);
            g.setColour (i == st.editTrack ? col::lcd : col::lcdDim);
            g.setFont (juce::FontOptions (15.0f, juce::Font::bold));
            g.drawText ("T" + juce::String (i + 1), strip.withHeight (26), juce::Justification::centred);

            // instrument name (click to change)
            auto ir = instRect (i).toFloat();
            g.setColour (col::screen.brighter (0.07f));
            g.fillRoundedRectangle (ir, 3.0f);
            g.setColour (col::screenLine);
            g.drawRoundedRectangle (ir, 3.0f, 1.0f);
            g.setColour (tr.instrument >= 0 ? col::lcd : col::lcdDim);
            g.setFont (juce::FontOptions (11.0f));
            juce::String iname = tr.instrument >= 0 && s.instruments[tr.instrument].used ? juce::String::fromUTF8 (s.instruments[tr.instrument].name) : juce::String ("no inst");
            g.drawFittedText (iname, ir.reduced (3.0f, 0.0f).toNearestInt(), juce::Justification::centred, 1, 0.7f);

            // pattern type / state
            g.setFont (juce::FontOptions (11.0f));
            juce::String typeTxt = "-";
            if (tr.pattern >= 0)
            {
                auto t = tr.patterns[tr.pattern].type;
                typeTxt = t == PatternType::P3 ? "P3" : t == PatternType::CK ? "CK" : "empty";
            }
            g.drawText (typeTxt, strip.getX(), 56, strip.getWidth(), 20, juce::Justification::centred);

            for (int sl = 0; sl < kPatternsPerTrack; ++sl)
            {
                auto r = slotRect (i, sl).toFloat();
                auto type = tr.patterns[sl].type;
                bool cur = tr.pattern == sl, pend = tr.pendingPattern == sl;
                g.setColour (type == PatternType::Empty ? col::screen.brighter (0.08f) : type == PatternType::P3 ? col::lcdDim : juce::Colour (0xff3c5f8a));
                g.fillRoundedRectangle (r, 2.0f);
                if (cur) { g.setColour (col::lcd); g.drawRoundedRectangle (r.expanded (1.0f), 2.0f, 2.0f); }
                if (pend && (juce::Time::getMillisecondCounter() / 250) % 2) { g.setColour (col::amber); g.drawRoundedRectangle (r.expanded (1.0f), 2.0f, 2.0f); }
                g.setColour (col::text.withAlpha (type == PatternType::Empty ? 0.25f : 0.9f));
                g.setFont (juce::FontOptions (11.0f));
                g.drawText ("P" + juce::String (sl + 1), r, juce::Justification::centred);
            }

            // status: mute / solo / playing position
            int y = slotRect (i, 15).getBottom() + 10;
            bool audible = s.trackAudible (i);
            g.setColour (audible ? col::green : col::red.withAlpha (0.7f));
            g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
            g.drawText (audible ? "PLAY" : (tr.active ? "SOLO-" : "MUTE"), strip.getX(), y, strip.getWidth(), 16, juce::Justification::centred);
            if (tr.solo) { g.setColour (col::amber); g.drawText ("SOLO", strip.getX(), y + 16, strip.getWidth(), 16, juce::Justification::centred); }
            auto& stt = proc.engine().status[i];
            if (stt.running && proc.engine().playing)
            {
                g.setColour (col::lcd);
                g.setFont (juce::FontOptions (11.0f));
                g.drawText ("b" + juce::String (stt.bar + 1) + " s" + juce::String (stt.step + 1), strip.getX(), y + 32, strip.getWidth(), 16, juce::Justification::centred);
            }
        }
        g.setColour (col::lcdDim);
        g.setFont (juce::FontOptions (11.0f));
        g.drawText ("click a slot to select it (queued to next global bar while playing)  |  right-click: new / copy / paste / clear  |  keys mute, shift+key solo",
                    getLocalBounds().removeFromBottom (18), juce::Justification::centred);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        int w = getWidth() / kNumTracks;
        int track = juce::jlimit (0, kNumTracks - 1, e.x / w);
        st.editTrack = track;
        if (instRect (track).contains (e.getPosition())) { instrumentMenu (track); return; }
        for (int sl = 0; sl < kPatternsPerTrack; ++sl)
        {
            if (! slotRect (track, sl).contains (e.getPosition())) continue;
            if (e.mods.isPopupMenu()) { slotMenu (track, sl); return; }
            proc.edit ([&] (Song& s) {
                if (s.tracks[track].patterns[sl].type == PatternType::Empty)
                    createPattern (s, track, sl, defaultTypeFor (s, track));
                s.tracks[track].pendingPattern = sl;
            });
            if (e.getNumberOfClicks() > 1) st.page = Page::Pattern;
            return;
        }
        repaint();
    }

    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        int w = getWidth() / kNumTracks;
        int track = juce::jlimit (0, kNumTracks - 1, e.x / w);
        for (int sl = 0; sl < kPatternsPerTrack; ++sl)
            if (slotRect (track, sl).contains (e.getPosition())) { st.editTrack = track; st.page = Page::Pattern; }
    }

    void slotMenu (int track, int sl)
    {
        juce::PopupMenu m;
        m.addItem (1, "New P3 (step) pattern");
        m.addItem (2, "New CK (event) pattern");
        m.addSeparator();
        m.addItem (3, "Copy", song().tracks[track].patterns[sl].type != PatternType::Empty);
        m.addItem (4, "Paste", ! st.patternClipboard.empty());
        m.addItem (5, "Clear", song().tracks[track].patterns[sl].type != PatternType::Empty);
        m.addItem (6, "Unassign track pattern");
        m.showMenuAsync (juce::PopupMenu::Options(), [this, track, sl] (int r) {
            if (r == 1 || r == 2)
                proc.edit ([&] (Song& s) { createPattern (s, track, sl, r == 1 ? PatternType::P3 : PatternType::CK); s.tracks[track].pendingPattern = sl; });
            else if (r == 3)
                st.patternClipboard = serializePattern (song().tracks[track].patterns[sl]);
            else if (r == 4)
            {
                auto tmp = std::make_unique<PatternSlot>();
                if (deserializePattern (st.patternClipboard.data(), st.patternClipboard.size(), *tmp))
                    proc.edit ([&] (Song& s) { s.tracks[track].patterns[sl] = *tmp; s.tracks[track].resyncRequest = true; });
            }
            else if (r == 5)
                proc.edit ([&] (Song& s) { s.tracks[track].patterns[sl].clear(); if (s.tracks[track].pattern == sl) s.tracks[track].pendingPattern = -1; });
            else if (r == 6)
                proc.edit ([&] (Song& s) { s.tracks[track].pendingPattern = -1; });
        });
    }

private:
    TrackStepControls ctl;
};

//==============================================================================
// PATTERN page (P3 and CK editors)
class PatternPage : public PageBase
{
public:
    PatternPage (OrbitProcessor& p, UiState& s) : PageBase (p, s)
    {
        auto addBox = [this] (ValueBox* b) { boxes.add (b); addAndMakeVisible (b); return b; };
        auto addBtn = [this] (const juce::String& t, std::function<void()> fn) {
            auto* b = buttons.add (new PanelButton (t));
            b->onClick = std::move (fn);
            addAndMakeVisible (b);
            return b;
        };

        // ---- P3 controls
        dirBox = addBox (new ValueBox ("DIR", 0, (int) Direction::Count - 1));
        dirBox->get = [this] { auto* p3 = p3p(); return p3 ? (int) p3->direction : 0; };
        dirBox->set = [this] (int v) { editP3 ([v] (P3Pattern& p) { p.direction = (Direction) v; }, true); };
        dirBox->format = [] (int v) { return juce::String (directionName ((Direction) v)); };

        tbBox = addBox (new ValueBox ("TIME", 0, (int) Timebase::Count - 1));
        tbBox->get = [this] { auto* p3 = p3p(); return p3 ? (int) p3->timebase : 4; };
        tbBox->set = [this] (int v) { editP3 ([v] (P3Pattern& p) { p.timebase = (Timebase) v; }, true); };
        tbBox->format = [] (int v) { return juce::String (timebaseName ((Timebase) v)); };

        barsBox = addBox (new ValueBox ("BARS", 1, kMaxBars));
        barsBox->get = [this] { auto* p3 = p3p(); return p3 ? (int) p3->numBars : 1; };
        barsBox->set = [this] (int v) { editP3 ([v] (P3Pattern& p) {
            // new bars copy the previous last bar (bar extend)
            for (int b = p.numBars; b < v; ++b) p.bars[b] = p.bars[p.numBars - 1];
            p.numBars = (uint8_t) v; }, true);
            st.editBar = juce::jmin (st.editBar, v - 1); };

        loopSBox = addBox (new ValueBox ("LOOP", 0, kMaxBars));
        loopSBox->get = [this] { auto* p3 = p3p(); return p3 ? p3->loopStart + 1 : 0; };
        loopSBox->set = [this] (int v) { editP3 ([v] (P3Pattern& p) { p.loopStart = (int8_t) (v - 1); if (p.loopEnd < p.loopStart) p.loopEnd = p.loopStart; if (v == 0) p.loopEnd = -1; }, false); };
        loopSBox->format = [] (int v) { return v == 0 ? juce::String ("off") : juce::String (v); };
        loopEBox = addBox (new ValueBox ("TO", 0, kMaxBars));
        loopEBox->get = [this] { auto* p3 = p3p(); return p3 ? p3->loopEnd + 1 : 0; };
        loopEBox->set = [this] (int v) { editP3 ([v] (P3Pattern& p) { p.loopEnd = (int8_t) (v - 1); if (p.loopStart < 0 || p.loopStart > p.loopEnd) p.loopStart = p.loopEnd; if (v == 0) p.loopStart = -1; }, false); };
        loopEBox->format = loopSBox->format;

        lastBox = addBox (new ValueBox ("LAST", 1, 16));
        lastBox->get = [this] { auto* b = barp(); return b ? (int) b->lastStep : 16; };
        lastBox->set = [this] (int v) { editBar ([v] (P3Bar& b) { b.lastStep = (uint8_t) v; }, true); };
        xposeBox = addBox (new ValueBox ("XPOSE", -60, 60));
        xposeBox->get = [this] { auto* b = barp(); return b ? (int) b->xpose : 0; };
        xposeBox->set = [this] (int v) { editBar ([v] (P3Bar& b) { b.xpose = (int8_t) v; }, false); };
        repsBox = addBox (new ValueBox ("REPS", 1, 99));
        repsBox->get = [this] { auto* b = barp(); return b ? (int) b->reps : 1; };
        repsBox->set = [this] (int v) { editBar ([v] (P3Bar& b) { b.reps = (uint8_t) v; }, false); };
        gbarBox = addBox (new ValueBox ("GBAR", 0, 1));
        gbarBox->get = [this] { auto* b = barp(); return b ? (b->gbar ? 1 : 0) : 0; };
        gbarBox->set = [this] (int v) { editBar ([v] (P3Bar& b) { b.gbar = v != 0; }, false); };
        gbarBox->format = [] (int v) { return v ? juce::String ("on") : juce::String ("off"); };

        auxTypeBox = addBox (new ValueBox ("SEND", 0, (int) AuxType::Count - 1));
        auxTypeBox->get = [this] { auto* p3 = p3p(); return (p3 && st.p3Row >= 4) ? (int) p3->aux[st.p3Row - 4].type : 0; };
        auxTypeBox->set = [this] (int v) { int a = st.p3Row - 4; if (a >= 0) editP3 ([a, v] (P3Pattern& p) { p.aux[a].type = (AuxType) v; }, false); };
        auxTypeBox->format = [] (int v) { return juce::String (auxTypeName ((AuxType) v)); };
        auxCcBox = addBox (new ValueBox ("CC#", 0, 127));
        auxCcBox->get = [this] { auto* p3 = p3p(); return (p3 && st.p3Row >= 4) ? (int) p3->aux[st.p3Row - 4].cc : 0; };
        auxCcBox->set = [this] (int v) { int a = st.p3Row - 4; if (a >= 0) editP3 ([a, v] (P3Pattern& p) { p.aux[a].cc = (uint8_t) v; }, false); };

        const char* rowNames[] = { "NOTE", "VELO", "LENGTH", "DELAY", "AUX A", "AUX B", "AUX C", "AUX D" };
        for (int r = 0; r < 8; ++r)
            rowButtons.add (addBtn (rowNames[r], [this, r] { st.p3Row = r; }));

        p3Buttons.add (addBtn ("CLEAR", [this] { confirmClear(); }));
        p3Buttons.add (addBtn ("ROT <", [this] { rotate (-1); }));
        p3Buttons.add (addBtn ("ROT >", [this] { rotate (1); }));
        p3Buttons.add (addBtn ("RANDOM", [this] { randomiseRow(); }));
        p3Buttons.add (addBtn ("COPY BAR", [this] { copyBarToNext(); }));
        p3Buttons.getLast()->setTooltip ("Copy the selected bar into the next bar (adds a bar if needed)");
        followBtn = addBtn ("FOLLOW", [this] { st.barFollow = ! st.barFollow; });

        // ---- CK controls
        ckLastBox = addBox (new ValueBox ("LAST", 1, 16));
        ckLastBox->get = [this] { auto* c = ckp(); return c ? (int) c->stepsPerBar : 16; };
        ckLastBox->set = [this] (int v) { editCk ([v] (CkPattern& c) { c.stepsPerBar = (uint8_t) v; }, true); };
        ckSigBox = addBox (new ValueBox ("SIG", 0, (int) Timebase::Count - 2));
        ckSigBox->get = [this] { auto* c = ckp(); return c ? (int) c->sigTimebase : 4; };
        ckSigBox->set = [this] (int v) { editCk ([v] (CkPattern& c) { c.sigTimebase = (Timebase) v; }, true); };
        ckSigBox->format = tbBox->format;
        ckViewBox = addBox (new ValueBox ("VIEW", 0, (int) Timebase::Count - 2));
        ckViewBox->get = [this] { auto* c = ckp(); return c ? (int) c->viewTimebase : 4; };
        ckViewBox->set = [this] (int v) { editCk ([v] (CkPattern& c) { c.viewTimebase = (Timebase) v; }, false); st.ckPage = 0; };
        ckViewBox->format = tbBox->format;
        ckBarsBox = addBox (new ValueBox ("BARS", 0, 64));
        ckBarsBox->get = [this] { auto* c = ckp(); return c ? c->numBars : 1; };
        ckBarsBox->set = [this] (int v) { editCk ([v] (CkPattern& c) { c.numBars = v; }, true); };
        ckBarsBox->format = [] (int v) { return v == 0 ? juce::String ("inf") : juce::String (v); };
        ckVeloBox = addBox (new ValueBox ("NEW VEL", 1, 127));
        ckVeloBox->get = [this] { return st.newVelo; };
        ckVeloBox->set = [this] (int v) { st.newVelo = v; };
        ckNoteBox = addBox (new ValueBox ("ROW", 0, 127));
        ckNoteBox->get = [this] { return newRowNote; };
        ckNoteBox->set = [this] (int v) { newRowNote = v; };
        ckNoteBox->format = [] (int v) { return noteName (v); };

        const char* subNames[] = { "VELO", "LENG", "DELAY" };
        for (int r = 0; r < 3; ++r)
            subButtons.add (addBtn (subNames[r], [this, r] { st.ckSub = r; }));
        ckButtons.add (addBtn ("ADD ROW", [this] { int n = newRowNote; editCk ([n] (CkPattern& c) { c.addRow (n); }, false); selectRowByNote (n); }));
        ckButtons.add (addBtn ("DEL ROW", [this] { auto* c = ckp(); if (! c || c->numRows == 0) return; int n = c->rows[juce::jlimit (0, c->numRows - 1, st.ckRow)]; editCk ([n] (CkPattern& ck) { ck.removeRow (n); }, false); st.ckRow = juce::jmax (0, st.ckRow - 1); }));
        ckButtons.add (addBtn ("PURGE MUTED", [this] { editCk ([] (CkPattern& c) { c.purgeMuted(); }, false); }));
        ckButtons.add (addBtn ("CLEAR", [this] { confirmClear(); }));
        ckButtons.add (addBtn ("< PAGE", [this] { st.ckPage = juce::jmax (0, st.ckPage - 1); }));
        ckButtons.add (addBtn ("PAGE >", [this] { st.ckPage = juce::jmin (juce::jmax (0, (ckColumns() - 1) / 16), st.ckPage + 1); }));

        // ---- empty slot
        newP3Btn = addBtn ("NEW P3 PATTERN", [this] { makeNew (PatternType::P3); });
        newCkBtn = addBtn ("NEW CK PATTERN", [this] { makeNew (PatternType::CK); });
    }

    //==========================================================================
    PatternType type() const
    {
        auto& tr = song().tracks[st.editTrack];
        if (tr.pattern < 0) return PatternType::Empty;
        return tr.patterns[tr.pattern].type;
    }
    const P3Pattern* p3p() const { return type() == PatternType::P3 ? &song().tracks[st.editTrack].patterns[song().tracks[st.editTrack].pattern].p3 : nullptr; }
    const CkPattern* ckp() const { return type() == PatternType::CK ? &song().tracks[st.editTrack].patterns[song().tracks[st.editTrack].pattern].ck : nullptr; }
    const P3Bar* barp() const { auto* p = p3p(); return p ? &p->bars[juce::jlimit (0, p->numBars - 1, st.editBar)] : nullptr; }

    void editP3 (std::function<void (P3Pattern&)> fn, bool resync)
    {
        int t = st.editTrack;
        proc.edit ([&] (Song& s) {
            auto& tr = s.tracks[t];
            if (tr.pattern < 0 || tr.patterns[tr.pattern].type != PatternType::P3) return;
            fn (tr.patterns[tr.pattern].p3);
            if (resync) tr.resyncRequest = true;
        });
        repaint();
    }
    void editBar (std::function<void (P3Bar&)> fn, bool resync)
    {
        int b = st.editBar;
        editP3 ([&] (P3Pattern& p) { fn (p.bars[juce::jlimit (0, p.numBars - 1, b)]); }, resync);
    }
    void editCk (std::function<void (CkPattern&)> fn, bool resync)
    {
        int t = st.editTrack;
        proc.edit ([&] (Song& s) {
            auto& tr = s.tracks[t];
            if (tr.pattern < 0 || tr.patterns[tr.pattern].type != PatternType::CK) return;
            fn (tr.patterns[tr.pattern].ck);
            if (resync) tr.resyncRequest = true;
        });
        repaint();
    }

    void makeNew (PatternType tp)
    {
        int t = st.editTrack;
        proc.edit ([&] (Song& s) {
            auto& tr = s.tracks[t];
            int slot = tr.pattern;
            if (slot < 0)
                for (int i = 0; i < kPatternsPerTrack; ++i)
                    if (tr.patterns[i].type == PatternType::Empty) { slot = i; break; }
            if (slot < 0) slot = 0;
            createPattern (s, t, slot, tp);
            tr.pattern = slot;
            tr.pendingPattern = slot;
        });
    }

    void confirmClear()
    {
        auto opts = juce::MessageBoxOptions().withTitle ("Clear pattern").withMessage ("Clear all steps / notes in this pattern?")
                        .withButton ("Clear").withButton ("Cancel").withIconType (juce::MessageBoxIconType::QuestionIcon);
        juce::Component::SafePointer<PatternPage> safe (this);
        juce::AlertWindow::showAsync (opts, [safe] (int r) {
            if (safe == nullptr || r != 1) return;
            if (safe->type() == PatternType::P3)
                safe->editP3 ([] (P3Pattern& p) { auto nb = p.numBars; auto note = p.bars[0].steps[0].note; P3Pattern fresh; fresh.numBars = nb; fresh.setDefaultNote (note); for (int a = 0; a < kNumAux; ++a) fresh.aux[a] = p.aux[a]; fresh.direction = p.direction; fresh.timebase = p.timebase; p = fresh; }, true);
            else
                safe->editCk ([] (CkPattern& c) { c.numEvents = 0; }, false);
        });
    }

    void rotate (int dir)
    {
        // rotate all steps of the pattern (across bars) by one step, bar values stay
        editP3 ([dir] (P3Pattern& p) {
            int total = p.numBars * kStepsPerBar;
            std::vector<P3Step> all;
            for (int b = 0; b < p.numBars; ++b) for (auto& s : p.bars[b].steps) all.push_back (s);
            std::vector<P3Step> out (all.size());
            for (int i = 0; i < total; ++i) out[(size_t) ((i + dir + total) % total)] = all[(size_t) i];
            for (int i = 0; i < total; ++i) p.bars[i / 16].steps[i % 16] = out[(size_t) i];
        }, false);
    }

    void randomiseRow()
    {
        int row = st.p3Row;
        auto& rng = juce::Random::getSystemRandom();
        editBar ([&] (P3Bar& b) {
            for (auto& s : b.steps)
            {
                switch (row)
                {
                    case 0: s.note = (uint8_t) juce::jlimit (0, 127, s.note + rng.nextInt (13) - 6); break;
                    case 1: s.velo = (uint8_t) (40 + rng.nextInt (88)); break;
                    case 2: s.length = (int16_t) (6 + rng.nextInt (60)); break;
                    case 3: s.delay = (uint8_t) rng.nextInt (24); break;
                    default: s.aux[row - 4] = (uint8_t) rng.nextInt (128); break;
                }
            }
        }, false);
    }

    void copyBarToNext()
    {
        int b = st.editBar;
        editP3 ([b] (P3Pattern& p) {
            if (b + 1 >= kMaxBars) return;
            p.bars[b + 1] = p.bars[b];
            if (p.numBars < b + 2) p.numBars = (uint8_t) (b + 2);
        }, true);
        st.editBar = juce::jmin (kMaxBars - 1, b + 1);
    }

    // P3 row value helpers
    static int rowValue (const P3Step& s, int row)
    {
        switch (row)
        {
            case 0: return s.note;
            case 1: return s.velo;
            case 2: return s.length;
            case 3: return s.delay;
            default: return s.aux[row - 4];
        }
    }
    static void setRowValue (P3Step& s, int row, int v)
    {
        switch (row)
        {
            case 0: s.note = (uint8_t) juce::jlimit (0, 127, v); break;
            case 1: s.velo = (uint8_t) juce::jlimit (1, 127, v); break;
            case 2: s.length = (int16_t) (v == kLenHold ? kLenHold : juce::jlimit (1, kMaxLength, v)); break;
            case 3: s.delay = (uint8_t) juce::jlimit (0, 47, v); break;
            default: s.aux[row - 4] = (uint8_t) juce::jlimit (0, 127, v); break;
        }
    }
    void rowRange (int row, int& lo, int& hi) const
    {
        switch (row)
        {
            case 0:
            {
                // zoom the note graph to the notes in this bar (at least 3 octaves)
                int mn = 127, mx = 0;
                if (auto* b = barp()) for (auto& st2 : b->steps) { mn = juce::jmin (mn, (int) st2.note); mx = juce::jmax (mx, (int) st2.note); }
                lo = juce::jmax (0, (mn / 12) * 12 - 12);
                hi = juce::jmin (127, juce::jmax (lo + 36, ((mx / 12) + 2) * 12));
                break;
            }
            case 1: lo = 1; hi = 127; break;
            case 2: lo = 1; hi = 192; break; // graph range up to 4 steps
            case 3: lo = 0; hi = 47; break;
            default: lo = 0; hi = 127; break;
        }
    }
    juce::String rowText (const P3Step& s, int row) const
    {
        int v = rowValue (s, row);
        if (row == 0) return noteName (v);
        if (row == 2) return lengthText (v);
        return juce::String (v);
    }

    //==========================================================================
    // CK helpers
    int ckViewTicks() const { auto* c = ckp(); return c ? timebaseTicks (c->viewTimebase) : 48; }
    int ckColumns() const
    {
        auto* c = ckp();
        if (! c) return 16;
        return juce::jlimit (1, 128, c->barTicks() / juce::jmax (1, ckViewTicks()));
    }
    int ckRowNote() const
    {
        auto* c = ckp();
        if (! c || c->numRows == 0) return -1;
        return c->rows[juce::jlimit (0, c->numRows - 1, st.ckRow)];
    }
    void selectRowByNote (int n)
    {
        auto* c = ckp();
        if (! c) return;
        for (int i = 0; i < c->numRows; ++i) if (c->rows[i] == n) st.ckRow = i;
    }
    int ckGridTick (int col) const
    {
        auto* c = ckp();
        return (c ? st.ckBar * c->barTicks() : 0) + col * ckViewTicks();
    }
    int ckFind (int col, int note) const
    {
        auto* c = ckp();
        if (! c) return -1;
        int vt = ckViewTicks();
        return c->findEventNear (ckGridTick (col), note, juce::jmax (1, vt / 2));
    }
    void ckToggle (int col, int note, bool remove)
    {
        int idx = ckFind (col, note);
        int tick = ckGridTick (col);
        int vel = st.newVelo;
        int len = juce::jmax (1, ckViewTicks() / 2);
        editCk ([&] (CkPattern& c) {
            if (idx >= 0)
            {
                if (remove) c.removeEvent (idx);
                else c.events[idx].muted = ! c.events[idx].muted;
            }
            else if (! remove)
            {
                CkEvent e; e.tick = tick; e.note = (uint8_t) note; e.velo = (uint8_t) vel; e.length = len;
                c.addEvent (e);
            }
        }, false);
        int inst = song().tracks[st.editTrack].instrument;
        if (idx < 0 && ! remove && ! proc.engine().playing && inst >= 0) proc.audition (inst, note, vel);
    }

    //==========================================================================
    // StepControls
    juce::String encoderText (int i) override
    {
        if (auto* b = barp()) return rowText (b->steps[i], st.p3Row);
        if (auto* c = ckp())
        {
            int note = ckRowNote();
            int col = st.ckPage * 16 + i;
            if (note < 0 || col >= ckColumns()) return "";
            int idx = ckFind (col, note);
            if (idx < 0) return "-";
            auto& e = c->events[idx];
            if (st.ckSub == 0) return juce::String (e.velo);
            if (st.ckSub == 1) return juce::String (e.length);
            return juce::String (e.tick - ckGridTick (col));
        }
        return "";
    }

    void encoderDelta (int i, int d, bool coarse) override
    {
        if (barp())
        {
            int row = st.p3Row;
            int step = coarse ? (row == 0 ? 12 : 10) : 1;
            uint16_t mask = (st.gang >> i) & 1 ? st.gang : (uint16_t) (1u << i);
            editBar ([&] (P3Bar& b) {
                for (int k = 0; k < 16; ++k)
                {
                    if (! ((mask >> k) & 1)) continue;
                    auto& s = b.steps[k];
                    if (row == 2) s.length = (int16_t) stepLength (s.length, d * (coarse ? 4 : 1));
                    else setRowValue (s, row, rowValue (s, row) + d * step);
                }
            }, false);
            if (row == 0 && ! proc.engine().playing)
            {
                int inst = song().tracks[st.editTrack].instrument;
                if (inst >= 0) proc.audition (inst, barp()->steps[i].note, barp()->steps[i].velo);
            }
            return;
        }
        if (ckp())
        {
            int note = ckRowNote();
            int col = st.ckPage * 16 + i;
            if (note < 0 || col >= ckColumns()) return;
            int idx = ckFind (col, note);
            if (idx < 0) return;
            int sub = st.ckSub, gt = ckGridTick (col), half = juce::jmax (1, ckViewTicks() / 2);
            editCk ([&] (CkPattern& c) {
                auto& e = c.events[idx];
                int step = coarse ? 10 : 1;
                if (sub == 0) e.velo = (uint8_t) juce::jlimit (1, 127, e.velo + d * step);
                else if (sub == 1) e.length = juce::jlimit (1, 768 * 16, e.length + d * step);
                else e.tick = juce::jlimit (gt - half, gt + half - 1, e.tick + d * (coarse ? 4 : 1));
            }, false);
        }
    }

    void encoderClick (int i, const juce::ModifierKeys& m) override
    {
        if (auto* b = barp())
        {
            if (m.isCommandDown() || m.isCtrlDown()) { st.gang ^= (uint16_t) (1u << i); return; }
            int inst = song().tracks[st.editTrack].instrument;
            if (inst >= 0) proc.audition (inst, b->steps[i].note, b->steps[i].velo);
        }
    }

    int keyState (int i) override
    {
        if (auto* b = barp())
        {
            auto& s = b->steps[i];
            bool beyond = i >= b->lastStep;
            int v = 0;
            if (st.p3Row >= 4) v = s.auxOn[st.p3Row - 4];
            else switch (st.flag)
            {
                case FlagMode::Gate: v = s.gate; break;
                case FlagMode::Tie:  v = s.tie; break;
                case FlagMode::Skip: v = s.skip; break;
                case FlagMode::X:    v = s.x; break;
            }
            if (v) return beyond ? 2 : 1;
            return 0;
        }
        if (auto* c = ckp())
        {
            int note = ckRowNote();
            int col = st.ckPage * 16 + i;
            if (note < 0 || col >= ckColumns()) return 0;
            int idx = ckFind (col, note);
            if (idx < 0) return 0;
            return c->events[idx].muted ? 2 : 1;
        }
        return 0;
    }

    void keyPress (int i, const juce::ModifierKeys& m) override
    {
        if (barp())
        {
            int row = st.p3Row;
            auto flag = st.flag;
            bool resync = row < 4 && flag == FlagMode::Skip;
            editBar ([&] (P3Bar& b) {
                auto& s = b.steps[i];
                if (row >= 4) s.auxOn[row - 4] = ! s.auxOn[row - 4];
                else switch (flag)
                {
                    case FlagMode::Gate: s.gate = ! s.gate; break;
                    case FlagMode::Tie:  s.tie = ! s.tie; break;
                    case FlagMode::Skip: s.skip = ! s.skip; break;
                    case FlagMode::X:    s.x = ! s.x; break;
                }
            }, resync);
            return;
        }
        if (ckp())
        {
            int note = ckRowNote();
            int col = st.ckPage * 16 + i;
            if (note < 0) { ckRowHint = true; return; }
            if (col < ckColumns()) ckToggle (col, note, m.isAltDown());
        }
    }

    juce::Colour ledColour (int i) override
    {
        auto& es = proc.engine().status[st.editTrack];
        bool playing = proc.engine().playing && es.running;
        if (barp())
        {
            if ((st.gang >> i) & 1) return col::green;
            if (playing && es.bar == st.editBar && es.step == i) return col::red;
            return juce::Colours::transparentBlack;
        }
        if (auto* c = ckp())
        {
            if (playing && es.bar == st.ckBar)
            {
                int stepTicks = timebaseTicks (c->sigTimebase == Timebase::Prh ? Timebase::T16 : c->sigTimebase);
                int col = es.step * stepTicks / juce::jmax (1, ckViewTicks());
                if (col - st.ckPage * 16 == i) return col::red;
            }
        }
        return juce::Colours::transparentBlack;
    }

    juce::String keyCaption (int i) override
    {
        if (ckp()) return juce::String (st.ckPage * 16 + i + 1);
        return juce::String (i + 1);
    }

    //==========================================================================
    void refresh() override
    {
        auto t = type();
        bool isP3 = t == PatternType::P3, isCk = t == PatternType::CK;
        for (auto* b : { dirBox, tbBox, barsBox, loopSBox, loopEBox, lastBox, xposeBox, repsBox, gbarBox }) b->setVisible (isP3);
        auxTypeBox->setVisible (isP3 && st.p3Row >= 4);
        auxCcBox->setVisible (isP3 && st.p3Row >= 4 && p3p() && p3p()->aux[st.p3Row - 4].type == AuxType::CC);
        for (auto* b : rowButtons) b->setVisible (isP3);
        for (auto* b : p3Buttons) b->setVisible (isP3);
        followBtn->setVisible (isP3 || isCk);
        for (auto* b : { ckLastBox, ckSigBox, ckViewBox, ckBarsBox, ckVeloBox, ckNoteBox }) b->setVisible (isCk);
        for (auto* b : subButtons) b->setVisible (isCk);
        for (auto* b : ckButtons) b->setVisible (isCk);
        newP3Btn->setVisible (! isP3 && ! isCk);
        newCkBtn->setVisible (! isP3 && ! isCk);

        for (int r = 0; r < rowButtons.size(); ++r) rowButtons[r]->lit = st.p3Row == r;
        for (int r = 0; r < subButtons.size(); ++r) subButtons[r]->lit = st.ckSub == r;
        followBtn->lit = st.barFollow;
        followBtn->ledColour = col::red;

        // bar follow
        auto& es = proc.engine().status[st.editTrack];
        if (st.barFollow && proc.engine().playing && es.running)
        {
            if (isP3) st.editBar = es.bar;
            if (isCk && ckp()->numBars > 0) st.ckBar = es.bar;
        }
        if (isP3) st.editBar = juce::jlimit (0, p3p()->numBars - 1, st.editBar);
        if (isCk)
        {
            auto* c = ckp();
            int nb = c->numBars <= 0 ? 999 : c->numBars;
            st.ckBar = juce::jlimit (0, nb - 1, st.ckBar);
            st.ckRow = juce::jlimit (0, juce::jmax (0, c->numRows - 1), st.ckRow);
            st.ckPage = juce::jlimit (0, juce::jmax (0, (ckColumns() - 1) / 16), st.ckPage);
        }
        for (auto* b : boxes) b->repaint();
        repaint();
    }

    void resized() override
    {
        auto r = getLocalBounds();
        auto top = r.removeFromTop (26);
        top.removeFromLeft (130); // name
        auto place = [] (juce::Component* c, juce::Rectangle<int>& area, int w) { c->setBounds (area.removeFromLeft (w).reduced (2, 1)); };

        // P3 line 1
        auto l1 = top;
        place (dirBox, l1, 120); place (tbBox, l1, 80); place (barsBox, l1, 74); place (loopSBox, l1, 74); place (loopEBox, l1, 60);
        place (followBtn, l1, 70);
        for (auto* b : p3Buttons) place (b, l1, 66);
        // CK line 1
        auto c1 = top;
        place (ckLastBox, c1, 70); place (ckSigBox, c1, 78); place (ckViewBox, c1, 82); place (ckBarsBox, c1, 74); place (ckVeloBox, c1, 96);
        c1.removeFromLeft (8);
        for (auto* b : subButtons) place (b, c1, 58);
        c1.removeFromLeft (8);
        for (int k = 4; k < ckButtons.size(); ++k) place (ckButtons[k], c1, 66);

        r.removeFromTop (4);
        auto line2 = r.removeFromTop (24);
        barStrip = line2.removeFromLeft (16 * 26);
        line2.removeFromLeft (10);
        auto l2 = line2;
        place (lastBox, l2, 70); place (xposeBox, l2, 84); place (repsBox, l2, 74); place (gbarBox, l2, 74);
        auto cl2 = line2;
        place (ckNoteBox, cl2, 90);
        for (int k = 0; k < 4; ++k) place (ckButtons[k], cl2, k == 2 ? 100 : 76);

        r.removeFromTop (4);
        auto line3 = r.removeFromTop (24);
        auto l3 = line3;
        for (auto* b : rowButtons) place (b, l3, 74);
        l3.removeFromLeft (10);
        place (auxTypeBox, l3, 130); place (auxCcBox, l3, 70);

        r.removeFromTop (6);
        graph = r;
        ckGrid = line3.getUnion (r);

        auto mid = getLocalBounds().withSizeKeepingCentre (220, 30);
        newP3Btn->setBounds (mid.translated (-120, 20));
        newCkBtn->setBounds (mid.translated (120, 20));
    }

    void paint (juce::Graphics& g) override
    {
        auto& tr = song().tracks[st.editTrack];
        g.setColour (col::lcd);
        g.setFont (juce::FontOptions (14.0f, juce::Font::bold));
        juce::String title = "T" + juce::String (st.editTrack + 1);
        if (tr.pattern >= 0) title << "  P" << (tr.pattern + 1) << " " << juce::String::fromUTF8 (tr.patterns[tr.pattern].name);
        g.drawText (title, 4, 0, 126, 26, juce::Justification::centredLeft, true);

        auto t = type();
        if (t == PatternType::P3) paintP3 (g);
        else if (t == PatternType::CK) paintCk (g);
        else
        {
            g.setColour (col::lcdDim);
            g.setFont (juce::FontOptions (16.0f));
            g.drawText (tr.instrument < 0 ? "No instrument on this track: assign one on the TRACKS page, then create a pattern."
                                          : "This track has no pattern selected. Create one:",
                        getLocalBounds().withSizeKeepingCentre (getWidth(), 40).translated (0, -30), juce::Justification::centred);
        }
    }

    void paintBarStrip (juce::Graphics& g, int numBars, int editBar, int playBar, int loopS, int loopE, int offset)
    {
        for (int i = 0; i < 16; ++i)
        {
            int bar = offset + i;
            auto r = juce::Rectangle<int> (barStrip.getX() + i * 26, barStrip.getY(), 24, barStrip.getHeight()).toFloat();
            bool exists = numBars <= 0 || bar < numBars;
            bool inLoop = loopS >= 0 && bar >= loopS && bar <= loopE;
            g.setColour (! exists ? col::screen.brighter (0.03f) : inLoop ? juce::Colour (0xff2c4f42) : col::screenLine);
            g.fillRoundedRectangle (r, 2.0f);
            if (bar == playBar && proc.engine().playing) { g.setColour (col::red.withAlpha (0.8f)); g.fillRoundedRectangle (r.removeFromBottom (4.0f), 1.0f); }
            if (bar == editBar) { g.setColour (col::lcd); g.drawRoundedRectangle (juce::Rectangle<int> (barStrip.getX() + i * 26, barStrip.getY(), 24, barStrip.getHeight()).toFloat(), 2.0f, 1.5f); }
            g.setColour (exists ? col::text : col::textDim.withAlpha (0.4f));
            g.setFont (juce::FontOptions (11.0f));
            g.drawText (juce::String (bar + 1), juce::Rectangle<int> (barStrip.getX() + i * 26, barStrip.getY(), 24, barStrip.getHeight()), juce::Justification::centred);
        }
    }

    void paintP3 (juce::Graphics& g)
    {
        auto* p = p3p();
        auto& es = proc.engine().status[st.editTrack];
        paintBarStrip (g, p->numBars, st.editBar, es.running ? es.bar : -1, p->loopStart, p->loopEnd, 0);

        auto& bar = p->bars[st.editBar];
        int lo, hi;
        rowRange (st.p3Row, lo, hi);
        auto area = graph;
        auto flagLane = area.removeFromBottom (40);
        area.removeFromTop (18);
        float cw = area.getWidth() / 16.0f;
        g.setColour (col::screenLine.withAlpha (0.6f));
        for (int k = 1; k < 4; ++k) g.drawHorizontalLine (area.getY() + area.getHeight() * k / 4, (float) area.getX(), (float) area.getRight());

        bool playingHere = proc.engine().playing && es.running && es.bar == st.editBar;
        for (int i = 0; i < 16; ++i)
        {
            auto& s = bar.steps[i];
            auto colR = juce::Rectangle<float> (area.getX() + i * cw, (float) area.getY(), cw, (float) area.getHeight()).reduced (4.0f, 0.0f);
            bool beyond = i >= bar.lastStep;
            if (playingHere && es.step == i) { g.setColour (col::lcd.withAlpha (0.12f)); g.fillRect (colR.expanded (3.0f, 0.0f)); }
            if ((st.gang >> i) & 1) { g.setColour (col::green.withAlpha (0.15f)); g.fillRect (colR.expanded (3.0f, 0.0f)); }
            int v = rowValue (s, st.p3Row);
            float norm = st.p3Row == 2 && v == kLenHold ? 1.0f : juce::jlimit (0.0f, 1.0f, (float) (v - lo) / (float) (hi - lo));
            auto barR = colR.withTop (colR.getBottom() - colR.getHeight() * norm - 2.0f);
            if (st.p3Row == 2 && v != kLenHold && v < 48) barR = barR.reduced (barR.getWidth() * 0.25f, 0.0f);
            bool active = st.p3Row >= 4 ? s.auxOn[st.p3Row - 4] : s.gate;
            juce::Colour c = s.skip ? col::textDim : active ? col::lcd : col::lcdDim.withAlpha (0.45f);
            if (beyond) c = c.withAlpha (0.25f);
            if (active) g.setColour (c), g.fillRect (barR);
            else { g.setColour (c); g.drawRect (barR, 1.0f); }

            g.setColour (beyond ? col::textDim.withAlpha (0.5f) : col::text);
            g.setFont (juce::FontOptions (11.0f));
            g.drawText (rowText (s, st.p3Row), colR.withHeight (16).translated (0, 2).expanded (3.0f, 0.0f).toNearestInt(), juce::Justification::centred);

            // flag lane: gate / tie / skip / x
            auto fl = juce::Rectangle<float> (flagLane.getX() + i * cw, (float) flagLane.getY() + 4.0f, cw, 32.0f).reduced (4.0f, 0.0f);
            auto drawFlag = [&] (int row, bool on, juce::Colour fc, const char* txt) {
                auto rr = fl.withHeight (8.0f).translated (0.0f, row * 8.0f).reduced (0.0f, 0.5f);
                g.setColour (on ? fc : col::screenLine.withAlpha (0.4f));
                g.fillRect (rr);
                if (on && i == 0) {}
                juce::ignoreUnused (txt);
            };
            drawFlag (0, s.gate, col::red, "G");
            drawFlag (1, s.tie, col::amber, "T");
            drawFlag (2, s.skip, col::textDim, "S");
            drawFlag (3, s.x, juce::Colour (0xff6fa8ff), "X");
            g.setColour (beyond ? col::textDim.withAlpha (0.4f) : col::textDim);
            g.setFont (juce::FontOptions (10.0f));
            g.drawText (juce::String (i + 1), fl.translated (0.0f, -36.0f).withHeight (12.0f).toNearestInt(), juce::Justification::centred);
        }
        g.setColour (col::textDim);
        g.setFont (juce::FontOptions (9.0f));
        g.drawText ("right-click a bar number to copy / paste / clear it      lanes: gate / tie / skip / X      drag bars to set values, shift-drag draws a line, ctrl-click knobs to gang, click a knob to hear its note",
                    flagLane.getX(), flagLane.getBottom() - 2, flagLane.getWidth(), 10, juce::Justification::left);
    }

    void paintCk (juce::Graphics& g)
    {
        auto* c = ckp();
        auto& es = proc.engine().status[st.editTrack];
        int offset = (st.ckBar / 16) * 16;
        paintBarStrip (g, c->numBars, st.ckBar, es.running ? es.bar : -1, -1, -1, offset);

        auto area = ckGrid;
        auto labels = area.removeFromLeft (52);
        int cols = ckColumns();
        int firstCol = st.ckPage * 16;
        int shown = juce::jmin (16, cols - firstCol);
        if (c->numRows == 0)
        {
            g.setColour (col::lcdDim);
            g.setFont (juce::FontOptions (14.0f));
            g.drawText (ckRowHint ? "add a note row first! (pick a note in ROW and press ADD ROW)" : "No note rows yet: choose a note in ROW, then ADD ROW. Recorded or added notes appear as rows.",
                        area, juce::Justification::centred);
            return;
        }
        float rh = juce::jmin (26.0f, area.getHeight() / (float) c->numRows);
        float cw = area.getWidth() / 16.0f;
        int vt = ckViewTicks();
        int barStart = st.ckBar * c->barTicks();

        for (int rIdx = 0; rIdx < c->numRows; ++rIdx)
        {
            int note = c->rows[rIdx];
            float y = area.getBottom() - (rIdx + 1) * rh;
            bool sel = rIdx == st.ckRow;
            if (sel) { g.setColour (col::lcd.withAlpha (0.10f)); g.fillRect ((float) labels.getX(), y, (float) (labels.getWidth() + area.getWidth()), rh); }
            g.setColour (sel ? col::lcd : col::lcdDim);
            g.setFont (juce::FontOptions (juce::jmin (13.0f, rh - 2.0f), sel ? juce::Font::bold : juce::Font::plain));
            g.drawText (noteName (note), labels.getX() + 2, (int) y, labels.getWidth() - 4, (int) rh, juce::Justification::centredLeft);
            g.setColour (col::screenLine.withAlpha (0.5f));
            g.drawHorizontalLine ((int) y, (float) area.getX(), (float) area.getRight());
        }
        for (int k = 0; k <= 16; ++k)
        {
            g.setColour (k % 4 == 0 ? col::screenLine.brighter (0.3f) : col::screenLine.withAlpha (0.5f));
            g.drawVerticalLine ((int) (area.getX() + k * cw), (float) area.getY(), (float) area.getBottom());
        }

        // events
        for (int i = 0; i < c->numEvents; ++i)
        {
            auto& e = c->events[i];
            int rIdx = -1;
            for (int k = 0; k < c->numRows; ++k) if (c->rows[k] == e.note) rIdx = k;
            if (rIdx < 0) continue;
            float colF = (float) (e.tick - barStart) / vt - firstCol;
            if (colF < -0.5f || colF >= shown - 0.5f) continue;
            float x = area.getX() + (colF + 0.5f) * cw;
            float y = area.getBottom() - (rIdx + 0.5f) * rh;
            float rad = juce::jmin (rh * 0.36f, cw * 0.3f);
            float tail = juce::jmin ((float) e.length / vt * cw, area.getRight() - x);
            auto cc = col::lcd.withAlpha (0.35f + 0.65f * e.velo / 127.0f);
            if (e.muted) cc = col::lcdDim;
            g.setColour (cc.withAlpha (0.5f));
            g.fillRect (x, y - 2.0f, tail, 4.0f);
            g.setColour (cc);
            if (e.muted) g.drawEllipse (x - rad, y - rad, rad * 2, rad * 2, 1.5f);
            else g.fillEllipse (x - rad, y - rad, rad * 2, rad * 2);
        }

        // playhead
        if (proc.engine().playing && es.running && es.bar == st.ckBar)
        {
            int stepTicks = timebaseTicks (c->sigTimebase == Timebase::Prh ? Timebase::T16 : c->sigTimebase);
            float colF = (float) (es.step * stepTicks) / vt - firstCol;
            if (colF >= 0 && colF < 16)
            {
                g.setColour (col::red.withAlpha (0.6f));
                g.fillRect (area.getX() + colF * cw, (float) area.getY(), 2.0f, (float) area.getHeight());
            }
        }
        g.setColour (col::textDim);
        g.setFont (juce::FontOptions (10.0f));
        g.drawText ("cols " + juce::String (firstCol + 1) + "-" + juce::String (firstCol + shown) + " / " + juce::String (cols),
                    getWidth() - 110, 0, 108, 26, juce::Justification::centredRight);
    }

    //==========================================================================
    // Right-click a bar number: copy / paste / clear that bar
    void barMenu (int bar)
    {
        const bool isP3 = type() == PatternType::P3;
        if (! isP3 && type() != PatternType::CK) return;
        juce::String n (bar + 1);
        juce::PopupMenu m;
        m.addSectionHeader ("Bar " + n);
        m.addItem (1, "Copy bar " + n);
        m.addItem (2, "Paste into bar " + n, isP3 ? st.hasP3Bar : st.hasCkBar);
        m.addItem (3, "Clear bar " + n);
        juce::Component::SafePointer<PatternPage> safe (this);
        m.showMenuAsync (juce::PopupMenu::Options(), [safe, bar, isP3] (int r) {
            if (safe == nullptr || r <= 0) return;
            if (isP3) safe->p3BarAction (bar, r);
            else safe->ckBarAction (bar, r);
        });
    }

    void p3BarAction (int bar, int action)
    {
        auto* p = p3p();
        if (! p || bar < 0 || bar >= kMaxBars) return;
        if (action == 1)
        {
            if (bar >= p->numBars) return;
            st.p3BarClip = p->bars[bar];
            st.hasP3Bar = true;
            return;
        }
        auto clip = st.p3BarClip;
        bool paste = action == 2;
        editP3 ([&] (P3Pattern& pat) {
            auto emptyBar = [&pat] { P3Bar b; for (auto& s : b.steps) s.note = pat.bars[0].steps[0].note; return b; };
            for (int k = pat.numBars; k < bar; ++k) pat.bars[k] = emptyBar();
            pat.bars[bar] = paste ? clip : emptyBar();
            if (bar >= pat.numBars) pat.numBars = (uint8_t) (bar + 1);
        }, true);
        st.editBar = bar;
        st.barFollow = false;
    }

    void ckBarAction (int bar, int action)
    {
        auto* c = ckp();
        if (! c || bar < 0) return;
        const int bt = c->barTicks();
        const int start = bar * bt, end = start + bt;
        if (action == 1)
        {
            st.ckBarClip.clear();
            for (int i = 0; i < c->numEvents; ++i)
                if (c->events[i].tick >= start && c->events[i].tick < end)
                {
                    auto e = c->events[i];
                    e.tick -= start;
                    st.ckBarClip.push_back (e);
                }
            st.hasCkBar = true;
            return;
        }
        auto clip = st.ckBarClip;
        bool paste = action == 2;
        editCk ([&] (CkPattern& ck) {
            for (int i = ck.numEvents; --i >= 0;)
                if (ck.events[i].tick >= start && ck.events[i].tick < end) ck.removeEvent (i);
            if (paste)
            {
                for (auto e : clip) { e.tick += start; ck.addEvent (e); }
                if (ck.numBars > 0 && bar >= ck.numBars) ck.numBars = bar + 1;
            }
        }, paste);
        st.ckBar = bar;
        st.barFollow = false;
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        auto pos = e.getPosition();
        if (barStrip.contains (pos))
        {
            int i = (pos.x - barStrip.getX()) / 26;
            if (e.mods.isPopupMenu())
            {
                barMenu (type() == PatternType::CK ? (st.ckBar / 16) * 16 + i : i);
                return;
            }
            if (type() == PatternType::P3)
            {
                if (e.mods.isShiftDown())
                {
                    // shift-click two bars to set loop
                    if (pendingLoopStart < 0) pendingLoopStart = i;
                    else { int a = juce::jmin (pendingLoopStart, i), b = juce::jmax (pendingLoopStart, i); editP3 ([a, b] (P3Pattern& p) { p.loopStart = (int8_t) a; p.loopEnd = (int8_t) b; }, false); pendingLoopStart = -1; }
                }
                else if (i < p3p()->numBars) st.editBar = i;
            }
            else if (type() == PatternType::CK)
            {
                int bar = (st.ckBar / 16) * 16 + i;
                auto* c = ckp();
                if (c->numBars <= 0 || bar < c->numBars) st.ckBar = bar;
            }
            st.barFollow = false;
            return;
        }

        if (type() == PatternType::P3 && graph.contains (pos))
        {
            dragStart = pos;
            dragStartStep = -1;
            auto flagLane = graph.withTop (graph.getBottom() - 40);
            if (flagLane.contains (pos))
            {
                int step = juce::jlimit (0, 15, (int) ((pos.x - graph.getX()) / (graph.getWidth() / 16.0f)));
                int row = juce::jlimit (0, 3, (pos.y - flagLane.getY() - 4) / 8);
                editBar ([step, row] (P3Bar& b) {
                    auto& s = b.steps[step];
                    if (row == 0) s.gate = ! s.gate; else if (row == 1) s.tie = ! s.tie; else if (row == 2) s.skip = ! s.skip; else s.x = ! s.x;
                }, row == 2);
                return;
            }
            graphDrag (e, true);
            return;
        }

        if (type() == PatternType::CK && ckGrid.contains (pos))
        {
            auto* c = ckp();
            if (c->numRows == 0) return;
            auto area = ckGrid;
            auto labels = area.removeFromLeft (52);
            float rh = juce::jmin (26.0f, area.getHeight() / (float) c->numRows);
            int rIdx = (int) ((area.getBottom() - pos.y) / rh);
            if (rIdx < 0 || rIdx >= c->numRows) return;
            st.ckRow = rIdx;
            if (labels.contains (pos))
            {
                int inst = song().tracks[st.editTrack].instrument;
                if (inst >= 0) proc.audition (inst, c->rows[rIdx], st.newVelo);
                return;
            }
            int col = st.ckPage * 16 + (int) ((pos.x - area.getX()) / (area.getWidth() / 16.0f));
            if (col < ckColumns()) ckToggle (col, c->rows[rIdx], e.mods.isAltDown() || e.mods.isPopupMenu());
        }
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (type() == PatternType::P3 && graph.contains (e.getMouseDownPosition()) && ! graph.withTop (graph.getBottom() - 40).contains (e.getMouseDownPosition()))
            graphDrag (e, false);
    }

    void graphDrag (const juce::MouseEvent& e, bool start)
    {
        auto area = graph.withTrimmedBottom (40).withTrimmedTop (18);
        float cw = area.getWidth() / 16.0f;
        if (start) rowRange (st.p3Row, dragLo, dragHi);
        int lo = dragLo, hi = dragHi;
        auto valueAt = [&] (int y) { float n = 1.0f - juce::jlimit (0.0f, 1.0f, (float) (y - area.getY()) / area.getHeight()); return lo + juce::roundToInt (n * (hi - lo)); };
        auto pos = e.getPosition();
        int step = juce::jlimit (0, 15, (int) ((pos.x - area.getX()) / cw));
        int row = st.p3Row;
        if (start) { dragStartStep = step; dragStartValue = valueAt (pos.y); }

        if (e.mods.isShiftDown() && ! start && dragStartStep >= 0)
        {
            // slope: straight line from drag start to here
            int a = dragStartStep, b = step;
            int va = dragStartValue, vb = valueAt (pos.y);
            editBar ([&] (P3Bar& bar) {
                int lo2 = juce::jmin (a, b), hi2 = juce::jmax (a, b);
                for (int k = lo2; k <= hi2; ++k)
                {
                    float f = a == b ? 1.0f : (float) (k - a) / (float) (b - a);
                    setRowValue (bar.steps[k], row, juce::roundToInt (va + f * (vb - va)));
                }
            }, false);
        }
        else
        {
            int v = valueAt (pos.y);
            editBar ([&] (P3Bar& bar) { setRowValue (bar.steps[step], row, v); }, false);
        }
    }

private:
    juce::OwnedArray<ValueBox> boxes;
    juce::OwnedArray<PanelButton> buttons;
    ValueBox *dirBox, *tbBox, *barsBox, *loopSBox, *loopEBox, *lastBox, *xposeBox, *repsBox, *gbarBox, *auxTypeBox, *auxCcBox;
    ValueBox *ckLastBox, *ckSigBox, *ckViewBox, *ckBarsBox, *ckVeloBox, *ckNoteBox;
    juce::Array<PanelButton*> rowButtons, p3Buttons, subButtons, ckButtons;
    PanelButton *followBtn, *newP3Btn, *newCkBtn;
    juce::Rectangle<int> barStrip, graph, ckGrid;
    juce::Point<int> dragStart;
    int dragStartStep = -1, dragStartValue = 0, dragLo = 0, dragHi = 127;
    int pendingLoopStart = -1;
    int newRowNote = 60;
    bool ckRowHint = false;
};

//==============================================================================
// SCENES page
class ScenesPage : public PageBase
{
public:
    ScenesPage (OrbitProcessor& p, UiState& s) : PageBase (p, s)
    {
        for (int i = 0; i < kNumScenes; ++i)
        {
            auto* ed = names.add (new juce::TextEditor());
            ed->setColour (juce::TextEditor::backgroundColourId, col::screen.brighter (0.05f));
            ed->setColour (juce::TextEditor::textColourId, col::lcd);
            ed->setColour (juce::TextEditor::outlineColourId, col::screenLine);
            ed->onTextChange = [this, i, ed] { auto txt = ed->getText().toStdString(); proc.edit ([&] (Song& s) { copyName (s.scenes[i].name, txt); }); };
            addAndMakeVisible (ed);
            auto* sv = saveBtns.add (new PanelButton ("SAVE"));
            sv->onClick = [this, i] { saveScene (i); };
            addAndMakeVisible (sv);
            auto* rc = recallBtns.add (new PanelButton ("RECALL"));
            rc->onClick = [this, i] { proc.edit ([i] (Song& s) { if (s.scenes[i].used) s.pendingScene = i; }); };
            addAndMakeVisible (rc);
            auto* dl = delBtns.add (new PanelButton ("DELETE"));
            dl->onClick = [this, i] { proc.edit ([i] (Song& s) { s.scenes[i] = Scene(); if (s.currentScene == i) s.currentScene = -1; }); };
            addAndMakeVisible (dl);
        }
        saveNext.setButtonText ("SAVE CURRENT STATE AS NEW SCENE");
        saveNext.onClick = [this] { for (int i = 0; i < kNumScenes; ++i) if (! song().scenes[i].used) { saveScene (i); break; } };
        addAndMakeVisible (saveNext);
    }

    void saveScene (int i)
    {
        proc.edit ([i] (Song& s) {
            auto& sc = s.scenes[i];
            bool wasUsed = sc.used;
            sc.used = true;
            if (! wasUsed) copyName (sc.name, "scene " + std::to_string (i + 1));
            for (int t = 0; t < kNumTracks; ++t)
            {
                int pat = s.tracks[t].pendingPattern != -2 ? s.tracks[t].pendingPattern : s.tracks[t].pattern;
                sc.pattern[t] = (int8_t) pat;
                sc.active[t] = s.tracks[t].active;
            }
            s.currentScene = i;
        });
    }

    juce::String encoderText (int i) override { return song().scenes[i].used ? "S" + juce::String (i + 1) : ""; }
    void encoderDelta (int, int, bool) override {}
    int keyState (int i) override { auto& s = song(); return s.currentScene == i ? 1 : s.scenes[i].used ? 2 : 0; }
    void keyPress (int i, const juce::ModifierKeys& m) override
    {
        if (m.isShiftDown()) saveScene (i);
        else proc.edit ([i] (Song& s) { if (s.scenes[i].used) s.pendingScene = i; });
    }
    juce::Colour ledColour (int i) override
    {
        if (song().pendingScene == i) return col::amber;
        if (song().currentScene == i) return col::green;
        return juce::Colours::transparentBlack;
    }

    void refresh() override
    {
        for (int i = 0; i < kNumScenes; ++i)
        {
            auto& sc = song().scenes[i];
            if (! names[i]->hasKeyboardFocus (true))
                names[i]->setText (juce::String::fromUTF8 (sc.name), juce::dontSendNotification);
            names[i]->setEnabled (sc.used);
            recallBtns[i]->setEnabled (sc.used);
            delBtns[i]->setEnabled (sc.used);
            recallBtns[i]->lit = song().currentScene == i || song().pendingScene == i;
            recallBtns[i]->ledColour = song().pendingScene == i ? col::amber : col::green;
            recallBtns[i]->repaint();
        }
        repaint();
    }

    void resized() override
    {
        auto r = getLocalBounds();
        saveNext.setBounds (r.removeFromTop (28).removeFromLeft (300).reduced (2));
        r.removeFromTop (6);
        int rowH = juce::jmin (24, r.getHeight() / 8);
        for (int i = 0; i < kNumScenes; ++i)
        {
            auto half = i < 8 ? r.withWidth (r.getWidth() / 2) : r.withTrimmedLeft (r.getWidth() / 2);
            auto row = half.withY (r.getY() + (i % 8) * (rowH + 22)).withHeight (rowH).reduced (4, 0);
            row.removeFromLeft (30);
            names[i]->setBounds (row.removeFromLeft (150));
            row.removeFromLeft (6);
            saveBtns[i]->setBounds (row.removeFromLeft (60).reduced (1));
            recallBtns[i]->setBounds (row.removeFromLeft (70).reduced (1));
            delBtns[i]->setBounds (row.removeFromLeft (66).reduced (1));
            rowRects[i] = half.withY (r.getY() + (i % 8) * (rowH + 22)).withHeight (rowH + 20).reduced (4, 0);
        }
    }

    void paint (juce::Graphics& g) override
    {
        auto& s = song();
        for (int i = 0; i < kNumScenes; ++i)
        {
            auto rr = rowRects[i];
            auto& sc = s.scenes[i];
            g.setColour (s.currentScene == i ? col::green : s.pendingScene == i ? col::amber : col::lcdDim);
            g.setFont (juce::FontOptions (14.0f, juce::Font::bold));
            g.drawText (juce::String (i + 1), rr.getX(), rr.getY(), 28, 24, juce::Justification::centredLeft);
            if (! sc.used) continue;
            juce::String summary;
            for (int t = 0; t < kNumTracks; ++t)
                if (sc.pattern[t] >= 0) summary << "T" << (t + 1) << ":P" << (sc.pattern[t] + 1) << (sc.active[t] ? "" : "m") << "  ";
            g.setColour (col::textDim);
            g.setFont (juce::FontOptions (10.0f));
            g.drawText (summary, rr.getX() + 30, rr.getY() + 25, rr.getWidth() - 30, 14, juce::Justification::centredLeft, true);
        }
        g.setColour (col::lcdDim);
        g.setFont (juce::FontOptions (11.0f));
        g.drawText ("Scenes store each track's pattern and mute state. Recall switches at the next global bar.  Keys: recall, shift+key: save.",
                    getLocalBounds().removeFromBottom (16), juce::Justification::centred);
    }

private:
    juce::OwnedArray<juce::TextEditor> names;
    juce::OwnedArray<PanelButton> saveBtns, recallBtns, delBtns;
    PanelButton saveNext;
    juce::Rectangle<int> rowRects[kNumScenes];
};

//==============================================================================
// INSTRUMENTS page
class InstrumentsPage : public PageBase
{
public:
    struct Row : public juce::Component
    {
        Row (InstrumentsPage& o, int idx) : owner (o), index (idx)
        {
            name.setColour (juce::TextEditor::backgroundColourId, col::screen.brighter (0.05f));
            name.setColour (juce::TextEditor::textColourId, col::lcd);
            name.setColour (juce::TextEditor::outlineColourId, col::screenLine);
            name.onTextChange = [this] { auto t = name.getText().toStdString(); owner.proc.edit ([&] (Song& s) { copyName (s.instruments[index].name, t); }); };
            addAndMakeVisible (name);
            styleCombo (port);
            port.onChange = [this] { portChanged(); };
            addAndMakeVisible (port);

            auto init = [this] (ValueBox& b, std::function<int (const Instrument&)> g, std::function<void (Instrument&, int)> s) {
                b.get = [this, g] { return g (owner.song().instruments[index]); };
                b.set = [this, s] (int v) { owner.proc.edit ([&] (Song& so) { s (so.instruments[index], v); }); };
                addAndMakeVisible (b);
            };
            init (chan, [] (const Instrument& i) { return (int) i.channel; }, [] (Instrument& i, int v) { i.channel = (uint8_t) v; });
            init (noX, [] (const Instrument& i) { return i.noXpose ? 1 : 0; }, [] (Instrument& i, int v) { i.noXpose = v != 0; });
            init (noF, [] (const Instrument& i) { return i.noFts ? 1 : 0; }, [] (Instrument& i, int v) { i.noFts = v != 0; });
            init (defNote, [] (const Instrument& i) { return i.defaultNote; }, [] (Instrument& i, int v) { i.defaultNote = v; });
            init (defType, [] (const Instrument& i) { return i.defaultType == PatternType::CK ? 1 : 0; }, [] (Instrument& i, int v) { i.defaultType = v ? PatternType::CK : PatternType::P3; });
            auto onOff = [] (int v) { return v ? juce::String ("on") : juce::String ("off"); };
            noX.format = onOff; noF.format = onOff;
            defNote.format = [] (int v) { return v < 0 ? juce::String ("root") : noteName (v); };
            defType.format = [] (int v) { return v ? juce::String ("CK") : juce::String ("P3"); };
            del.setButtonText ("DELETE");
            del.onClick = [this] {
                owner.proc.edit ([this] (Song& s) {
                    s.instruments[index] = Instrument();
                    for (auto& t : s.tracks) if (t.instrument == index) t.instrument = -1;
                });
                owner.proc.updateInstrumentPorts();
            };
            addAndMakeVisible (del);
            addAndMakeVisible (status);
            styleLabel (status, 11.0f, col::textDim);
        }

        void portChanged()
        {
            int id = port.getSelectedId();
            if (id == 0) return;
            juce::String dev = id == 1 ? juce::String() : port.getItemText (port.getSelectedItemIndex());
            auto std = dev.toStdString();
            owner.proc.edit ([&] (Song& s) {
                std::memset (s.instruments[index].port, 0, sizeof (s.instruments[index].port));
                std::strncpy (s.instruments[index].port, std.c_str(), sizeof (s.instruments[index].port) - 1);
            });
            owner.proc.updateInstrumentPorts();
        }

        void refresh (const juce::StringArray& devices)
        {
            auto& in = owner.song().instruments[index];
            if (! name.hasKeyboardFocus (true)) name.setText (juce::String::fromUTF8 (in.name), juce::dontSendNotification);
            if (! port.isPopupActive())
            {
                port.clear (juce::dontSendNotification);
                port.addItem ("Ableton (host)", 1);
                juce::String cur = juce::String::fromUTF8 (in.port);
                int sel = 1;
                for (int d = 0; d < devices.size(); ++d)
                {
                    port.addItem (devices[d], d + 2);
                    if (devices[d] == cur) sel = d + 2;
                }
                if (cur.isNotEmpty() && sel == 1) { port.addItem (cur + " (missing)", 999); sel = 999; }
                port.setSelectedId (sel, juce::dontSendNotification);
            }
            status.setText (owner.proc.portStatus (index), juce::dontSendNotification);
            for (auto* b : { &chan, &noX, &noF, &defNote, &defType }) b->repaint();
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (0, 2);
            r.removeFromLeft (28);
            name.setBounds (r.removeFromLeft (150)); r.removeFromLeft (4);
            port.setBounds (r.removeFromLeft (230)); r.removeFromLeft (4);
            chan.setBounds (r.removeFromLeft (64)); r.removeFromLeft (4);
            noX.setBounds (r.removeFromLeft (84)); r.removeFromLeft (4);
            noF.setBounds (r.removeFromLeft (76)); r.removeFromLeft (4);
            defNote.setBounds (r.removeFromLeft (96)); r.removeFromLeft (4);
            defType.setBounds (r.removeFromLeft (84)); r.removeFromLeft (4);
            del.setBounds (r.removeFromLeft (66)); r.removeFromLeft (6);
            status.setBounds (r);
        }

        void paint (juce::Graphics& g) override
        {
            g.setColour (col::lcd);
            g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
            g.drawText (juce::String (index + 1), 0, 0, 26, getHeight(), juce::Justification::centredLeft);
        }

        InstrumentsPage& owner;
        int index;
        juce::TextEditor name;
        juce::ComboBox port;
        ValueBox chan { "CH", 1, 16 }, noX { "NO XPOS", 0, 1 }, noF { "NO FTS", 0, 1 }, defNote { "DEF NOTE", -1, 127 }, defType { "DEF PAT", 0, 1 };
        PanelButton del;
        juce::Label status;
    };

    InstrumentsPage (OrbitProcessor& p, UiState& s) : PageBase (p, s), ctl (p, s)
    {
        addBtn.setButtonText ("CREATE NEW INSTRUMENT");
        addBtn.onClick = [this] {
            int used = 0;
            for (auto& in : song().instruments) if (in.used) ++used;
            int newIdx = -1;
            proc.edit ([&] (Song& so) { newIdx = so.addInstrument (("Inst " + std::to_string (used + 1)).c_str(), juce::jlimit (1, 16, used + 1)); });
            if (newIdx >= 0 && song().tracks[st.editTrack].instrument < 0)
                proc.edit ([&] (Song& so) { so.tracks[st.editTrack].instrument = newIdx; });
            proc.updateInstrumentPorts();
        };
        addAndMakeVisible (addBtn);
        refreshBtn.setButtonText ("RESCAN MIDI PORTS");
        refreshBtn.onClick = [this] { proc.refreshMidiDevices(); };
        addAndMakeVisible (refreshBtn);
        latency.get = [this] { return juce::roundToInt (proc.directLatencyMs.load()); };
        latency.set = [this] (int v) { proc.directLatencyMs.store ((float) v); };
        latency.format = [] (int v) { return juce::String (v) + " ms"; };
        latency.setTooltip ("Delay added to direct MIDI port output so it lines up with Ableton's audio (try your audio buffer latency).");
        addAndMakeVisible (latency);
        for (int i = 0; i < kMaxInstruments; ++i)
        {
            auto* r = rows.add (new Row (*this, i));
            content.addChildComponent (r);
        }
        viewport.setViewedComponent (&content, false);
        viewport.setScrollBarsShown (true, false);
        addAndMakeVisible (viewport);
    }

    juce::String encoderText (int i) override { return ctl.encoderText (i); }
    void encoderDelta (int i, int d, bool c) override { ctl.encoderDelta (i, d, c); }
    void encoderClick (int i, const juce::ModifierKeys& m) override { ctl.encoderClick (i, m); }
    int keyState (int i) override { return ctl.keyState (i); }
    void keyPress (int i, const juce::ModifierKeys& m) override { ctl.keyPress (i, m); }
    juce::Colour ledColour (int i) override { return ctl.ledColour (i); }

    void refresh() override
    {
        auto devices = proc.midiDeviceNames();
        int y = 0;
        for (int i = 0; i < kMaxInstruments; ++i)
        {
            bool used = song().instruments[i].used;
            rows[i]->setVisible (used);
            if (! used) continue;
            rows[i]->setBounds (0, y, content.getWidth(), 28);
            rows[i]->refresh (devices);
            y += 30;
        }
        content.setSize (viewport.getWidth() - 10, juce::jmax (y, 10));
        latency.repaint();
    }

    void resized() override
    {
        auto r = getLocalBounds();
        auto top = r.removeFromTop (28);
        addBtn.setBounds (top.removeFromLeft (220).reduced (2));
        refreshBtn.setBounds (top.removeFromLeft (180).reduced (2));
        top.removeFromLeft (10);
        latency.setBounds (top.removeFromLeft (200).reduced (2));
        r.removeFromTop (4);
        auto header = r.removeFromTop (16);
        headerRect = header;
        r.removeFromBottom (36);
        viewport.setBounds (r);
        content.setSize (r.getWidth() - 10, content.getHeight());
        refresh();
    }

    void paint (juce::Graphics& g) override
    {
        g.setColour (col::textDim);
        g.setFont (juce::FontOptions (10.0f));
        auto h = headerRect;
        h.removeFromLeft (28);
        const std::pair<int, const char*> cols[] = { { 154, "NAME" }, { 234, "PORT" }, { 68, "CHANNEL" }, { 88, "" }, { 80, "" }, { 100, "" }, { 88, "" }, { 72, "" }, { 200, "STATUS" } };
        for (auto& c : cols) g.drawText (c.second, h.removeFromLeft (c.first), juce::Justification::centredLeft);
        g.setColour (col::lcdDim);
        g.setFont (juce::FontOptions (11.0f));
        auto foot = getLocalBounds().removeFromBottom (34);
        g.drawFittedText ("PORT \"Ableton (host)\" sends MIDI out of the plugin into Ableton (route another track's MIDI From to this track). "
                          "Picking a MIDI interface sends straight to that port on the instrument's channel, so one plugin can drive many synths. "
                          "If a port shows busy, turn off that port's Track/Sync output in Ableton's MIDI preferences.",
                          foot, juce::Justification::centredLeft, 3);
    }

    juce::Rectangle<int> headerRect;
    TrackStepControls ctl;
    PanelButton addBtn, refreshBtn;
    ValueBox latency { "DIRECT OUT DELAY", 0, 500 };
    juce::Viewport viewport;
    juce::Component content;
    juce::OwnedArray<Row> rows;
};

std::unique_ptr<PageBase> makeTracksPage (OrbitProcessor& p, UiState& s)      { return std::make_unique<TracksPage> (p, s); }
std::unique_ptr<PageBase> makePatternPage (OrbitProcessor& p, UiState& s)     { return std::make_unique<PatternPage> (p, s); }
std::unique_ptr<PageBase> makeScenesPage (OrbitProcessor& p, UiState& s)      { return std::make_unique<ScenesPage> (p, s); }
std::unique_ptr<PageBase> makeInstrumentsPage (OrbitProcessor& p, UiState& s) { return std::make_unique<InstrumentsPage> (p, s); }
} // namespace ui
