// Library: what is stored in the synth, as far as the plugin has read it, plus the user's own favourites and tags. Kept on disk so the
// names are there before the synth is read again. No connection to anything but local files.
#pragma once
#include <juce_core/juce_core.h>
#include "CobaltLink.h"

struct Library
{
    using Type = cobalt::Type; using Preset = cobalt::Preset;
    struct Slot { bool known = false, fav = false, differs = false; Preset p; juce::StringArray tags; };
    static constexpr int kCount[3] { cobalt::kBanks * cobalt::kSlots, cobalt::kSlots, cobalt::kSlots };        // patches, sequences, FX presets
    std::vector<Slot> slots[3];
    juce::File dir; int revision = 0;
    Library() { for (int t = 0; t < 3; ++t) slots[t].resize(size_t(kCount[t])); }

    static int index(int bank, int slot) { return bank * cobalt::kSlots + slot; }
    static bool inRange(Type t, int bank, int slot) { return bank >= 0 && slot >= 0 && slot < cobalt::kSlots && index(bank, slot) < kCount[int(t)]; }
    Slot* at(Type t, int bank, int slot) { return inRange(t, bank, slot) ? &slots[int(t)][size_t(index(bank, slot))] : nullptr; }
    juce::String name(Type t, int bank, int slot) { auto* s = at(t, bank, slot); return s != nullptr && s->known ? juce::String(s->p.name) : juce::String(); }
    int knownCount(Type t) const { int n = 0; for (auto& s : slots[int(t)]) n += s.known; return n; }
    void put(const Preset& p) { if (auto* s = at(p.type, p.bank, p.slot)) { const auto keep = p.name.empty() && s->known ? s->p.name : p.name; s->p = p; s->p.name = keep; s->known = true; ++revision; } }
    std::vector<Preset> all(Type t) const { std::vector<Preset> v; for (auto& s : slots[int(t)]) if (s.known) v.push_back(s.p); return v; }

    static juce::MemoryBlock blockOf(const std::vector<Preset>& v) { const auto b = cobalt::fileOf(v); return { b.data(), b.size() }; }
    static cobalt::FileResult read(const juce::File& f)
    {
        if (f.getSize() > 8 * 1024 * 1024) { cobalt::FileResult r; r.error = "That file is too big to be a Cobalt8 file."; return r; }
        juce::MemoryBlock m; if (! f.loadFileAsData(m)) { cobalt::FileResult r; r.error = "The file could not be read."; return r; }
        const auto* d = static_cast<const uint8_t*>(m.getData()); return cobalt::readFile(cobalt::Bytes(d, d + m.getSize()));
    }
    // Writes a file and reads it back before saying it is there.
    static bool write(const juce::File& f, const std::vector<Preset>& v)
    {
        if (v.empty()) return false;
        f.getParentDirectory().createDirectory(); const auto m = blockOf(v); if (! f.replaceWithData(m.getData(), m.getSize())) return false;
        const auto r = read(f); return r.error.empty() && r.presets.size() == v.size();
    }
    void save()
    {
        if (dir == juce::File()) return;
        std::vector<Preset> v; for (int t = 0; t < 3; ++t) for (auto& p : all(Type(t))) v.push_back(p);
        if (! v.empty()) write(dir.getChildFile("library.syx"), v);
        juce::XmlElement x("LIBRARY"); for (int t = 0; t < 3; ++t) for (size_t i = 0; i < slots[t].size(); ++i) { auto& s = slots[t][i]; if (! s.fav && s.tags.isEmpty()) continue; auto* e = x.createNewChildElement("S"); e->setAttribute("t", t); e->setAttribute("i", int(i)); e->setAttribute("fav", s.fav ? 1 : 0); e->setAttribute("tags", s.tags.joinIntoString("|")); }
        dir.createDirectory(); x.writeTo(dir.getChildFile("favourites.xml"));
    }
    void load()
    {
        if (dir == juce::File()) return;
        if (const auto f = dir.getChildFile("library.syx"); f.existsAsFile()) for (auto& p : read(f).presets) put(p);
        if (auto x = juce::parseXML(dir.getChildFile("favourites.xml"))) for (auto* e : x->getChildIterator()) { const int t = e->getIntAttribute("t", -1), i = e->getIntAttribute("i", -1); if (t < 0 || t > 2 || i < 0 || i >= kCount[t]) continue; auto& s = slots[t][size_t(i)]; s.fav = e->getIntAttribute("fav") != 0; s.tags = juce::StringArray::fromTokens(e->getStringAttribute("tags"), "|", ""); s.tags.removeEmptyStrings(); }
        ++revision;
    }
};
