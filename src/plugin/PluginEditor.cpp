#include "PluginEditor.h"
#include "Scales.h"

using namespace orbit;

OrbitEditor::OrbitEditor (OrbitProcessor& p) : AudioProcessorEditor (&p), proc (p)
{
    tracksPage = ui::makeTracksPage (proc, st);
    patternPage = ui::makePatternPage (proc, st);
    scenesPage = ui::makeScenesPage (proc, st);
    instrumentsPage = ui::makeInstrumentsPage (proc, st);
    for (auto* pg : { tracksPage.get(), patternPage.get(), scenesPage.get(), instrumentsPage.get() })
        addChildComponent (pg);

    auto pageBtn = [this] (ui::PanelButton& b, ui::Page pg) { b.onClick = [this, pg] { st.page = pg; }; addAndMakeVisible (b); };
    pageBtn (pageTracks, ui::Page::Tracks);
    pageBtn (pagePattern, ui::Page::Pattern);
    pageBtn (pageScenes, ui::Page::Scenes);
    pageBtn (pageInstr, ui::Page::Instruments);

    auto flagBtn = [this] (ui::PanelButton& b, ui::FlagMode f) {
        b.onClick = [this, f] { st.flag = st.flag == f ? ui::FlagMode::Gate : f; if (st.p3Row >= 4) st.p3Row = 0; };
        addAndMakeVisible (b);
    };
    flagBtn (flagTie, ui::FlagMode::Tie);
    flagBtn (flagSkip, ui::FlagMode::Skip);
    flagBtn (flagX, ui::FlagMode::X);

    soloBtn.onClick = [this] {
        bool shift = juce::ModifierKeys::currentModifiers.isShiftDown();
        proc.edit ([shift] (Song& s) { s.soloMode = ! s.soloMode; if (shift) for (auto& t : s.tracks) t.solo = false; });
    };
    soloBtn.setTooltip ("Toggle solo mode (shift-click also clears all solos). In solo mode the track keys pick soloed tracks.");
    addAndMakeVisible (soloBtn);

    playBtn.onClick = [this] { proc.internalPlay.store (! proc.internalPlay.load()); };
    playBtn.setTooltip ("Internal clock run/stop (only used when there is no host transport, e.g. the standalone app)");
    addChildComponent (playBtn);

    trackBox.get = [this] { return st.editTrack + 1; };
    trackBox.set = [this] (int v) { st.editTrack = v - 1; };
    addAndMakeVisible (trackBox);

    auto bindSong = [this] (ui::ValueBox& b, std::function<int (const Song&)> g, std::function<void (Song&, int)> s) {
        b.get = [this, g] { return g (proc.song()); };
        b.set = [this, s] (int v) { proc.edit ([&] (Song& so) { s (so, v); }); };
        addAndMakeVisible (b);
    };
    bindSong (swingBox, [] (const Song& s) { return s.swing; }, [] (Song& s, int v) { s.swing = v; });
    bindSong (gbarBox, [] (const Song& s) { return s.work.gbar; }, [] (Song& s, int v) { s.work.gbar = v; });
    bindSong (xposeBox, [] (const Song& s) { return s.work.xpose; }, [] (Song& s, int v) { s.work.xpose = v; });
    bindSong (rootBox, [] (const Song& s) { return s.work.ftsRoot; }, [] (Song& s, int v) { s.work.ftsRoot = v; });
    bindSong (scaleBox, [] (const Song& s) { return s.work.ftsScale; }, [] (Song& s, int v) { s.work.ftsScale = v; });
    bindSong (postBox, [] (const Song& s) { return s.work.ftsPost ? 1 : 0; }, [] (Song& s, int v) { s.work.ftsPost = v != 0; });
    scaleBox.maxV = numScales() - 1;
    rootBox.format = [] (int v) { return juce::String (noteNameOnly (v)); };
    scaleBox.format = [] (int v) { return juce::String (scaleName (v)); };
    postBox.format = [] (int v) { return v ? juce::String ("post") : juce::String ("pre"); };
    gbarBox.setTooltip ("Global bar length in 16th steps: pattern and scene changes happen on this boundary");
    postBox.setTooltip ("post: key follows the scene transpose. pre: notes are transposed, then forced into the scale");
    swingBox.setTooltip ("16th note swing, 0 = straight, 16 = triplet shuffle");

    bpmBox.get = [this] { return juce::roundToInt (proc.internalBpm.load()); };
    bpmBox.set = [this] (int v) { proc.internalBpm.store ((double) v); };
    addChildComponent (bpmBox);

    for (int i = 0; i < 16; ++i)
    {
        auto* e = encoders.add (new ui::StepEncoder());
        e->onDelta = [this, i] (int d, bool coarse) { if (auto* pg = currentPage()) pg->encoderDelta (i, d, coarse); };
        e->onClick = [this, i] (const juce::ModifierKeys& m) {
            if (auto* pg = currentPage())
            {
                if (st.page == ui::Page::Pattern && m.isAltDown())
                {
                    pg->encoderClick (i, juce::ModifierKeys());
                    return;
                }
                pg->encoderClick (i, m);
            }
        };
        addAndMakeVisible (e);
        auto* k = keys.add (new ui::StepKey());
        k->onPress = [this, i] (const juce::ModifierKeys& m) { if (auto* pg = currentPage()) pg->keyPress (i, m); };
        addAndMakeVisible (k);
    }

    setWantsKeyboardFocus (true);
    setResizable (true, true);
    setResizeLimits (1100, 720, 1800, 1200);
    setSize (1200, 760);
    showPage (st.page);
    startTimerHz (30);
}

