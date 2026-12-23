// usage: tests <folder>          music + engine + presets checks, pictures of the window
//        tests ref < cases       prints the music for each case (compared with the design's own code)
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"
#include <iostream>
#include <map>
#include <set>

using juce::MidiMessage; using juce::String;
using C = Engine::Command;
static int fails = 0;
static void check (bool ok, const String& what) { if (! ok) ++fails; std::cout << (ok ? "ok    " : "FAIL  ") << what << "\n"; }
namespace pid = params::id;
using Set = std::set<int>;

static brain::Cell usual (int pc, int nat, int col = -1, int bass = -1) { brain::Cell c; c.on = true; c.pc = pc; c.nat = c.ownNat = nat; c.col = c.ownCol = col < 0 ? brain::plainColour (nat) : col; c.bass = bass; return c; }

struct Ev { double t; bool on; int note, vel; };
// Plays MIDI through the plugin; optionally sends its notes back to it, like a synth that echoes.
struct Rig
{
    GloriaKeyProcessor p; double sr = 48000; int block = 256; juce::int64 now = 0;
    std::vector<Ev> out; std::vector<std::pair<juce::int64, MidiMessage>> in; int echoDelay = 0; bool balanced = true; std::map<int, int> on;
    Rig() { p.setPlayConfigDetails (0, 2, sr, block); p.prepareToPlay (sr, block); }
    // Am, F, C, G/B, Cmaj9 : C# D# F# G# A#
    void song() { p.setCell (0, usual (9, 1)); p.setCell (1, usual (5, 0)); p.setCell (2, usual (0, 0)); p.setCell (3, usual (7, 0, 0, 11)); p.setCell (4, usual (0, 0, 5)); }
    void set (const String& i, int v) { p.setValue (i, v); }
    void note (double t, int n, bool isOn, int vel = 100) { in.push_back ({ (juce::int64) (t * sr), isOn ? MidiMessage::noteOn (1, n, (juce::uint8) vel) : MidiMessage::noteOff (1, n) }); }
    void run (double seconds)
    {
        const auto end = now + (juce::int64) (seconds * sr); juce::AudioBuffer<float> a (2, block);
        while (now < end)
        {
            juce::MidiBuffer m; std::vector<std::pair<juce::int64, MidiMessage>> later;
            for (auto& e : in) if (e.first < now + block) m.addEvent (e.second, (int) juce::jmax ((juce::int64) 0, e.first - now)); else later.push_back (e);
            in = later;
            p.processBlock (a, m); int last = 0;
            for (const auto x : m)
            {
                const auto msg = x.getMessage(); if (x.samplePosition < last || x.samplePosition >= block) balanced = false; last = x.samplePosition;
                if (! msg.isNoteOnOrOff()) continue;
                const int n = msg.getNoteNumber(); out.push_back ({ (double) (now + x.samplePosition) / sr, msg.isNoteOn(), n, msg.getVelocity() });
                if (msg.isNoteOn()) { if (++on[n] > 1) balanced = false; } else if (--on[n] < 0) balanced = false;
                if (echoDelay > 0) in.push_back ({ now + x.samplePosition + echoDelay, msg });
            }
            now += block;
        }
    }
    Set notes() const { Set s; for (auto& o : on) if (o.second > 0) s.insert (o.first); return s; }
    int ons() const { int c = 0; for (auto& e : out) c += e.on ? 1 : 0; return c; }
    double t() const { return (double) now / sr; }
};

