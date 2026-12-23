// Engine.h
// MIDI in, the notes of the chosen chord out. Runs on the audio thread: no
// memory allocation (every list has a fixed size).
//
// - Black keys choose a chord and make no sound. White keys play its notes.
// - Changing chord moves the notes that are held at once; the ones both
//   chords share keep ringing.
// - Split: under the split key the left hand plays the bass, one note at a
//   time, the last key pressed wins.
// - Two keys on the same note: it is struck again, and rings until both are released.
// - Recording a chord (and "off"): the keys play their real notes.
// - MIDI loops (a synth that sends back what it gets): see heard().
#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include <atomic>
#include "Theory.h"

class Engine
{
public:
    struct Settings { bool on = true; std::array<theory::Chord, theory::numChords> chords {}; int split = 0; bool fifth = false; };

    // Orders from the window.
    struct Command
    {
        enum Type { press, release, select, listen, stopListening, recordOn, recordOff, stopAll } type = stopAll;
        int source = 0, note = 0;       // press: the key. select: the chord. listen: the note itself
        float wait = 0, seconds = 0;    // listen
    };
    static constexpr int mouse = 1000;
    struct Recorded { int note = 0; bool on = false; };

    void prepare (double sampleRate)
    {
        sr = sampleRate; heldCount = rawCount = listenCount = sentCount = 0; clock = 0; recording = false; loop = false; streak = misses = 0;
        sounding.fill (0); echoes.fill (0); offAt.fill (-1000000000); out.ensureSize (8192); publish();
    }

    void process (juce::MidiBuffer& midi, int n, const Settings& s, const Command* commands, int numCommands)
    {
        out.clear(); set = &s; forget();
        if (! s.on) heldCount = listenCount = 0;
        for (int i = 0; i < numCommands; ++i) obey (commands[i]);
        update (0);
        for (const auto meta : midi) handle (meta.getMessage(), juce::jlimit (0, juce::jmax (0, n - 1), meta.samplePosition));
        for (int i = listenCount; --i >= 0;)
        {
            auto& l = listening[(size_t) i]; if (l.wait > 0) { l.wait -= n; continue; }
            if ((l.left -= n) <= 0) { for (int j = i; j < listenCount - 1; ++j) listening[(size_t) j] = listening[(size_t) j + 1]; --listenCount; }
        }
        clock += n;
        midi.swapWith (out); publish();
    }

    // ---- for the window ----
    std::atomic<int> selected { 0 };                                       // the last black key chosen (saved with the session)
    std::atomic<int> current { -1 };                                       // the chord in use, -1 = none
    std::atomic<juce::uint64> soundingLow { 0 }, soundingHigh { 0 }, keysLow { 0 }, keysHigh { 0 };
    std::atomic<bool> loopSeen { false };
    bool takeRecorded (Recorded& r)
    {
        const auto x = fifo.read (1);
        if (x.blockSize1 + x.blockSize2 == 0) return false;
        r = recorded[(size_t) (x.blockSize1 > 0 ? x.startIndex1 : x.startIndex2)]; return true;
    }

private:
    struct Held { int source, key, channel; int velocity; bool suspect; };
    struct Raw { int source, note, channel; };
    struct Listen { int note, wait, left; };
    struct Sent { int note, velocity; juce::int64 at; bool back; };
    static constexpr int maxHeld = 64;

    // ---- keys ----
    bool isHeld (int source) const
    {
        for (int i = 0; i < heldCount; ++i) if (held[(size_t) i].source == source) return true;
        for (int i = 0; i < rawCount; ++i)  if (raws[(size_t) i].source == source) return true;
        return false;
    }
    void keyDown (int source, int key, int ch, int vel, bool suspect, int pos)
    {
        if (! set->on || recording) { rawDown (source, key, ch, vel, pos); return; }
        const int chord = theory::chordKey (key);
        if (chord >= 0) { if (set->chords[(size_t) chord].valid) selected = chord; update (pos); return; }
        drop (source);
        if (heldCount == maxHeld) return;
        held[(size_t) heldCount++] = { source, key, ch, vel, suspect };
        update (pos, source);
    }
    void keyUp (int source, int pos) { rawUp (source, pos); drop (source); update (pos); }
    void drop (int source)
    {
        for (int i = 0; i < heldCount; ++i)
            if (held[(size_t) i].source == source) { for (int j = i; j < heldCount - 1; ++j) held[(size_t) j] = held[(size_t) j + 1]; --heldCount; return; }
    }

