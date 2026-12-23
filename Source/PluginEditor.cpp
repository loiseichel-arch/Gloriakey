#include "PluginEditor.h"

namespace pid = params::id;
using J = juce::Justification;
using juce::String;
using theory::numChords;

static const int blackAfter[numChords] = { 0,1,3,4,5,7,8,10,11,12 };       // the white key on the left of each black one, over two octaves
static String keyLetter (int white) { return String::charToString ((juce::juce_wchar) "CDEFGAB"[white % 7]); }
static String blackName (int chord) { return String::charToString ((juce::juce_wchar) "CDFGA"[chord % 5]) + brain::u (brain::sharp); }

GloriaKeyEditor::GloriaKeyEditor (GloriaKeyProcessor& p) : AudioProcessorEditor (p), proc (p), presetBar (p.presets)
{
    addAndMakeVisible (root);
    root.addAndMakeVisible (canvas);
    root.addAndMakeVisible (presetBar);
    root.addChildComponent (modal);
    modal.addChildComponent (nameField);
    nameField.setFont (canvas.font (Hand::title, 48));
    for (auto id : { juce::TextEditor::backgroundColourId, juce::TextEditor::outlineColourId, juce::TextEditor::focusedOutlineColourId, juce::TextEditor::shadowColourId }) nameField.setColour (id, juce::Colours::transparentBlack);
    nameField.setColour (juce::TextEditor::textColourId, look::accent);
    nameField.setColour (juce::CaretComponent::caretColourId, look::accent);
    nameField.setInputRestrictions (14);
    nameField.setIndents (0, 0); nameField.setBorder ({}); nameField.setSelectAllWhenFocused (true);
    nameField.onTextChange = [this] { if (own) { own->name = nameField.getText(); refreshAll(); } };
    nameField.onReturnKey = [this] { root.grabKeyboardFocus(); };
    canvas.build = [this] { buildMain(); };
    modal.build = [this] { buildModal(); };
    mine = OwnChords::load();
    sel = juce::jmax (0, proc.engine.selected.load());

    root.setSize (W, H); canvas.setBounds (0, 0, W, H); modal.setBounds (0, 0, W, H);
    presetBar.setBounds (440, 27, 420, 34);

    const double scale = juce::jlimit (0.6, 2.0, (double) proc.apvts.state.getProperty ("windowScale", 1.0));
    setResizable (true, true);
    getConstrainer()->setFixedAspectRatio ((double) W / H);
    setResizeLimits (W * 6 / 10, H * 6 / 10, W * 2, H * 2);
    ready = true;
    setSize (juce::roundToInt (W * scale), juce::roundToInt (H * scale));
    refreshAll();
    startTimerHz (25);
}

GloriaKeyEditor::~GloriaKeyEditor() { proc.send ({ Engine::Command::stopAll }); }

void GloriaKeyEditor::resized()
{
    const float s = (float) getWidth() / (float) W;
    root.setTransform (juce::AffineTransform::scale (s));
    if (ready) proc.apvts.state.setProperty ("windowScale", (double) s, nullptr);
}

juce::uint64 GloriaKeyEditor::signature() const
{
    juce::uint64 h = 1469598103934665603ull;
    auto mix = [&] (juce::uint64 x) { h = (h ^ x) * 1099511628211ull; };
    for (auto* p : proc.getParameters()) mix ((juce::uint64) (p->getValue() * 1.0e6f));
    const auto& e = proc.engine;
    mix (e.soundingLow.load()); mix (e.soundingHigh.load()); mix (e.keysLow.load()); mix (e.keysHigh.load()); mix ((juce::uint64) (e.current.load() + 5)); mix ((juce::uint64) e.loopSeen.load());
    return h;
}

void GloriaKeyEditor::timerCallback()
{
    // The window follows the black keys that are played.
    const int now = proc.engine.current.load();
    if (panel == Panel::none && now >= 0 && now != sel) { sel = now; lastSignature = 0; }

    for (Engine::Recorded r; proc.engine.takeRecorded (r);)
    {
        if (! own || ! own->rec) continue;
        recDown = juce::jmax (0, recDown + (r.on ? 1 : -1)); recQuiet = juce::Time::getMillisecondCounter();
        if (! r.on) continue;
        auto n = own->notes; if (own->fresh) { n.clear(); own->low = -1; own->name.clear(); own->fresh = false; }
        if (std::find (n.begin(), n.end(), r.note) == n.end() && n.size() < 7) n.push_back (r.note);
        setNotes (n);
    }
    // Written: one second after the last key is released.
    if (own && own->rec && ! own->fresh && recDown == 0 && juce::Time::getMillisecondCounter() - recQuiet > 1000) { setRecording (false); refreshAll(); }

    if (signature() != lastSignature) refreshAll();
}

void GloriaKeyEditor::refreshAll()
{
    lastSignature = signature();
    song = proc.song();
    const int f = v (pid::songKey);
    if (f > 0) { theKey = { (f - 1) % 12, (f - 1) / 12 }; hasKey = true; } else hasKey = brain::detect (song, theKey);
    canvas.refresh();
    const bool open = panel != Panel::none;
    if (modal.isVisible() != open) modal.setVisible (open);
    if (open) modal.refresh();
    if (nameField.isVisible() != (panel == Panel::own)) nameField.setVisible (panel == Panel::own);
}

void GloriaKeyEditor::show (Panel p, int chord)
{
    if (own) closeOwn();
    if (chord >= 0) sel = chord;
    sugOn = false; sug = -1; panel = p == Panel::own ? Panel::chord : p;
    mine = OwnChords::load();
    refreshAll();
    if (p == Panel::own) openOwn();
}

