// SongBrain.h
// The musical advice (window only): note names, the key of a song, the
// colours to try on a chord, the chords that could come next, the name of
// a chord made by hand. The advice is the same as in GloriaChords, on ten chords.
#pragma once
#include <juce_core/juce_core.h>
#include <array>
#include <vector>
#include "Theory.h"

namespace brain
{
using juce::String;
inline String u (const char* s) { return String (juce::CharPointer_UTF8 (s)); }
inline const char* sharp = "\xe2\x99\xaf";
inline const char* flat  = "\xe2\x99\xad";

struct Key { int key = 0, mode = 0; bool operator== (const Key& o) const { return key == o.key && mode == o.mode; } };
struct Name { int pc = 0, letter = 0; String text; };

inline const int letterPc[7] = {0,2,4,5,7,9,11};
inline String letter (int i) { return String::charToString ((juce::juce_wchar) "CDEFGAB"[i]); }

inline String tonic (int key, int mode)
{
    static const char* t[2][12] = {
        { "C","D\xe2\x99\xad","D","E\xe2\x99\xad","E","F","G\xe2\x99\xad","G","A\xe2\x99\xad","A","B\xe2\x99\xad","B" },
        { "C","C\xe2\x99\xaf","D","E\xe2\x99\xad","E","F","F\xe2\x99\xaf","G","G\xe2\x99\xaf","A","B\xe2\x99\xad","B" } };
    return u (t[mode][key]);
}
inline String rootName (int pc)
{
    static const char* t[12] = { "C","D\xe2\x99\xad","D","E\xe2\x99\xad","E","F","F\xe2\x99\xaf","G","A\xe2\x99\xad","A","B\xe2\x99\xad","B" };
    return u (t[pc]);
}
inline int letterOf (const String& name) { return String ("CDEFGAB").indexOfChar (name[0]); }

inline String spell (int pc, int letterIndex)
{
    int a = theory::mod (pc - letterPc[letterIndex], 12); if (a > 6) a -= 12;
    return letter (letterIndex) + (a > 0 ? String::repeatedString (u (sharp), a) : String::repeatedString (u (flat), -a));
}

inline Name degreeName (Key k, int d)
{
    const int li = theory::mod (letterOf (tonic (k.key, k.mode)) + d, 7), pc = theory::mod (k.key + theory::scales[k.mode][d], 12);
    return { pc, li, spell (pc, li) };
}
inline Name nameIn (const Key* k, int pc)
{
    if (k != nullptr) for (int d = 0; d < 7; ++d) { const auto x = degreeName (*k, d); if (x.pc == pc) return x; }
    const auto t = rootName (pc);
    return { pc, letterOf (t), t };
}

inline String plainSuffix (int nat) { static const char* s[] = { "", "m", "", "dim", "sus2", "sus4" }; return s[nat]; }
inline String shortSuffix (int nat) { static const char* s[] = { "", "m", "7", "dim", "sus2", "sus4" }; return s[nat]; }
inline String colourSuffix (int nat, int col) { return col == 0 ? plainSuffix (nat) : u (theory::colours[nat][col].name); }
inline String colourLabel (int nat, int col) { return col == 0 ? String ("triad") : u (theory::colours[nat][col].name); }
inline int plainColour (int nat) { return nat == theory::dom ? 2 : 0; }        // what a guitar chord means

struct Cell
{
    bool on = false;
    int pc = 0, nat = 0, col = 0, bass = -1;
    int ownNat = 0, ownCol = 0;                                                // the chord as it was entered
    int my = 0;                                                                // a chord of one's own: 0 no, 1 yes, 2 it was, a usual one is tried
    int low = 0; std::vector<int> notes; String name;
};
using Song = std::array<Cell, theory::numChords>;

inline int plainNature (int n) { return n == theory::dom ? (int) theory::maj : n; }

// The most likely key. false = no chord yet.
inline bool detect (const Song& song, Key& result)
{
    using namespace theory;
    std::vector<const Cell*> ch;
    for (auto& c : song) if (c.on) ch.push_back (&c);
    if (ch.empty()) return false;
    double top = -1.0e9;
    const int count = (int) ch.size();
    for (int mode = 0; mode < 2; ++mode)
        for (int key = 0; key < 12; ++key)
        {
            double p = 0;
            for (int i = 0; i < count; ++i)
            {
                const auto& c = *ch[(size_t) i];
                const int nat = c.ownNat, simple = plainNature (nat), d = degreeOf (mode, mod (c.pc - key, 12));
                const auto& t = colours[nat][0];
                int fit = 0; for (int j = 0; j < t.n; ++j) fit += inScale (mode, mod (c.pc + t.iv[j] - key, 12)) ? 1 : 0;
                p += 2.0 * fit / t.n;
                const int n = d < 0 ? -1 : natures[mode][d];
                if (d >= 0 && (n == simple || (n == dom && simple == maj))) p += 1;
                if (d == 4 && (nat == dom || (mode == 1 && nat == maj))) p += 1.6;
                if (d == 0 && (mode == 0 ? simple == maj : simple == min)) p += 1 + (i == 0 ? 1.2 : 0) + (i == count - 1 ? 0.5 : 0) - (nat == dom ? 1.5 : 0);
                if (d == 0 && nat >= sus2) p += 0.8;
                if (d == 0 && (mode == 0 ? nat == min : simple == maj)) p -= 2.5;
                const Cell* a = i > 0 ? ch[(size_t) i - 1] : nullptr; const Cell* b = i > 1 ? ch[(size_t) i - 2] : nullptr;
                const auto& nx = *ch[(size_t) ((i + 1) % count)];
                if (d == 4 && a && mode == 0 && (nat == maj || nat == dom) && mod (a->pc - key, 12) == 2 && a->ownNat == min) p += 1.6;
                // V then I, and even better ii, V, I: the strongest sign of a key.
                if (d == 0 && a && mod (a->pc - c.pc, 12) == 7 && (a->ownNat == maj || a->ownNat == dom))
                    p += b && mod (b->pc - c.pc, 12) == 2 && (b->ownNat == min || b->ownNat == dim) ? 3 : 1;
                // A borrowed 7 chord that leads to a chord of the key is not a mistake.
                if (nat == dom && d != 4 && mod (nx.pc - c.pc, 12) == 5 && inScale (mode, mod (nx.pc - key, 12))) p += 0.8;
            }
            if (mode == 0) p += 0.1;
            if (p > top) { top = p; result = { key, mode }; }
        }
    return true;
}

struct Idea { int nat = 0, col = 0; String why; };

// The colours to try on chord d, the best one first.
inline std::vector<Idea> ideas (const Song& song, int d, Key k, bool jazz)
{
    using namespace theory;
    const auto& c = song[(size_t) d];
    if (! c.on) return {};
    const int nat = c.ownNat, deg = degreeOf (k.mode, mod (c.pc - k.key, 12));
    const Cell* nx = nullptr;
    for (int i = 1; i < numChords && nx == nullptr; ++i) if (song[(size_t) ((d + i) % numChords)].on) nx = &song[(size_t) ((d + i) % numChords)];
    const String next = nx ? nameIn (&k, nx->pc).text + shortSuffix (nx->ownNat) : String();
    const bool own = deg >= 0 && plainNature (natures[k.mode][deg]) == nat;
    const bool falls = nx && mod (nx->pc - c.pc, 12) == 5;
    std::vector<Idea> L;
    auto add = [&] (int n, std::initializer_list<int> cols, const String& why) { for (int x : cols) L.push_back ({ n, x, why }); };
    using I = std::initializer_list<int>;
    // colour numbers: see the table in Theory.h
    if (nat == dom || (nat == maj && deg != 0 && (falls || deg == 4)))
    {
        const String w = falls ? "leads to " + next : deg == 4 ? String ("pulls back home") : String ("warmer, bluesy");
        if (falls && nx->ownNat == min) add (dom, jazz ? I { 5, 7, 6 } : I { 5, 2, 1 }, w);
        else                            add (dom, jazz ? I { 4, 3, 5 } : I { 3, 2, 1 }, w);
    }
    else if (nat == maj)
    {
        if (deg == 0)                      add (maj, jazz ? I { 5, 4, 2 } : I { 2, 3, 1 }, "home chord");
        else if (deg == 3 && k.mode == 0)  add (maj, jazz ? I { 5, 6, 4 } : I { 2, 3, 1 }, "open and bright");
        else if (! own)                    add (maj, jazz ? I { 5, 4, 3 } : I { 3, 1, 2 }, "outside the key");
        else                               add (maj, jazz ? I { 5, 4, 2 } : I { 2, 3, 1 }, "fits the key");
    }
    else if (nat == min)
        add (min, jazz ? I { 4, 5, 2, 1 } : I { 2, 3, 4 }, falls ? "leads to " + next : deg == 0 && own ? String ("home chord") : own ? String ("fits the key") : String ("outside the key"));
    else if (nat == dim)
    {
        if (nx && mod (nx->pc - c.pc, 12) == 1) add (dim, { 3, 1 }, "climbs to " + next);
        else                                    add (dim, { 1, 3 }, "more colour");
    }
    else
        add (nat, nat == sus4 ? (jazz ? I { 2, 1 } : I { 1, 2 }) : I { 2, 1 }, falls ? "leads to " + next : String ("keeps it floating"));

    auto inKey = [&] (const Idea& x)
    {
        const auto& t = colours[x.nat][x.col];
        for (int i = 0; i < t.n; ++i) if (! inScale (k.mode, mod (c.pc + t.iv[i] - k.key, 12))) return false;
        return true;
    };
    std::vector<Idea> out = L;
    if (own && (nat == min || (nat == maj && L[0].nat == maj)))
    {
        std::vector<Idea> f; for (auto& x : L) if (inKey (x)) f.push_back (x);
        if (! f.empty()) out = f;
    }
    return out;
}

struct Suggestion { int pc = 0, nat = 0; String why; };

// Chords that could come on key d, from the most expected to the most surprising.
inline std::vector<Suggestion> suggestions (Song rest, int d, const Key* fixedKey)
{
    using namespace theory;
    static const std::vector<int> moves[2][7] = {
        { {4,3,5,1,2}, {4,0,5,3}, {5,3,1,4}, {4,0,1,5}, {0,5,3,1}, {3,1,4,2}, {0,5} },
        { {5,3,6,4,2}, {4,0}, {6,5,3,0}, {4,0,6,5}, {0,5,3}, {6,2,3,4}, {0,2,5,4} } };
    static const char* role[2][7] = {
        { "comes home","gentle step","delicate","keeps moving","builds tension","turns darker","uneasy" },
        { "comes home","uneasy","gets brighter","goes deeper","pulls back home","wide and warm","lifts up" } };

    rest[(size_t) d].on = false;
    Key k; if (fixedKey) k = *fixedKey; else detect (rest, k);
    const Cell* prev = nullptr; for (int i = d - 1; i >= 0 && ! prev; --i) if (rest[(size_t) i].on) prev = &rest[(size_t) i];
    const Cell* next = d < numChords - 1 && rest[(size_t) d + 1].on ? &rest[(size_t) d + 1] : nullptr;
    std::vector<Suggestion> L;
    if (! prev && ! next)
    {
        const int start[9][2] = { {9,min},{0,maj},{7,maj},{4,min},{2,maj},{2,min},{5,maj},{4,maj},{9,maj} };
        for (auto& s : start) L.push_back ({ s[0], s[1], "a good place to start" });
        return L;
    }
    auto nm = [&] (int pc, int nat) { return nameIn (&k, mod (pc, 12)).text + shortSuffix (nat); };
    auto diat = [&] (int i) { return Suggestion { mod (k.key + scales[k.mode][i], 12), k.mode == 1 && i == 4 ? (int) maj : plainNature (natures[k.mode][i]), {} }; };
    auto add = [&] (int pc, int nat, const String& why) { L.push_back ({ mod (pc, 12), nat, why }); };
    if (next)   // towards the chord that follows
    {
        const int v = mod (next->pc + 7, 12), i = degreeOf (k.mode, mod (v - k.key, 12));
        add (v, i >= 0 && diat (i).nat == maj ? (int) maj : (int) dom, "leads to " + nm (next->pc, next->ownNat));
    }
    const int pd = prev ? degreeOf (k.mode, mod (prev->pc - k.key, 12)) : -1;
    if (prev && prev->ownNat == dom && pd != 4)   // a 7 chord wants to fall a fifth
    {
        const int t = mod (prev->pc + 5, 12), i = degreeOf (k.mode, mod (t - k.key, 12));
        add (t, i >= 0 ? diat (i).nat : (int) maj, "where " + nm (prev->pc, dom) + " wants to go");
    }
    std::vector<int> order = pd >= 0 ? moves[k.mode][pd] : std::vector<int> { 0,3,4,5,1 };
    for (int i : { 0,3,4,5,1,2 }) order.push_back (i);
    for (int i : order) { const auto x = diat (i); add (x.pc, x.nat, pd == 4 && i == 5 ? "softer landing" : role[k.mode][i]); }
    const int K = k.key;
    if (k.mode == 0)
    {
        add (K + 4, dom, "surprise, leads to " + nm (K + 9, min));   add (K + 10, maj, "outside the key");
        add (K + 5, min, "bittersweet, outside the key");             add (K + 9, dom, "surprise, leads to " + nm (K + 2, min));
        add (K + 8, maj, "cinematic, outside the key");               add (K + 2, dom, "surprise, leads to " + nm (K + 7, maj));
    }
    else
    {
        add (K + 5, maj, "unexpected light");                         add (K + 1, maj, "dark, outside the key");
        add (K, dom, "surprise, leads to " + nm (K + 5, min));        add (K + 7, min, "softer, no pull");
        add (K + 2, dom, "surprise, leads to " + nm (K + 7, maj));
    }
    std::vector<Suggestion> out;
    for (auto& x : L)
    {
        bool known = false;
        for (auto& c : rest) known = known || (c.on && c.pc == x.pc && plainNature (c.ownNat) == plainNature (x.nat));
        for (auto& y : out)  known = known || (y.pc == x.pc && plainNature (y.nat) == plainNature (x.nat));
        if (! known) out.push_back (x);
    }
    return out;
}

// ---- a chord made by hand ----
struct Found { int pc = 0, nat = 0, col = 0; bool known = false; };

// Looks for the usual chord that has these notes, the simplest first; a missing fifth is fine.
inline Found recognise (const std::vector<int>& notes, int low)
{
    using namespace theory;
    std::vector<int> pcs { low };
    for (int n : notes) if (std::find (pcs.begin(), pcs.end(), n % 12) == pcs.end()) pcs.push_back (n % 12);
    if (pcs.size() > 2)
        for (int root : pcs)
        {
            int set = 0; for (int p : pcs) set |= 1 << mod (p - root, 12);
            for (int skip : { 0, 1 << 7 }) for (int nat : { maj, min, dom, sus4, sus2, dim }) for (int i = 0; i < numColours[nat]; ++i)
            {
                const int col = colourAt (nat, i); const auto& t = colours[nat][col];
                int want = 0; for (int j = 0; j < t.n; ++j) want |= 1 << (t.iv[j] % 12);
                if ((want & ~skip) == set) return { root, nat, col, true };
            }
        }
    auto has = [&] (int i) { return std::find (pcs.begin(), pcs.end(), mod (low + i, 12)) != pcs.end(); };
    const int nat = has (4) ? (has (10) ? dom : maj) : has (3) ? (has (6) && ! has (7) ? dim : min) : has (5) ? sus4 : has (2) ? sus2 : maj;
    return { low, nat, plainColour (nat), false };
}

// low = -1: the lowest note.
inline Cell ownChord (std::vector<int> notes, int low, const String& name)
{
    std::sort (notes.begin(), notes.end()); notes.erase (std::unique (notes.begin(), notes.end()), notes.end());
    bool in = false; for (int n : notes) in = in || n % 12 == low;
    Cell c; c.on = true; c.my = 1; c.notes = notes; c.low = in ? low : notes.front() % 12; c.name = name;
    const auto f = recognise (notes, c.low); c.pc = f.pc; c.nat = c.ownNat = f.nat; c.col = c.ownCol = f.col;
    return c;
}

inline theory::Chord toChord (const Cell& c)
{
    theory::Chord r; r.valid = c.on; r.pc = c.pc; r.nat = c.nat; r.col = c.col; r.bass = c.bass;
    if (c.my == 1) { r.n = juce::jmin (7, (int) c.notes.size()); for (int i = 0; i < r.n; ++i) r.notes[i] = c.notes[(size_t) i]; r.low = c.low; r.bass = -1; }
    return r;
}

// The name of a chord in three pieces, as it is written on a black key.
struct Parts { String root, colour, bass; bool own = false; String all() const { return root + (colour == "mine" ? " (mine)" : colour) + bass; } };
inline Parts partsOf (const Cell& c, const Key* k)
{
    if (c.my == 1)
    {
        if (c.name.isNotEmpty()) return { c.name, {}, {}, true };
        if (! recognise (c.notes, c.low).known) return { nameIn (k, c.low).text, "mine", {} };
        return { nameIn (k, c.pc).text, colourSuffix (c.nat, c.col), c.low != c.pc ? "/" + nameIn (k, c.low).text : String() };
    }
    return { nameIn (k, c.pc).text, colourSuffix (c.nat, c.col), c.bass >= 0 && c.bass != c.pc ? "/" + nameIn (k, c.bass).text : String() };
}

// How to write a note inside a chord (E sharp or F, F sharp or G flat...).
inline String noteName (const Cell& c, const Key* k, int note)
{
    const int pc = theory::mod (note, 12), root = nameIn (k, c.pc).letter;
    if (c.my == 1 && ! recognise (c.notes, c.low).known)
    {
        static const int step[12] = { 0,1,1,2,2,3,4,4,5,5,6,6 };
        for (int n : c.notes) if (n % 12 == pc) return spell (pc, theory::mod (root + step[theory::mod (pc - c.pc, 12)], 7));
        return nameIn (k, pc).text;
    }
    static const int step[22] = { 0,0,1,2,2,3,4,4,5,5,6,6,0,1,1,1,0,3,3,0,5,5 };
    const auto& t = theory::colours[c.nat][c.col]; const bool dim7 = c.nat == theory::dim && c.col == 3;
    String name = nameIn (k, pc).text;
    for (int j = 0; j < t.n; ++j) if (theory::mod (c.pc + t.iv[j], 12) == pc) name = spell (pc, theory::mod (root + (dim7 && t.iv[j] == 9 ? 6 : step[t.iv[j]]), 7));
    return name;
}

inline String roleName (const Cell& c, int role)
{
    if (role == theory::roleBass) return "bass";
    if (role >= theory::ownRole)
    {
        static const char* t[12] = { "root","\xe2\x99\xad""9","9th","3rd","3rd","4th","\xe2\x99\xad""5","5th","\xe2\x99\xaf""5","6th","7th","7th" };
        return u (t[role - theory::ownRole]);
    }
    static const char* t[22] = { "root","","2nd","3rd","3rd","4th","5th","5th","","6th","7th","7th","","\xe2\x99\xad""9","9th","\xe2\x99\xaf""9","","11th","\xe2\x99\xaf""11","","\xe2\x99\xad""13","13th" };
    return role == 9 && c.nat == theory::dim ? String ("7th") : u (t[role]);
}
} // namespace brain
