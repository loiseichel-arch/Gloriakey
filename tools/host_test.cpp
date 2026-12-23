// usage: host_test <GloriaKey.vst3> [window.png]
#include <juce_audio_utils/juce_audio_utils.h>
#include <iostream>

using juce::MidiMessage;
static int fails = 0;

static juce::String run (juce::AudioPluginInstance& p, std::vector<std::pair<MidiMessage, int>> in)
{
    juce::AudioBuffer<float> audio (juce::jmax (2, p.getTotalNumInputChannels(), p.getTotalNumOutputChannels()), 256);
    audio.clear();
    audio.setSample (0, 5, 0.5f);
    juce::MidiBuffer midi;
    for (auto& e : in)
        midi.addEvent (e.first, e.second);
    p.processBlock (audio, midi);
    if (p.getTotalNumOutputChannels() > 0 && audio.getMagnitude (0, 0, 256) != 0.0f) { ++fails; std::cout << "FAIL: not silent\n"; }

    juce::StringArray s;
    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        s.add ((m.isNoteOn() ? "+" : m.isNoteOff() ? "-" : m.isController() ? "cc" : "?")
               + juce::String (m.isController() ? m.getControllerNumber() : m.getNoteNumber()) + "@" + juce::String (meta.samplePosition));
    }
    return s.joinIntoString (" ");
}

static void check (const char* what, const juce::String& got, const juce::String& want)
{
    const bool ok = got == want;
    fails += ok ? 0 : 1;
    std::cout << (ok ? "ok    " : "FAIL  ") << what << " : " << got << (ok ? "" : "   expected " + want) << "\n";
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    juce::VST3PluginFormat format;
    juce::OwnedArray<juce::PluginDescription> found;
    format.findAllTypesForFile (found, argv[1]);
    if (found.isEmpty()) { std::cout << "FAIL: not loadable\n"; return 1; }

    juce::String err;
    auto p = format.createInstanceFromDescription (*found[0], 48000.0, 256, err);
    if (p == nullptr) { std::cout << "FAIL: " << err << "\n"; return 1; }
    std::cout << found[0]->name << " | " << found[0]->manufacturerName << " | " << found[0]->category
              << " | MIDI in " << p->acceptsMidi() << ", out " << p->producesMidi() << "\n";
    if (! found[0]->isInstrument) { ++fails; std::cout << "FAIL: not listed as an instrument\n"; }
    for (auto out : { juce::AudioChannelSet::mono(), juce::AudioChannelSet::stereo() })
    {
        auto l = p->getBusesLayout();
        l.outputBuses.set (0, out);
        const bool ok = p->setBusesLayout (l);
        fails += ok ? 0 : 1;
        std::cout << (ok ? "ok    " : "FAIL  ") << "audio in " << p->getTotalNumInputChannels() << ", out " << p->getTotalNumOutputChannels() << "\n";
    }
    p->prepareToPlay (48000.0, 256);

    auto on  = [] (int n, int at) { return std::make_pair (MidiMessage::noteOn (1, n, 0.8f), at); };
    auto off = [] (int n, int at) { return std::make_pair (MidiMessage::noteOff (1, n), at); };

    // Two chords: Am on C sharp, C on F sharp. Parameters are found by name, like a host does.
    auto set = [&] (const juce::String& name, float v) { for (auto* q : p->getParameters()) if (q->getName (64) == name) { q->setValue (v); return; } ++fails; std::cout << "FAIL: no parameter " << name << "\n"; };
    check ("no chord: silence",       run (*p, { on (60, 10), off (60, 90) }), "");
    set ("Chord 1 On", 1); set ("Chord 1 Root", 9.0f / 11); set ("Chord 1 Nature", 1.0f / 5); set ("Chord 3 On", 1); run (*p, {}); run (*p, {});
    check ("C and E pressed",         run (*p, { on (60, 10), on (64, 20) }), "+57@10 +64@20");
    check ("F sharp: C chord",        run (*p, { on (54, 5), off (54, 40) }), "-57@5 -64@5 +60@5 +67@5");
    check ("released",                run (*p, { off (60, 30), off (64, 31) }), "-60@30 -67@31");
    check ("nothing in, nothing out", run (*p, {}), "");

    if (argc > 2)
        if (auto ed = std::unique_ptr<juce::AudioProcessorEditor> (p->createEditorIfNeeded()))
            std::cout << "window " << ed->getWidth() << " x " << ed->getHeight() << "\n";

    p->releaseResources();
    std::cout << (fails ? "FAILED\n" : "ALL OK\n");
    return fails;
}