// ================================ music ================================

void GloriaKeyEditor::hear (const brain::Cell& c, float wait)
{
    if (! c.on) return;
    const auto t = brain::toChord (c); const auto l = theory::ladder (t); const int from = theory::nearest (t.base(), 60);
    const int count = t.n > 0 ? juce::jmin (7, t.n + (theory::mod (t.notes[0], 12) != t.low ? 1 : 0)) : juce::jmax (4, theory::colours[t.nat][t.col].n);
    for (int i = 0; i < count; ++i) proc.send ({ Engine::Command::listen, 0, theory::inRange (from + l[(size_t) i].semitones), wait + (float) i * 0.07f, 0.7f });
}

void GloriaKeyEditor::write (const brain::Cell& c, bool listen)
{
    proc.setCell (sel, c); sugOn = false; emptied.reset();
    if (c.on) proc.send ({ Engine::Command::select, 0, sel });
    refreshAll();
    if (listen && (proc.engine.keysLow.load() | proc.engine.keysHigh.load()) == 0) { proc.send ({ Engine::Command::stopListening }); hear (c); }
}

void GloriaKeyEditor::change (int pc, int nat, int col, int bass, bool keepOwn)
{
    constexpr int same = -9; auto c = cell();
    if (! c.on) c = {};
    c.on = true;
    if (c.my == 1) c.my = keepOwn ? 2 : 0;          // back to a usual chord
    if (pc != same) c.pc = pc;
    if (nat != same) c.nat = nat;
    if (col != same) c.col = col;
    if (bass != same) c.bass = bass;
    if (c.bass == c.pc) c.bass = -1;
    if (! keepOwn) { c.ownNat = c.nat; c.ownCol = c.col; c.my = 0; }
    write (c);
}

// Another root for a chord made by hand: the whole hand moves.
void GloriaKeyEditor::transpose (int pc)
{
    auto c = cell(); const int t = theory::mod (pc - c.pc + 5, 12) - 5;
    for (auto& n : c.notes) n += t;
    while (c.notes.front() < 0) for (auto& n : c.notes) n += 12;
    while (c.notes.back() > 127) for (auto& n : c.notes) n -= 12;
    write (brain::ownChord (c.notes, theory::mod (c.low + t, 12), {}));
}

// The colours marked with a red dot: the best simple one, the two best rich ones. The first is the reason shown.
std::vector<brain::Idea> GloriaKeyEditor::tipsFor (int chord) const
{
    if (! hasKey || ! song[(size_t) chord].on) return {};
    auto rich = brain::ideas (song, chord, theKey, true); if (rich.size() > 2) rich.resize (2);
    const auto simple = brain::ideas (song, chord, theKey, false);
    if (! simple.empty()) rich.push_back (simple.front());
    return rich;
}

void GloriaKeyEditor::openChord (int chord)
{
    if (song[(size_t) chord].on) proc.send ({ Engine::Command::select, 0, chord });
    show (Panel::chord, chord); hear (cell());
}
void GloriaKeyEditor::closeChord()
{
    if (! cell().on) { sel = 0; for (int i = numChords; --i >= 0;) if (song[(size_t) i].on) sel = i; }
    if (cell().on) proc.send ({ Engine::Command::select, 0, sel });
    const int now = sel; show (Panel::none, now);
}

void GloriaKeyEditor::selectSuggestion (int step)
{
    if (! sugOn) { sugs = brain::suggestions (song, sel, v (pid::songKey) > 0 ? &theKey : nullptr); sug = -1; sugBefore = cell(); }
    if (sugs.empty()) return;
    sug += step; if (sug >= (int) sugs.size()) sug = 0;
    brain::Cell c = sugBefore;
    if (sug >= 0) { const auto& s = sugs[(size_t) sug]; c = {}; c.on = true; c.pc = s.pc; c.nat = c.ownNat = s.nat; c.col = c.ownCol = brain::plainColour (s.nat); }
    write (c, false); sugOn = sug >= 0; refreshAll();
    // The chord before, then this one: it is the move that one judges.
    int before = sel - 1; while (before >= 0 && ! song[(size_t) before].on) --before;
    proc.send ({ Engine::Command::stopListening });
    if (! c.on) return;
    if (before >= 0) hear (song[(size_t) before]);
    hear (c, before >= 0 ? 0.9f : 0.0f);
}

// ================================ a chord made by hand ================================

