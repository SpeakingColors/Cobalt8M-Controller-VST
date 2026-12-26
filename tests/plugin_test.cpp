// The real processor and the real window against a make-believe Cobalt8M (tests/SimCobalt.h). Nothing here touches real hardware.
#include "Processor.h"
#include "Editor.h"
#include "SimCobalt.h"
juce::AudioProcessorEditor* CtlProcessor::createEditor() { return new ctled::CtlEditor(*this); }
static int fails = 0, checks = 0;
#define CHECK(c) do { ++checks; if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)
using Type = cobalt::Type;

struct Rig
{
    SimCobalt sim; juce::CriticalSection lock; std::deque<cobalt::Bytes> back; std::vector<juce::MidiMessage> shorts; CtlProcessor proc { false };
    Rig(bool connect = true) { sim.strict = true; proc.prepareToPlay(48000, 256); if (connect) plug(); }
    ~Rig() { proc.port.close(); }
    void plug() { proc.connectTest([this] (const juce::MidiMessage& m) { const juce::ScopedLock l(lock); if (! m.isSysEx()) { shorts.push_back(m); if (sim.listen != 0 && m.getChannel() != sim.listen) return; if (m.isProgramChange()) { sim.onSlot = bank * 100 + m.getProgramChangeNumber(); sim.edit[0] = sim.mem[0][sim.onSlot]; } if (m.isController() && m.getControllerNumber() == 0) bank = m.getControllerValue(); if (m.isController() && m.getControllerNumber() == 34) sim.edit[0].data[24] = juce::uint8(m.getControllerValue()); return; } const auto* d = m.getRawData(); sim.in(cobalt::Bytes(d, d + m.getRawDataSize())); while (! sim.out.empty()) { back.push_back(sim.out.front()); sim.out.pop_front(); } }); }
    int bank = 0;
    void run(int ms) { const auto end = juce::Time::getMillisecondCounter() + juce::uint32(ms); while (juce::Time::getMillisecondCounter() < end) { std::deque<cobalt::Bytes> q; { const juce::ScopedLock l(lock); q.swap(back); } for (auto& b : q) proc.port.receive(juce::MidiMessage(b.data(), int(b.size()))); proc.pump(); juce::Thread::sleep(1); } }
    bool settle(int max = 60000) { run(60); for (int i = 0; i < max / 20 && ! proc.idle(); ++i) run(20); run(40); return proc.idle(); }
    std::vector<juce::MidiMessage> took() { const juce::ScopedLock l(lock); auto v = shorts; shorts.clear(); return v; }
    bool sent(int cc, int v) { for (auto& m : took()) if (m.isController() && m.getControllerNumber() == cc && m.getControllerValue() == v) return true; return false; }
};
static std::vector<juce::MidiMessage> block(CtlProcessor& p, juce::MidiBuffer in = {}, int n = 256) { juce::AudioBuffer<float> a(2, n); a.clear(); p.processBlock(a, in); std::vector<juce::MidiMessage> v; for (const auto m : in) v.push_back(m.getMessage()); return v; }
static bool has(const std::vector<juce::MidiMessage>& v, int a, int b, int c) { for (auto& m : v) { const auto* d = m.getRawData(); if (d[0] == a && (m.getRawDataSize() < 2 || d[1] == b) && (c < 0 || m.getRawDataSize() < 3 || d[2] == c)) return true; } return false; }

