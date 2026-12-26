// Processor: parameters from map/params.csv, the connection to the synth, the preset library, state. Header only so the editor and the
// tests can share it. The value of every parameter is the value the synth itself uses.
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <atomic>
#include <map>
#include <memory>
#include <array>
#include "BinaryData.h"
#include "MidiCore.h"
#include "CobaltLink.h"
#include "Library.h"
#include "SynthPort.h"
#include "MessageLog.h"

inline ctl::ParseResult loadMap() { return ctl::parseMap(std::string(BinaryData::params_csv, size_t(BinaryData::params_csvSize))); }

class CtlProcessor : public juce::AudioProcessor, private juce::AudioProcessorParameter::Listener, private juce::Timer
{
public:
    using Type = cobalt::Type; using Preset = cobalt::Preset; using Patch = cobalt::Patch;
    enum Filter { Notes = 1, Controls = 2, Bend = 4, Programs = 8 };
    static constexpr const char* kThroughDaw = "off";

    explicit CtlProcessor(bool connect = true)
        : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)), mapRes(loadMap()), decoder(mapRes.params), fromSynth(mapRes.params),
          link([this] (const cobalt::Bytes& b) { const juce::ScopedLock l(outLock); toSynth.push_back(b); }), autoConnect(connect)
    {
        auto ch = std::make_unique<juce::AudioParameterInt>(juce::ParameterID { "midi_channel", 1 }, "MIDI channel", 1, 16, 1);
        channelParam = ch.get(); addParameter(ch.release());
        for (auto& p : mapRes.params)
        {
            if (p.kind == ctl::Kind::Pair) continue;
            const std::string id = p.id;
            auto ip = std::make_unique<juce::AudioParameterInt>(juce::ParameterID { p.id, 1 }, p.name, p.minV, p.maxV, p.defV, juce::AudioParameterIntAttributes()
                .withStringFromValueFunction([id] (int v, int) { return juce::String(cobalt::text(id, v)); })
                .withValueFromStringFunction([id] (const juce::String& s) { int v = 0; cobalt::parse(id, s.toStdString(), v); return v; }));
            Slot s; s.param = ip.get(); s.map = int(&p - mapRes.params.data()); slots.push_back(s); addParameter(ip.release());
        }
        const size_t n = slots.size();
        pending = std::make_unique<std::atomic<int>[]>(n); incoming = std::make_unique<std::atomic<int>[]>(n); movedAt = std::make_unique<std::atomic<juce::uint32>[]>(n); silent = std::make_unique<std::atomic<bool>[]>(n); byMap.assign(mapRes.params.size(), -1);
        for (size_t i = 0; i < n; ++i) { pending[i] = -1; incoming[i] = -1; movedAt[i] = 0; silent[i] = false; byMap[size_t(slots[i].map)] = int(i); slots[i].param->addListener(this); }
        for (size_t b = 0; b < cobalt::kPatchBytes; ++b) byteSlot[b] = cobalt::patchIds()[b] ? findSlot(cobalt::patchIds()[b]) : -1;
        inPatch.assign(n, false); for (const int s : byteSlot) if (s >= 0) inPatch[size_t(s)] = true;
        initPatch = buildPatch(); history.push_back(initPatch); ab[0] = ab[1] = initPatch;
        port.onReceive = [this] (const juce::uint8* d, int len) { receiveFromSynth(d, len); };
        { const auto b = cobalt::Link::editorLeaves(); port.goodbye = juce::MidiMessage(b.data(), int(b.size())); }
        port.collect = [this] (juce::MidiBuffer& m) { collect(m); for (const auto x : m) messages.add(true, x.data, x.numBytes); };
        autoNames = autoConnect; link.onRead = [this] (const Preset& p) { got(p); };
        link.onCurrent = [this] (const Preset& p) { if (std::find(recent.begin(), recent.end(), p.data) != recent.end()) { synthSlot = p.bank * 100 + p.slot; return; } if (! busyWriting) applyFromSynth(p, false); };
        link.onName = [this] (int b, int s, const std::string& nm) { clicked = Library::inRange(Type::Patch, b, s) ? b * 100 + s : -1; if (! busyWriting) setShown(b, s, nm); };
        library.dir = dataDir(); if (autoConnect) { library.load(); loadSetup(); }
        startTimer(16);
    }
    ~CtlProcessor() override { stopTimer(); port.close(); sound.close(); for (auto& s : slots) s.param->removeListener(this); if (libraryDirty && autoConnect) library.save(); }

    static juce::File& dataOverride() { static juce::File f; return f; }           // tests keep their files to themselves
    static juce::File dataDir() { return dataOverride() != juce::File() ? dataOverride() : juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory).getChildFile("Studio 87").getChildFile("Cobalt8M Controller"); }

    const ctl::ParseResult mapRes;
    struct Slot { juce::AudioParameterInt* param = nullptr; int map = 0; };
    std::vector<Slot> slots; juce::AudioParameterInt* channelParam = nullptr;
    int findSlot(const juce::String& id) const { for (size_t i = 0; i < slots.size(); ++i) if (slots[i].param->paramID == id) return int(i); return -1; }
    int value(const char* id) const { const int i = findSlot(id); return i < 0 ? 0 : slots[size_t(i)].param->get(); }
    // A change by the user: heard at once, remembered for undo.
    void setValue(const char* id, int v) { const int i = findSlot(id); if (i < 0) return; auto* p = slots[size_t(i)].param; p->beginChangeGesture(); p->setValueNotifyingHost(p->convertTo0to1(float(juce::jlimit(p->getRange().getStart(), p->getRange().getEnd(), v)))); p->endChangeGesture(); }

    //============================================================================== options
    struct Options { juce::String midiPort, soundIn; int filters = Notes | Controls | Bend | Programs; bool sendOnLoad = true, clock = false, bubbles = true; int width = 0, control = 0; } options;        // width: of the window, 0 = not chosen yet
    struct Ui { int page = 0, bank = 0, type = 0; bool swap = false; } ui;
    void optionsChanged() { filterBits = options.filters; clockOut = options.clock; if (autoConnect) saveSetup(); updateHostDisplay(ChangeDetails().withNonParameterStateChanged(true)); }
    void keepWidth(int w) { if (w == options.width) return; options.width = w; if (autoConnect) saveSetup(); }
    void choosePort(const juce::String& n) { options.midiPort = n; optionsChanged(); connectMidi(); }
    void chooseSound(const juce::String& id) { options.soundIn = id; optionsChanged(); connectSound(); }
    juce::StringArray portNames() const { return SynthPort::names(); }
    std::vector<SoundIn::Entry> soundNames() { return sound.list(); }

    //============================================================================== the connection
    SynthPort port; SoundIn sound; juce::String soundError;
    bool direct() const { return port.connected(); }
    bool online() const { return isOnline; }
    juce::String linkText() const
    {
        using S = SynthPort::State; if (options.midiPort == kThroughDaw) return "Through the DAW";
        switch (port.state.load()) { case S::Connected: return isOnline ? "Connected" : helloTries > 2 ? "Port open, no answer" : "Connecting"; case S::Busy: return "Port is in use"; case S::Missing: return "Not found"; default: return "Connecting"; }
    }
    juce::String firmware() const { return link.firmware; }
    void connectMidi()
    {
        isOnline = false; helloTries = 0; helloAt = 0; link.reset(); menuChosen.clear(); fromSynth.reset(); searched = mute = false; synthSlot = loading = -1; if (options.midiPort == kThroughDaw) { port.close(); return; }
        port.open(options.midiPort);
    }
    void connectSound() { soundError = options.soundIn.isEmpty() ? juce::String() : sound.open(options.soundIn, sampleRate, blockSize); if (options.soundIn.isEmpty()) sound.close(); }

    //============================================================================== the sound now playing
    int shownBank = 0, shownSlot = 0; juce::String shownName { "Init" }; bool edited = false;
    Patch buildPatch() const
    {
        Patch p {}; for (size_t b = 0; b < p.size(); ++b)
        {
            const int s = byteSlot[b]; if (s < 0) { p[b] = base[b]; continue; }
            const int v = slots[size_t(s)].param->get(); const auto r = slots[size_t(s)].param->getRange(); p[b] = uint8_t(haveBase && v == juce::jlimit(r.getStart(), r.getEnd(), int(base[b])) ? base[b] : v);
        }
        return p;
    }
    // Moves every control to a patch. The synth is not told unless send is set, and then as one message.
    void applyPatch(const Patch& p, bool send)
    {
        base = p; haveBase = true;
        for (size_t b = 0; b < p.size(); ++b) if (byteSlot[b] >= 0) setSilently(size_t(byteSlot[b]), p[b]);
        if (send) { if (direct()) play(p); else for (size_t b = 0; b < p.size(); ++b) if (byteSlot[b] >= 0) pending[size_t(byteSlot[b])] = slots[size_t(byteSlot[b])].param->get(); }
    }
    // What plays now. Some synths do not answer that question: then the preset chosen here is read from its slot instead.
    void readSynth(bool askAgain = true)
    {
        if (! direct()) return; const int want = loading; if (askAgain) mute = false; if (mute && clicked >= 0) { fromSlot(clicked); return; }
        link.readCurrent([this, want] (bool ok, const Preset& p, const std::string&)
        {
            if (! ok) { mute = true; if (clicked >= 0) fromSlot(clicked); else say("The synth does not tell what it plays. Click a preset and both will match."); return; }
            synthSlot = p.bank * 100 + p.slot; if (want >= 0 && want == loading && synthSlot != want) { fromSlot(want); return; }       // it did not follow the preset change
            loading = -1; applyFromSynth(p, true);
        });
    }
    void fromSlot(int i)
    {
        link.readSlot(Type::Patch, i / 100, i % 100, [this, i] (bool ok, const Preset& q, const std::string&)
        {
            if (! ok) { loading = -1; say("The synth did not send its sound. Try again."); return; }
            got(q); if (clicked != i) return; applyFromSynth(q, true); if (loading == i) insist(i, q.patch(), 0);
        });
    }
    // Makes sure the chosen preset really plays, and learns on which channel the synth takes knobs and preset changes. That can be another
    // one than the channel of the notes (with MPE on it is 1 or 16). The synth answers a sound with a copy that names the slot it is on.
    void insist(int i, const Patch& p, int tried)
    {
        sent(p); link.playPatch(p, [this, i, p, tried] (int slot)
        {
            if (slot >= 0) synthSlot = slot; if (loading != i) return;
            if (slot == i) { loading = -1; if (tried > 0) { setControl(trying); say("Knobs and presets go out on channel " + juce::String(trying) + ": that is where your synth listens."); } return; }
            if (slot < 0 || searched) { loading = -1; return; }
            const int notes = channelParam->get(), first = control > 0 ? control.load() : notes; std::vector<int> all { first }; for (int c : { notes, 1, 16 }) if (std::find(all.begin(), all.end(), c) == all.end()) all.push_back(c); for (int c = 1; c <= 16; ++c) if (std::find(all.begin(), all.end(), c) == all.end()) all.push_back(c);
            if (tried + 1 >= int(all.size())) { searched = true; loading = -1; setControl(-1); say("The synth takes no preset changes over MIDI. The plugin sends it whole sounds instead."); return; }
            trying = all[size_t(tried + 1)]; std::vector<cobalt::Bytes> m; for (const auto& x : ctl::programChange(trying, i / 100, i % 100)) m.emplace_back(x.b, x.b + x.len);
            link.plain(m, 130, [this, i, p, tried] { if (loading == i) insist(i, p, tried + 1); });
        });
    }
    void setControl(int c) { options.control = c == channelParam->get() ? 0 : c; control = options.control; optionsChanged(); }
    int controlChannel() const { const int c = control.load(); return c > 0 ? c : channelParam->get(); }
    void sent(const Patch& p) { lastSent = juce::Time::getMillisecondCounter(); recent.push_back(cobalt::patchData(p)); if (recent.size() > 600) recent.pop_front(); }
    void play(const Patch& p) { sent(p); link.sendPatch(p); }
    std::atomic<int> control { 0 };                                         // channel for knobs and presets. 0: the same as the notes, -1: whole sounds instead
    int loading = -1, synthSlot = -1, trying = 0; bool mute = false, searched = false; juce::uint32 lastSent = 0; std::deque<cobalt::Bytes> recent;
    bool autoNames = false;                                                 // read unknown names without being asked
    int clicked = -1;                                                       // the patch last chosen here
    void initSound() { userPatch(initPatch, "Init"); }
    void randomSound() { userPatch(randomPatch(), "Random"); }
    void userPatch(const Patch& p, const juce::String& name) { applyPatch(p, true); shownName = name; edited = true; remember(); }

    // undo and redo work on the whole sound
    bool canUndo() const { return historyAt > 0; }
    bool canRedo() const { return historyAt + 1 < history.size(); }
    void undo() { if (canUndo()) { applyPatch(history[--historyAt], true); edited = true; } }
    void redo() { if (canRedo()) { applyPatch(history[++historyAt], true); edited = true; } }
    int abSide = 0; void toggleAB() { ab[abSide] = buildPatch(); abSide ^= 1; applyPatch(ab[abSide], true); remember(); }
    void copyAB() { ab[abSide ^ 1] = buildPatch(); say("Copied this sound to " + juce::String(abSide ? "A" : "B") + "."); }

    // effects on and off: the slot goes to None and gets its type back later
    struct FxMemory { int type = 0; std::array<int, 6> knob {}; }; std::array<FxMemory, 3> fxMemory;
    static juce::String fxId(int slot, int k) { return "nr_" + juce::String(128 + slot * 7 + k); }
    std::array<int, 3> fxNow() const { return { value("nr_128"), value("nr_135"), value("nr_142") }; }
    juce::String setFxType(int slot, int type) { const auto why = cobalt::fxProblem(slot, type, fxNow()); if (why.empty()) setValue(fxId(slot, 0).toRawUTF8(), type); return why; }
    void toggleFx(int slot)
    {
        auto& m = fxMemory[size_t(slot)]; const int t = value(fxId(slot, 0).toRawUTF8());
        if (t > 0) { m.type = t; for (int k = 0; k < 6; ++k) m.knob[size_t(k)] = value(fxId(slot, k + 1).toRawUTF8()); setValue(fxId(slot, 0).toRawUTF8(), 0); return; }
        const auto why = setFxType(slot, m.type > 0 ? m.type : 11); if (why.isNotEmpty()) { say(why); return; }
        if (m.type > 0) for (int k = 0; k < 6; ++k) setValue(fxId(slot, k + 1).toRawUTF8(), m.knob[size_t(k)]);
    }
    void swapFx(int a, int b)
    {
        auto p = buildPatch(); for (int k = 0; k < 7; ++k) std::swap(p[size_t(59 + a * 7 + k)], p[size_t(59 + b * 7 + k)]);
        applyPatch(p, true); std::swap(fxMemory[size_t(a)], fxMemory[size_t(b)]); edited = true; remember();
    }

    //============================================================================== the library
    Library library; juce::String message; juce::uint32 messageAt = 0; int jobDone = 0, jobTotal = 0; juce::String jobText; std::atomic<bool> stopJob { false };
    void say(const juce::String& s) { message = s; messageAt = juce::Time::getMillisecondCounter(); }
    bool working() const { return jobTotal > 0; }
    bool blocked() { if (! direct() || ! isOnline) { say("Connect the Cobalt8M first."); return true; } if (working() || busyWriting) { say("One moment, still busy."); return true; } return false; }

    void loadSlot(Type t, int bank, int slot)
    {
        if (! Library::inRange(t, bank, slot)) return;
        if (t == Type::Patch) { clicked = loading = bank * 100 + slot; queueProgram(bank, slot); setShown(bank, slot, library.name(t, bank, slot).toStdString()); edited = false; readAt = juce::Time::getMillisecondCounter() + 150; return; }
        if (blocked()) return;
        link.readSlot(t, bank, slot, [this, t] (bool ok, const Preset& p, const std::string& why) { if (! ok) { say("Could not read it: " + juce::String(why)); return; } got(p); link.load(p); say("Loaded " + juce::String(p.name) + "."); if (t == Type::Fx) readAt = juce::Time::getMillisecondCounter() + 200; });
    }
    void stepSlot(int d) { const int i = juce::jlimit(0, 499, shownBank * 100 + shownSlot + d); loadSlot(Type::Patch, i / 100, i % 100); }
    void readLibrary(Type t)
    {
        if (blocked()) return; std::vector<std::pair<int, int>> v; for (int i = 0; i < Library::kCount[int(t)]; ++i) v.push_back({ i / 100, i % 100 });
        startJob("Reading " + juce::String(cobalt::typeName(t)) + (t == Type::Patch ? "es" : "s"), int(v.size()));
        link.readRange(t, v, [this] (int d, int) { jobDone = d; return ! stopJob.load(); }, [this] (bool ok, std::vector<Preset> r, const std::string& why)
        { endJob(); say(ok ? "Read " + juce::String(int(r.size())) + " from the synth." : "Reading stopped: " + juce::String(why) + "."); });
    }
    // Everything in the synth to one file. What cannot be read is said, never left out quietly.
    void backupAll(const juce::File& f, std::function<void(bool, juce::String)> done = {})
    {
        if (blocked()) return; startJob("Backing up", 700); auto all = std::make_shared<std::vector<Preset>>(); auto notes = std::make_shared<juce::StringArray>(); backupStep(0, f, all, notes, std::move(done));
    }
    void exportSlot(Type t, int bank, int slot, const juce::File& f) { auto* s = library.at(t, bank, slot); say(s && s->known && Library::write(f, { s->p }) ? "Saved " + f.getFileName() + "." : "Could not save the file."); }
    void exportCurrent(const juce::File& f) { Preset p; p.bank = shownBank; p.slot = shownSlot; p.name = shownName.toStdString(); p.data = cobalt::patchData(buildPatch()); say(Library::write(f, { p }) ? "Saved " + f.getFileName() + "." : "Could not save the file."); }
    void playPreset(const Preset& p) { if (p.type == Type::Patch && p.valid()) userPatch(p.patch(), p.name); }

    // Each of these keeps a copy of what it replaces first (in the safety folder) and reads the result back.
    void storeCurrent(int bank, int slot, const juce::String& name)
    {
        if (blocked() || ! Library::inRange(Type::Patch, bank, slot)) return;
        withSafety({ { Type::Patch, bank * 100 + slot } }, [this, bank, slot, name] { Preset p; p.bank = bank; p.slot = slot; p.name = name.toStdString(); p.data = cobalt::patchData(buildPatch()); sent(buildPatch()); link.write(p, bank, slot, [this, bank, slot] (bool ok, const std::string& why) { finishWrite(ok, why, "Stored in " + label(bank, slot) + ".", { { Type::Patch, bank * 100 + slot } }); if (ok) { setShown(bank, slot, {}); edited = false; } }); });
    }
    void renameSlot(Type t, int bank, int slot, const juce::String& name)
    {
        if (blocked() || ! Library::inRange(t, bank, slot)) return;
        withSafety({ { t, bank * 100 + slot } }, [this, t, bank, slot, name] { link.rename(t, bank, slot, name.toStdString(), [this, t, bank, slot, name] (bool ok, const std::string& why) { finishWrite(ok, why, "Renamed.", { { t, bank * 100 + slot } }); if (ok && t == Type::Patch && bank == shownBank && slot == shownSlot) shownName = cobalt::cleanName(name.toStdString()); }); });
    }
    void clearSlot(int bank, int slot) { Preset p; p.name = "Init"; p.bank = bank; p.slot = slot; p.data = cobalt::patchData(initPatch); writePresets({ p }, "Emptied " + label(bank, slot) + "."); }
    void copySlot(Type t, int from, int to, bool swap)
    {
        auto *a = library.at(t, from / 100, from % 100), *b = library.at(t, to / 100, to % 100); if (a == nullptr || b == nullptr || from == to) return;
        if (blocked()) return; busyWriting = true;
        link.readSlot(t, from / 100, from % 100, [this, t, from, to, swap] (bool ok, const Preset& p, const std::string& why)
        {
            if (! ok) { finishWrite(false, why, {}, {}); return; }
            link.readSlot(t, to / 100, to % 100, [this, p, from, to, swap] (bool ok2, const Preset& q, const std::string& why2)
            {
                if (! ok2) { finishWrite(false, why2, {}, {}); return; }
                busyWriting = false; std::vector<Preset> v { p }; v[0].bank = to / 100; v[0].slot = to % 100; if (swap) { v.push_back(q); v[1].bank = from / 100; v[1].slot = from % 100; }
                writePresets(v, swap ? "Swapped." : "Copied to " + label(to / 100, to % 100) + ".");
            });
        });
    }
    void writePresets(std::vector<Preset> v, const juce::String& doneText)
    {
        if (blocked() || v.empty()) return; std::vector<std::pair<Type, int>> where; for (auto& p : v) { if (! Library::inRange(p.type, p.bank, p.slot)) { say("A preset does not fit the synth's memory."); return; } where.push_back({ p.type, p.bank * 100 + p.slot }); }
        withSafety(where, [this, v, where, doneText]
        {
            const auto now = buildPatch(); startJob("Writing", int(v.size()));
            link.writeAll(v, [this] (int d, int) { jobDone = d; return ! stopJob.load(); }, [this, now, where, doneText] (bool ok, const std::string& why) { endJob(); play(now); finishWrite(ok, why, doneText, where); });      // the sound that was playing comes back
        });
    }
    //============================================================================== the synth's own menu settings
    // -1: the synth has not told it (or cannot) and it was not set here since the cable went in.
    int menuValue(const cobalt::Setting& s) const { if (s.reported()) { const auto i = link.told.find(s.cmd[0]); return i == link.told.end() ? -1 : i->second; } const auto i = menuChosen.find(s.id); return i == menuChosen.end() ? -1 : i->second; }
    void readMenu(bool quiet = false) { if (! direct() || ! isOnline || working() || busyWriting) { if (! quiet) blocked(); return; } link.readMenu([this, quiet] (bool ok, const std::string&) { const bool any = ok || ! link.told.empty(); if (! quiet || ! any) say(any ? "Read the settings of the synth." : "The synth did not tell its settings. You can still change them."); }); }
    void setMenu(const cobalt::Setting& s, int v)
    {
        if (blocked() || ! link.setMenu(s, v)) return; if (s.reported()) link.told[s.cmd[0]] = v; else menuChosen[s.id] = v; ++link.toldCount;
        if (s.id == "channel") { link.channel = seenChannel = v + 1; *channelParam = v + 1; optionsChanged(); }
        say(s.name + ": " + s.text(v) + ".");
    }
    // Reads a little of everything, changes nothing, and writes what happened to a text file.
    void checkSynth(std::function<void(juce::File)> done = {})
    {
        if (working() || busyWriting) { say("One moment, still busy."); return; }
        auto r = std::make_shared<juce::StringArray>(); r->add("Cobalt8M Controller check, version " + juce::String(JucePlugin_VersionString)); r->add("System: " + juce::SystemStats::getOperatingSystemName() + ", " + juce::String(wrapperType == wrapperType_Standalone ? "standalone app" : wrapperType == wrapperType_VST3 ? "VST3" : "other") + ", " + juce::PluginHostType().getHostDescription());
        r->add("Status: " + linkText() + ", port \"" + port.name + "\", firmware " + (firmware().isEmpty() ? juce::String("not read") : firmware()) + ", channel " + juce::String(link.channel)); r->add("Channels: notes " + juce::String(channelParam->get()) + ", knobs and presets " + (control < 0 ? juce::String("as whole sounds") : juce::String(controlChannel())) + ". Notes sent: " + juce::String(notesOut.load()) + ". The synth is on " + (synthSlot < 0 ? juce::String("an unknown place") : label(synthSlot / 100, synthSlot % 100)) + "."); r->add("Ports: " + portNames().joinIntoString(" | "));
        if (! direct() || ! isOnline) { 
            r->add("The synth was not connected, so nothing could be read.");
            if (! direct()) { finishCheck(r, done); return; }
            startJob("Listening", 1); saying = true; link.reset(); link.probe([this, r, done] (bool, const std::string&) { saying = false; endJob(); r->add("Heard since the plugin opened: " + juce::String(heardCount.load()) + " messages, " + juce::String(tickCount.load()) + " of them clock ticks."); finishCheck(r, done); }); return;
        }
        startJob("Checking", 9); checkStep(0, r, juce::Time::getMillisecondCounter(), done);
    }
    juce::File reportDir() const { return dataDir().getChildFile("reports"); }
    int menuRevision() const { return link.toldCount; }
    juce::File safetyDir() const { return dataDir().getChildFile("safety"); }
    static juce::String label(int bank, int slot) { return juce::String(bank) + "-" + juce::String(slot).paddedLeft('0', 2); }
    int compareWith(const juce::File& f)      // marks what differs from a file; -1: not a usable file
    {
        for (auto& l : library.slots) for (auto& s : l) s.differs = false;
        const auto r = Library::read(f); if (! r.error.empty()) { say(r.error); return -1; } int n = 0;
        for (auto& p : r.presets) if (auto* s = library.at(p.type, p.bank, p.slot)) if (s->known && (s->p.data != p.data || s->p.name != p.name)) { s->differs = true; ++n; }
        ++library.revision; return n;
    }

    //============================================================================== notes and raw MIDI from the window
    void queueMidi(int status, int d1, int d2)
    {
        if (direct()) { const juce::ScopedLock l(outLock); if (uiMidi.size() < 512) uiMidi.push_back(uint32_t(status) | uint32_t(d1) << 8 | uint32_t(d2) << 16); return; }
        int s1, n1, s2, n2; fifo.prepareToWrite(1, s1, n1, s2, n2); if (n1 + n2 > 0) { ring[size_t(n1 ? s1 : s2)] = uint32_t(status) | uint32_t(d1) << 8 | uint32_t(d2) << 16; fifo.finishedWrite(1); }
    }
    int chan() const { return (channelParam->get() - 1) & 15; }
    void queueNote(int note, bool on, int vel = 100) { note = juce::jlimit(0, 127, note); lit[size_t(note)] = on; queueMidi((on ? 0x90 : 0x80) | chan(), note, on ? vel : 0); }
    void queueProgram(int bank, int program) { for (const auto& r : ctl::programChange(controlChannel(), bank, program)) queueMidi(r.b[0], r.b[1], r.len > 2 ? r.b[2] : 0); }
    void queueCC(int cc, int v) { queueMidi(0xB0 | (cc == 74 ? chan() : (controlChannel() - 1) & 15), cc, juce::jlimit(0, 127, v)); }
    void queueBend(float x) { const int v = juce::jlimit(0, 16383, int(std::lround(8192 + x * 8191))); queueMidi(0xE0 | chan(), v & 127, v >> 7); }
    std::array<std::atomic<bool>, 128> lit {}; std::atomic<float> peak { 0 };

    //==============================================================================
    void prepareToPlay(double sr, int block) override
    {
        decoder.reset(); const bool changed = std::abs(sampleRate - sr) > 0.5 || blockSize != block; sampleRate = sr > 0 ? sr : 48000.0; blockSize = juce::jmax(16, block); guard.reset(); guard.setWindow(int64_t(sampleRate * 0.030));
        if (changed && options.soundIn.isNotEmpty() && autoConnect) soundAgain = true;
    }
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& l) const override { const auto o = l.getMainOutputChannelSet(); return o.isDisabled() || o == juce::AudioChannelSet::stereo() || o == juce::AudioChannelSet::mono(); }

    void processBlock(juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi) override
    {
        juce::ScopedNoDenormals nd; audio.clear(); const bool straight = direct(); const int bits = filterBits.load(), channel = channelParam->get(), wide = control.load();
        const double ms = 1000.0 / sampleRate, now = juce::Time::getMillisecondCounterHiRes(); juce::MidiBuffer through;
        for (const auto meta : midi)
        {
            const auto* raw = meta.data; const int len = meta.numBytes; if (len < 1) continue; const int kind = raw[0] & 0xF0;
            if (len <= 3 && ! straight && guard.isEcho(raw, len, clock + meta.samplePosition)) continue;
            if (kind == 0x80 || kind == 0x90) { if (! (bits & Notes)) continue; lit[size_t(raw[1] & 127)] = kind == 0x90 && raw[2] > 0; }
            else if (kind == 0xB0)
            {
                if (! (bits & Controls)) continue;
                if (ctl::onChannel(raw[0], channel)) if (auto e = decoder.feedCC(raw[1], raw[2])) if (byMap[size_t(e->paramIndex)] >= 0) incoming[size_t(byMap[size_t(e->paramIndex)])] = e->value;       // moves the knob too
            }
            else if (kind == 0xE0 || kind == 0xD0 || kind == 0xA0) { if (! (bits & Bend)) continue; }
            else if (kind == 0xC0) { if (! (bits & Programs)) continue; }
            if (straight) { if (len <= 3 && kind != 0xF0) { juce::uint8 d[3] { raw[0], len > 1 ? raw[1] : juce::uint8(0), len > 2 ? raw[2] : juce::uint8(0) }; const bool knob = kind == 0xC0 || (kind == 0xB0 && d[1] != 74); d[0] = juce::uint8((d[0] & 0xF0) | (((knob && wide > 0 ? wide : channel) - 1) & 15)); if (kind == 0x90) ++notesOut; if (wide < 0 && kind == 0xB0 && d[1] != 0) wholeSound = true; port.at(now + meta.samplePosition * ms, d, len); } }
            else through.addEvent(raw, len, meta.samplePosition);
        }
        if (straight) midi.clear();
        else
        {   // no port of our own: everything goes out through the DAW, a few controls per block so the synth is never flooded
            midi.swapWith(through); int pos = 0; const int last = juce::jmax(0, audio.getNumSamples() - 1);
            { int s1, n1, s2, n2; fifo.prepareToRead(fifo.getNumReady(), s1, n1, s2, n2);
              auto emit = [&] (int s, int n) { for (int k = 0; k < n; ++k) { const auto w = ring[size_t(s + k)]; const juce::uint8 b[3] { juce::uint8(w), juce::uint8(w >> 8), juce::uint8(w >> 16) }; midi.addEvent(b, (b[0] & 0xF0) == 0xC0 ? 2 : 3, juce::jmin(pos++, last)); } };
              emit(s1, n1); emit(s2, n2); fifo.finishedRead(n1 + n2); }
            ctl::Msg out[4]; int n = 0; for (int k = 0; k < 16 && nextPending(channel, out, n); ++k) for (int i = 0; i < n; ++i) { const juce::uint8 b[3] { out[i].status, out[i].d1, out[i].d2 }; midi.addEvent(b, 3, juce::jmin(pos++, last)); }
            for (const auto meta : midi) if (meta.numBytes <= 3) guard.sent(meta.data, meta.numBytes, clock + meta.samplePosition);
        }
        if (straight && clockOut.load()) sendClock(audio.getNumSamples(), now, ms);
        clock += audio.getNumSamples();
        if (sound.running()) { sound.addTo(audio); float m = 0; for (int c = 0; c < audio.getNumChannels(); ++c) m = juce::jmax(m, audio.getMagnitude(c, 0, audio.getNumSamples())); if (m > peak.load()) peak = m; }
    }

    juce::AudioProcessorEditor* createEditor() override;                         // defined in Plugin.cpp
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "Cobalt8M Controller"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& dest) override
    {
        juce::XmlElement x("STATE"); x.setAttribute("v", 2); x.setAttribute("midi_channel", channelParam->get());
        for (auto& s : slots) x.setAttribute(s.param->paramID, s.param->get());
        const auto p = buildPatch(); x.setAttribute("patch", juce::String::toHexString(p.data(), int(p.size()), 0)); x.setAttribute("bank", shownBank); x.setAttribute("slot", shownSlot); x.setAttribute("name", shownName); x.setAttribute("edited", edited ? 1 : 0);
        x.setAttribute("page", ui.page); x.setAttribute("list_bank", ui.bank); x.setAttribute("list_type", ui.type); writeOptions(x);
        for (int s = 0; s < 3; ++s) { x.setAttribute("fx" + juce::String(s), fxMemory[size_t(s)].type); for (int k = 0; k < 6; ++k) x.setAttribute("fx" + juce::String(s) + "k" + juce::String(k), fxMemory[size_t(s)].knob[size_t(k)]); }
        copyXmlToBinary(x, dest);
    }
    void setStateInformation(const void* data, int size) override
    {
        auto x = getXmlFromBinary(data, size); if (x == nullptr || ! x->hasTagName("STATE")) return;
        *channelParam = juce::jlimit(1, 16, x->getIntAttribute("midi_channel", 1)); const int version = x->getIntAttribute("v", 1);
        if (const auto hex = x->getStringAttribute("patch"); hex.length() == cobalt::kPatchBytes * 2) { juce::MemoryBlock m; m.loadFromHexString(hex); if (m.getSize() == size_t(cobalt::kPatchBytes)) { for (size_t i = 0; i < base.size(); ++i) base[i] = uint8_t(m[i]) & 127; haveBase = true; } }
        for (size_t i = 0; i < slots.size(); ++i) if (x->hasAttribute(slots[i].param->paramID)) setSilently(i, x->getIntAttribute(slots[i].param->paramID));      // restoring a project moves no knob on the synth by itself
        shownBank = juce::jlimit(0, 4, x->getIntAttribute("bank", x->getIntAttribute("u222"))); shownSlot = juce::jlimit(0, 99, x->getIntAttribute("slot", x->getIntAttribute("u223", 1) - 1)); shownName = x->getStringAttribute("name", "Project sound"); edited = x->getIntAttribute("edited") != 0;
        ui.page = juce::jlimit(0, 5, x->getIntAttribute("page", x->getIntAttribute("u221"))); ui.bank = juce::jlimit(0, 4, x->getIntAttribute("list_bank")); ui.type = juce::jlimit(0, 2, x->getIntAttribute("list_type"));
        const auto was = options; readOptions(*x); filterBits = options.filters; clockOut = options.clock;
        for (int s = 0; s < 3; ++s) { auto& m = fxMemory[size_t(s)]; m.type = juce::jlimit(0, 26, x->getIntAttribute("fx" + juce::String(s))); for (int k = 0; k < 6; ++k) m.knob[size_t(k)] = juce::jlimit(0, 127, x->getIntAttribute("fx" + juce::String(s) + "k" + juce::String(k))); }
        history = { buildPatch() }; historyAt = 0; ab[0] = ab[1] = history[0]; abSide = 0;
        recall = version >= 2 && options.sendOnLoad && wrapperType != wrapperType_Standalone; if (was.midiPort != options.midiPort) again = true; else if (isOnline && recall) sendRecall = true; if (was.soundIn != options.soundIn) soundAgain = true;
        stateRevision.fetch_add(1);
    }
    std::atomic<int> stateRevision { 0 };

    // tests: a make-believe synth
    void connectTest(std::function<void(const juce::MidiMessage&)> f) { options.midiPort = {}; port.openTest(std::move(f)); isOnline = false; helloTries = 0; helloAt = 0; link.reset(); }
    void pump() { timerCallback(); }
    bool idle() const { return link.waiting() == 0 && ! working() && ! busyWriting && readAt == 0 && ! wholeSound.load(); }