void GloriaKeyEditor::openOwn()
{
    const auto c = cell(); own = Own();
    if (c.on && c.my == 1)
    {
        own->notes = c.notes; own->low = c.low; own->name = c.name;
        const auto f = OwnChords::fileOf (brain::partsOf (c, key()).all()); if (f.existsAsFile()) own->from = f;
    }
    else if (c.on)                                    // start from the chord of the key
    {
        const auto t = brain::toChord (c); const auto l = theory::ladder (t); const int from = theory::nearest (c.pc, 48);
        for (int i = 0; i < theory::colours[c.nat][c.col].n + (c.bass >= 0 && c.bass != c.pc ? 1 : 0); ++i) own->notes.push_back (from + l[(size_t) i].semitones);
    }
    auto& n = own->notes;
    while (! n.empty() && n.front() < 36) for (auto& x : n) x += 12;
    while (! n.empty() && n.back() > 83 && n.front() >= 48) for (auto& x : n) x -= 12;
    panel = Panel::own; updateNameField(); refreshAll();
}
void GloriaKeyEditor::closeOwn() { setRecording (false); own.reset(); panel = Panel::chord; refreshAll(); }
void GloriaKeyEditor::saveOwn()
{
    if (own->notes.size() < 2) return;
    const auto c = ownCell(); OwnChords::save (brain::partsOf (c, key()).all(), c); mine = OwnChords::load();
    closeOwn(); write (c);
}
void GloriaKeyEditor::updateNameField()
{
    nameField.setText (own->name.isNotEmpty() ? own->name : own->notes.empty() ? String() : brain::partsOf (ownCell(), key()).all().replace (brain::u (brain::sharp), "#").replace (brain::u (brain::flat), "b"), false);
}
void GloriaKeyEditor::setNotes (std::vector<int> n) { std::sort (n.begin(), n.end()); own->notes = n; updateNameField(); refreshAll(); }
void GloriaKeyEditor::toggleNote (int note)
{
    auto n = own->notes; const auto at = std::find (n.begin(), n.end(), note);
    if (at != n.end()) n.erase (at);
    else { if (n.size() >= 7) return; n.push_back (note); proc.send ({ Engine::Command::listen, 0, note, 0, 0.5f }); }
    setNotes (n);
}
void GloriaKeyEditor::setRecording (bool on)
{
    if (! own || own->rec == on) return;
    for (Engine::Recorded r; proc.engine.takeRecorded (r);) {}
    own->rec = own->fresh = on; recDown = 0; if (on) root.grabKeyboardFocus();
    proc.send ({ on ? Engine::Command::recordOn : Engine::Command::recordOff });
}

// ================================ main window ================================

void GloriaKeyEditor::buildMain()
{
    auto& c = canvas;
    c.draw ([&c] (juce::Graphics& g)
    {
        g.fillAll (look::paper);
        const float w = c.textWidth (Hand::title, 48, "Gloria");
        c.drawText (g, Hand::title, 48, "Gloria", { 32, 18, 300, 52 }, J::left, look::ink);
        c.drawText (g, Hand::title, 48, "Key", { 32 + w, 18, 300, 52 }, J::left, look::accent);
        c.drawText (g, Hand::text, 16, "Planet Gloria", { 42 + w + c.textWidth (Hand::title, 48, "Key"), 44, 120, 22 }, J::left, look::soft);
    });
    const bool on = v (pid::on) != 0;
    c.pill (880, 26, on ? "on" : "off", on ? Style::selected : Style::normal, [this, on] { set (pid::on, on ? 0 : 1); }, 44, 4);
    buildTopRow(); buildKeys(); buildInfo(); buildSmallKeyboard();
    if (! on) c.draw ([] (juce::Graphics& g) { g.setColour (look::paper.withAlpha (0.55f)); g.fillRect (0, 76, W, H - 76); });
}

void GloriaKeyEditor::buildTopRow()
{
    auto& c = canvas; constexpr float y = 109, ly = 95; float x = 28;
    const auto k = theKey; const bool has = hasKey, fixed = v (pid::songKey) > 0;
    c.label (fixed ? "key, set by you" : "detected key", x, ly);
    auto move = [this, k, has] (int d) { if (has) set (pid::songKey, 1 + k.mode * 12 + theory::mod (k.key + d, 12)); };
    x += c.arrow (x, y, -1, [move] (bool) { move (-1); }) + 5;
    c.text (Hand::title, 34, has ? brain::tonic (k.key, k.mode) : String ("?"), { x, y, 44, 36 }, J::centred); x += 49;
    x += c.arrow (x, y, 1, [move] (bool) { move (1); }) + 5;
    x = c.choices (x, y, { "major", "minor" }, has ? k.mode : -1, [this, k, has] (int m) { if (has) set (pid::songKey, 1 + m * 12 + k.key); }) + 5;
    if (fixed) c.pill (x, y, "detect", Style::normal, [this] { set (pid::songKey, 0); });

    const bool split = v (pid::split) > 24; const int fifth = v (pid::fifth);
    const juce::StringArray names { "root only", "root + 5th" };
    float w = 5; for (auto& n : names) w += std::ceil (c.textWidth (Hand::text, 18, n)) + 28;
    x = 924 - w; c.label (split ? "left hand" : "left hand (the split is off)", x, ly);
    if (split) c.choices (x, y, names, fifth, [this] (int i) { set (pid::fifth, i); });
    else for (auto& n : names) x += c.pill (x, y, n, Style::faded, {}) + 5;
}

int GloriaKeyEditor::keyAt (const Canvas::Mouse& m, int first, int whites, float blackHeight, float reach, bool whiteOnly)
{
    const float x = (m.at.x - m.area.getX()) / m.area.getWidth() * (float) whites;
    auto white = [&] (int i) { return first + 12 * (i / 7) + theory::scales[0][i % 7]; };
    if (! whiteOnly && m.at.y - m.area.getY() < blackHeight)
    {
        const int e = juce::roundToInt (x);
        if (e > 0 && e < whites && e % 7 != 0 && e % 7 != 3 && std::abs (x - (float) e) < reach) return white (e - 1) + 1;
    }
    return white (juce::jlimit (0, whites - 1, (int) std::floor (x)));
}

// The mouse on a keyboard: black keys choose, sliding along the white keys plays the chord.
void GloriaKeyEditor::keyboardHot (Rect r, int first, int whites, float blackHeight, float reach)
{
    canvas.hot (r, [=] (const Canvas::Mouse& m)
    {
        const int k = keyAt (m, first, whites, blackHeight, reach, false), chord = theory::chordKey (k);
        mouseKey = askChord = -1;
        if (chord >= 0) { if (song[(size_t) chord].on) { sel = chord; proc.send ({ Engine::Command::select, 0, chord }); refreshAll(); } else askChord = chord; return; }
        mouseKey = k; proc.send ({ Engine::Command::press, Engine::mouse, k });
    },
    [=] (const Canvas::Mouse& m)
    {
        if (mouseKey < 0) return;
        const int k = keyAt (m, first, whites, blackHeight, reach, true);
        if (k != mouseKey) { mouseKey = k; proc.send ({ Engine::Command::press, Engine::mouse, k }); }
    },
    [this]
    {
        if (mouseKey >= 0) proc.send ({ Engine::Command::release, Engine::mouse });
        mouseKey = -1;
        if (const int a = std::exchange (askChord, -1); a >= 0) openChord (a);
    });
}