static void connection()
{
    Rig r; r.sim.edit[0] = r.sim.mem[0][231]; r.sim.edit[0].data[24] = 77; r.sim.edit[0].data[60] = 33; CHECK(r.settle()); CHECK(r.proc.online() && r.proc.firmware() == "2.1");
    CHECK(r.proc.value("cc_34") == 77 && r.proc.value("nr_129") == 33 && r.proc.shownBank == 2 && r.proc.shownSlot == 31 && r.proc.shownName == "P2-31" && ! r.proc.edited);
    CHECK(r.took().empty());                                                     // reading the synth moves nothing on the synth
    for (auto& m : r.sim.seen) CHECK(m[5] != 0x09 && m[5] != 0x0A && m[5] != 0x08 && m[5] != 0x15);
    // here to there: heard within a few milliseconds
    const double t0 = juce::Time::getMillisecondCounterHiRes(); r.proc.setValue("cc_34", 90); bool got = false; while (! got && juce::Time::getMillisecondCounterHiRes() - t0 < 200) { got = r.sent(34, 90); if (! got) juce::Thread::sleep(1); } const double took = juce::Time::getMillisecondCounterHiRes() - t0; CHECK(got && took < 60);
    std::printf("knob to synth: %.1f ms\n", took); r.run(30); CHECK(r.proc.edited);
    r.took(); r.proc.setValue("nr_144", 55); r.run(30); { auto v = r.took(); CHECK(v.size() == 4 && v[0].getControllerNumber() == 99 && v[0].getControllerValue() == 0x22 && v[1].getControllerNumber() == 98 && v[1].getControllerValue() == 3 && v[2].getControllerNumber() == 38 && v[2].getControllerValue() == 55 && v[3].getControllerNumber() == 6 && v[3].getControllerValue() == 2); }
    // there to here, and it does not come back
    r.run(260); r.proc.port.receive(juce::MidiMessage::controllerEvent(1, 35, 12)); for (auto [c, v] : { std::pair<int, int> { 99, 0x22 }, { 98, 2 }, { 38, 44 }, { 6, 3 } }) r.proc.port.receive(juce::MidiMessage::controllerEvent(1, c, v)); r.run(60); CHECK(r.proc.value("cc_35") == 12 && r.proc.value("nr_138") == 44); CHECK(r.took().empty());
    // the synth answers late while the user turns the same knob: the user wins
    r.proc.setValue("cc_35", 100); r.proc.port.receive(juce::MidiMessage::controllerEvent(1, 35, 12)); r.run(40); CHECK(r.proc.value("cc_35") == 100); for (int i = 0; i < 40; ++i) { r.proc.setValue("cc_35", 60 + i); r.proc.port.receive(juce::MidiMessage::controllerEvent(1, 35, 12)); r.run(3); CHECK(r.proc.value("cc_35") == 60 + i); }
    // the user picks another patch on the synth
    { const juce::ScopedLock l(r.lock); r.sim.edit[0] = r.sim.mem[0][404]; } r.proc.port.receive(juce::MidiMessage::programChange(1, 4)); r.run(250); CHECK(r.settle()); CHECK(r.proc.shownName == "P4-4" && r.proc.shownBank == 4);
    // load from here
    r.took(); r.proc.loadSlot(Type::Patch, 3, 12); r.run(250); r.settle(); CHECK(r.proc.shownName == "P3-12" && r.proc.buildPatch() == r.sim.mem[0][312].patch()); { auto v = r.took(); CHECK(has(v, 0xB0, 0, 3) && has(v, 0xC0, 12, -1)); }
    // unplugged and back
    r.sim.dead = true; r.proc.readSynth(); r.run(2800); CHECK(r.proc.message.contains("did not send"));
}
static void sounds()
{
    Rig r; CHECK(r.settle()); auto& p = r.proc; const auto start = p.buildPatch(); r.sim.seen.clear(); p.randomSound(); const auto rnd = p.buildPatch(); r.run(60); CHECK(rnd != start && r.sim.edit[0].patch() == rnd); int dumps = 0; for (auto& m : r.sim.seen) dumps += m[5] == 2; CHECK(dumps == 1); CHECK(r.sim.writes == 0); { auto v = r.took(); CHECK(v.empty()); }       // one message, not a hundred
    p.undo(); r.run(40); CHECK(p.buildPatch() == start && r.sim.edit[0].patch() == start); p.redo(); r.run(40); CHECK(p.buildPatch() == rnd); p.setValue("cc_34", 5); r.run(40); p.undo(); CHECK(p.buildPatch() == rnd); CHECK(p.canRedo()); p.setValue("cc_34", 6); r.run(40); CHECK(! p.canRedo());
    const auto a = p.buildPatch(); p.toggleAB(); p.initSound(); r.run(30); const auto b = p.buildPatch(); p.toggleAB(); r.run(30); CHECK(p.buildPatch() == a); p.toggleAB(); r.run(30); CHECK(p.buildPatch() == b && r.sim.edit[0].patch() == b);
    for (int i = 0; i < 300; ++i) { p.randomSound(); const auto q = p.buildPatch(); bool ok = q[18] + q[17] > 0 && q[24] >= 45 && q[28] == 127; std::array<int, 3> f { q[59], q[66], q[73] }; for (int s = 0; s < 3; ++s) ok = ok && cobalt::fxProblem(s, f[size_t(s)], f).empty(); if (! ok) { CHECK(ok); break; } }
    // effects
    p.initSound(); r.run(30); CHECK(p.setFxType(0, 1).isEmpty()); CHECK(p.setFxType(1, 1).isNotEmpty() && p.value("nr_135") == 0); p.setValue("nr_129", 88); p.toggleFx(0); CHECK(p.value("nr_128") == 0); p.toggleFx(0); CHECK(p.value("nr_128") == 1 && p.value("nr_129") == 88); CHECK(p.setFxType(1, 9).isEmpty()); p.setValue("nr_136", 11); p.swapFx(0, 1); CHECK(p.value("nr_128") == 9 && p.value("nr_129") == 11 && p.value("nr_135") == 1 && p.value("nr_136") == 88); CHECK(p.setFxType(2, 14).isNotEmpty());
    r.run(60); CHECK(r.sim.edit[0].patch()[59] == 9);
    // a patch with values this version does not know keeps them
    cobalt::Patch odd = p.buildPatch(); odd[101] = 66; odd[49] = 90; p.applyPatch(odd, true); r.run(30); CHECK(r.sim.edit[0].patch() == odd && p.buildPatch() == odd);
}
static void libraryChecks()
{
    Rig r; CHECK(r.settle()); auto& p = r.proc; p.readLibrary(Type::Patch); CHECK(r.settle()); CHECK(p.library.knownCount(Type::Patch) == 500 && p.library.name(Type::Patch, 4, 99) == "P4-99" && r.sim.writes == 0);
    // store: the old one is kept first
    p.setValue("cc_34", 101); r.run(20); { const juce::ScopedLock l(r.lock); r.sim.edit[0].data = cobalt::patchData(p.buildPatch()); } p.storeCurrent(1, 5, "New Name"); CHECK(r.settle()); CHECK(r.sim.mem[0][105].name == "New Name" && r.sim.mem[0][105].data[24] == 101); CHECK(p.message.startsWith("Stored") && p.library.name(Type::Patch, 1, 5) == "New Name" && p.shownSlot == 5 && ! p.edited);
    { auto files = p.safetyDir().findChildFiles(juce::File::findFiles, false, "*.syx"); CHECK(files.size() == 1); if (files.size() == 1) { const auto f = Library::read(files[0]); CHECK(f.presets.size() == 1 && f.presets[0].name == "P1-5" && f.presets[0].bank == 1 && f.presets[0].slot == 5); } }
    p.renameSlot(Type::Patch, 1, 5, "Again"); CHECK(r.settle()); CHECK(r.sim.mem[0][105].name == "Again" && p.library.name(Type::Patch, 1, 5) == "Again" && p.shownName == "Again");
    const auto playing = p.buildPatch(), five = r.sim.mem[0][105].patch(), other = r.sim.mem[0][207].patch(); p.copySlot(Type::Patch, 105, 207, true); CHECK(r.settle()); CHECK(r.sim.mem[0][207].name == "Again" && r.sim.mem[0][105].name == "P2-7" && r.sim.mem[0][207].patch() == five && r.sim.mem[0][105].patch() == other); CHECK(p.buildPatch() == playing && r.sim.edit[0].patch() == playing);      // still the same sound
    p.copySlot(Type::Sequence, 3, 4, false); CHECK(r.settle()); CHECK(r.sim.mem[1][4].name == "P0-3" && r.sim.mem[1][3].name == "P0-3" && r.sim.mem[1][4].data == r.sim.mem[1][3].data && r.sim.mem[1][4].data.size() == cobalt::kSeqBytes); p.clearSlot(0, 9); CHECK(r.settle()); CHECK(r.sim.mem[0][9].name == "Init");
    // everything to a file and back
    const auto f = CtlProcessor::dataDir().getChildFile("all.syx"); bool ok = false; p.backupAll(f, [&] (bool o, juce::String) { ok = o; }); CHECK(r.settle(90000)); CHECK(ok); const auto all = Library::read(f); CHECK(all.presets.size() == 700); CHECK(p.compareWith(f) == 0);
    const auto keep = r.sim.mem[0]; for (int i = 0; i < 6; ++i) { r.sim.mem[0][i].name = "wrecked"; r.sim.mem[0][i].data.assign(128, 1); } std::vector<cobalt::Preset> some(all.presets.begin(), all.presets.begin() + 6); p.writePresets(some, "ok"); CHECK(r.settle()); for (int i = 0; i < 6; ++i) CHECK(r.sim.mem[0][i].name == keep.at(i).name && r.sim.mem[0][i].data == keep.at(i).data);
    // what goes wrong is said, and nothing is half done quietly
    r.sim.dropStore = true; p.storeCurrent(0, 0, "Lost"); CHECK(r.settle()); CHECK(p.message.startsWith("Not done")); r.sim.dropStore = false; const int w = r.sim.writes; r.sim.dead = true; p.storeCurrent(0, 1, "Lost"); CHECK(r.settle()); CHECK(p.message.contains("nothing was changed") && r.sim.writes == w); r.sim.dead = false;
    p.readLibrary(Type::Patch); r.run(100); p.stopJob = true; CHECK(r.settle()); CHECK(p.message.contains("stopped")); p.storeCurrent(9, 0, "x"); r.run(50); CHECK(r.sim.writes == w);
    // the cable comes out in the middle
    p.writePresets(some, "ok"); r.run(30); p.port.close(); r.run(50); CHECK(p.message.contains("connection was lost") && p.idle());
    // the names are there next time
    p.library.at(Type::Patch, 1, 5)->fav = true; p.library.at(Type::Patch, 1, 5)->tags.add("Lead"); p.library.save(); Library again; again.dir = CtlProcessor::dataDir(); again.load(); CHECK(again.knownCount(Type::Patch) == 500 && again.at(Type::Patch, 1, 5)->fav && again.at(Type::Patch, 1, 5)->tags.contains("Lead"));
    CHECK(! Library::read(CtlProcessor::dataDir().getChildFile("favourites.xml")).error.empty()); f.deleteFile();
}
static void report()
{
    Rig r; CHECK(r.settle()); r.sim.seen.clear(); juce::File f; r.proc.checkSynth([&] (juce::File x) { f = x; }); CHECK(r.settle()); const auto t = f.loadFileAsString();
    CHECK(f.existsAsFile() && t.contains("firmware 2.1") && t.contains("patch 0-00: \"P0-0\"") && t.contains("sequence 0-03") && t.contains("4120 bytes") && t.contains("FX preset 0-00") && ! t.contains("NOT READ") && ! t.contains("FAILED") && t.contains("f0 00 21 07 19 10 01 03")); CHECK(r.sim.writes == 0);
    for (auto& m : r.sim.seen) CHECK(m[5] == 0x01 || m[5] == 0x17 || m[5] == 0x1B || m[5] == 0x3E);       // questions only
    r.sim.half = true; r.proc.checkSynth([&] (juce::File x) { f = x; }); CHECK(r.settle()); CHECK(f.loadFileAsString().contains("NOT READ, only a part of it came")); r.sim.half = false;
    {   // nothing answers: it still asks a few harmless things and writes them down
        Rig q; q.sim.dead = true; q.run(200); juce::File g; q.proc.checkSynth([&] (juce::File x) { g = x; }); q.run(5200); const auto u = g.loadFileAsString(); CHECK(u.contains("f0 7e 7f 06 01 f7") && u.contains("f0 00 21 07 64 01 01 f7") && u.contains("Heard since")); CHECK(q.sim.writes == 0);
        q.sim.dead = false; q.run(5000); CHECK(q.proc.online()); q.sim.seen.clear(); q.proc.port.close(); CHECK(! q.sim.seen.empty() && q.sim.seen.back() == cobalt::Link::editorLeaves() && ! q.sim.open);
    }
    CtlProcessor p(false); bool made = false; p.checkSynth([&] (juce::File x) { made = x.loadFileAsString().contains("not connected"); }); CHECK(made);
    CHECK(! t.contains(juce::File::getSpecialLocation(juce::File::userHomeDirectory).getFullPathName() + "/"));
}
static void names()
{
    {   // the names come by themselves, and a click still works meanwhile
        Rig r; r.proc.autoNames = true; for (int i = 0; i < 300 && r.proc.library.knownCount(Type::Patch) < 5; ++i) r.run(5); const int some = r.proc.library.knownCount(Type::Patch); CHECK(some > 3 && some < 500 && ! r.proc.working()); r.proc.loadSlot(Type::Patch, 3, 21); r.run(500); CHECK(r.proc.shownName == "P3-21" && r.proc.shownBank == 3); for (int i = 0; i < 400 && r.proc.library.knownCount(Type::Patch) < 500; ++i) r.run(50); CHECK(r.proc.library.knownCount(Type::Patch) == 500 && r.sim.writes == 0); r.proc.autoNames = false;
    }
    for (int where : { 1, 16, 5 })
    {   // his real unit: notes on 8, silent about its sound, and deaf to knobs and presets on 8
        Rig r; r.sim.mute = true; r.sim.menu.clear(); r.sim.listen = where; r.sim.onSlot = 344; *r.proc.channelParam = 8; r.run(1500); CHECK(r.proc.online() && r.proc.controlChannel() == 8); r.sim.mem[0][28].data[24] = 41;
        r.proc.loadSlot(Type::Patch, 0, 28); r.run(5200); CHECK(r.sim.onSlot == 28 && r.sim.edit[0].data == r.sim.mem[0][28].data && r.proc.controlChannel() == where && r.proc.shownName == "P0-28"); CHECK(r.proc.message.contains("channel " + juce::String(where)));
        r.proc.setValue("cc_34", 99); r.run(60); CHECK(r.sim.edit[0].data[24] == 99); r.took(); r.proc.loadSlot(Type::Patch, 0, 30); r.run(700); CHECK(r.sim.onSlot == 30 && r.proc.shownName == "P0-30" && r.sim.edit[0].data == r.sim.mem[0][30].data); auto v = r.took(); CHECK(has(v, 0xC0 | (where - 1), 30, -1) && ! has(v, 0xC7, 30, -1));
        juce::AudioBuffer<float> a(2, 256); juce::MidiBuffer in; in.addEvent(juce::MidiMessage::noteOn(1, 60, (juce::uint8) 100), 0); in.addEvent(juce::MidiMessage::controllerEvent(1, 34, 12), 1); r.proc.processBlock(a, in); r.run(60); v = r.took(); CHECK(has(v, 0x97, 60, 100) && has(v, 0xB0 | (where - 1), 34, 12));      // notes stay on 8
        r.proc.setValue("cc_34", 77); r.run(60); r.proc.storeCurrent(2, 2, "Mine"); CHECK(r.settle()); CHECK(r.sim.mem[0][202].name == "Mine" && r.sim.mem[0][202].data[24] == 77);
        juce::MemoryBlock keep; r.proc.getStateInformation(keep); CtlProcessor q(false); q.setStateInformation(keep.getData(), int(keep.getSize())); q.pump(); q.pump(); CHECK(q.controlChannel() == where);
        *r.proc.channelParam = 3; r.run(40); CHECK(r.proc.controlChannel() == 3);
    }
    {   // a synth that takes neither on any channel gets whole sounds
        Rig r; r.sim.mute = true; r.sim.listen = 99; r.sim.onSlot = 344; r.run(1500); r.proc.loadSlot(Type::Patch, 1, 7); r.run(7000); CHECK(r.sim.edit[0].data == r.sim.mem[0][107].data && r.proc.control == -1 && r.proc.shownName == "P1-7"); r.sim.seen.clear(); for (int i = 0; i <= 50; ++i) { r.proc.setValue("cc_34", 40 + i); r.run(4); } r.run(150); CHECK(r.sim.edit[0].data[24] == 90); int n = 0; for (auto& m : r.sim.seen) n += m[5] == 2; CHECK(n >= 2 && n <= 9);
        r.proc.storeCurrent(2, 3, "Whole"); CHECK(r.settle()); CHECK(r.sim.mem[0][203].data[24] == 90 && r.sim.mem[0][203].name == "Whole"); CHECK(r.proc.idle());
    }
    {   // the first knob after opening the window, no preset clicked: a synth that is deaf to knobs must still follow, and quickly
        Rig r; r.sim.listen = 99; r.run(1500); CHECK(r.proc.online()); r.sim.seen.clear(); r.proc.setValue("cc_34", 93); r.proc.setValue("nr_129", 21); r.run(120); CHECK(r.sim.edit[0].data[24] == 93 && r.sim.edit[0].data[60] == 21); CHECK(r.proc.value("cc_34") == 93);
        for (int i = 0; i <= 40; ++i) { r.proc.setValue("cc_34", 20 + i); r.run(5); } r.run(120); CHECK(r.sim.edit[0].data[24] == 60 && r.proc.value("cc_34") == 60);
    }
    {   // a synth that never says what is playing: the preset chosen here is read from its place
        Rig r; r.sim.mute = true; r.run(1500); CHECK(r.proc.online()); r.sim.mem[0][413].data[24] = 55; r.sim.mem[0][413].name = "Drive"; r.proc.loadSlot(Type::Patch, 4, 13); r.run(1600); CHECK(r.proc.value("cc_34") == 55 && r.proc.shownName == "Drive" && ! r.proc.edited);
    }
}
static void throughDaw()
{
    CtlProcessor p(false); p.prepareToPlay(48000, 256); auto one = [] (juce::MidiMessage m) { juce::MidiBuffer b; b.addEvent(m, 3); return b; };
    CHECK(has(block(p, one(juce::MidiMessage::controllerEvent(1, 34, 90))), 0xB0, 34, 90)); p.pump(); CHECK(p.value("cc_34") == 90); CHECK(has(block(p, one(juce::MidiMessage::controllerEvent(1, 10, 33))), 0xB0, 10, 33)); CHECK(has(block(p, one(juce::MidiMessage::noteOn(1, 60, (juce::uint8) 100))), 0x90, 60, 100)); CHECK(! has(block(p, one(juce::MidiMessage::noteOn(1, 60, (juce::uint8) 100))), 0x90, 60, 100)); CHECK(has(block(p, one(juce::MidiMessage::noteOn(1, 61, (juce::uint8) 100))), 0x90, 61, 100));
    p.setValue("cc_35", 21); CHECK(has(block(p), 0xB0, 35, 21)); p.loadSlot(Type::Patch, 2, 56); { auto v = block(p); CHECK(has(v, 0xB0, 0, 2) && has(v, 0xC0, 56, -1)); } CHECK(p.shownBank == 2 && p.shownSlot == 56); p.options.filters = CtlProcessor::Controls; p.optionsChanged(); CHECK(block(p, one(juce::MidiMessage::noteOn(1, 70, (juce::uint8) 9))).empty());
    CHECK(p.isMidiEffect() == false && p.getTotalNumOutputChannels() == 2);
}
static void timing()
{
    Rig r; CHECK(r.settle()); r.took(); juce::MidiBuffer in; in.addEvent(juce::MidiMessage::noteOn(3, 60, (juce::uint8) 100), 0); in.addEvent(juce::MidiMessage::noteOff(3, 60), 4800); auto left = block(r.proc, in, 9600); CHECK(left.empty()); const double t0 = juce::Time::getMillisecondCounterHiRes(); double on = -1, off = -1; while (juce::Time::getMillisecondCounterHiRes() - t0 < 400 && off < 0) { for (auto& m : r.took()) { if (m.isNoteOn()) { on = juce::Time::getMillisecondCounterHiRes(); CHECK(m.getChannel() == 1); } if (m.isNoteOff()) off = juce::Time::getMillisecondCounterHiRes(); } juce::Thread::sleep(1); } CHECK(on > 0 && off > 0 && std::abs(off - on - 100) < 25);
    block(r.proc, [] { juce::MidiBuffer b; b.addEvent(juce::MidiMessage::noteOn(1, 50, (juce::uint8) 80), 0); return b; }()); r.run(30); r.took(); r.proc.port.close(); { bool rel = false; for (auto& m : r.took()) rel = rel || (m.isNoteOff() && m.getNoteNumber() == 50); CHECK(rel); }       // no hanging note
    { Rig q; CHECK(q.settle()); const double t1 = juce::Time::getMillisecondCounterHiRes(); juce::AudioBuffer<float> a(2, 64); for (int i = 0; i < 20000; ++i) { juce::MidiBuffer m; if (i % 8 == 0) m.addEvent(juce::MidiMessage::controllerEvent(1, 34, i / 8 % 128), 3); q.proc.processBlock(a, m); } const double load = 100 * (juce::Time::getMillisecondCounterHiRes() - t1) / (20000 * 64 / 48.0); std::printf("load on the DAW: %.2f %% of one core\n", load); CHECK(load < 5); }
    // sound of the synth on the track, clocks that differ a little
    SoundIn s; s.testStart(44100, 128, 48000, 256); juce::AudioBuffer<float> b(2, 256); std::vector<float> x(128); double ph = 0, want = 0; float peak = 0, jump = 0, last = 0; int got = 0; for (int i = 0; i < 4000; ++i) { want += 256.0 * 44100 / 48000; while (want >= 128) { for (auto& v : x) { v = 0.5f * float(std::sin(ph)); ph += 2 * juce::MathConstants<double>::pi * 440 / 44100; } const float* q[2] { x.data(), x.data() }; s.testCallback(q, 2, 128); want -= 128; } b.clear(); s.addTo(b); if (i > 2000) for (int k = 0; k < 256; ++k) { const float v = b.getSample(0, k); peak = juce::jmax(peak, std::abs(v)); if (got++ > 0) jump = juce::jmax(jump, std::abs(v - last)); last = v; } } CHECK(peak > 0.48f && peak < 0.52f && jump < 0.032f);
}
static void states()
{
    juce::MemoryBlock blk; cobalt::Patch was; { Rig r; CHECK(r.settle()); r.proc.randomSound(); was = r.proc.buildPatch(); r.proc.options.midiPort = {}; r.proc.ui.page = 4; r.proc.options.clock = true; r.proc.optionsChanged(); r.proc.getStateInformation(blk); }
    { Rig r(false); r.proc.setStateInformation(blk.getData(), int(blk.getSize())); CHECK(r.proc.buildPatch() == was && r.proc.ui.page == 4 && r.proc.options.clock && r.proc.shownName == "Random"); r.plug(); CHECK(r.settle()); CHECK(r.sim.edit[0].patch() == was && r.proc.buildPatch() == was && r.sim.writes == 0); }                              // the project's sound comes back on the synth, nothing is stored
    { Rig r(false); r.proc.setStateInformation(blk.getData(), int(blk.getSize())); r.proc.options.sendOnLoad = false; juce::MemoryBlock b2; r.proc.getStateInformation(b2); Rig q(false); q.proc.setStateInformation(b2.getData(), int(b2.getSize())); q.plug(); CHECK(q.settle()); CHECK(q.proc.buildPatch() == q.sim.edit[0].patch()); }
    {   // a project saved with version 0.2.0 still opens
        juce::XmlElement x("STATE"); x.setAttribute("v", 1); x.setAttribute("midi_channel", 5); x.setAttribute("cc_34", 77); x.setAttribute("cc_62", 120); x.setAttribute("cc_7", 11); x.setAttribute("u221", 3); x.setAttribute("u223", 57); x.setAttribute("u3", 1); juce::MemoryBlock m; juce::AudioProcessor::copyXmlToBinary(x, m); Rig r(false); r.proc.setStateInformation(m.getData(), int(m.getSize())); CHECK(r.proc.value("cc_34") == 77 && r.proc.value("cc_62") == 39 && r.proc.value("cc_7") == 11 && r.proc.channelParam->get() == 5 && r.proc.ui.page == 3 && r.proc.shownSlot == 56); }
    { Rig r(false); auto& rnd = juce::Random::getSystemRandom(); for (int i = 0; i < 400; ++i) { juce::MemoryBlock m(blk); for (int k = 0; k < 6; ++k) static_cast<char*>(m.getData())[rnd.nextInt(int(m.getSize()))] = char(rnd.nextInt(256)); r.proc.setStateInformation(m.getData(), rnd.nextInt(int(m.getSize()) + 1)); } r.proc.setStateInformation(nullptr, 0); CHECK(true); }
    { CtlProcessor p(false); const juce::StringArray old { "midi_channel", "cc_1", "cc_34", "cc_54", "cc_119" }; juce::StringArray ids; for (auto* q : p.getParameters()) ids.add(static_cast<juce::AudioProcessorParameterWithID*>(q)->paramID); { juce::StringArray nm; for (auto* q : p.getParameters()) { CHECK(! nm.contains(q->getName(80)) && q->getName(80).isNotEmpty() && q->isAutomatable()); nm.add(q->getName(80)); } } for (auto& o : old) CHECK(ids.contains(o)); CHECK(ids.size() == 148); for (auto* q : p.getParameters()) { const auto t = q->getText(q->getValue(), 40); CHECK(t.isNotEmpty()); if (std::abs(q->getValueForText(t) - q->getValue()) > 0.02f) { std::printf("  text: %s %s\n", q->getName(40).toRawUTF8(), t.toRawUTF8()); CHECK(false); } } }
}
static void window()
{
    Rig r; CHECK(r.settle()); r.proc.readLibrary(Type::Patch); r.settle(); r.proc.initSound(); r.run(30); std::unique_ptr<juce::AudioProcessorEditor> ed(r.proc.createEditor()); auto& v = static_cast<ctled::CtlEditor*>(ed.get())->view; auto draw = [&] { ed->createComponentSnapshot(ed->getLocalBounds(), true, 0.5f); }; auto click = [&] (const juce::String& n, bool right = false) { draw(); const auto p = v.find(n); if (p.x < 0) { std::printf("not there: %s\n", n.toRawUTF8()); return false; } v.down(p, 1, right); v.up(p); r.run(20); return true; };
    draw(); CHECK(ed->getWidth() == 1200); auto p = v.find("cc_34"); v.down(p, 1); v.drag({ p.x, p.y + 75 }, false); v.up({ p.x, p.y + 75 }); CHECK(std::abs(r.proc.value("cc_34") - 63) < 3); v.down(p, 2); v.up(p); CHECK(r.proc.value("cc_34") == 127);
    // every knob on every page really moves its own control
    std::set<juce::String> moved; for (int page = 0; page < 6; ++page) { v.setPage(page); draw(); for (auto& n : v.controlNames()) { const int i = r.proc.findSlot(n); if (i < 0) continue; if (moved.count(n)) continue; auto* pa = r.proc.slots[size_t(i)].param; if (cobalt::choices(n.toStdString())) continue; const int was = pa->get(); draw(); const auto q = v.find(n); if (q.x < 0) continue; const bool up = was <= (pa->getRange().getStart() + pa->getRange().getEnd()) / 2; if (n == "cc_119" || n == "cc_7") { v.down({ q.x + 40, q.y }, 1); v.up({ q.x + 40, q.y }); } else { v.down(q, 1); v.drag({ q.x, q.y + (up ? -60 : 60) }, false); v.up(q); } CHECK(pa->get() != was); if (pa->get() == was) std::printf("  stuck: %s\n", n.toRawUTF8()); moved.insert(n); } } std::printf("%d knobs and sliders moved\n", int(moved.size())); CHECK(moved.size() >= 70);
    // every list opens inside the window and sets the control
    int lists = 0; for (int page = 1; page < 5; ++page) { v.setPage(page); draw(); for (auto& n : v.controlNames()) { auto* c = cobalt::choices(n.toStdString()); if (! c || c->size() < 3) continue; CHECK(click(n)); CHECK(v.menuOpen()); const auto name = juce::String((*c)[1].name); const int was = r.proc.value(n.toRawUTF8()); click("menu:" + name); CHECK(! v.menuOpen()); if (! n.startsWith("nr_1")) CHECK(r.proc.value(n.toRawUTF8()) == (*c)[1].value); juce::ignoreUnused(was); ++lists; } } CHECK(lists > 40);
    // drawings
    for (auto* n : { "Amp envelope decay", "Filter envelope attack", "filter curve", "cc_62 wave" }) { draw(); const auto before = r.proc.buildPatch(); const auto q = v.find(n); CHECK(q.x > 0); v.down(q, 1); v.drag({ q.x + 25, q.y - 12 }, false); v.up(q); CHECK(r.proc.buildPatch() != before); }
    v.setPage(1); draw(); r.took(); { const auto q = v.find("joystick"); v.down(q, 1); v.drag({ q.x + 60, q.y - 40 }, false); v.up(q); r.run(20); auto m = r.took(); bool bend = false; for (auto& x : m) bend = bend || x.isPitchWheel(); CHECK(bend && has(m, 0xE0, 0, 64)); }
    v.setPage(4); draw(); { const auto q = v.find("key 48"); r.took(); v.down({ q.x, q.y + 80 }, 1); r.run(15); CHECK(has(r.took(), 0x90, 48, -1)); v.up(q); r.run(15); CHECK(has(r.took(), 0x80, 48, -1)); }
    // presets: click, right click, store with a name, drag to swap
    v.setPage(0); r.proc.ui.type = 0; r.proc.ui.bank = 0; draw(); CHECK(click("slot 42")); r.run(250); r.settle(); CHECK(r.proc.shownName == "P0-42"); r.proc.setValue("cc_34", 3); r.run(20); { const juce::ScopedLock l(r.lock); r.sim.edit[0].data = cobalt::patchData(r.proc.buildPatch()); } CHECK(click("slot 50", true)); CHECK(v.menuOpen()); CHECK(click(juce::String::fromUTF8("menu:Store the current sound here\342\200\246"))); CHECK(v.dialogOpen()); const int w = r.sim.writes; v.textField().setText("From Window", false); CHECK(click("Store")); CHECK(! v.dialogOpen()); r.settle(); CHECK(r.sim.mem[0][50].name == "From Window" && r.sim.writes == w + 1);
    CHECK(click("Swap")); draw(); { const auto a = v.find("slot 50"), b = v.find("slot 51"); v.down(a, 1); v.drag({ a.x, a.y + 10 }, false); v.drag(b, false); v.up(b); CHECK(v.dialogOpen()); CHECK(click("Cancel")); CHECK(r.sim.mem[0][50].name == "From Window"); draw(); v.down(a, 1); v.drag({ a.x, a.y + 10 }, false); v.drag(b, false); v.up(b); draw(); CHECK(v.dialogOpen()); draw(); const auto s = v.find("Swap"); v.down(s, 1); v.up(s); r.settle(); CHECK(r.sim.mem[0][51].name == "From Window" && r.sim.mem[0][50].name == "P0-51"); }
    CHECK(click("name")); CHECK(click("?")); CHECK(v.dialogOpen()); CHECK(click("Close")); CHECK(! v.dialogOpen()); v.setPage(5); CHECK(click("filter0")); CHECK((r.proc.options.filters & 1) == 0); CHECK(click("filter0"));
    // the synth's own menu: nothing is sent by looking, one message for one choice
    { r.sim.seen.clear(); r.sim.menu[0x23] = 3; CHECK(click(juce::String::fromUTF8("Synth settings\342\200\246"))); r.run(700); r.settle(); draw(); CHECK(r.sim.seen.size() == 1 && r.sim.seen[0][5] == 1 && r.sim.seen[0][6] == 4); CHECK(r.proc.menuValue(*cobalt::findSetting("clock")) == 3 && r.proc.menuValue(*cobalt::findSetting("led")) == -1);
      for (auto& s : cobalt::synthMenu()) { r.sim.seen.clear(); CHECK(click("synth " + s.id)); CHECK(r.sim.seen.empty()); if (v.menuOpen()) CHECK(click("menu:" + juce::String(s.text(s.hi)))); else { CHECK(v.dialogOpen()); v.textField().setText(juce::String(s.hi), false); CHECK(click("Set")); } r.run(20); CHECK(r.sim.seen.size() == 1 && r.proc.menuValue(s) == s.hi); }
      CHECK(r.proc.channelParam->get() == 16); r.proc.setMenu(*cobalt::findSetting("channel"), 0); r.run(20); CHECK(r.proc.channelParam->get() == 1); r.sim.seen.clear(); CHECK(click("synth tuning")); v.textField().setText("900", false); CHECK(click("Set")); r.run(20); CHECK(r.sim.seen.empty()); CHECK(click("Back")); draw(); CHECK(click("filter0")); CHECK(click("filter0")); }
    // sizes: the shape stays the same
    {   // the window comes back as it was left, also in a saved project
        CtlProcessor a(false); { std::unique_ptr<juce::AudioProcessorEditor> x(a.createEditor()); x->setSize(1200, 818); } { std::unique_ptr<juce::AudioProcessorEditor> x(a.createEditor()); CHECK(x->getWidth() == 1200); }
        juce::MemoryBlock mb; a.getStateInformation(mb); CtlProcessor b(false); b.setStateInformation(mb.getData(), int(mb.getSize())); std::unique_ptr<juce::AudioProcessorEditor> x(b.createEditor()); CHECK(x->getWidth() == 1200);
    }
    for (int wd : { 600, 1668, 3000 }) { ed->setSize(wd, int(std::lround(wd * 1137.0 / 1668))); for (int pg = 0; pg < 6; ++pg) { v.setPage(pg); draw(); } CHECK(v.find("cc_34").x > 0); } juce::Random rnd(5); for (int i = 0; i < 1500; ++i) { const juce::Point<float> q(rnd.nextFloat() * 1668, 125 + rnd.nextFloat() * 1010); if (v.page() == 5) v.setPage(i % 5); if (i % 10 == 0) draw(); v.down(q, 1 + rnd.nextInt(2), rnd.nextInt(4) == 0); v.drag({ q.x + rnd.nextFloat() * 80 - 40, q.y + rnd.nextFloat() * 80 - 40 }, false); v.up(q); if (i % 50 == 0) r.run(5); } r.run(50); CHECK(true);      // wild clicking does no harm
    ed.reset();
}
int main()
{
    juce::ScopedJuceInitialiser_GUI gui; CtlProcessor::dataOverride() = juce::File::createTempFile("cobalt-test"); std::setvbuf(stdout, nullptr, _IONBF, 0);
    for (auto [n, f] : std::initializer_list<std::pair<const char*, void (*)()>> { { "connection", connection }, { "sounds", sounds }, { "library", libraryChecks }, { "report", report }, { "names", names }, { "through the DAW", throughDaw }, { "timing", timing }, { "states", states }, { "window", window } }) { const int b = fails; f(); std::printf("%s: %s\n", n, fails == b ? "ok" : "FAILED"); }
    CtlProcessor::dataOverride().deleteRecursively(); if (fails) std::printf("%d of %d plugin checks failed\n", fails, checks); else std::printf("all %d plugin checks passed\n", checks); return fails ? 1 : 0;
}
