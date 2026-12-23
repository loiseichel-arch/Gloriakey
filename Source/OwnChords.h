// OwnChords.h
// The user's own chords ("mine"): one small file each, in
// Documents/Planet Gloria/GloriaKey/Chords, so every session has them.
#pragma once
#include <juce_core/juce_core.h>
#include <vector>
#include "SongBrain.h"

struct OwnChords
{
    struct Item { juce::File file; brain::Cell cell; };

    static juce::File folder() { return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Planet Gloria/GloriaKey/Chords"); }
    // "C/E" cannot be a file name: "C-E".
    static juce::File fileOf (const juce::String& title)
    {
        const auto n = juce::File::createLegalFileName (title.trim().replaceCharacters ("/\\:", "---"));
        return n.isEmpty() || n.startsWithChar ('.') ? juce::File() : folder().getChildFile (n + ".chord");
    }
    static std::vector<Item> load()
    {
        std::vector<Item> all;
        auto files = folder().findChildFiles (juce::File::findFiles, false, "*.chord");
        std::sort (files.begin(), files.end(), [] (const juce::File& a, const juce::File& b) { return a.getFileName().compareNatural (b.getFileName()) < 0; });
        for (auto& f : files)
        {
            const auto x = juce::XmlDocument::parse (f);
            if (x == nullptr || ! x->hasTagName ("PlanetGloriaChord")) continue;
            std::vector<int> notes;
            for (auto& t : juce::StringArray::fromTokens (x->getStringAttribute ("notes"), " ", "")) if (t.isNotEmpty() && notes.size() < 7) notes.push_back (juce::jlimit (0, 127, t.getIntValue()));
            if (notes.size() > 1) all.push_back ({ f, brain::ownChord (notes, x->getIntAttribute ("low", -1), x->getStringAttribute ("name").substring (0, 14)) });
        }
        return all;
    }
    static bool save (const juce::String& title, const brain::Cell& c)
    {
        const auto f = fileOf (title);
        if (f == juce::File() || ! folder().createDirectory().wasOk()) return false;
        juce::XmlElement x ("PlanetGloriaChord"); juce::StringArray notes; for (int n : c.notes) notes.add (juce::String (n));
        x.setAttribute ("name", c.name); x.setAttribute ("notes", notes.joinIntoString (" ")); x.setAttribute ("low", c.low);
        return x.writeTo (f);
    }
};