static bool bit (juce::uint64 lo, juce::uint64 hi, int n) { return (((n < 64 ? lo : hi) >> (n & 63)) & 1) != 0; }

void GloriaKeyEditor::buildKeys()
{
    auto& c = canvas; constexpr float x0 = 28, y = 163, w = 64, h = 270; constexpr int first = 48;
    const auto lo = proc.engine.keysLow.load(), hi = proc.engine.keysHigh.load();
    const int split = v (pid::split) > 24 ? v (pid::split) : 0; const auto me = cell(); const auto chord = brain::toChord (me);
    for (int i = 0; i < 14; ++i)
    {
        const int note = first + 12 * (i / 7) + theory::scales[0][i % 7]; const bool down = bit (lo, hi, note);
        const Rect r (x0 + (float) i * w, y, w, h); const auto s = theory::soundOf (chord, note, split, v (pid::fifth) != 0);
        c.box (Canvas::blob (r.reduced (1.2f), 4, 5, 13, 11), down ? look::accent : note < split ? look::rose : look::card, 2.4f);
        c.text (Hand::title, 35, s.note < 0 ? brain::u ("\xe2\x80\x93") : brain::noteName (me, key(), s.note), { r.getX(), y + 180, w, 36 }, J::centred, down ? look::card : look::ink);
        if (s.note >= 0) c.text (Hand::text, 17, brain::roleName (me, s.role), { r.getX(), y + 216, w, 18 }, J::centred, down ? look::card : look::accent);
        c.text (Hand::text, 15, keyLetter (i), { r.getX(), y + 239, w, 17 }, J::centred, down ? look::card : look::soft);
    }
    for (int i = 0; i < numChords; ++i)
    {
        const Rect r (x0 + (float) (blackAfter[i] + 1) * w - 28, y, 56, 168); const auto& d = song[(size_t) i]; const bool now = d.on && i == sel;
        c.box (Canvas::blob (r.reduced (1), 3, 4, 12, 9), now ? look::accent : d.on ? look::ink : look::soft, 2, now ? look::accent : look::ink);
        if (! d.on) { c.text (Hand::title, 46, "+", { r.getX(), y + 36, 56, 44 }, J::centred, look::card); continue; }
        const auto p = brain::partsOf (d, key());
        if (p.own)                                        // a name of one's own: up to three lines
        {
            juce::StringArray lines; float px = p.root.length() < 5 ? 25.0f : 20.0f;
            for (auto& word : juce::StringArray::fromTokens (p.root, " ", ""))
            {
                String line; for (int j = 0; j < word.length(); ++j) { const auto next = line + word.substring (j, j + 1); if (c.textWidth (Hand::title, px, next) > 50 && line.isNotEmpty()) { lines.add (line); line = word.substring (j, j + 1); } else line = next; }
                if (lines.size() > 0 && c.textWidth (Hand::title, px, lines[lines.size() - 1] + " " + line) <= 50) lines.set (lines.size() - 1, lines[lines.size() - 1] + " " + line); else if (line.isNotEmpty()) lines.add (line);
            }
            for (int j = 0; j < juce::jmin (5, lines.size()); ++j) c.text (Hand::title, px, lines[j], { r.getX(), y + 40 + (float) j * 20, 56, 22 }, J::centred, look::card);
        }
        else
        {
            c.text (Hand::title, 36, p.root, { r.getX(), y + 38, 56, 36 }, J::centred, look::card);
            float px = 18; while (px > 12 && c.textWidth (Hand::text, px, p.colour) > 50) px -= 0.5f;
            c.text (Hand::text, px, p.colour, { r.getX(), y + 76, 56, 19 }, J::centred, look::card);
            c.text (Hand::text, 18, p.bass, { r.getX(), y + 96, 56, 19 }, J::centred, look::card);
        }
    }
    keyboardHot ({ x0, y, w * 14, h }, first, 14, 168, 0.44f);
    for (int i = 0; i < numChords; ++i)
    {
        if (! song[(size_t) i].on) continue;
        const Rect gear (x0 + (float) (blackAfter[i] + 1) * w - 22, y + 4, 44, 34);
        c.draw ([gear] (juce::Graphics& g)
        {
            const auto m = gear.getCentre(); g.setColour (juce::Colour (0xffd9cdb8));
            g.drawEllipse (juce::Rectangle<float> (11.6f, 11.6f).withCentre (m), 1.9f); g.drawEllipse (juce::Rectangle<float> (4, 4).withCentre (m), 1.9f);
            for (int t = 0; t < 8; ++t) { const float a = (float) t * juce::MathConstants<float>::pi / 4; g.drawLine ({ m + juce::Point<float> (std::sin (a), std::cos (a)) * 5.8f, m + juce::Point<float> (std::sin (a), std::cos (a)) * 8.8f }, 1.9f); }
        });
        c.click (gear, [this, i] { openChord (i); });
    }
}