// One line in, the same line and the answer out.
//   W pc nat col bass fifth split          what the white keys 24..107 play, their places
//   O low name n1 n2...                    a chord made by hand: what it is, its name, what the keys play
//   S d  pc nat (x10, pc -1 = empty)       key, ideas (simple, jazz), suggestions
static void reference()
{
    std::string line;
    while (std::getline (std::cin, line))
    {
        const auto t = juce::StringArray::fromTokens (String::fromUTF8 (line.c_str()), " ", ""); auto n = [&] (int i) { return t[i].getIntValue(); };
        std::cout << line << " =";
        auto keys = [] (const brain::Cell& c, int split, bool fifth) { const auto ch = brain::toChord (c); for (int k = 24; k < 108; ++k) if (theory::whiteOf (k) >= 0) { const auto s = theory::soundOf (ch, k, split, fifth); std::cout << " " << s.note << ":" << (k < split ? String() : brain::roleName (c, s.role)) << ":" << brain::noteName (c, nullptr, s.note); } };
        if (t[0] == "W") { auto c = usual (n (1), n (2), n (3), n (4)); std::cout << " " << brain::partsOf (c, nullptr).all(); keys (c, n (6), n (5) != 0); }
        if (t[0] == "O") { std::vector<int> v; for (int i = 2; i < t.size(); ++i) v.push_back (n (i)); const auto c = brain::ownChord (v, n (1), {}); std::cout << " " << c.pc << " " << c.nat << " " << c.low << " " << brain::partsOf (c, nullptr).all(); keys (c, 60, true); }
        if (t[0] == "S")
        {
            brain::Song s; for (int i = 0; i < theory::numChords; ++i) if (n (2 + i * 2) >= 0) s[(size_t) i] = usual (n (2 + i * 2), n (3 + i * 2));
            brain::Key k; const bool has = brain::detect (s, k); std::cout << " " << (has ? k.key : -1) << " " << (has ? k.mode : -1) << " |";
            for (bool jazz : { false, true }) { if (has) for (auto& i : brain::ideas (s, n (1), k, jazz)) std::cout << " " << i.nat << ":" << brain::u (theory::colours[i.nat][i.col].name) << ":" << i.why; std::cout << " |"; }
            for (auto& i : brain::suggestions (s, n (1), nullptr)) std::cout << " " << i.pc << ":" << i.nat << ":" << i.why;
        }
        std::cout << "\n";
    }
}

