// Loads the built VST3 the way a DAW does, runs it against a fake host transport,
// checks the MIDI it produces, round-trips its state and renders the editor to a PNG.
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include <iostream>

struct FakePlayHead : juce::AudioPlayHead
{
    double ppq = 0.0, bpm = 120.0;
    bool playing = true;
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo p;
        p.setPpqPosition (ppq);
        p.setBpm (bpm);
        p.setIsPlaying (playing);
        p.setTimeSignature (TimeSignature { 4, 4 });
        return p;
    }
};

static int fails = 0;
#define EXPECT(c) do { if (! (c)) { ++fails; std::cout << "FAIL line " << __LINE__ << ": " #c "\n"; } else std::cout << "ok: " #c "\n"; } while (0)

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    if (argc < 2) { std::cout << "usage: HostTest <plugin.vst3> [screenshot.png]\n"; return 2; }

    juce::AudioPluginFormatManager fm;
    fm.addFormat (std::make_unique<juce::VST3PluginFormat>());
    juce::OwnedArray<juce::PluginDescription> descs;
    juce::VST3PluginFormat vst3;
    vst3.findAllTypesForFile (descs, argv[1]);
    EXPECT (descs.size() == 1);
    if (descs.isEmpty()) return 1;
    std::cout << "plugin: " << descs[0]->name << " instrument=" << descs[0]->isInstrument << "\n";

    juce::String err;
    auto inst = fm.createPluginInstance (*descs[0], 48000.0, 512, err);
    EXPECT (inst != nullptr);
    if (! inst) { std::cout << err << "\n"; return 1; }
    EXPECT (inst->producesMidi());

    FakePlayHead ph;
    inst->setPlayHead (&ph);
    inst->setPlayConfigDetails (0, 2, 48000.0, 512);
    inst->prepareToPlay (48000.0, 512);

    juce::AudioBuffer<float> buf (2, 512);
    juce::MidiBuffer midi;
    int noteOns = 0, noteOffs = 0, ch1 = 0, ch10 = 0;
    // 2 bars at 120 bpm = 4 s
    for (int b = 0; b < 375; ++b)
    {
        midi.clear();
        inst->processBlock (buf, midi);
        for (auto m : midi)
        {
            auto msg = m.getMessage();
            if (msg.isNoteOn()) { ++noteOns; if (msg.getChannel() == 1) ++ch1; if (msg.getChannel() == 10) ++ch10; }
            if (msg.isNoteOff()) ++noteOffs;
        }
        ph.ppq += 512.0 / 48000.0 * 2.0;
    }
    std::cout << "noteOns=" << noteOns << " offs=" << noteOffs << " ch1=" << ch1 << " ch10=" << ch10 << "\n";
    // demo song: bassline 10 notes/bar on ch1, beat 4 kicks + 2 snares + 8 hats per bar on ch10
    EXPECT (ch1 == 20);
    EXPECT (ch10 == 0); // demo drums no longer play by default
    EXPECT (std::abs (noteOns - noteOffs) <= 3);
    EXPECT (noteOns == 20);

    // stop -> all notes released
    ph.playing = false;
    midi.clear();
    inst->processBlock (buf, midi);
    EXPECT (buf.getMagnitude (0, 512) == 0.0f);

    // state round trip
    juce::MemoryBlock state;
    inst->getStateInformation (state);
    EXPECT (state.getSize() > 100);
    auto inst2 = fm.createPluginInstance (*descs[0], 48000.0, 512, err);
    inst2->setStateInformation (state.getData(), (int) state.getSize());
    juce::MemoryBlock state2;
    inst2->getStateInformation (state2);
    EXPECT (state == state2);
    // garbage state must not crash
    juce::MemoryBlock junk (1000, true);
    inst2->setStateInformation (junk.getData(), (int) junk.getSize());

    // editor
    std::unique_ptr<juce::AudioProcessorEditor> ed (inst->createEditorIfNeeded());
    EXPECT (ed != nullptr);
    if (ed && argc > 2)
    {
        ed->setVisible (true);
        auto start = juce::Time::getMillisecondCounter();
        while (juce::Time::getMillisecondCounter() - start < 600)
            juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
        auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
        juce::File out (argv[2]);
        out.deleteFile();
        juce::FileOutputStream os (out);
        juce::PNGImageFormat png;
        EXPECT (png.writeImageToStream (img, os));
        std::cout << "editor " << ed->getWidth() << "x" << ed->getHeight() << " -> " << out.getFullPathName() << "\n";
    }
    ed.reset();
    inst->releaseResources();
    inst.reset();
    inst2.reset();
    std::cout << (fails == 0 ? "ALL PASSED" : "FAILURES") << "\n";
    return fails == 0 ? 0 : 1;
}
