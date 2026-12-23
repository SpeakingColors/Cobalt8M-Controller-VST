// The plugin's own connection to the Cobalt8M. DAWs differ a lot in what MIDI a plugin may send (some drop SysEx completely), so the
// plugin opens the synth's MIDI port itself, and can bring the synth's sound in from an input of the audio interface.
#pragma once
#include <functional>
#include <map>
#include <juce_audio_devices/juce_audio_devices.h>
#include "ClockBridge.h"

// Sound from one input pair of the audio interface (where the synth is plugged in), added to the plugin's output.
class SoundIn : private juce::AudioIODeviceCallback
{
public:
    ~SoundIn() override { close(); }
    struct Entry { juce::String id, label; };                       // id: "type|device|first channel"
    std::vector<Entry> list()                                        // message thread; asks every driver, so only on request
    {
        std::vector<Entry> v;
        for (auto* t : types())
        {
            t->scanForDevices();
            for (auto& n : t->getDeviceNames(true))
            {
                int ch = 2; if (std::unique_ptr<juce::AudioIODevice> d { t->createDevice({}, n) }) ch = d->getInputChannelNames().size();
                for (int c = 0; c < juce::jmax(1, ch) && c < 64; c += 2) v.push_back({ t->getTypeName() + "|" + n + "|" + juce::String(c), (ch > 2 ? n + "  " + juce::String(c + 1) + "/" + juce::String(c + 2) : n) + (types().size() > 1 ? "  [" + t->getTypeName() + "]" : juce::String()) });
            }
        }
        return v;
    }
    static juce::String labelOf(const juce::String& id) { const auto p = juce::StringArray::fromTokens(id, "|", ""); return p.size() < 3 ? juce::String() : p[1] + "  " + juce::String(p[2].getIntValue() + 1) + "/" + juce::String(p[2].getIntValue() + 2); }
    juce::String open(const juce::String& id, double hostRate, int hostBlock)      // empty text: it runs
    {
        close(); const auto p = juce::StringArray::fromTokens(id, "|", ""); if (p.size() < 3) return "Choose the input first.";
        for (auto* t : types())
        {
            if (t->getTypeName() != p[0]) continue;
            t->scanForDevices(); device.reset(t->createDevice({}, p[1])); if (device == nullptr) return "That input is not there.";
            const int first = p[2].getIntValue(); juce::BigInteger in; in.setRange(first, juce::jlimit(1, 2, device->getInputChannelNames().size() - first), true);
            double rate = device->getCurrentSampleRate(); const auto rates = device->getAvailableSampleRates();
            if (rates.contains(hostRate) && (rate <= 0 || p[0] == "ALSA")) rate = hostRate;       // never change the clock of a shared interface
            if (rate <= 0) rate = rates.isEmpty() ? 48000.0 : rates.getLast();
            const auto err = device->open(in, {}, rate, device->getDefaultBufferSize()); if (err.isNotEmpty() || ! device->isOpen()) { device.reset(); return err.isNotEmpty() ? err : juce::String("The driver would not open it."); }
            prepare(device->getCurrentSampleRate(), device->getCurrentBufferSizeSamples(), hostRate, hostBlock); active = true; failed = false; device->start(this); return {};
        }
        return "That driver is not on this computer.";
    }
    void close() { active = false; if (device) { device->stop(); device->close(); device.reset(); } }
    bool running() const { return active.load(); }
    bool lost() const { return failed.load(); }
    void addTo(juce::AudioBuffer<float>& b)                         // audio thread
    {
        const juce::SpinLock::ScopedTryLockType l(lock); if (! active.load() || ! l.isLocked() || b.getNumChannels() < 1) return;
        for (int at = 0; at < b.getNumSamples();)
        {
            const int n = juce::jmin(b.getNumSamples() - at, scratch.getNumSamples()); bridge.read(scratch.getArrayOfWritePointers(), n);
            for (int c = 0; c < juce::jmin(2, b.getNumChannels()); ++c) b.addFrom(c, at, scratch, c, 0, n);
            at += n;
        }
    }
    void testStart(double devRate, int devBlock, double hostRate, int hostBlock) { prepare(devRate, devBlock, hostRate, hostBlock); active = true; }
    void testCallback(const float* const* i, int ni, int n) { audioDeviceIOCallbackWithContext(i, ni, nullptr, 0, n, {}); }
private:
    juce::OwnedArray<juce::AudioIODeviceType>& types()
    {
        if (allTypes.isEmpty())
        {
            auto add = [this] (juce::AudioIODeviceType* x) { if (x != nullptr) allTypes.add(x); };
           #if JUCE_WINDOWS
            add(juce::AudioIODeviceType::createAudioIODeviceType_WASAPI(juce::WASAPIDeviceMode::shared));
           #elif JUCE_MAC
            add(juce::AudioIODeviceType::createAudioIODeviceType_CoreAudio());
           #else
            add(juce::AudioIODeviceType::createAudioIODeviceType_JACK()); add(juce::AudioIODeviceType::createAudioIODeviceType_ALSA());
           #endif
        }
        return allTypes;
    }
    void prepare(double devRate, int devBlock, double hostRate, int hostBlock) { const juce::SpinLock::ScopedLockType l(lock); bridge.prepare(devRate, hostRate, devBlock, hostBlock); scratch.setSize(2, 8192); }
    void audioDeviceIOCallbackWithContext(const float* const* i, int ni, float* const* o, int no, int n, const juce::AudioIODeviceCallbackContext&) override
    {
        for (int c = 0; c < no; ++c) if (o[c] != nullptr) juce::FloatVectorOperations::clear(o[c], n);
        const float* q[2] { ni > 0 ? i[0] : nullptr, ni > 1 ? i[1] : ni > 0 ? i[0] : nullptr }; if (active.load()) bridge.write(q, n);
    }
    void audioDeviceAboutToStart(juce::AudioIODevice*) override { failed = false; }
    void audioDeviceStopped() override {}
    void audioDeviceError(const juce::String&) override { failed = true; }
    juce::OwnedArray<juce::AudioIODeviceType> allTypes; std::unique_ptr<juce::AudioIODevice> device; cobalt::ClockBridge<2> bridge; juce::AudioBuffer<float> scratch; juce::SpinLock lock; std::atomic<bool> active { false }, failed { false };
};