static void engineTests()
{
    {
        Rig r; r.note (0.1, 60, true); r.note (0.2, 61, true); r.note (0.3, 61, false); r.note (0.4, 60, false); r.run (0.6); check (r.ons() == 0, "no chord yet: silence");
    }
    {
        Rig r; r.song(); r.note (0.1, 60, true, 50); r.run (0.2); check (r.notes() == Set { 57 } && r.out[0].vel == 50, "first chord ready at once: C plays A, with its own touch");
        r.note (0.25, 62, true); r.note (0.25, 64, true); r.run (0.2); check (r.notes() == Set { 57, 60, 64 }, "C D E: A C E");
        const int before = r.ons(); r.note (0.5, 51, true); r.note (0.55, 51, false); r.run (0.2); check (r.notes() == Set { 65, 69, 72 } && r.ons() == before + 3, "black key: F at once, the black key itself is silent");
        r.note (0.7, 54, true); r.note (0.72, 54, false); r.run (0.1); check (r.notes() == Set { 60, 64, 67 }, "C");
        r.note (0.8, 82, true); r.note (0.82, 82, false); r.run (0.1); const int b2 = r.ons(); check (r.notes() == Set { 60, 64, 67 }, "two octaves higher, the same black key: Cmaj9, the notes in common keep ringing");
        r.note (0.95, 66, true); r.note (0.96, 66, false); r.run (0.1); check (r.ons() == b2, "empty black key: nothing changes");
        for (int n : { 60, 62, 64 }) r.note (1.1, n, false); r.run (0.3); check (r.notes().empty() && r.balanced, "released: silence, every note-on has its note-off");
    }
    {
        Rig r; r.song(); r.note (0.1, 65, true); r.run (0.2); r.note (0.3, 72, true); r.run (0.2); check (r.notes() == Set { 69 } && r.ons() == 2 && r.balanced, "two keys on the same note: struck again"); r.note (0.5, 65, false); r.run (0.2); check (r.notes() == Set { 69 }, "it rings until both are released"); r.note (0.7, 72, false); r.run (0.2); check (r.notes().empty() && r.balanced, "then stops");
    }
    {
        Rig r; r.song(); r.set (pid::split, 60); r.note (0.1, 48, true); r.note (0.2, 60, true); r.note (0.2, 64, true); r.run (0.3); check (r.notes() == Set { 45, 57, 64 }, "split: the left hand plays the root");
        r.note (0.4, 52, true); r.run (0.2); check (r.notes() == Set { 57, 64 }, "second key on the left: one bass note"); r.note (0.6, 52, false); r.run (0.2); check (r.notes() == Set { 45, 57, 64 }, "released: back to the first");
        r.note (0.8, 51, true); r.note (0.85, 51, false); r.run (0.2); check (r.notes() == Set { 53, 65, 72 }, "F: the bass follows the song"); r.note (1.1, 56, true); r.note (1.15, 56, false); r.run (0.2); check (r.notes() == Set { 47, 59 }, "G/B: B in the bass and on the C key");
        r.set (pid::fifth, 1); r.note (1.4, 49, true); r.note (1.41, 49, false); r.note (1.45, 48, false); r.note (1.5, 53, true); r.run (0.4); check (r.notes().count (52) == 1, "with the fifth: F on the left plays E");
        for (int n : { 53, 60, 64 }) r.note (1.8, n, false); r.run (0.3); check (r.notes().empty() && r.balanced, "silence");
    }
    {   // a chord made by hand
        Rig r; r.p.setCell (0, brain::ownChord ({ 48, 55, 64 }, -1, "Mien")); for (int n : { 60, 62, 64, 65 }) r.note (0.1, n, true); r.run (0.3); check (r.notes() == Set { 60, 67, 76, 79 }, "own chord: C G E as they were played, then on");
        r.p.setCell (0, brain::ownChord ({ 48, 55, 64 }, 4, {})); r.run (0.1); check (r.notes().count (64) == 1, "own chord with E on the C key");
    }
    {   // recording: real notes, whatever the chord
        Rig r; r.song(); r.p.send ({ C::recordOn }); r.note (0.1, 61, true); r.note (0.12, 68, true); r.note (0.3, 61, false); r.run (0.2); const auto a = r.notes(); r.p.send ({ C::recordOff }); r.note (0.5, 68, false); r.run (0.5); String s; for (Engine::Recorded x; r.p.engine.takeRecorded (x);) s << x.note << (x.on ? "+ " : "- ");
        check (a == Set { 61, 68 } && s == "61+ 68+ " && r.notes().empty() && r.balanced, "recording: the keys play their real notes (" + s + ")");
    }
    {
        Rig r; r.song(); r.note (0.1, 60, true); r.run (0.2); r.set (pid::on, 0); r.run (0.1); const bool quiet = r.notes().empty(); r.note (0.4, 61, true); r.run (0.2); check (quiet && r.notes() == Set { 61 }, "off: silence, then the notes go through as played"); r.set (pid::on, 1); r.note (0.7, 61, false); r.note (0.6, 60, false); r.run (0.4); check (r.notes().empty() && r.balanced, "on again: nothing stuck");
    }
    // ---- MIDI loops, and playing that must not look like one ----
    for (int delay : { 40, 600, 3000, 6000 })
    {
        Rig r; r.song(); r.echoDelay = delay; r.note (0.1, 60, true); r.note (0.5, 62, true); r.run (1.0); const auto held = r.notes(); const int a = r.ons(); r.note (1.1, 51, true); r.note (1.12, 51, false); r.run (0.6); const auto f = r.notes(); r.note (1.8, 60, false); r.note (1.9, 62, false); r.run (1.0);
        check (held == Set { 57, 60 } && f == Set { 65, 69 } && a < 14 && r.notes().empty() && r.balanced, "MIDI loop, echo after " + String (delay * 1000 / 48000.0, 1) + " ms: caught (" + String (a) + " notes), then normal");
    }
    for (int jitter : { 0, 900 })
    {   // a loop whose first notes never fall on a key that is down
        Rig r; r.song(); juce::Random rnd (4); r.note (0.05, 54, true); r.note (0.06, 54, false); r.echoDelay = 500; r.note (0.1, 62, true); for (int i = 0; i < 40; ++i) { r.run (0.05); r.echoDelay = 500 + (jitter > 0 ? rnd.nextInt (jitter) : 0); }
        const int a = r.ons(); r.note (r.t() + 0.1, 62, false); r.run (2.0); check (a < 30 && r.notes().empty() && r.balanced, "MIDI loop climbing from key to key" + String (jitter > 0 ? ", irregular" : "") + ": caught after " + String (a) + " notes, silence at the end");
    }
    for (double step : { 0.01, 0.02, 0.05, 0.09, 0.125, 0.2 }) for (int chord : { 49, 51, 54, 58 }) for (bool legato : { false, true })
    {
        // Fast arpeggios on a keyboard without touch: no key may be lost.
        Rig r; r.song(); r.note (0.01, chord, true); r.note (0.02, chord, false); double t = 0.1; const int up[] = { 48,50,52,53,55,57,59,60,62,64,65,67,69,71,72,71,69,67,65,64,62,60,59,57,55,53,52,50,48 };
        for (int k : up) { r.note (t, k, true); r.note (t + step * (legato ? 1.4 : 0.8), k, false); t += step; } r.run (t + 0.5);
        if (r.ons() != 29 || ! r.balanced || ! r.notes().empty()) check (false, "arpeggio, " + String (step) + " s, chord " + String (chord) + ": " + String (r.ons()) + " notes of 29");
    }
    check (true, "fast arpeggios, always the same velocity: tried 48 ways");
    for (int chord : { 49, 51, 54, 58 })
    {
        Rig r; r.song(); r.note (0.01, chord, true); r.note (0.02, chord, false); const int hands[] = { 48,52,55,57,59, 60,64,65,67,71 }; double t = 0.1; for (int k : hands) { r.note (t, k, true); r.note (t + 0.5, k, false); t += 0.003; } r.run (1.0);
        check (r.ons() == 10 && r.balanced, "ten fingers almost together, same velocity: " + String (r.ons()) + " notes");
    }
    {
        Rig r; r.song(); for (int n = 0; n < 128; ++n) { r.note (n * 0.05 + 0.01, n, true); r.note (n * 0.05 + 0.04, n, false); } r.run (7.0); check (r.balanced && r.notes().empty(), "every key of the MIDI range: no stuck note");
    }
    {
        Rig r; r.song(); juce::Random rnd (3); bool down[128] {}; double t = 0.1;
        for (int i = 0; i < 6000; ++i) { const int n = 30 + rnd.nextInt (60); down[n] = ! down[n]; r.note (t, n, down[n], 1 + rnd.nextInt (127)); t += rnd.nextFloat() * 0.03; if (i % 200 == 0) { r.run (juce::jmax (0.0, t - r.t())); r.set (pid::split, rnd.nextBool() ? 60 : 24); r.set (pid::fifth, rnd.nextInt (2)); } }
        for (int n = 0; n < 128; ++n) r.note (t, n, false); r.run (t - r.t() + 0.5); check (r.balanced && r.notes().empty(), "6000 random keys, split moving: no stuck note");
    }
    {
        Rig r; r.song(); r.p.send ({ C::listen, 0, 60, 0, 0.3f }); r.p.send ({ C::listen, 0, 64, 0.2f, 0.3f }); r.run (0.1); const auto a = r.notes(); r.run (0.15); const auto b = r.notes(); r.run (0.5); check (a == Set { 60 } && b == Set { 60, 64 } && r.notes().empty() && r.balanced, "listening to a chord from the window");
    }
    {   // session and presets: everything comes back
        GloriaKeyProcessor a, b; a.setCell (2, usual (9, 1, 4, 4)); a.setCell (7, brain::ownChord ({ 48, 54, 64, 65 }, 4, "Rainy night")); auto tried = brain::ownChord ({ 50, 57, 60 }, -1, "Un autre"); tried.my = 2; tried.nat = 1; tried.col = 2; a.setCell (9, tried); a.setValue (pid::split, 60); a.engine.selected = 7;
        juce::MemoryBlock m; a.getStateInformation (m); b.setStateInformation (m.getData(), (int) m.getSize());
        auto same = [&] (GloriaKeyProcessor& x) { bool ok = x.value (pid::split) == 60; for (int i = 0; i < theory::numChords; ++i) { const auto p = a.cell (i), q = x.cell (i); ok = ok && p.on == q.on && brain::toChord (p) == brain::toChord (q) && p.my == q.my && p.notes == q.notes && p.name == q.name && p.ownNat == q.ownNat && p.low == q.low; } return ok; };
        check (same (b) && b.engine.selected == 7 && b.cell (7).name == "Rainy night", "session: chords, own chords, names and the chosen one come back");
        const bool saved = a.presets.save ("__test__"); GloriaKeyProcessor c; const bool loaded = c.presets.load (a.presets.currentFile()); check (saved && loaded && same (c) && ! c.presets.isModified(), "preset: the same");
        c.presets.loadInit(); bool empty = true; for (int i = 0; i < theory::numChords; ++i) empty = empty && ! c.cell (i).on && c.apvts.state.getProperty ("name" + String (i)).toString().isEmpty(); check (empty && c.value (pid::split) == 24, "Init: empty"); a.presets.deleteCurrent();
        const juce::uint8 junk[] = { 1, 2, 3, 4, 5 }; b.setStateInformation (junk, 5); check (same (b), "damaged data is ignored");
    }
    {   // the folder "mine"
        const auto c = brain::ownChord ({ 48, 54, 64 }, 4, "__a/b"); const bool saved = OwnChords::save ("__a/b", c); bool found = false; for (auto& i : OwnChords::load()) found = found || (i.cell.name == "__a/b" && i.cell.notes == c.notes && i.cell.low == 4); OwnChords::fileOf ("__a/b").deleteFile(); check (saved && found && OwnChords::fileOf ("..") == juce::File(), "own chords: saved and read again");
    }
}