// One version of the chord. A red dot: it suits the song.
float GloriaKeyEditor::version (Canvas& c, float x, float y, int nat, int col, const String& label, bool keepOwn, const std::vector<brain::Idea>& tips, float pad)
{
    const auto me = cell(); const bool now = me.on && me.my != 1 && me.nat == nat && me.col == col;
    bool tip = false; for (auto& t : tips) tip = tip || (t.nat == nat && t.col == col);
    const float w = std::ceil (c.textWidth (Hand::text, 18, label)) + pad * 2 + 4 + (tip ? 9 : 0);
    c.pill (x, y, {}, ! me.on ? Style::faded : now ? Style::selected : Style::normal, [=] { change (-9, nat, col, -9, keepOwn); }, w);
    c.text (Hand::text, 18, label, { x, y, tip ? w - 9 : w, 36 }, J::centred, (now ? look::card : look::ink).withMultipliedAlpha (me.on ? 1.0f : 0.45f));
    if (tip) { const Rect dot (x + w - pad - 6, y + 16, 5, 5); const auto red = now ? juce::Colour (0xfff4a590) : look::accent; c.draw ([dot, red] (juce::Graphics& g) { g.setColour (red); g.fillEllipse (dot); }); }
    return w;
}

void GloriaKeyEditor::buildInfo()
{
    auto& c = canvas; const Rect r (28, 451, 896, 204); const auto me = cell();
    c.box (Canvas::blob (r.reduced (1.2f), 17, 13, 19, 12), look::card, 2.4f);
    c.label (me.on ? "chord " + String (sel + 1) + ", " + blackName (sel) + " key" : String ("no chord"), 50, 514);
    const auto name = me.on ? brain::partsOf (me, key()).all() : String ("empty");
    float px = 44; while (px > 18 && c.textWidth (Hand::title, px, name) > 192) px -= 1;
    c.text (Hand::title, px, name, { 50, 526, 200, 48 }, J::left, look::accent);
    constexpr float lx = 264, x0 = 346, y1 = 468, y2 = 513, y3 = 558, y4 = 603;
    if (! me.on)
    {
        c.text (Hand::text, 21, "Click + on a black key to add a chord of your song,", { lx, 521, 500, 28 }, J::left);
        c.text (Hand::text, 21, "then play it on the white keys.", { lx, 549, 500, 28 }, J::left);
        if (emptied) c.pill (836, 535, "undo", Style::normal, [this] { const auto s = *emptied; for (int i = 0; i < numChords; ++i) proc.setCell (i, s[(size_t) i]); emptied.reset(); refreshAll(); });
        return;
    }
    {
        juce::StringArray notes; for (auto& s : theory::ladder (brain::toChord (me))) notes.addIfNotAlreadyThere (brain::noteName (me, key(), brain::toChord (me).base() + s.semitones));
        const auto t = notes.joinIntoString (brain::u (" \xc2\xb7 ")); float q = 18; while (q > 12 && c.textWidth (Hand::text, q, t) > 205) q -= 0.5f;
        c.text (Hand::text, q, t, { 50, 577, 210, 24 }, J::left);
    }
    const auto tips = tipsFor (sel);
    c.label ("yours", lx, y1 + 18);
    auto mineAgain = me; mineAgain.my = me.my != 0 ? 1 : 0; mineAgain.nat = me.ownNat; mineAgain.col = me.ownCol; if (mineAgain.my == 1) mineAgain.bass = -1;
    c.pill (x0, y1, brain::partsOf (mineAgain, key()).all(), me.my == 1 || (me.my == 0 && me.nat == me.ownNat && me.col == me.ownCol) ? Style::selected : Style::normal, [this, mineAgain] { write (mineAgain); });
    if (! tips.empty())
    {
        const auto why = tips.front().why; const float w = c.textWidth (Hand::text, 18, why);
        c.text (Hand::text, 18, why, { 902 - w - 4, y1, w + 4, 36 }, J::right, look::accent);
        c.draw ([w] (juce::Graphics& g) { g.setColour (look::accent); g.fillEllipse (902 - w - 14, y1 + 16, 5, 5); });
    }
    const auto rootText = brain::nameIn (key(), me.pc).text;
    auto family = [&] (const String& label, int nat, float y, bool skipPlain)
    {
        c.label (label, lx, y + 18); float x = x0;
        for (int i = skipPlain ? 1 : 0; i < theory::numColours[nat]; ++i) { const int col = theory::colourAt (nat, i); x += version (c, x, y, nat, col, rootText + brain::colourSuffix (nat, col), true, tips, 8) + 4; }
    };
    static const char* families[] = { "major", "minor", "with a 7", "dim", "sus2", "sus4" };
    if (me.nat == theory::maj || me.nat == theory::dom) { family ("major", theory::maj, y2, false); family ("with a 7", theory::dom, y3, true); }
    else family (families[me.nat], me.nat, y2, false);

    c.label ("song", lx, y4 + 18);
    float x = x0;
    x += c.pill (x, y4, "enrich all", Style::normal, [this] { for (int i = 0; i < numChords; ++i) { auto a = song[(size_t) i]; if (! a.on || a.my == 1 || ! hasKey) continue; const auto f = brain::ideas (song, i, theKey, true); if (f.empty()) continue; a.nat = f[0].nat; a.col = f[0].col; proc.setCell (i, a); } emptied.reset(); refreshAll(); }) + 5;
    c.pill (x, y4, "back to my chords", Style::normal, [this] { for (int i = 0; i < numChords; ++i) { auto a = song[(size_t) i]; if (! a.on) continue; a.nat = a.ownNat; a.col = a.ownCol; if (a.my != 0) { a.my = 1; a.bass = -1; } proc.setCell (i, a); } refreshAll(); });
    const float w = std::ceil (c.textWidth (Hand::text, 18, "empty all keys")) + 28;
    c.pill (902 - w, y4, "empty all keys", Style::normal, [this] { const auto was = song; for (int i = 0; i < numChords; ++i) proc.setCell (i, {}); proc.setValue (pid::songKey, 0); emptied = was; sel = 0; refreshAll(); }, w);
}

