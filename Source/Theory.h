// Theory.h
// Chords as numbers: tables, and what each key plays. Nothing here allocates
// memory: the audio thread uses it.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>

namespace theory
{
enum Nature { maj, min, dom, dim, sus2, sus4, numNatures };
constexpr int numChords = 10;                    // the black keys of two octaves

inline int mod (int n, int m) { return ((n % m) + m) % m; }

struct Colour { const char* name; int n; int iv[6]; };
constexpr int maxColours = 8;

// The names are UTF-8. "" = the plain chord (its name comes from the nature). Same table as GloriaChords.
inline const Colour colours[numNatures][maxColours] = {
    { { "", 3, {0,4,7} }, { "6", 4, {0,4,7,9} }, { "maj7", 4, {0,4,7,11} }, { "add9", 4, {0,4,7,14} },
      { "6/9", 5, {0,4,7,9,14} }, { "maj9", 5, {0,4,7,11,14} }, { "maj7\xe2\x99\xaf""11", 5, {0,4,7,11,18} } },
    { { "", 3, {0,3,7} }, { "m6", 4, {0,3,7,9} }, { "m7", 4, {0,3,7,10} }, { "m(add9)", 4, {0,3,7,14} },
      { "m9", 5, {0,3,7,10,14} }, { "m11", 6, {0,3,7,10,14,17} } },
    { { "", 3, {0,4,7} }, { "7sus4", 4, {0,5,7,10} }, { "7", 4, {0,4,7,10} }, { "9", 5, {0,4,7,10,14} },
      { "13", 6, {0,4,7,10,14,21} }, { "7\xe2\x99\xad""9", 5, {0,4,7,10,13} }, { "7\xe2\x99\xaf""9", 5, {0,4,7,10,15} }, { "7alt", 5, {0,4,10,15,20} } },
    { { "", 3, {0,3,6} }, { "m7\xe2\x99\xad""5", 4, {0,3,6,10} }, { "m11\xe2\x99\xad""5", 5, {0,3,6,10,17} }, { "dim7", 4, {0,3,6,9} } },
    { { "", 3, {0,2,7} }, { "6sus2", 4, {0,2,7,9} }, { "7sus2", 4, {0,2,7,10} } },
    { { "", 3, {0,5,7} }, { "7sus4", 4, {0,5,7,10} }, { "9sus4", 5, {0,5,7,10,14} } }
};
inline const int numColours[numNatures] = { 7, 6, 8, 4, 3, 3 };
// The colours from the simplest to the richest.
inline int colourAt (int nat, int i) { static const int d[8] = { 0,2,1,3,4,5,6,7 }; return nat == dom ? d[i] : i; }

inline const int scales[2][7] = { {0,2,4,5,7,9,11}, {0,2,3,5,7,8,10} };          // major, natural minor
inline const int natures[2][7] = { {maj,min,min,maj,dom,min,dim}, {min,dim,maj,min,min,maj,dom} };

inline bool inScale (int mode, int pc) { for (int x : scales[mode]) if (x == pc) return true; return false; }
inline int degreeOf (int mode, int pc) { for (int i = 0; i < 7; ++i) if (scales[mode][i] == pc) return i; return -1; }

// ---- the keyboard ----
inline int whiteOf (int note) { static const int k[12] = { 0,-1,1,-1,2,3,-1,4,-1,5,-1,6 }; return k[note % 12]; }
// Which of the ten chords a black key chooses (-1 = a white key). The same two octaves all along the keyboard.
inline int chordKey (int note)
{
    static const int k[24] = { -1,0,-1,1,-1,-1,2,-1,3,-1,4,-1, -1,5,-1,6,-1,-1,7,-1,8,-1,9,-1 };
    return k[note % 24];
}

struct Chord
{
    bool valid = false;
    int pc = 0, nat = maj, col = 0;
    int bass = -1;                      // -1 = the root
    int n = 0;                          // more than 0: a chord of one's own, its notes as they were played
    int notes[7] {};
    int low = 0;                        // own chord: the note of the C key and of the left hand