static void windowTests()
{
    using E = GloriaKeyEditor; Rig r; r.song(); std::unique_ptr<E> e (dynamic_cast<E*> (r.p.createEditor()));
    auto poke = [&] (float x, float y) { e->surface().poke ({ x, y }, { x, y }, {}); };
    poke (120, 300); r.run (0.01); e->tick(); check (r.p.engine.current == 1 || r.p.engine.current == 0, "click on a black key: it is chosen");
    e->show (E::Panel::own, 0); check (e->ownWindow() && e->ownWindow()->notes == std::vector<int> { 45, 48, 52 }, "my chord starts from the chord of the key");
    e->setRecording (true); r.note (r.t() + 0.05, 50, true); r.note (r.t() + 0.06, 57, true); r.note (r.t() + 0.07, 66, true); r.run (0.2); e->tick(); check (e->ownWindow()->notes == std::vector<int> { 50, 57, 66 } && e->ownWindow()->rec, "rec: the notes are written as they are played");
    for (int n : { 50, 57, 66 }) r.note (r.t() + 0.05, n, false); r.run (0.2); e->tick(); check (e->ownWindow()->rec, "rec waits a little"); juce::Thread::sleep (1100); e->tick(); check (! e->ownWindow()->rec, "then stops by itself");
    e->show (E::Panel::none, 0); r.run (0.1); r.note (r.t() + 0.01, 60, true); r.run (0.1); check (r.notes() == Set { 57 }, "window closed: the keys play the song again"); r.note (r.t() + 0.01, 60, false); r.run (0.1);
    e->show (E::Panel::chord, 0); e->selectSuggestion (1); e->selectSuggestion (1); e->selectSuggestion (-1); e->selectSuggestion (-1); check (brain::toChord (r.p.cell (0)) == brain::toChord (usual (9, 1)), "suggestions, then back: the first chord returns");
}