OrbitEditor::~OrbitEditor() { stopTimer(); }

ui::PageBase* OrbitEditor::currentPage()
{
    switch (st.page)
    {
        case ui::Page::Tracks:      return tracksPage.get();
        case ui::Page::Pattern:     return patternPage.get();
        case ui::Page::Scenes:      return scenesPage.get();
        case ui::Page::Instruments: return instrumentsPage.get();
    }
    return patternPage.get();
}

void OrbitEditor::showPage (ui::Page p)
{
    shownPage = p;
    tracksPage->setVisible (p == ui::Page::Tracks);
    patternPage->setVisible (p == ui::Page::Pattern);
    scenesPage->setVisible (p == ui::Page::Scenes);
    instrumentsPage->setVisible (p == ui::Page::Instruments);
    pageTracks.lit = p == ui::Page::Tracks;
    pagePattern.lit = p == ui::Page::Pattern;
    pageScenes.lit = p == ui::Page::Scenes;
    pageInstr.lit = p == ui::Page::Instruments;
    for (auto* b : { &pageTracks, &pagePattern, &pageScenes, &pageInstr }) { b->ledColour = ui::col::green; b->repaint(); }
    if (auto* pg = currentPage()) pg->refresh();
    repaint();
}

void OrbitEditor::timerCallback()
{
    if (st.page != shownPage) showPage (st.page);
    st.editTrack = juce::jlimit (0, kNumTracks - 1, st.editTrack);

    const bool internal = ! proc.hostHasTransport.load();
    playBtn.setVisible (internal);
    bpmBox.setVisible (internal);
    playBtn.lit = proc.internalPlay.load();
    playBtn.ledColour = ui::col::green;

    const bool onPattern = st.page == ui::Page::Pattern;
    for (auto* b : { &flagTie, &flagSkip, &flagX }) b->setVisible (onPattern);
    flagTie.lit = st.flag == ui::FlagMode::Tie;
    flagSkip.lit = st.flag == ui::FlagMode::Skip;
    flagX.lit = st.flag == ui::FlagMode::X;
    flagTie.ledColour = ui::col::amber; flagSkip.ledColour = ui::col::amber; flagX.ledColour = ui::col::amber;
    soloBtn.lit = proc.song().soloMode;
    soloBtn.ledColour = ui::col::amber;

    if (auto* pg = currentPage())
    {
        pg->refresh();
        for (int i = 0; i < 16; ++i)
        {
            auto t = pg->encoderText (i);
            auto led = pg->ledColour (i);
            if (encoders[i]->text != t || encoders[i]->led != led) { encoders[i]->text = t; encoders[i]->led = led; encoders[i]->repaint(); }
            int ks = pg->keyState (i);
            auto cap = pg->keyCaption (i);
            if (keys[i]->state != ks || keys[i]->caption != cap) { keys[i]->state = ks; keys[i]->caption = cap; keys[i]->repaint(); }
        }
    }
    for (auto* c : getChildren())
        if (auto* vb = dynamic_cast<ui::ValueBox*> (c)) vb->repaint();
    for (auto* b : { &flagTie, &flagSkip, &flagX, &soloBtn, &playBtn }) b->repaint();
    repaint (headerRect);
}

