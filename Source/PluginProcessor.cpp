#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace pid = params::id;

GloriaKeyProcessor::GloriaKeyProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "GloriaKeyState", params::createLayout())
{
    auto p = [this] (const juce::String& i) { auto* v = apvts.getRawParameterValue (i); jassert (v != nullptr); return v; };
    raw = { p (pid::on), p (pid::split), p (pid::fifth) };
    for (int i = 0; i < theory::numChords; ++i)
    {
        using params::cell;
        auto& r = rawCells[(size_t) i];
        r.on = p (cell (i, "on")); r.pc = p (cell (i, "pc")); r.nat = p (cell (i, "nat")); r.col = p (cell (i, "col")); r.bass = p (cell (i, "bass")); r.my = p (cell (i, "my")); r.low = p (cell (i, "low"));
        for (int n = 0; n < 7; ++n) r.n[(size_t) n] = p (cell (i, "n" + juce::String (n)));
    }
    presets.writeExtra = [this] (juce::XmlElement& x)
    {
        auto* e = x.createNewChildElement ("NAMES");
        for (int i = 0; i < theory::numChords; ++i) if (const auto n = apvts.state.getProperty (nameId (i)).toString(); n.isNotEmpty()) e->setAttribute (nameId (i), n);
    };
    presets.readExtra = [this] (const juce::XmlElement* x)
    {
        const auto* e = x != nullptr ? x->getChildByName ("NAMES") : nullptr;
        for (int i = 0; i < theory::numChords; ++i) apvts.state.setProperty (nameId (i), e != nullptr ? e->getStringAttribute (nameId (i)).substring (0, 14) : juce::String(), nullptr);
        engine.selected = 0;
    };
}

void GloriaKeyProcessor::setValue (const juce::String& i, int v)
{
    auto* p = apvts.getParameter (i);
    jassert (p != nullptr);
    const float x = p->convertTo0to1 ((float) v);
    if (std::abs (x - p->getValue()) < 1.0e-6f) return;
    p->beginChangeGesture(); p->setValueNotifyingHost (x); p->endChangeGesture();
}

brain::Cell GloriaKeyProcessor::cell (int i) const
{
    auto g = [&] (const juce::String& w) { return value (params::cell (i, w)); };
    brain::Cell c; c.on = g ("on") != 0; c.pc = g ("pc"); c.nat = g ("nat"); c.bass = g ("bass"); c.ownNat = g ("ownNat"); c.my = g ("my"); c.low = g ("low");
    c.col = juce::jlimit (0, theory::numColours[c.nat] - 1, g ("col")); c.ownCol = juce::jlimit (0, theory::numColours[c.ownNat] - 1, g ("ownCol"));
    if (c.my != 0)
    {
        for (int n = 0; n < 7; ++n) if (const int x = g ("n" + juce::String (n)); x >= 0) c.notes.push_back (x);
        c.name = apvts.state.getProperty ("name" + juce::String (i)).toString();
        if (c.notes.empty()) c.my = 0;
    }
    return c;
}

void GloriaKeyProcessor::setCell (int i, const brain::Cell& c)
{
    auto w = [&] (const juce::String& what, int x) { setValue (params::cell (i, what), x); };
    w ("pc", c.pc); w ("nat", c.nat); w ("col", c.col); w ("bass", c.bass); w ("ownNat", c.ownNat); w ("ownCol", c.ownCol); w ("low", c.low);
    for (int n = 0; n < 7; ++n) w ("n" + juce::String (n), c.my != 0 && n < (int) c.notes.size() ? c.notes[(size_t) n] : -1);
    w ("my", c.my); w ("on", c.on ? 1 : 0);
    apvts.state.setProperty (nameId (i), c.my != 0 ? c.name : juce::String(), nullptr);
}

theory::Chord GloriaKeyProcessor::chordOf (int i) const
{
    const auto& r = rawCells[(size_t) i];
    auto get = [] (const std::atomic<float>* p) { return juce::roundToInt (p->load()); };
    theory::Chord c; c.valid = get (r.on) != 0; c.pc = get (r.pc); c.nat = get (r.nat); c.col = juce::jlimit (0, theory::numColours[c.nat] - 1, get (r.col)); c.bass = get (r.bass);
    if (get (r.my) == 1)
    {
        for (auto* n : r.n) if (const int x = get (n); x >= 0) c.notes[c.n++] = x;
        std::sort (c.notes, c.notes + c.n);
        c.low = get (r.low); if (c.n > 0) c.bass = -1;
    }
    return c;
}

void GloriaKeyProcessor::send (const Engine::Command& c)
{
    const auto w = fifo.write (1);
    if (w.blockSize1 > 0) commands[(size_t) w.startIndex1] = c; else if (w.blockSize2 > 0) commands[(size_t) w.startIndex2] = c;
}

void GloriaKeyProcessor::processBlock (juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi)
{
    audio.clear();
    Engine::Settings s; s.on = raw.on->load() > 0.5f; s.fifth = raw.fifth->load() > 0.5f;
    const int split = juce::roundToInt (raw.split->load()); s.split = split > 24 ? split : 0;
    for (int i = 0; i < theory::numChords; ++i) s.chords[(size_t) i] = chordOf (i);

    std::array<Engine::Command, 256> todo; int count = 0;
    {
        const auto r = fifo.read (fifo.getNumReady());
        for (int i = 0; i < r.blockSize1; ++i) todo[(size_t) count++] = commands[(size_t) (r.startIndex1 + i)];
        for (int i = 0; i < r.blockSize2; ++i) todo[(size_t) count++] = commands[(size_t) (r.startIndex2 + i)];
    }
    engine.process (midi, audio.getNumSamples(), s, todo.data(), count);
}

void GloriaKeyProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    state.setProperty ("selected", engine.selected.load(), nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, dest);
}

void GloriaKeyProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
        {
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
            engine.selected = juce::jlimit (0, theory::numChords - 1, xml->getIntAttribute ("selected"));
        }
}

juce::AudioProcessorEditor* GloriaKeyProcessor::createEditor() { return new GloriaKeyEditor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new GloriaKeyProcessor(); }