// Thousands of random clicks everywhere while the plugin runs.
static void monkey()
{
    using E = GloriaKeyEditor; Rig r; const auto before = OwnChords::folder().findChildFiles (juce::File::findFiles, false); std::unique_ptr<E> e (dynamic_cast<E*> (r.p.createEditor())); juce::Random rnd (7);
    auto at = [&] { return juce::Point<float> (rnd.nextFloat() * E::W, rnd.nextFloat() * E::H); }; bool keys[128] {}, tidy = true; int saved = 0;
    for (int i = 0; i < 15000; ++i)
    {
        const auto a = at(); e->surface().poke (a, rnd.nextBool() ? a : at(), rnd.nextInt (9) == 0 ? juce::ModifierKeys (juce::ModifierKeys::altModifier) : juce::ModifierKeys());
        if (rnd.nextInt (4) == 0) { const int n = 36 + rnd.nextInt (48); keys[n] = ! keys[n]; r.note (r.t(), n, keys[n]); }
        if (rnd.nextInt (60) == 0) e->show ((E::Panel) rnd.nextInt (3), rnd.nextInt (10));
        r.run (0.006); if (i % 3 == 0) e->tick();
        for (int k = 0; k < theory::numChords; ++k) { const auto c = r.p.cell (k); tidy = tidy && c.notes.size() <= 7; for (int n : c.notes) tidy = tidy && n >= 0 && n < 128; }
        if (i % 1500 == 0) e.reset (dynamic_cast<E*> (r.p.createEditor()));
        if (i % 40 == 0) e->createComponentSnapshot (e->getLocalBounds(), true, 0.3f);
    }
    e.reset(); r.set (pid::on, 1); for (int n = 0; n < 128; ++n) r.note (r.t(), n, false); r.run (1.5);
    for (auto& f : OwnChords::folder().findChildFiles (juce::File::findFiles, false)) if (! before.contains (f)) { f.deleteFile(); ++saved; }
    check (tidy && r.balanced && r.notes().empty(), "15000 random clicks and keys: no crash, no stuck note (" + String (r.ons()) + " notes, " + String (saved) + " chords saved)");
}