void GloriaKeyEditor::buildSmallKeyboard()
{
    auto& c = canvas; constexpr float x0 = 28, y = 715, w = 896.0f / 49.0f;     // C1 to B7
    const auto lo = proc.engine.soundingLow.load(), hi = proc.engine.soundingHigh.load(), klo = proc.engine.keysLow.load(), khi = proc.engine.keysHigh.load();
    const auto me = cell(); String sent; int count = 0;
    for (int n = 0; n < 128; ++n) if (bit (lo, hi, n) && ++count <= 12) sent << (me.on ? brain::noteName (me, key(), n) : brain::rootName (n % 12)) << String (n / 12 - 2) << "  ";
    c.text (Hand::text, 16, "notes sent to the synth: " + (count == 0 ? String ("none") : sent.trimEnd()), { 28, 667, 600, 20 }, J::left, look::soft);
    if (proc.engine.loopSeen.load()) c.text (Hand::text, 16, "the synth sends its notes back: they are ignored", { 524, 667, 400, 20 }, J::right, look::accent);

    // The split: what is on its left plays the bass.
    const int split = v (pid::split); const bool on = split > 24;
    const float sx = x0 + (float) (7 * ((split - 24) / 12) + juce::jmax (0, theory::degreeOf (0, split % 12))) * w;
    const Rect tab (juce::jlimit (x0, x0 + 834, sx - 31), 690, 62, 24);
    const String name = on ? keyLetter (juce::jmax (0, theory::degreeOf (0, split % 12))) + String (split / 12 - 2) : String ("split");
    c.draw ([&c, sx, tab, name, on] (juce::Graphics& g)
    {
        g.setColour (look::ink); g.fillRect (28.0f, 701.0f, 896.0f, 2.5f);
        if (on) { g.setColour (look::accent); g.fillRoundedRectangle (28, 699, sx - 28, 7, 3); }
        auto tag = [&] (const String& t, float x, juce::Colour col) { const float tw = c.textWidth (Hand::text, 16, t); g.setColour (look::paper); g.fillRect (x, 691.0f, tw + 16, 22.0f); c.drawText (g, Hand::text, 16, t, { x + 8, 692, tw, 20 }, J::left, col); };
        if (! on) tag ("slide it right to play the bass with your left hand", 104, look::soft);
        else { if (sx > 160) tag ("bass", 28 + (sx - 28) / 2 - 34, look::accent); if (tab.getRight() < 770) tag ("notes of the chord", tab.getRight() + 16, look::soft); }
        const auto p = Canvas::blob (tab.reduced (1.2f), 8, 6, 9, 5); g.setColour (on ? look::accent : look::card); g.fillPath (p); g.setColour (look::ink); g.strokePath (p, juce::PathStrokeType (2.3f));
        c.drawText (g, Hand::text, 16, name, tab, J::centred, on ? look::card : look::ink);
    });
    auto slide = [this] (const Canvas::Mouse& m) { if (m.mods.isAltDown()) { set (pid::split, 24); return; } const int i = juce::jlimit (0, 42, juce::roundToInt ((m.at.x - 28) / 896.0f * 49.0f)); set (pid::split, 24 + 12 * (i / 7) + theory::scales[0][i % 7]); };
    c.hot ({ x0, 689, 896, 26 }, slide, slide);

    std::array<bool, numChords> filled {}; for (int i = 0; i < numChords; ++i) filled[(size_t) i] = song[(size_t) i].on;
    const int now = me.on ? sel : -1;
    c.draw ([=] (juce::Graphics& g)
    {
        const juce::Colour red (0xffc4432f), none (0xff8a7f72);
        for (int pass = 0; pass < 2; ++pass)
            for (int n = 24, white = 0; n < 108; ++n)
            {
                const int k = theory::chordKey (n); const bool black = k >= 0;
                if (black == (pass == 1))
                {
                    const Rect r = black ? Rect (x0 + (float) white * w - 5.8f, y, 11.6f, 45) : Rect (x0 + (float) white * w, y, w, 74);
                    const auto p = Canvas::blob (r.reduced (0.7f), 1, 1, 4, 3);
                    g.setColour (black ? (k == now ? red : filled[(size_t) k] ? look::ink : none) : bit (klo, khi, n) ? red : on && n < split ? look::rose : look::card); g.fillPath (p);
                    g.setColour (look::ink); g.strokePath (p, juce::PathStrokeType (1.4f));
                }
                if (! black) ++white;
            }
    });
    keyboardHot ({ x0, y, 896, 74 }, 24, 49, 45, 0.33f);
}

// ================================ panels over the window ================================

void GloriaKeyEditor::buildModal()
{
    modal.draw ([] (juce::Graphics& g) { g.fillAll (look::ink.withAlpha (0.5f)); });
    modal.hot (modal.getLocalBounds().toFloat(), {});        // nothing behind answers
    if (panel == Panel::chord) buildChordPanel();
    if (panel == Panel::own && own) buildOwnPanel();
}