    // ---- real notes: "off", and recording a chord ----
    void rawDown (int source, int note, int ch, int vel, int pos)
    {
        rawUp (source, pos);
        if (rawCount == maxHeld) return;
        bool already = false; for (int i = 0; i < rawCount; ++i) already = already || raws[(size_t) i].note == note;
        raws[(size_t) rawCount++] = { source, note, ch };
        if (! already) { release (note, pos); noteOn (note, ch, vel, pos); }
        tell ({ note, true });
    }
    void rawUp (int source, int pos)
    {
        for (int i = 0; i < rawCount; ++i)
        {
            if (raws[(size_t) i].source != source) continue;
            const int note = raws[(size_t) i].note;
            for (int j = i; j < rawCount - 1; ++j) raws[(size_t) j] = raws[(size_t) j + 1];
            --rawCount;
            for (int j = 0; j < rawCount; ++j) if (raws[(size_t) j].note == note) return;
            release (note, pos); tell ({ note, false }); return;
        }
    }
    void tell (Recorded r)
    {
        if (! recording) return;
        const auto w = fifo.write (1); const int at = w.blockSize1 > 0 ? w.startIndex1 : w.blockSize2 > 0 ? w.startIndex2 : -1;
        if (at >= 0) recorded[(size_t) at] = r;
    }

    // ---- MIDI in ----
    void handle (const juce::MidiMessage& m, int pos)
    {
        const int note = m.getNoteNumber();
        if (m.isNoteOn())
        {
            const bool back = heard (note, m.getVelocity(), pos);
            if (loop && back) { ++echoes[(size_t) note]; return; }
            keyDown (note, note, m.getChannel(), m.getVelocity(), back, pos);
        }
        else if (m.isNoteOff())
        {
            // In a loop, two note-offs come for a held key: ours (just sent) and the player's.
            auto& e = echoes[(size_t) note];
            if (loop && e > 0 && (! isHeld (note) || (double) (clock + pos - offAt[(size_t) note]) < window * sr)) { --e; return; }
            keyUp (note, pos);
        }
        else
        {
            if (m.isAllNotesOff() || m.isAllSoundOff()) { heldCount = listenCount = 0; while (rawCount > 0) rawUp (raws[0].source, pos); echoes.fill (0); update (pos); }
            out.addEvent (m, pos);
        }
    }

    // Is this note one of ours, sent back by the synth? One cannot tell from a single
    // note: a fast arpeggio also presses keys that have just been played (C then E plays
    // C E G...). A synth that echoes sends back every note: five in a row, or one on a key
    // that is already down, and the filter goes on (see also "all"). It goes off when notes stop coming back.
    bool heard (int note, int velocity, int pos)
    {
        for (int i = 0; i < sentCount; ++i)
        {
            auto& s = sent[(size_t) i];
            if (s.back || s.note != note || s.velocity != velocity || (double) (clock + pos - s.at) > window * sr) continue;
            s.back = true; ++streak; misses = 0;
            // Every older note should be back too (a player skips some), after about the same time.
            const auto lag = clock + pos - s.at; bool all = true;
            for (int j = 0; j < sentCount; ++j) all = all && (sent[(size_t) j].back || (double) (clock + pos - sent[(size_t) j].at) < (double) lag + 0.02 * sr);
            lags[(size_t) (streak % 5)] = lag;
            const auto range = std::minmax_element (lags.begin(), lags.end()); const bool steady = (double) (*range.second - *range.first) < 0.012 * sr;
            if (! loop && ((streak >= 5 && all && (steady || streak >= 10)) || isHeld (note)))
            {
                loop = true;
                for (int j = heldCount; --j >= 0;)                          // the keys the loop has pressed
                    if (held[(size_t) j].suspect) { ++echoes[(size_t) held[(size_t) j].key]; drop (held[(size_t) j].source); }
                update (pos);
            }
            return true;
        }
        return false;
    }
    void forget()
    {
        int keep = 0;
        for (int i = 0; i < sentCount; ++i)
        {
            const auto s = sent[(size_t) i];
            if ((double) (clock - s.at) <= window * sr) { sent[(size_t) keep++] = s; continue; }
            if (! s.back) { streak = 0; if (++misses >= 4 && loop) { loop = false; echoes.fill (0); } }
        }
        sentCount = keep;
    }

    void obey (const Command& c)
    {
        switch (c.type)
        {
            case Command::press:   keyDown (c.source, juce::jlimit (0, 127, c.note), 1, 102, false, 0); break;
            case Command::release: keyUp (c.source, 0); break;
            case Command::select:  selected = juce::jlimit (0, theory::numChords - 1, c.note); break;
            case Command::listen:  if (listenCount < (int) listening.size()) listening[(size_t) listenCount++] = { c.note, (int) (c.wait * sr), juce::jmax (1, (int) (c.seconds * sr)) }; break;
            case Command::stopListening: listenCount = 0; break;
            case Command::recordOn:  heldCount = listenCount = 0; recording = true; break;
            case Command::recordOff: recording = false; break;
            case Command::stopAll: heldCount = listenCount = 0; recording = false; while (rawCount > 0) rawUp (raws[0].source, 0); break;
        }
    }