static void picture (GloriaKeyEditor& e, const juce::File& f)
{
    const auto img = e.createComponentSnapshot (e.getLocalBounds(), true, 1); f.deleteFile(); juce::FileOutputStream o (f); juce::PNGImageFormat().writeImageToStream (img, o);
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    if (argc > 1 && String (argv[1]) == "ref") { reference(); return 0; }
    engineTests(); windowTests(); monkey();
    if (argc > 1)
    {
        using E = GloriaKeyEditor; using P = E::Panel;
        const juce::File dir (juce::File::getCurrentWorkingDirectory().getChildFile (argv[1])); dir.createDirectory();
        Rig r; std::unique_ptr<E> e (dynamic_cast<E*> (r.p.createEditor())); auto shot = [&] (const char* n) { e->tick(); picture (*e, dir.getChildFile (n)); };
        shot ("1-empty.png"); r.song(); r.p.setCell (4, usual (4, 2)); r.p.setCell (5, usual (2, 1, 4)); r.p.setCell (6, usual (7, 0, 6)); r.p.setCell (7, brain::ownChord ({ 48, 54, 64, 65 }, -1, "Rainy night")); r.p.setCell (8, brain::ownChord ({ 48, 54, 64, 65 }, -1, {}));
        r.set (pid::split, 60); r.run (0.1); e->show (P::none, 0); r.note (r.t(), 51, true); r.note (r.t() + 0.01, 48, true); r.note (r.t() + 0.01, 64, true); r.note (r.t() + 0.01, 60, true); r.run (0.1); shot ("2-playing.png");
        r.note (r.t(), 56, true); r.run (0.05); shot ("3-slash.png"); e->show (P::chord, 1); shot ("4-chord.png"); e->show (P::chord, 9); e->selectSuggestion (1); shot ("5-suggest.png");
        OwnChords::save ("__Rainy night", brain::ownChord ({ 48, 54, 64, 65 }, -1, "__Rainy night")); e->show (P::own, 3); shot ("6-own.png"); e->setRecording (true); shot ("7-rec.png"); e->show (P::chord, 7); shot ("8-mine.png"); OwnChords::fileOf ("__Rainy night").deleteFile();
        r.set (pid::split, 24); r.p.engine.selected = 7; r.run (0.05); e->show (P::none, 7); shot ("9-named.png");
    }
    std::cout << (fails ? String (fails) + " FAILED\n" : String ("ALL OK\n"));
    return fails;
}
