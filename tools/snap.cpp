// Makes the pictures for the docs from the real window (not shipped). Needs a display, for example: xvfb-run -a snap <folder> [full]
// The synth in these pictures is the make-believe one from tests/SimCobalt.h.
#include "Processor.h"
#include "Editor.h"
#include "../tests/SimCobalt.h"
juce::AudioProcessorEditor* CtlProcessor::createEditor() { return new ctled::CtlEditor(*this); }
int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui; const juce::File out(argc > 1 ? argv[1] : "."); out.createDirectory(); CtlProcessor::dataOverride() = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("Studio 87").getChildFile("Cobalt8M Controller");
    CtlProcessor proc(false); SimCobalt sim; juce::CriticalSection lock; std::deque<cobalt::Bytes> back;
    const char* names[] { "Night Drive", "Warm Pad", "Glass Keys", "Sub Bass", "Soft Lead", "Slow Choir", "Pluck One", "Rave Stab", "Deep Saw", "Wide Strings" }; for (int t = 0; t < 3; ++t) for (auto& m : sim.mem[t]) m.second.name = std::string(names[size_t(m.first * 7) % 10]) + " " + std::to_string(m.first % 100);
    proc.randomSound(); { auto p = proc.buildPatch(); for (auto& m : sim.mem[0]) m.second.data = cobalt::patchData(p); sim.edit[0] = sim.mem[0][23]; }
    proc.connectTest([&] (const juce::MidiMessage& m) { if (! m.isSysEx()) return; const auto* d = m.getRawData(); const juce::ScopedLock l(lock); sim.in(cobalt::Bytes(d, d + m.getRawDataSize())); while (! sim.out.empty()) { back.push_back(sim.out.front()); sim.out.pop_front(); } });
    auto run = [&] (int ms) { for (int i = 0; i < ms; ++i) { std::deque<cobalt::Bytes> q; { const juce::ScopedLock l(lock); q.swap(back); } for (auto& b : q) proc.port.receive(juce::MidiMessage(b.data(), int(b.size()))); proc.pump(); juce::Thread::sleep(1); } };
    run(600); for (auto t : { cobalt::Type::Patch, cobalt::Type::Sequence, cobalt::Type::Fx }) { proc.readLibrary(t); for (int i = 0; i < 60 && ! proc.idle(); ++i) run(250); }
    for (int i : { 3, 23, 41, 77 }) proc.library.slots[0][size_t(i)].fav = true; proc.message.clear(); proc.messageAt = 0;
    if (argc > 3)
    {   // the menus and questions, to look at
        proc.ui.page = 0; std::unique_ptr<juce::AudioProcessorEditor> ed(proc.createEditor()); ed->setSize(int(ctled::kDesignW), int(ctled::kDesignH)); auto& v = static_cast<ctled::CtlEditor*>(ed.get())->view; int n = 0;
        auto shot = [&] { auto img = ed->createComponentSnapshot(ed->getLocalBounds(), true, 1.0f); juce::PNGImageFormat png; juce::FileOutputStream os(out.getChildFile("menu" + juce::String(n++) + ".png")); os.setPosition(0); os.truncate(); png.writeImageToStream(img, os); };
        for (auto [name, right] : std::initializer_list<std::pair<const char*, bool>> { { "cc_108", false }, { "slot 44", true }, { "?", false } }) { shot(); --n; const auto p = v.find(name); v.down(p, 1, right); v.up(p); shot(); v.keyPressed(juce::KeyPress(juce::KeyPress::escapeKey)); }
        shot(); --n; const auto p = v.find(juce::String::fromUTF8("Save\342\200\246")); v.down(p, 1); v.up(p); shot();
    }
    for (int page = 0; page < 6; ++page)
    {
        proc.ui.page = page; std::unique_ptr<juce::AudioProcessorEditor> ed(proc.createEditor()); ed->setVisible(true); if (argc > 2) ed->setSize(int(ctled::kDesignW), int(ctled::kDesignH));
        auto img = ed->createComponentSnapshot(ed->getLocalBounds(), true, 1.0f); juce::PNGImageFormat png; juce::FileOutputStream os(out.getChildFile("page" + juce::String(page) + ".png")); os.setPosition(0); os.truncate(); png.writeImageToStream(img, os);
    }
    {   // the settings of the synth itself
        for (auto& m : cobalt::synthMenu()) if (m.reported()) sim.menu[m.cmd[0]] = m.id == "tuning" ? 64 : m.id == "led" ? 100 : m.id == "lcd" ? 8 : m.id == "mpe_bend" ? 48 : m.list.empty() ? m.lo : juce::jmin(m.hi, 1);
        proc.ui.page = 5; std::unique_ptr<juce::AudioProcessorEditor> ed(proc.createEditor()); if (argc > 2) ed->setSize(int(ctled::kDesignW), int(ctled::kDesignH)); auto& v = static_cast<ctled::CtlEditor*>(ed.get())->view; ed->createComponentSnapshot(ed->getLocalBounds(), true, 0.5f); const auto p = v.find(juce::String::fromUTF8("Synth settings\342\200\246")); v.down(p, 1); v.up(p); run(700); for (int k = 0; k < 8; ++k) { proc.setMenu(*cobalt::findSetting("din" + std::to_string(k)), k != 6); run(20); } proc.message.clear(); proc.messageAt = 0;
        auto img = ed->createComponentSnapshot(ed->getLocalBounds(), true, 1.0f); juce::PNGImageFormat png; juce::FileOutputStream os(out.getChildFile("page6.png")); os.setPosition(0); os.truncate(); png.writeImageToStream(img, os);
    }
    CtlProcessor::dataOverride().deleteRecursively(); return 0;
}
