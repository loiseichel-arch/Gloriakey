#pragma once
#include <memory>
#include <optional>
#include "OwnChords.h"
#include "PluginProcessor.h"
#include "ui/Canvas.h"
#include "ui/Patina.h"
#include "ui/PresetBar.h"

class GloriaKeyEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit GloriaKeyEditor (GloriaKeyProcessor&);
    ~GloriaKeyEditor() override;
    void paint (juce::Graphics& g) override { g.fillAll (look::paper); }
    void resized() override;

    static constexpr int W = 952, H = 820;

    // Also used by tools/tests.cpp to photograph the window.
    enum class Panel { none, chord, own };
    void show (Panel p, int key);
    void selectSuggestion (int step);
    void setRecording (bool);
    Canvas& surface() { return panel == Panel::none ? canvas : modal; }
    void tick() { timerCallback(); }
    struct Own { std::vector<int> notes; int low = -1; juce::String name; juce::File from; bool rec = false, fresh = false; };
    const std::optional<Own>& ownWindow() const { return own; }

private:
    struct Root : juce::Component
    {
        void paintOverChildren (juce::Graphics& g) override { patina.draw (g, getWidth(), getHeight()); }
        sketch::Patina patina { 0x4B657921 };           // "Key!"
    };
    using Style = Canvas::Style; using Hand = Canvas::Hand; using Rect = Canvas::Rect; using String = juce::String;

    // ---- the window ----
    void buildMain();
    void buildTopRow();
    void buildKeys();
    void buildInfo();
    void buildSmallKeyboard();
    void buildModal();
    void buildChordPanel();
    void buildOwnPanel();
    void timerCallback() override;
    void refreshAll();
    juce::uint64 signature() const;
    float version (Canvas&, float x, float y, int nat, int col, const String& label, bool keepOwn, const std::vector<brain::Idea>& tips, float pad);
    void keyboardHot (Canvas::Rect, int first, int whites, float blackHeight, float reach);
    static int keyAt (const Canvas::Mouse&, int first, int whites, float blackHeight, float reach, bool whiteOnly);

    // ---- music ----
    int v (const String& i) const { return proc.value (i); }
    void set (const String& i, int x) { proc.setValue (i, x); refreshAll(); }
    const brain::Key* key() const { return hasKey ? &theKey : nullptr; }
    brain::Cell cell() const { return song[(size_t) sel]; }
    void write (const brain::Cell&, bool listen = true);
    void change (int pc, int nat, int col, int bass, bool keepOwn);        // -9 = leave as it is
    void transpose (int pc);
    void hear (const brain::Cell&, float wait = 0);
    std::vector<brain::Idea> tipsFor (int chord) const;
    void openChord (int chord);
    void closeChord();

    // ---- a chord made by hand ----
    void openOwn();
    void closeOwn();
    void saveOwn();
    void toggleNote (int note);
    void setNotes (std::vector<int>);
    brain::Cell ownCell() const { return brain::ownChord (own->notes, own->low, own->name.trim()); }
    void updateNameField();

    GloriaKeyProcessor& proc;
    Root root;
    Canvas canvas, modal;
    PresetBar presetBar;
    juce::TextEditor nameField;

    Panel panel = Panel::none;
    int sel = 0; bool ready = false;
    juce::uint64 lastSignature = 0;
    brain::Song song; brain::Key theKey; bool hasKey = false;                // read again at each refresh

    std::vector<brain::Suggestion> sugs; int sug = -1; brain::Cell sugBefore; bool sugOn = false;
    std::optional<brain::Song> emptied;                                       // what "empty all keys" removed
    std::vector<OwnChords::Item> mine;
    std::optional<Own> own; int recDown = 0; juce::uint32 recQuiet = 0;
    int mouseKey = -1, askChord = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GloriaKeyEditor)
};