bool OrbitEditor::keyPressed (const juce::KeyPress& k)
{
    if (k == juce::KeyPress::spaceKey && ! proc.hostHasTransport.load())
    {
        proc.internalPlay.store (! proc.internalPlay.load());
        return true;
    }
    if (k.getKeyCode() == juce::KeyPress::F1Key) { st.page = ui::Page::Tracks; return true; }
    if (k.getKeyCode() == juce::KeyPress::F2Key) { st.page = ui::Page::Pattern; return true; }
    if (k.getKeyCode() == juce::KeyPress::F3Key) { st.page = ui::Page::Scenes; return true; }
    if (k.getKeyCode() == juce::KeyPress::F4Key) { st.page = ui::Page::Instruments; return true; }
    if (k == juce::KeyPress::upKey)   { st.editTrack = juce::jmax (0, st.editTrack - 1); return true; }
    if (k == juce::KeyPress::downKey) { st.editTrack = juce::jmin (kNumTracks - 1, st.editTrack + 1); return true; }
    return false;
}

void OrbitEditor::paint (juce::Graphics& g)
{
    // panel
    juce::ColourGradient bg (ui::col::panelHi, 0, 0, ui::col::panel, 0, (float) getHeight(), false);
    g.setGradientFill (bg);
    g.fillAll();

    // header
    auto h = headerRect;
    g.setColour (ui::col::text);
    g.setFont (juce::FontOptions (22.0f, juce::Font::bold));
    g.drawText ("ORBIT", h.removeFromLeft (84), juce::Justification::centredLeft);
    g.setColour (ui::col::textDim);
    g.setFont (juce::FontOptions (11.0f));
    g.drawText ("STEP + EVENT SEQUENCER", h.removeFromLeft (150), juce::Justification::centredLeft);

    // transport readout
    auto tick = (int64_t) proc.engine().currentTick;
    int bar = (int) (tick / kWholeNoteTicks) + 1;
    int beat = (int) ((tick % kWholeNoteTicks) / kPPQN) + 1;
    int six = (int) ((tick % kPPQN) / kTicksPer16th) + 1;
    auto readout = juce::Rectangle<int> (h.getX(), h.getY() + 6, 190, h.getHeight() - 12);
    g.setColour (ui::col::screen);
    g.fillRoundedRectangle (readout.toFloat(), 4.0f);
    g.setColour (proc.engine().playing ? ui::col::green : ui::col::lcdDim);
    g.setFont (juce::FontOptions (15.0f, juce::Font::bold));
    juce::String rt = (proc.engine().playing ? juce::String (juce::CharPointer_UTF8 ("\xe2\x96\xb6 ")) : juce::String (juce::CharPointer_UTF8 ("\xe2\x96\xa0 ")))
                      + juce::String (bar) + "." + juce::String (beat) + "." + juce::String (six)
                      + "   " + juce::String (proc.displayBpm.load(), 1);
    g.drawText (rt, readout.reduced (8, 0), juce::Justification::centredLeft);
    g.setColour (ui::col::textDim);
    g.setFont (juce::FontOptions (10.0f));
    g.drawText (proc.hostHasTransport.load() ? "HOST SYNC" : "INTERNAL", readout.getRight() + 4, readout.getY(), 70, readout.getHeight(), juce::Justification::centredLeft);

    // scene indicator
    auto& s = proc.song();
    juce::String sceneTxt = s.currentScene >= 0 ? "SCENE " + juce::String (s.currentScene + 1) + " " + juce::String::fromUTF8 (s.scenes[s.currentScene].name) : "WORKSCENE";
    if (s.pendingScene >= 0) sceneTxt << "  > " << (s.pendingScene + 1);
    g.setColour (ui::col::lcdDim);
    g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
    g.drawFittedText (sceneTxt, soloBtn.getX(), soloBtn.getY() - 40, soloBtn.getWidth(), 36, juce::Justification::centredLeft, 2);

    // screen bezel
    g.setColour (juce::Colour (0xff0a0b0c));
    g.fillRoundedRectangle (screenRect.toFloat().expanded (6.0f), 8.0f);
    g.setColour (ui::col::screen);
    g.fillRoundedRectangle (screenRect.toFloat().expanded (2.0f), 4.0f);

    // control panel separator + labels
    g.setColour (juce::Colour (0x22000000));
    g.fillRect (panelRect.withHeight (2));
    g.setColour (ui::col::textDim);
    g.setFont (juce::FontOptions (10.0f));
    juce::String encLabel, keyLabel;
    switch (st.page)
    {
        case ui::Page::Pattern:
            encLabel = "STEP ENCODERS";
            keyLabel = st.p3Row >= 4 ? "AUX ON/OFF" : st.flag == ui::FlagMode::Tie ? "TIE" : st.flag == ui::FlagMode::Skip ? "SKIP" : st.flag == ui::FlagMode::X ? "X (NO TRANSPOSE)" : "GATE";
            break;
        case ui::Page::Scenes: encLabel = "SCENES"; keyLabel = "RECALL (SHIFT: SAVE)"; break;
        default: encLabel = "PATTERN SELECT (CLICK: EDIT TRACK)"; keyLabel = "TRACK ACTIVE (SHIFT: SOLO)"; break;
    }
    g.drawText (encLabel, panelRect.getX() + 8, panelRect.getY() + 4, 300, 12, juce::Justification::left);
    g.drawText (keyLabel, panelRect.getX() + 8, keys[0]->getY() - 14, 300, 12, juce::Justification::left);
}

