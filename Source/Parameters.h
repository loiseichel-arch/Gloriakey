// Parameters.h
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Theory.h"

namespace params
{
namespace id
{
inline const juce::String on { "on" }, songKey { "songKey" }, split { "split" }, fifth { "fifth" };
} // split: under this key, the left hand plays the bass (24 = no split)
// The ten chords: saved with the session and the presets, not automatable.
inline juce::String cell (int i, const juce::String& what) { return "song" + juce::String (i) + "_" + what; }

inline juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout l;
    auto pid = [] (const String& s) { return ParameterID (s, 1); };
    auto hidden = [&] (const String& i, const String& n, int a, int b, int d) { l.add (std::make_unique<AudioParameterInt> (pid (i), n, a, b, d, AudioParameterIntAttributes().withAutomatable (false))); };

    const StringArray keys { "C","Db","D","Eb","E","F","F#/Gb","G","G#/Ab","A","Bb","B" };
    StringArray songKeys { "Detect" }; for (auto m : { " major", " minor" }) for (auto& k : keys) songKeys.add (k + m);

    l.add (std::make_unique<AudioParameterBool> (pid (id::on), "On", true));
    l.add (std::make_unique<AudioParameterChoice> (pid (id::songKey), "Song Key", songKeys, 0));
    l.add (std::make_unique<AudioParameterInt> (pid (id::split), "Bass Split", 24, 96, 24));
    l.add (std::make_unique<AudioParameterBool> (pid (id::fifth), "Bass Fifth", false));

    for (int i = 0; i < theory::numChords; ++i)
    {
        const String s = "Chord " + String (i + 1) + " ";
        hidden (cell (i, "on"), s + "On", 0, 1, 0);
        hidden (cell (i, "pc"), s + "Root", 0, 11, 0);
        hidden (cell (i, "nat"), s + "Nature", 0, 5, 0);
        hidden (cell (i, "col"), s + "Colour", 0, 7, 0);
        hidden (cell (i, "bass"), s + "Bass", -1, 11, -1);
        hidden (cell (i, "ownNat"), s + "Own Nature", 0, 5, 0);
        hidden (cell (i, "ownCol"), s + "Own Colour", 0, 7, 0);
        hidden (cell (i, "my"), s + "Mine", 0, 2, 0);                // a chord made by hand: see brain::Cell
        hidden (cell (i, "low"), s + "Mine Low", 0, 11, 0);
        for (int n = 0; n < 7; ++n) hidden (cell (i, "n" + String (n)), s + "Note " + String (n + 1), -1, 127, -1);
    }
    return l;
}
} // namespace params