void GloriaKeyEditor::buildChordPanel()
{
    auto& c = modal; const auto me = cell(); const auto tips = tipsFor (sel);
    constexpr float x = 98, lx = x + 32, x0 = x + 107, right = x + 724;
    // The row of one's own chords can take several lines.
    const float firstX = x0 + std::ceil (c.textWidth (Hand::text, 18, me.my == 1 ? "edit my chord" : "my chord")) + 36 + 5;
    struct Place { float x, y; }; std::vector<Place> places; float px = firstX, py = 0;
    std::vector<String> titles;
    for (auto& i : mine)
    {
        titles.push_back (brain::partsOf (i.cell, key()).all()); const float w = std::ceil (c.textWidth (Hand::text, 18, titles.back())) + 28;
        if (px + w > right && px > firstX) { px = firstX; py += 41; }
        places.push_back ({ px, py }); px += w + 5;
    }
    const bool tooMany = py > 82; const float rows = juce::jmin (82.0f, py), h = 502 + rows, top = (H - h) / 2;

    c.box (Canvas::blob ({ x, top, 756, h }, 19, 14, 21, 13), look::card, 2.4f);
    c.label ("chord " + String (sel + 1) + " of your song, on the " + blackName (sel) + " key", lx, top + 34);
    c.text (Hand::title, 60, me.on ? brain::partsOf (me, key()).all() : String ("pick a root"), { lx, top + 48, 480, 58 }, J::left, look::accent);
    if (me.on)
    {
        juce::StringArray notes; for (auto& s : theory::ladder (brain::toChord (me))) notes.addIfNotAlreadyThere (brain::noteName (me, key(), brain::toChord (me).base() + s.semitones));
        c.text (Hand::text, 20, notes.joinIntoString (brain::u (" \xc2\xb7 ")), { x + 424, top + 78, 300, 28 }, J::right);
    }
    float y = top + 122;
    auto line = [&] (const String& n) { c.label (n, lx, y + 18); };
    line ("ideas"); px = x0;
    px += c.arrow (px, y, -1, [this] (bool) { if (sugOn) selectSuggestion (-1); }, sugOn) + 5;
    px += c.pill (px, y, sugOn ? "suggest another" : "suggest a chord", Style::red, [this] { selectSuggestion (1); }, 0, 18) + 13;
    if (sugOn && sug >= 0) c.text (Hand::text, 19, sugs[(size_t) sug].why, { px, y, 400, 36 }, J::left, look::accent);
    y += 52; line ("root");
    for (int i = 0; i < 12; ++i) c.pill (x0 + (float) i * 51, y, brain::rootName (i), me.on && me.pc == i ? Style::selected : Style::normal, [this, i] { if (cell().on && cell().my == 1) transpose (i); else change (i, -9, -9, -9, false); }, 46);
    const auto style = [&] (bool on) { return ! me.on ? Style::faded : on ? Style::selected : Style::normal; };
    y += 52; line ("chord"); px = x0;
    static const char* names[] = { "major","minor","dominant (7)","diminished","sus2","sus4" };
    for (int i = 0; i < 6; ++i) px += c.pill (px, y, names[i], style (me.nat == i && me.my != 1), [this, i] { change (-9, i, brain::plainColour (i), -9, false); }) + 5;
    y += 52; line ("colour"); px = x0;
    for (int i = 0; i < theory::numColours[me.nat]; ++i) { const int col = theory::colourAt (me.nat, i); px += version (c, px, y, me.nat, col, brain::colourLabel (me.nat, col), false, tips, 11) + 5; }
    y += 52; line ("bass"); px = x0;
    px += c.pill (px, y, "same", style (me.bass < 0), [this] { change (-9, -9, -9, -1, true); }, 50, 2) + 5;
    for (int i = 0; i < 12; ++i) px += c.pill (px, y, brain::rootName (i), style (me.bass == i), [this, i] { change (-9, -9, -9, i, true); }, 41, 2) + 5;
    y += 52; line ("mine");
    const Rect r (x0, y, firstX - x0 - 5, 36);
    c.box (Canvas::blob (r.reduced (1), 12, 9, 13, 8), look::card, 2, look::accent); c.text (Hand::text, 18, me.my == 1 ? "edit my chord" : "my chord", r, J::centred, look::accent);
    c.click (r, [this] { openOwn(); });
    if (mine.empty()) c.text (Hand::text, 16, "write or play your own notes", { firstX + 6, y, 300, 36 }, J::left, look::soft);
    for (size_t i = 0; i < mine.size(); ++i)
    {
        if (places[i].y > rows) break;
        const auto& it = mine[i].cell; const bool now = me.on && me.my == 1 && me.notes == it.notes && me.low == it.low && me.name == it.name;
        c.pill (places[i].x, y + places[i].y, titles[i], now ? Style::selected : Style::normal, [this, it] { write (it); });
    }
    if (tooMany) c.text (Hand::text, 15, "more in the folder Chords", { lx, y + rows + 34, 300, 18 }, J::left, look::soft);
    y += 58 + rows;
    c.pill (lx, y, "clear", style (false), [this] { write ({}, false); });
    c.pill (right - 82, y, "done", Style::selected, [this] { closeChord(); }, 82);
    if (sel < numChords - 1 && me.on) { const float w = std::ceil (c.textWidth (Hand::text, 18, "next chord")) + 40; c.pill (right - 90 - w, y, "next chord", Style::normal, [this] { const int n = sel + 1; openChord (n); }, w); }
}