void OrbitEditor::resized()
{
    auto r = getLocalBounds().reduced (10, 6);
    headerRect = r.removeFromTop (40);
    {
        auto h = headerRect;
        h.removeFromLeft (84 + 150 + 190 + 76);
        auto place = [&h] (juce::Component& c, int w) { c.setBounds (h.removeFromLeft (w).reduced (2, 8)); };
        place (playBtn, 54); place (bpmBox, 74);
        place (swingBox, 76); place (gbarBox, 70); place (xposeBox, 80); place (rootBox, 66); place (scaleBox, 132); place (postBox, 88);
    }

    panelRect = r.removeFromBottom (210);
    auto left = r.removeFromLeft (96);
    r.removeFromLeft (10);
    screenRect = r.reduced (6, 8);

    auto lb = left.reduced (2, 8);
    for (auto* b : { &pageTracks, &pagePattern, &pageScenes, &pageInstr })
        b->setBounds (lb.removeFromTop (34).reduced (0, 2));
    lb.removeFromTop (10);
    trackBox.setBounds (lb.removeFromTop (26).reduced (0, 1));
    lb.removeFromTop (14);
    for (auto* b : { &flagTie, &flagSkip, &flagX })
        b->setBounds (lb.removeFromTop (32).reduced (0, 2));
    soloBtn.setBounds (lb.removeFromBottom (32).reduced (0, 2));

    for (auto* pg : { tracksPage.get(), patternPage.get(), scenesPage.get(), instrumentsPage.get() })
        pg->setBounds (screenRect.reduced (6, 4));

    auto pr = panelRect.reduced (110, 0).withTrimmedTop (18);
    pr.setX (screenRect.getX());
    pr.setWidth (screenRect.getWidth());
    float cw = pr.getWidth() / 16.0f;
    for (int i = 0; i < 16; ++i)
    {
        int x = pr.getX() + (int) (i * cw);
        int w = (int) cw;
        int knob = juce::jmin (w - 6, 74);
        encoders[i]->setBounds (x + (w - knob) / 2, pr.getY(), knob, knob + 26);
        keys[i]->setBounds (x + 3, pr.getY() + knob + 36, w - 6, juce::jmin (48, pr.getBottom() - (pr.getY() + knob + 36) - 4));
    }
}
