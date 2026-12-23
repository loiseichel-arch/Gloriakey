#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include <atomic>
#include "Engine.h"
#include "Parameters.h"
#include "PresetManager.h"
#include "SongBrain.h"

// GloriaKey: black keys choose the chord, white keys play its notes. An
// instrument with a silent output, so that hosts (and Blue Cat PatchWork
// Synth) run it like any virtual synth.
class GloriaKeyProcessor : public juce::AudioProcessor
{
public:
    GloriaKeyProcessor();

    void prepareToPlay (double sampleRate, int) override { engine.prepare (sampleRate); }
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override { return true; }   // silent: anything will do
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    int value (const juce::String& id) const { return juce::roundToInt (apvts.getRawParameterValue (id)->load()); }
    void setValue (const juce::String& id, int v);

    // ---- window only ----
    brain::Cell cell (int i) const;
    void setCell (int i, const brain::Cell&);
    brain::Song song() const { brain::Song s; for (int i = 0; i < theory::numChords; ++i) s[(size_t) i] = cell (i); return s; }
    void send (const Engine::Command&);

    juce::AudioProcessorValueTreeState apvts;
    PresetManager presets { apvts, "GloriaKey", { params::id::on } };   // a preset recalls everything but "on"
    Engine engine;

private:
    static juce::String nameId (int i) { return "name" + juce::String (i); }     // the names of own chords live in the state, beside the parameters
    theory::Chord chordOf (int i) const;                                            // audio thread

    struct Raw { std::atomic<float> *on, *split, *fifth; } raw {};
    struct RawCell { std::atomic<float> *on, *pc, *nat, *col, *bass, *my, *low; std::array<std::atomic<float>*, 7> n; };
    std::array<RawCell, theory::numChords> rawCells {};

    juce::AbstractFifo fifo { 256 };
    std::array<Engine::Command, 256> commands;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GloriaKeyProcessor)
};