private:
    void setSilently(size_t i, int v) { auto* p = slots[i].param; const auto r = p->getRange(); v = juce::jlimit(r.getStart(), r.getEnd(), v); silent[i] = true; if (p->get() != v) p->setValueNotifyingHost(p->convertTo0to1(float(v))); silent[i] = false; pending[i] = -1; incoming[i] = -1; }
    void parameterValueChanged(int index, float) override      // any thread: the new value waits for the next millisecond, nothing else happens here
    {
        const int i = index - 1; if (i < 0 || i >= int(slots.size()) || silent[size_t(i)].load()) return;
        pending[size_t(i)] = slots[size_t(i)].param->get(); movedAt[size_t(i)] = juce::Time::getMillisecondCounter() | 1; touched = true;
    }
    void parameterGestureChanged(int, bool starting) override { if (! starting) gestureEnded = true; }
    bool nextPending(int notes, ctl::Msg* out, int& n, int knobs = 0)
    {
        const int count = int(slots.size());
        for (int k = 0; k < count; ++k)
        {
            const int i = (rotate + k) % count, v = pending[size_t(i)].load(); if (v < 0) continue; pending[size_t(i)].exchange(-1);
            lastSlot = i; const auto& p = mapRes.params[size_t(slots[size_t(i)].map)]; rotate = (i + 1) % count; const int channel = knobs > 0 && ! (p.kind == ctl::Kind::CC && p.a == 74) ? knobs : notes;
            if (p.kind == ctl::Kind::CC) { out[0] = ctl::cc(channel, p.a, v); n = 1; } else { out[0] = ctl::cc(channel, 99, p.a); out[1] = ctl::cc(channel, 98, p.b); out[2] = ctl::cc(channel, 38, v); out[3] = ctl::cc(channel, 6, p.idx); n = 4; }
            return true;
        }
        return false;
    }
    void collect(juce::MidiBuffer& m)                               // sender thread, every millisecond
    {
        { const juce::ScopedLock l(outLock);
          for (auto w : uiMidi) { const juce::uint8 b[3] { juce::uint8(w), juce::uint8(w >> 8), juce::uint8(w >> 16) }; const int kind = b[0] & 0xF0; m.addEvent(b, kind == 0xC0 || kind == 0xD0 ? 2 : 3, 0); } uiMidi.clear();
          if (! toSynth.empty()) { for (auto& b : toSynth) m.addEvent(b.data(), int(b.size()), 0); toSynth.clear(); return; } }
        if (control.load() < 0) { bool any = false; for (const int i : byteSlot) if (i >= 0 && pending[size_t(i)].exchange(-1) >= 0) any = true; if (any) wholeSound = true; }
        ctl::Msg out[4]; int n = 0; if (nextPending(channelParam->get(), out, n, controlChannel()))
        {
            for (int i = 0; i < n; ++i) { const juce::uint8 b[3] { out[i].status, out[i].d1, out[i].d2 }; m.addEvent(b, 3, 0); }
            // A real unit was seen that plays the notes of its channel but ignores every knob there, and nothing tells the plugin so.
            // The whole sound always arrives, so it follows each move. A synth that did take the knob hears no difference.
            if (inPatch[size_t(lastSlot)]) { wholeSound = true; knobAt = juce::Time::getMillisecondCounter() | 1; }
        }
    }
    void receiveFromSynth(const juce::uint8* d, int len)             // MIDI thread
    {
        ++heardCount; if (len > 1) messages.add(false, d, len); else ++tickCount;        // clock ticks are only counted
        if (len > 3) { if (d[0] == 0xF0 && len < 65536) { const juce::ScopedLock l(inLock); if (inbox.size() < 4096) inbox.emplace_back(d, d + len); } return; }
        if (len < 2) return; const int kind = d[0] & 0xF0;
        if (kind == 0xC0) { synthMoved = true; return; }
        if (kind != 0xB0 || len != 3 || d[1] == 0) return;
        if (auto e = fromSynth.feedCC(d[1], d[2])) { const int i = byMap[size_t(e->paramIndex)]; const auto last = i >= 0 ? movedAt[size_t(i)].load() : 0u; if (i >= 0 && (last == 0 || int(juce::Time::getMillisecondCounter() - last) > 200)) incoming[size_t(i)] = e->value; }      // not while the user holds that knob here
    }
    void timerCallback() override
    {
        const auto now = juce::Time::getMillisecondCounter();
        for (size_t i = 0; i < slots.size(); ++i) { const int v = incoming[i].exchange(-1); if (v >= 0 && slots[i].param->get() != v) { setSilently(i, v); edited = true; touchedOnSynth = now | 1; } }
        if (touched.exchange(false)) edited = true;
        if (gestureEnded.exchange(false)) remember();
        if (touchedOnSynth != 0 && int(now - touchedOnSynth) > 600) { touchedOnSynth = 0; remember(); }      // a turn on the synth can be undone too
        std::deque<cobalt::Bytes> in; { const juce::ScopedLock l(inLock); in.swap(inbox); }
        for (auto& b : in) link.receive(b, now);
        if (seenNotes != channelParam->get()) { if (seenNotes > 0 && control != 0) { setControl(0); searched = false; } seenNotes = channelParam->get(); }
        if (link.channel > 0 && link.channel != seenChannel) { seenChannel = link.channel; *channelParam = link.channel; }
        if (autoConnect && options.midiPort != kThroughDaw && now - portCheck > 1500)
        {
            portCheck = now; if (port.connected()) { if (! port.stillThere()) { port.close(); port.state = SynthPort::State::Missing; isOnline = false; } } else connectMidi();
            if (soundAgain || (options.soundIn.isNotEmpty() && (sound.lost() || ! sound.running()) && ++soundRetry % 4 == 0)) { soundAgain = false; connectSound(); }
        }
        if (again) { again = false; if (autoConnect) connectMidi(); }
        if (direct())
        {
            if (! isOnline && ! saying && (helloAt == 0 || int(now - helloAt) > (helloTries < 3 ? 900 : 4000))) { helloAt = now | 1; ++helloTries; saying = true; link.hello([this] (bool ok, const std::string&) { saying = false; if (ok) { isOnline = true; const bool greetedBefore = port.greeted.exchange(true); helloTries = 0; namesAt = 0; namesFailed = 0; if (link.taken && ! greetedBefore) say("Another editor may be connected to the synth. Close MODALapp if something is odd."); if (recall) { recall = false; sendRecall = true; } else readSynth(); } }); }
            if (isOnline && sendRecall) { sendRecall = recall = false; play(buildPatch()); say("The project's sound was sent to the synth."); }
            if (synthMoved.exchange(false) && ! busyWriting) readAt = (now + 150) | 1;
            if (readAt != 0 && int(now - readAt) >= 0) { readAt = 0; if (isOnline && ! busyWriting) readSynth(false); }
            if (wholeSound.load() && ! haveBase) { wholeSound = false; if (isOnline && ! busyWriting) say("Click a preset first, so the plugin knows the synth's sound. Then the knobs work."); }      // nothing known yet to build on
            if (wholeSound.load() && isOnline && ! busyWriting && ! working() && link.waiting() == 0 && int(now - lastSent) > (SynthPort::isCobalt(port.name) ? 30 : 150)) { wholeSound = false; play(buildPatch()); }
            fillNames();
            link.tick(now);
        }
        else { saying = false; if (busyWriting || working()) { endJob(); link.reset(); busyWriting = false; say("The connection was lost. Nothing more was written."); } if (readAt != 0 && int(now - readAt) >= 0) readAt = 0; }
        const int want = link.waiting() > 0 ? 4 : 16; if (getTimerInterval() != want) startTimer(want);
        if (libraryDirty && autoConnect && ! working() && ! busyWriting && now - librarySaved > 3000) { librarySaved = now; libraryDirty = false; library.save(); }
    }
    // The names nobody has read yet come in by themselves, one at a time and only while nothing else is going on.
    void fillNames()
    {
        if (! autoNames || ! isOnline || working() || busyWriting || saying || readAt != 0 || loading >= 0 || int(juce::Time::getMillisecondCounter() - lastSent) < 250 || (knobAt != 0 && int(juce::Time::getMillisecondCounter() - knobAt) < 1500) || link.waiting() > 0 || namesFailed > 2) return;
        auto& all = library.slots[0]; while (namesAt < all.size() && all[namesAt].known) ++namesAt; if (namesAt >= all.size()) return;
        const int i = int(namesAt); link.readSlot(Type::Patch, i / 100, i % 100, [this] (bool ok, const Preset& p, const std::string&) { ++namesAt; if (! ok) { ++namesFailed; return; } namesFailed = 0; got(p); if (p.bank == shownBank && p.slot == shownSlot && shownName == "Patch " + label(p.bank, p.slot)) shownName = p.name; });
    }
    size_t namesAt = 0; int namesFailed = 0;
    void applyFromSynth(const Preset& p, bool whole) { if (! p.valid()) return; applyPatch(p.patch(), false); if (whole || ! p.name.empty()) setShown(p.bank, p.slot, p.name); edited = false; remember(); }
    void setShown(int b, int s, const std::string& n)
    {
        if (! Library::inRange(Type::Patch, b, s)) { if (! n.empty()) shownName = n; return; }
        shownBank = b; shownSlot = s; const auto known = library.name(Type::Patch, b, s); shownName = ! n.empty() ? juce::String(n) : known.isNotEmpty() ? known : "Patch " + label(b, s);
    }
    void remember() { const auto p = buildPatch(); if (history[historyAt] == p) return; history.resize(historyAt + 1); history.push_back(p); if (history.size() > 100) history.erase(history.begin()); historyAt = history.size() - 1; }
    void got(const Preset& p) { library.put(p); libraryDirty = true; librarySaved = juce::Time::getMillisecondCounter(); }
    void checkStep(int i, std::shared_ptr<juce::StringArray> r, juce::uint32 since, std::function<void(juce::File)> done)
    {
        jobDone = i; if (stopJob || i >= 9) { if (stopJob) r->add("Stopped by the user."); endJob(); finishCheck(r, done); return; }
        auto next = [this, i, r, done] { checkStep(i + 1, r, juce::Time::getMillisecondCounter(), done); };
        if (i == 1) { link.readMenu([this, r, next] (bool ok, const std::string&) { r->add(ok ? "Synth settings: it answered" : "Synth settings: nothing came for this question"); for (auto& s : cobalt::synthMenu()) if (s.reported()) { const int v = menuValue(s); r->add("    " + juce::String(s.name).paddedRight(' ', 22) + (v < 0 ? juce::String("not told") : juce::String(s.text(v)))); } next(); }); return; }
        auto got1 = [this, i, r, since, next] (bool ok, const Preset& p, const std::string& why)
        {
            const juce::String what = i == 0 ? juce::String("Sound now playing") : juce::String(cobalt::typeName(p.type)) + " " + label(p.bank, p.slot); const auto ms = juce::String(juce::Time::getMillisecondCounter() - since) + " ms";
            if (! ok) { r->add(what + ": NOT READ, " + juce::String(why) + " (" + ms + ")"); next(); return; }
            const auto back = cobalt::readFile(cobalt::fileOf({ p })); r->add(what + ": \"" + juce::String(p.name) + "\", " + juce::String(int(p.data.size())) + " bytes, " + ms + (back.error.empty() && back.presets.size() == 1 && back.presets[0].data == p.data ? ", file check ok" : ", FILE CHECK FAILED")); next();
        };
        if (i == 0) link.readCurrent(got1); else if (i == 2) link.readSlot(Type::Patch, 0, 0, got1); else if (i == 3) link.readSlot(Type::Patch, 4, 99, got1); else if (i == 4) link.readSlot(Type::Fx, 0, 0, got1); else link.readSlot(Type::Sequence, 0, i - 5, got1);
    }
    void finishCheck(std::shared_ptr<juce::StringArray> r, std::function<void(juce::File)> done)
    {
        r->add({}); r->add("Messages (time in ms):"); const auto dir = reportDir(); dir.createDirectory(); const auto f = dir.getChildFile("cobalt-check-" + juce::Time::getCurrentTime().formatted("%Y%m%d-%H%M%S") + ".txt").getNonexistentSibling();
        const bool ok = f.replaceWithText(r->joinIntoString("\n") + "\n" + messages.text()); say(ok ? "Report written: " + f.getFileName() + "." : "The report could not be saved."); if (ok && done) done(f);
    }
    void startJob(const juce::String& t, int total) { jobText = t; jobDone = 0; jobTotal = juce::jmax(1, total); stopJob = false; }
    void endJob() { jobTotal = 0; jobDone = 0; jobText.clear(); }

    void withSafety(std::vector<std::pair<Type, int>> where, std::function<void()> then)       // first a copy of what is about to be replaced
    {
        busyWriting = true; startJob("Keeping a copy first", int(where.size())); auto kept = std::make_shared<std::vector<Preset>>(); safetyStep(std::make_shared<std::vector<std::pair<Type, int>>>(std::move(where)), 0, kept, std::move(then));
    }
    void safetyStep(std::shared_ptr<std::vector<std::pair<Type, int>>> w, size_t i, std::shared_ptr<std::vector<Preset>> kept, std::function<void()> then)
    {
        jobDone = int(i); if (stopJob) { finishWrite(false, "stopped, nothing was changed", {}, {}); return; }
        if (i >= w->size())
        {
            endJob(); auto f = safetyDir().getChildFile("before-" + juce::Time::getCurrentTime().formatted("%Y%m%d-%H%M%S") + ".syx").getNonexistentSibling();
            if (! Library::write(f, *kept)) { finishWrite(false, "the safety copy could not be saved, so nothing was changed", {}, {}); return; }
            lastSafety = f; then(); return;
        }
        link.readSlot((*w)[i].first, (*w)[i].second / 100, (*w)[i].second % 100, [this, w, i, kept, then] (bool ok, const Preset& p, const std::string& why)
        { if (! ok) { finishWrite(false, "the old preset could not be read (" + why + "), so nothing was changed", {}, {}); return; } kept->push_back(p); safetyStep(w, i + 1, kept, then); });
    }
    void finishWrite(bool ok, const std::string& why, const juce::String& text, std::vector<std::pair<Type, int>> changed)
    {
        endJob(); busyWriting = false; say(ok ? text : "Not done: " + juce::String(why) + ".");
        for (auto& c : changed) link.readSlot(c.first, c.second / 100, c.second % 100, [this] (bool o, const Preset& p, const std::string&) { if (o) { got(p); if (p.type == Type::Patch && p.bank == shownBank && p.slot == shownSlot && ! p.name.empty()) shownName = p.name; } });
    }
    void backupStep(int t, juce::File f, std::shared_ptr<std::vector<Preset>> all, std::shared_ptr<juce::StringArray> notes, std::function<void(bool, juce::String)> done)
    {
        if (t == 3 || stopJob)
        {
            const bool stopped = stopJob; endJob(); for (auto& p : *all) got(p); const bool ok = ! stopped && Library::write(f, *all);
            say(stopped ? juce::String("Backup stopped, no file was written.") : ! ok ? juce::String("The backup could not be saved.") : "Backed up " + juce::String(int(all->size())) + " presets to " + f.getFileName() + "." + (notes->isEmpty() ? juce::String() : " Not read: " + notes->joinIntoString(", ") + ".")); if (done) done(ok, message); return;
        }
        std::vector<std::pair<int, int>> v; for (int i = 0; i < Library::kCount[t]; ++i) v.push_back({ i / 100, i % 100 }); const int before = int(all->size());
        link.readRange(Type(t), v, [this, before] (int d, int) { jobDone = before + d; return ! stopJob.load(); }, [this, t, f, all, notes, done] (bool ok, std::vector<Preset> r, const std::string& why)
        {
            if (t == 0 && ! ok && ! stopJob) { endJob(); say("Backup stopped: " + juce::String(why) + ". No file was written."); if (done) done(false, message); return; }
            for (auto& p : r) all->push_back(p); if (! ok && ! stopJob) notes->add(juce::String(t == 1 ? "sequences" : "FX presets") + " after number " + juce::String(int(r.size()))); backupStep(t + 1, f, all, notes, done);
        });
    }
    Patch randomPatch()
    {   // a new sound that still plays: envelopes that open, a filter that lets sound through, no wild tuning
        auto& r = juce::Random::getSystemRandom(); auto p = initPatch; auto set = [&] (const char* id, int v) { for (size_t b = 0; b < p.size(); ++b) if (cobalt::patchIds()[b] && std::string(cobalt::patchIds()[b]) == id) p[b] = uint8_t(juce::jlimit(0, 127, v)); }; auto in = [&] (int a, int b) { return a + r.nextInt(b - a + 1); };
        set("cc_62", in(0, 39)); set("cc_63", in(0, 39)); for (auto* k : { "cc_16", "cc_17", "cc_19", "cc_20" }) set(k, in(0, 127)); set("cc_18", in(20, 106));
        const int tunes[] { -12, 0, 0, 0, 7, 12 }; set("cc_14", cobalt::tuneValue(0)); set("cc_30", cobalt::tuneValue(tunes[r.nextInt(6)])); set("cc_15", cobalt::fineValue(-in(0, 8))); set("cc_31", cobalt::fineValue(in(0, 8)));
        set("cc_42", in(0, 9)); set("cc_34", in(45, 115)); set("cc_35", in(0, 80)); set("cc_33", in(0, 127)); set("cc_32", in(50, 110)); set("cc_22", in(0, 50)); set("cc_23", in(20, 110)); set("cc_24", in(0, 110)); set("cc_25", in(15, 90));
        const bool pluck = r.nextInt(3) == 0; set("cc_51", 127); set("cc_26", pluck ? 0 : in(0, 60)); set("cc_27", in(30, 110)); set("cc_28", pluck ? 0 : in(60, 127)); set("cc_29", in(15, 90));
        set("cc_36", in(10, 90)); set("cc_39", in(0, 126)); set("cc_37", 63); set("cc_47", in(10, 90)); set("cc_48", 63 + in(0, 40)); const int dst[] { 0, 1, 3, 4, 2, 16, 18 }; set("cc_100", 1); set("cc_108", dst[r.nextInt(7)]); set("cc_88", 63 + in(-30, 30));
        const int fx[] { 1, 12, 2, 13, 15 }, fx2[] { 8, 9, 10 }; set("nr_128", fx[r.nextInt(5)]); set("nr_129", in(20, 70)); set("nr_130", in(20, 80)); set("nr_131", in(10, 60)); set("nr_135", fx2[r.nextInt(3)]); set("nr_136", in(10, 45)); set("nr_137", in(30, 90)); set("nr_138", in(20, 70)); set("nr_139", in(70, 127)); set("nr_142", 11); set("nr_143", in(10, 50)); set("nr_144", in(30, 100)); set("nr_145", in(30, 110)); set("nr_146", in(30, 90)); set("cc_73", 127); set("nr_152", in(40, 127)); return p;
    }
    void sendClock(int samples, double now, double ms)              // audio thread: 24 ticks per beat at the DAW's tempo
    {
        double bpm = 0; if (auto* h = getPlayHead()) if (auto p = h->getPosition()) if (auto b = p->getBpm()) bpm = *b; if (bpm < 20 || bpm > 400) return;
        const double per = sampleRate * 60.0 / (bpm * 24.0); const juce::uint8 tick = 0xF8; for (; clockPhase < samples; clockPhase += per) port.at(now + clockPhase * ms, &tick, 1); clockPhase -= samples;
    }

    void writeOptions(juce::XmlElement& x) const { x.setAttribute("port", options.midiPort); x.setAttribute("sound", options.soundIn); x.setAttribute("filters", options.filters); x.setAttribute("send_on_load", options.sendOnLoad ? 1 : 0); x.setAttribute("clock", options.clock ? 1 : 0); x.setAttribute("bubbles", options.bubbles ? 1 : 0); x.setAttribute("control", options.control); if (options.width > 0) x.setAttribute("width", options.width); }
    void readOptions(const juce::XmlElement& x) { options.midiPort = x.getStringAttribute("port", options.midiPort); options.control = juce::jlimit(-1, 16, x.getIntAttribute("control", options.control)); control = options.control; seenNotes = -1; options.soundIn = x.getStringAttribute("sound", options.soundIn); options.filters = x.getIntAttribute("filters", options.filters) & 15; options.sendOnLoad = x.getIntAttribute("send_on_load", options.sendOnLoad ? 1 : 0) != 0; options.clock = x.getIntAttribute("clock", options.clock ? 1 : 0) != 0; options.bubbles = x.getIntAttribute("bubbles", options.bubbles ? 1 : 0) != 0; options.width = juce::jlimit(0, 3600, x.getIntAttribute("width", options.width)); }
    juce::File setupFile() const { return dataDir().getChildFile("my-setup.xml"); }
    void saveSetup() { juce::XmlElement x("COBALTSETUP"); writeOptions(x); x.setAttribute("channel", channelParam->get()); dataDir().createDirectory(); x.writeTo(setupFile()); }
    void loadSetup() { if (auto x = juce::parseXML(setupFile())) if (x->hasTagName("COBALTSETUP")) { readOptions(*x); *channelParam = juce::jlimit(1, 16, x->getIntAttribute("channel", 1)); filterBits = options.filters; clockOut = options.clock; soundAgain = options.soundIn.isNotEmpty(); } }

    std::atomic<int> heardCount { 0 }, tickCount { 0 }; MessageLog messages; std::map<std::string, int> menuChosen; ctl::Decoder decoder, fromSynth; ctl::LoopGuard guard; cobalt::Link link;
    double sampleRate = 48000.0, clockPhase = 0; int blockSize = 512; int64_t clock = 0; bool autoConnect = true;
    juce::AbstractFifo fifo { 256 }; std::array<uint32_t, 256> ring {};
    std::unique_ptr<std::atomic<int>[]> pending, incoming; std::unique_ptr<std::atomic<juce::uint32>[]> movedAt; std::unique_ptr<std::atomic<bool>[]> silent; std::vector<int> byMap; std::array<int, cobalt::kPatchBytes> byteSlot {}; int rotate = 0, lastSlot = 0; std::vector<bool> inPatch; std::atomic<juce::uint32> knobAt { 0 };
    std::atomic<int> filterBits { 15 }; std::atomic<bool> clockOut { false }, touched { false }, gestureEnded { false }, synthMoved { false }, wholeSound { false }; std::atomic<int> notesOut { 0 };
    juce::CriticalSection outLock, inLock; std::vector<cobalt::Bytes> toSynth; std::vector<uint32_t> uiMidi; std::deque<cobalt::Bytes> inbox;
    Patch base {}, initPatch {}, ab[2] {}; bool haveBase = false; std::vector<Patch> history; size_t historyAt = 0; juce::uint32 touchedOnSynth = 0;
    bool isOnline = false, saying = false, recall = false, sendRecall = false, busyWriting = false, again = false, soundAgain = false, libraryDirty = false; int helloTries = 0, seenNotes = -1, seenChannel = 0, soundRetry = 0; juce::uint32 helloAt = 0, readAt = 0, portCheck = 0, librarySaved = 0; juce::File lastSafety;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(CtlProcessor)
};