// The synth's MIDI port. A small thread sends what is due every millisecond, so notes keep their place inside a block.
class SynthPort : private juce::MidiInputCallback, private juce::Thread
{
public:
    std::function<void(const juce::uint8*, int)> onReceive;         // MIDI thread
    std::function<void(juce::MidiBuffer&)> collect;                  // sender thread: what the plugin wants to send now
    enum class State { Off, Missing, Busy, Connected };
    SynthPort() : juce::Thread("Cobalt8M MIDI") {}
    ~SynthPort() override { close(); }
    static bool isCobalt(const juce::String& n) { return n.containsIgnoreCase("cobalt"); }
    static juce::StringArray names() { juce::StringArray o; const auto ins = juce::MidiInput::getAvailableDevices(); for (auto& d : juce::MidiOutput::getAvailableDevices()) for (auto& i : ins) if (sameUnit(i.name, d.name)) { o.addIfNotAlreadyThere(d.name); break; } return o; }
    bool open(const juce::String& wanted)                            // message thread. Empty: the first Cobalt
    {
        close(); juce::MidiDeviceInfo in, out;
        for (auto& d : juce::MidiOutput::getAvailableDevices()) if (wanted.isEmpty() ? isCobalt(d.name) : d.name == wanted) { out = d; break; }
        for (auto& d : juce::MidiInput::getAvailableDevices()) if (out.identifier.isNotEmpty() && sameUnit(d.name, out.name)) { in = d; break; }
        if (out.identifier.isEmpty() || in.identifier.isEmpty()) { state = State::Missing; return false; }
        auto o = juce::MidiOutput::openDevice(out.identifier); auto i = o ? juce::MidiInput::openDevice(in.identifier, this) : nullptr;
        if (! o || ! i) { state = State::Busy; name = out.name; return false; }
        { const juce::ScopedLock l(portLock); output = std::move(o); input = std::move(i); held.clear(); }
        name = out.name; state = State::Connected; input->start(); startThread(juce::Thread::Priority::high); return true;
    }
    void close()
    {
        const bool was = state.exchange(State::Off) == State::Connected; stopThread(2000);
        std::unique_ptr<juce::MidiInput> i; { const juce::ScopedLock l(portLock); if (was) { releaseNotes(); if (goodbye.getRawDataSize() > 3 && greeted.exchange(false)) put(goodbye); } testOut = nullptr; i = std::move(input); output.reset(); }
        if (i) i->stop();
    }
    void openTest(std::function<void(const juce::MidiMessage&)> f) { close(); { const juce::ScopedLock l(portLock); testOut = std::move(f); } name = "COBALT8 (test)"; state = State::Connected; startThread(); }
    void receive(const juce::MidiMessage& m) { handleIncomingMidiMessage(nullptr, m); }
    bool stillThere() const { if (testOut) return true; for (auto& d : juce::MidiOutput::getAvailableDevices()) if (d.name == name) return true; return false; }
    bool connected() const { return state.load() == State::Connected; }
    void at(double due, const juce::uint8* d, int n)                 // audio thread: a short message for this time (milliseconds)
    {
        if (n < 1 || n > 3) return; int a, na, b, nb; fifo.prepareToWrite(1, a, na, b, nb); if (na + nb < 1) return; auto& e = events[size_t(na ? a : b)]; e.due = due; e.n = juce::uint8(n); for (int i = 0; i < n; ++i) e.d[i] = d[i]; fifo.finishedWrite(1);
    }
    juce::MidiMessage goodbye; std::atomic<bool> greeted { false };           // said to the synth before the port closes
    std::atomic<State> state { State::Off }; juce::String name;
private:
    // Windows numbers the output side of a port ("2- COBALT8"); compare what is left of the name
    static bool sameUnit(const juce::String& a, const juce::String& b) { return a == b || (isCobalt(a) && isCobalt(b)); }
    void handleIncomingMidiMessage(juce::MidiInput*, const juce::MidiMessage& m) override { if (onReceive) onReceive(m.getRawData(), m.getRawDataSize()); }
    void releaseNotes() { for (auto& k : held) if (k.second) put(juce::MidiMessage::noteOff(k.first >> 7, k.first & 127)); held.clear(); }
    void send(const juce::MidiMessage& m) { if (m.isNoteOnOrOff()) held[m.getChannel() << 7 | m.getNoteNumber()] = m.isNoteOn(); put(m); }
    void put(const juce::MidiMessage& m) { if (testOut) testOut(m); else if (output) output->sendMessageNow(m); }
    void run() override
    {
        juce::MidiBuffer out;
        while (! threadShouldExit())
        {
            { const juce::ScopedLock l(portLock);
              if (output || testOut)
              {
                  const double now = juce::Time::getMillisecondCounterHiRes();
                  while (fifo.getNumReady() > 0) { int a, na, b, nb; fifo.prepareToRead(1, a, na, b, nb); const auto e = events[size_t(na ? a : b)]; if (e.due > now + 0.5 && e.due < now + 500.0) break; fifo.finishedRead(1); send(juce::MidiMessage(e.d, e.n)); }
                  if (collect) { out.clear(); collect(out); for (const auto m : out) send(m.getMessage()); }
              } }
            wait(1);
        }
    }
    std::function<void(const juce::MidiMessage&)> testOut;
    struct Event { double due = 0; juce::uint8 d[3] {}, n = 0; };
    juce::CriticalSection portLock; std::unique_ptr<juce::MidiInput> input; std::unique_ptr<juce::MidiOutput> output; std::map<int, bool> held; juce::AbstractFifo fifo { 4096 }; std::array<Event, 4096> events;
};
