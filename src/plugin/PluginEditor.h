#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "EditorPanels.h"

class OrbitEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit OrbitEditor (OrbitProcessor&);
    ~OrbitEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;

private:
    void timerCallback() override;
    void showPage (ui::Page p);
    ui::PageBase* currentPage();

    OrbitProcessor& proc;
    ui::UiState st;
    ui::Page shownPage = ui::Page::Pattern;

    std::unique_ptr<ui::PageBase> tracksPage, patternPage, scenesPage, instrumentsPage;

    ui::PanelButton pageTracks { "TRACKS" }, pagePattern { "PATTERN" }, pageScenes { "SCENES" }, pageInstr { "INSTR" };
    ui::PanelButton flagTie { "TIE" }, flagSkip { "SKIP" }, flagX { "X" }, soloBtn { "SOLO" }, playBtn { "RUN" };
    ui::ValueBox trackBox { "TRACK", 1, orbit::kNumTracks };
    ui::ValueBox swingBox { "SWING", 0, 16 }, gbarBox { "GBAR", 1, 64 }, xposeBox { "XPOSE", -24, 24 };
    ui::ValueBox rootBox { "ROOT", 0, 11 }, scaleBox { "FTS", 0, 14 }, postBox { "FTS/XP", 0, 1 }, bpmBox { "BPM", 20, 300 };

    juce::OwnedArray<ui::StepEncoder> encoders;
    juce::OwnedArray<ui::StepKey> keys;
    juce::Rectangle<int> screenRect, headerRect, panelRect;
    juce::TooltipWindow tooltips { this, 600 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (OrbitEditor)
};