    int base() const { return n > 0 ? low : pc; }
    int bassPc() const { return n > 0 ? low : bass >= 0 ? bass : pc; }
    bool operator== (const Chord& o) const
    {
        if (valid != o.valid || pc != o.pc || nat != o.nat || col != o.col || bass != o.bass || n != o.n || (n > 0 && low != o.low)) return false;
        for (int i = 0; i < n; ++i) if (notes[i] != o.notes[i]) return false;
        return true;
    }
};

// The seven white keys, going up from the note of the C key.
// role: the interval in the table, roleBass, or ownRole + interval for a chord of one's own.
constexpr int roleBass = -1, ownRole = 100;
struct Step { int semitones = 0, role = 0; };
using Ladder = std::array<Step, 7>;

inline Ladder ladder (const Chord& c)
{
    Ladder l; int n = 0;
    auto add = [&] (int s, int r) { if (n < 7) l[(size_t) n++] = { s, r }; };
    if (c.n > 0)
    {
        const int d = mod (c.notes[0] - c.low, 12), from = c.notes[0] - d;
        auto role = [&] (int s) { return ownRole + mod (s + c.low - c.pc, 12); };
        if (d > 0) add (0, role (0));
        for (int i = 0; i < c.n; ++i) add (c.notes[i] - from, role (c.notes[i] - from));
        for (int s = l[(size_t) n - 1].semitones + 1; n < 7; ++s)
        {
            bool in = d > 0 && mod (s, 12) == 0;
            for (int i = 0; i < c.n; ++i) in = in || mod (c.notes[i] - from - s, 12) == 0;
            if (in) add (s, role (s));
        }
        if (c.low != c.pc) l[0].role = roleBass;
        return l;
    }
    const auto& t = colours[c.nat][c.col];
    if (c.bass >= 0 && c.bass != c.pc) add (mod (c.bass - c.pc, 12) - 12, roleBass);
    for (int i = 0; i < t.n; ++i) add (t.iv[i], t.iv[i]);
    for (int s = t.iv[t.n - 1] + 1; n < 7; ++s)
        for (int i = 0; i < t.n; ++i) if (mod (t.iv[i] - s, 12) == 0) { add (s, t.iv[i]); break; }
    return l;
}

inline int nearest (int pc, int note) { return note + mod (pc - note + 5, 12) - 5; }
inline int inRange (int m) { while (m > 107) m -= 12; while (m < 0) m += 12; return m; }

struct Sound { int note = -1, role = 0; };       // note -1 = nothing

// What a white key plays. Under split, the left hand: the root (or the chord's own bass),
// and with fifth, F G A B play its fifth.
inline Sound soundOf (const Chord& c, int key, int split, bool fifth)
{
    const int w = whiteOf (key);
    if (! c.valid || w < 0) return {};
    if (key < split)
    {
        const int low = c.bassPc();
        if (fifth && w > 2)
        {
            auto has = [&] (int iv)
            {
                if (c.n > 0) { for (int i = 0; i < c.n; ++i) if (mod (c.notes[i] - c.pc, 12) == iv) return true; return false; }
                const auto& t = colours[c.nat][c.col]; for (int i = 0; i < t.n; ++i) if (t.iv[i] == iv) return true; return false;
            };
            const int q = has (7) ? 7 : has (6) ? 6 : has (8) || c.n == 0 ? 8 : 0, pc = mod (c.pc + q, 12);
            if (pc == low) return { inRange (nearest (c.pc, key)), 0 };      // C/G has its fifth in the bass: the other note is the root
            return { inRange (nearest (pc, key)), q > 0 ? 7 : 0 };
        }
        return { inRange (nearest (low, key)), roleBass };
    }
    const auto s = ladder (c)[(size_t) w];
    return { inRange (nearest (c.base(), key - key % 12) + s.semitones), s.role };
}
} // namespace theory