void GloriaKeyEditor::buildOwnPanel()
{
    auto& c = modal; constexpr float x = 76, top = 170, h = 480, lx = x + 32, kx = lx, ky = top + 122, kw = 26.25f;
    const auto& o = *own; const bool any = ! o.notes.empty(); const brain::Cell me = any ? ownCell() : brain::Cell();
    c.box (Canvas::blob ({ x, top, 800, h }, 19, 14, 21, 13), look::card, 2.4f);
    const bool known = any && brain::recognise (me.notes, me.low).known;
    c.label (o.name.trim().isNotEmpty() ? "your name for it" : known ? "name found, type to change it" : "name, type your own", lx, top + 34);
    nameField.setBounds ((int) lx, (int) top + 46, 330, 56);
    c.draw ([=] (juce::Graphics& g) { g.setColour (look::ink); g.fillRect (lx, top + 103, 330.0f, 2.4f); });
    const bool full = any && (int) o.notes.size() + (o.notes[0] % 12 != me.low ? 1 : 0) > 7;
    const String hint = full ? "There are only 7 white keys:\nthe highest note is left out." : o.rec ? "Play your chord on your keyboard.\nIt is written when you release the keys."
                        : ! any ? "Click the notes,\nor press rec and play them." : o.notes.size() > 6 ? "7 notes: the maximum,\none for each white key." : "Click to add or remove a note,\nor press rec and play.";
    const auto lines = juce::StringArray::fromLines (hint);
    for (int i = 0; i < lines.size(); ++i) c.text (Hand::text, 19, lines[i], { x + 400, top + 54 + (float) i * 24, 367, 24 }, J::right);

    for (int pass = 0; pass < 2; ++pass)
        for (int n = 36, w = 0; n < 84; ++n)
        {
            const bool black = theory::whiteOf (n) < 0, on = std::find (o.notes.begin(), o.notes.end(), n) != o.notes.end(); const juce::Colour red (0xffc4432f);
            if (black == (pass == 1))
            {
                const Rect r = black ? Rect (kx + (float) w * kw - 9, ky, 18, 84) : Rect (kx + (float) w * kw, ky, kw, 138);
                c.box (Canvas::blob (r.reduced (0.9f), 2, 2, 6, 5), on ? red : black ? look::ink : look::card, 1.8f);
                if (! black && (on || n % 12 == 0)) c.text (Hand::text, 16, on ? brain::noteName (me, key(), n) : "C" + String (n / 12 - 2), { r.getX(), ky + 112, kw, 18 }, J::centred, on ? look::card : look::soft);
            }
            if (! black) ++w;
        }
    c.hot ({ kx, ky, kw * 28, 138 }, [this] (const Canvas::Mouse& m)
    {
        const int n = keyAt (m, 36, 28, 84, 0.36f, false);
        if (own->rec) { mouseKey = n; proc.send ({ Engine::Command::press, Engine::mouse, n }); } else { mouseKey = -1; toggleNote (n); }
    }, {}, [this] { if (mouseKey >= 0) proc.send ({ Engine::Command::release, Engine::mouse }); mouseKey = -1; });
    // Notes out of the picture are still in the chord.
    int outside = 0; for (int n : o.notes) outside += n < 36 || n > 83 ? 1 : 0;

    float y = top + 278; c.label ("C key and bass play", lx, y + 18); float px = lx + 160;
    if (any)
    {
        std::vector<int> done; for (int n : o.notes) { const int p = n % 12; if (std::find (done.begin(), done.end(), p) != done.end()) continue; done.push_back (p); px += c.pill (px, y, brain::noteName (me, key(), p), me.low == p ? Style::selected : Style::normal, [this, p] { own->low = p; updateNameField(); refreshAll(); }, 46) + 5; }
        if (outside > 0) c.text (Hand::text, 16, String (outside) + (outside == 1 ? " note" : " notes") + " outside the picture", { 500, y, 343, 36 }, J::right, look::soft);
    }
    y += 54; c.label ("on the white keys", lx, y + 24); px = lx + 160;
    const auto l = any ? theory::ladder (brain::toChord (me)) : theory::Ladder();
    for (int i = 0; i < 7; ++i, px += 59)
    {
        c.box (Canvas::blob (Rect (px, y, 54, 48).reduced (1), 4, 4, 9, 8), look::card, 1.8f);
        c.text (Hand::text, 21, any ? brain::noteName (me, key(), me.low + l[(size_t) i].semitones) : brain::u ("\xe2\x80\x93"), { px, y + 4, 54, 22 }, J::centred, look::accent);
        c.text (Hand::text, 15, keyLetter (i), { px, y + 27, 54, 16 }, J::centred, look::soft);
    }
    y += 70; px = lx;
    if (o.rec) px += c.pill (px, y, "recording...", Style::red, [this] { setRecording (false); refreshAll(); }, 0, 16) + 5;
    else
    {
        const Rect r (px, y, 62, 36); c.box (Canvas::blob (r.reduced (1), 12, 9, 13, 8), look::card, 2, look::accent); c.text (Hand::text, 18, "rec", r, J::centred, look::accent);
        c.click (r, [this] { setRecording (true); refreshAll(); }); px += 67;
    }
    px += c.pill (px, y, "listen", any ? Style::normal : Style::faded, [this] { proc.send ({ Engine::Command::stopListening }); hear (ownCell()); }) + 5;
    px += c.pill (px, y, "clear", any ? Style::normal : Style::faded, [this] { own->low = -1; own->name.clear(); setNotes ({}); }) + 5;
    if (o.from != juce::File()) c.pill (px, y, "delete from mine", Style::normal, [this] { own->from.moveToTrash(); mine = OwnChords::load(); closeOwn(); });
    const float w = std::ceil (c.textWidth (Hand::text, 18, "save in mine")) + 48, right = x + 768;
    c.pill (right - w, y, "save in mine", o.notes.size() > 1 ? Style::selected : Style::faded, [this] { saveOwn(); }, w);
    const float cw = std::ceil (c.textWidth (Hand::text, 18, "cancel")) + 28; c.pill (right - w - 8 - cw, y, "cancel", Style::normal, [this] { closeOwn(); }, cw);
}
