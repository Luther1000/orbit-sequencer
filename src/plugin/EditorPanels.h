// Orbit Sequencer - editor pages and shared widgets
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"

namespace ui
{
// ---- colours -------------------------------------------------------------------
namespace col
{
    const juce::Colour panel     { 0xff202226 };
    const juce::Colour panelHi   { 0xff2b2e33 };
    const juce::Colour screen    { 0xff0d1512 };
    const juce::Colour screenLine{ 0xff1f3a30 };
    const juce::Colour lcd       { 0xff7dffc4 };
    const juce::Colour lcdDim    { 0xff3c7a5f };
    const juce::Colour amber     { 0xffffb341 };
    const juce::Colour red       { 0xffff4a3d };
    const juce::Colour green     { 0xff46e07a };
    const juce::Colour key       { 0xffd9d9d4 };
    const juce::Colour text      { 0xffe6e6e0 };
    const juce::Colour textDim   { 0xff8a8d93 };
}

juce::String noteName (int n);          // 60 -> "C 5" (manual convention: 0 = C 0)
juce::String lengthText (int len48);    // P3 length display

// ---- shared editor state ---------------------------------------------------------
enum class Page { Tracks, Pattern, Scenes, Instruments };
enum class FlagMode { Gate, Tie, Skip, X };

struct UiState
{
    Page page = Page::Pattern;
    int editTrack = 0;
    int p3Row = 0;               // 0 note,1 velo,2 length,3 delay,4..7 aux A-D
    FlagMode flag = FlagMode::Gate;
    int editBar = 0;
    bool barFollow = true;
    uint16_t gang = 0;           // P3 step gang mask
    int ckRow = 0;               // index into CK pattern rows
    int ckSub = 0;               // 0 velo, 1 length, 2 delay
    int ckBar = 0;
    int ckPage = 0;              // when view has more than 16 columns
    int newVelo = 100;           // velocity for new CK notes ("knob A")
    std::vector<uint8_t> patternClipboard;
    bool hasP3Bar = false;            // bar clipboard (right-click a bar number)
    orbit::P3Bar p3BarClip;
    bool hasCkBar = false;
    std::vector<orbit::CkEvent> ckBarClip; // ticks relative to bar start
};

// ---- per-page mapping of the 16 encoders / keys ------------------------------------
struct StepControls
{
    virtual ~StepControls() = default;
    virtual juce::String encoderText (int i) = 0;
    virtual void encoderDelta (int i, int delta, bool coarse) = 0;
    virtual void encoderClick (int i, const juce::ModifierKeys& m) { juce::ignoreUnused (i, m); }
    virtual int keyState (int i) = 0;   // 0 off, 1 lit, 2 half-lit
    virtual void keyPress (int i, const juce::ModifierKeys& m) = 0;
    virtual juce::Colour ledColour (int i) = 0; // LED under the encoder (transparent = off)
    virtual juce::String keyCaption (int i) { return juce::String (i + 1); }
};

// ---- widgets --------------------------------------------------------------------
class StepEncoder : public juce::Component
{
public:
    std::function<void (int delta, bool coarse)> onDelta;
    std::function<void (const juce::ModifierKeys&)> onClick;
    juce::String text;
    juce::Colour led = juce::Colours::transparentBlack;

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

private:
    float accum = 0.0f;
    int lastY = 0;
    bool dragged = false;
    float angle = 0.0f;
    float wheelAccum = 0.0f;
};

class StepKey : public juce::Component
{
public:
    std::function<void (const juce::ModifierKeys&)> onPress;
    int state = 0;
    juce::String caption;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent& e) override { if (onPress) onPress (e.mods); }
};

class PanelButton : public juce::TextButton
{
public:
    PanelButton (const juce::String& t = {}) : juce::TextButton (t) {}
    bool lit = false;
    juce::Colour ledColour = col::red;
    void paintButton (juce::Graphics&, bool over, bool down) override;
};

// Compact numeric field: drag vertically or use the wheel to change, double-click for a menu of values.
class ValueBox : public juce::Component, public juce::SettableTooltipClient
{
public:
    ValueBox (const juce::String& nm, int mn, int mx) : name (nm), minV (mn), maxV (mx) {}
    juce::String name;
    int minV, maxV;
    std::function<int()> get;
    std::function<void (int)> set;
    std::function<juce::String (int)> format;
    bool listMenu = false; // double-click shows all values in a popup

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
private:
    void change (int d);
    int lastY = 0;
    float accum = 0.0f, wheelAccum = 0.0f;
};

// ---- pages ----------------------------------------------------------------------
class PageBase : public juce::Component, public StepControls
{
public:
    PageBase (OrbitProcessor& p, UiState& s) : proc (p), st (s) {}
    virtual void refresh() {}  // called ~30 Hz
protected:
    OrbitProcessor& proc;
    UiState& st;
    const orbit::Song& song() const { return proc.song(); }
};

std::unique_ptr<PageBase> makeTracksPage (OrbitProcessor&, UiState&);
std::unique_ptr<PageBase> makePatternPage (OrbitProcessor&, UiState&);
std::unique_ptr<PageBase> makeScenesPage (OrbitProcessor&, UiState&);
std::unique_ptr<PageBase> makeInstrumentsPage (OrbitProcessor&, UiState&);

void styleCombo (juce::ComboBox&);
void styleLabel (juce::Label&, float size = 13.0f, juce::Colour c = col::text);
} // namespace ui