    // ---- what should sound now ----
    // struck: the key that has just been pressed (its note is played again even if it rings).
    void update (int pos, int struck = -1)
    {
        int c = selected.load();
        if (! set->chords[(size_t) c].valid) { c = -1; for (int i = theory::numChords; --i >= 0;) if (set->chords[(size_t) i].valid) c = i; }
        current = c;

        struct Want { int channel = 0, velocity = 0; bool again = false; };
        std::array<Want, 128> want {};
        int left = -1; for (int i = 0; i < heldCount; ++i) if (held[(size_t) i].key < set->split) left = i;
        if (c >= 0)
            for (int i = 0; i < heldCount; ++i)
            {
                const auto& h = held[(size_t) i];
                if (h.key < set->split && i != left) continue;
                const int note = theory::soundOf (set->chords[(size_t) c], h.key, set->split, set->fifth).note; if (note < 0) continue;
                auto& w = want[(size_t) note]; const bool now = h.source == struck;
                if (w.channel == 0 || now) { w.channel = h.channel; w.velocity = h.velocity; }
                w.again = w.again || now;
            }
        for (int i = 0; i < listenCount; ++i)
            if (const auto& l = listening[(size_t) i]; l.wait <= 0) { auto& w = want[(size_t) juce::jlimit (0, 127, l.note)]; if (w.channel == 0) { w.channel = 1; w.velocity = 96; } }
        for (int i = 0; i < rawCount; ++i) { auto& w = want[(size_t) raws[(size_t) i].note]; if (w.channel == 0) w.channel = -1; }      // they look after themselves

        for (int n = 0; n < 128; ++n) if (want[(size_t) n].channel == 0 || want[(size_t) n].again) release (n, pos);
        for (int n = 0; n < 128; ++n) if (want[(size_t) n].channel > 0 && sounding[(size_t) n] == 0) noteOn (n, want[(size_t) n].channel, want[(size_t) n].velocity, pos);
    }

    void noteOn (int note, int ch, int vel, int pos)
    {
        vel = juce::jlimit (1, 127, vel);
        out.addEvent (juce::MidiMessage::noteOn (ch, note, (juce::uint8) vel), pos);
        sounding[(size_t) note] = ch;
        if (sentCount == (int) sent.size()) { for (int i = 1; i < sentCount; ++i) sent[(size_t) i - 1] = sent[(size_t) i]; --sentCount; }
        sent[(size_t) sentCount++] = { note, vel, clock + pos, false };
    }
    void release (int note, int pos)
    {
        auto& ch = sounding[(size_t) note]; if (ch == 0) return;
        out.addEvent (juce::MidiMessage::noteOff (ch, note), pos); ch = 0; offAt[(size_t) note] = clock + pos;
    }

    void publish()
    {
        juce::uint64 s[2] {}, k[2] {};
        for (int i = 0; i < 128; ++i) if (sounding[(size_t) i] != 0) s[i / 64] |= (juce::uint64) 1 << (i & 63);
        int left = -1;
        for (int i = 0; i < heldCount; ++i) { const int key = held[(size_t) i].key; if (set != nullptr && key < set->split) left = key; else k[key / 64] |= (juce::uint64) 1 << (key & 63); }
        if (left >= 0) k[left / 64] |= (juce::uint64) 1 << (left & 63);
        soundingLow = s[0]; soundingHigh = s[1]; keysLow = k[0]; keysHigh = k[1]; loopSeen = loop;
    }

    static constexpr double window = 0.15;                                 // seconds: how late an echo can be
    double sr = 48000; juce::int64 clock = 0;
    const Settings* set = nullptr;
    juce::MidiBuffer out;
    std::array<Held, maxHeld> held {}; int heldCount = 0;
    std::array<Raw, maxHeld> raws {}; int rawCount = 0;
    std::array<Listen, 32> listening {}; int listenCount = 0;
    std::array<int, 128> sounding {};                                      // the channel of each note that rings, 0 = silent
    std::array<Sent, 64> sent {}; int sentCount = 0; std::array<juce::int64, 5> lags {};
    std::array<int, 128> echoes {}; std::array<juce::int64, 128> offAt {};
    bool recording = false, loop = false; int streak = 0, misses = 0;
    juce::AbstractFifo fifo { 256 }; std::array<Recorded, 256> recorded {};
};
