// CobaltLink: the conversation with a Cobalt8, one request at a time. Pure C++ (no JUCE).
// Every message is F0 00 21 07 19 <command> ... F7. Requests only read. The three writing commands (store, rename, send) are used
// only when the user asks, and what was stored is read back before it is called done.
#pragma once
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <string>
#include <vector>
#include "CobaltMap.h"

namespace cobalt
{
using Bytes = std::vector<uint8_t>;
constexpr uint8_t kDevice = 0x19;
enum class Type { Patch = 0, Sequence = 1, Fx = 2 };        // the three kinds of presets, numbered as the synth does
inline const char* typeName(Type t) { return t == Type::Patch ? "patch" : t == Type::Sequence ? "sequence" : "FX preset"; }
struct Cmd { uint8_t request, data, name, store; };
inline Cmd cmdFor(Type t) { return t == Type::Patch ? Cmd { 0x17, 0x02, 0x03, 0x08 } : t == Type::Sequence ? Cmd { 0x1B, 0x10, 0x11, 0x13 } : Cmd { 0x3E, 0x32, 0x31, 0x3D }; }

inline Bytes frame(uint8_t cmd, const Bytes& body) { Bytes b { 0xF0, 0x00, 0x21, 0x07, kDevice, cmd }; for (auto x : body) b.push_back(uint8_t(x & 0x7F)); b.push_back(0xF7); return b; }
inline bool isCobalt(const Bytes& b)
{
    if (b.size() < 7 || b[0] != 0xF0 || b.back() != 0xF7 || b[1] != 0x00 || b[2] != 0x21 || b[3] != 0x07 || b[4] != kDevice) return false;
    for (size_t i = 1; i + 1 < b.size(); ++i) if (b[i] & 0x80) return false;
    return true;
}
constexpr size_t kMaxName = 20;
inline std::string cleanName(const std::string& s)           // plain printable text only
{
    std::string o; for (unsigned char c : s) if (c >= 32 && c < 127 && o.size() < kMaxName) o += char(c);
    while (! o.empty() && o.back() == ' ') o.pop_back();
    while (! o.empty() && o.front() == ' ') o.erase(o.begin());
    return o;
}
inline Bytes nameBytes(const std::string& s) { const auto c = cleanName(s); return Bytes(c.begin(), c.end()); }

// One preset: the message that carries it, exactly as the synth sent it, and its name.
struct Preset
{
    Type type = Type::Patch; int bank = 0, slot = 0; std::string name; Bytes data;       // data: everything after bank and slot
    bool valid() const { return type == Type::Patch ? data.size() == size_t(kPatchBytes) : data.size() > 8; }
    Bytes message() const { Bytes b { uint8_t(bank), uint8_t(slot) }; b.insert(b.end(), data.begin(), data.end()); return frame(cmdFor(type).data, b); }
    Bytes nameMessage() const { Bytes b { uint8_t(bank), uint8_t(slot), 0 }; const auto n = nameBytes(name); b.insert(b.end(), n.begin(), n.end()); return frame(cmdFor(type).name, b); }
    Patch patch() const { Patch p {}; for (size_t i = 0; i < p.size() && i < data.size(); ++i) p[i] = data[i]; return p; }
};
inline Bytes patchData(const Patch& p) { Bytes b; for (auto x : p) b.push_back(uint8_t(x & 0x7F)); return b; }

// A .syx file: the presets in it, in order. Names follow or precede their data. Anything that is not a Cobalt8 preset is refused.
struct FileResult { std::vector<Preset> presets; std::string error; };
inline Bytes fileOf(const std::vector<Preset>& v) { Bytes b; for (auto& p : v) { auto m = p.message(); b.insert(b.end(), m.begin(), m.end()); m = p.nameMessage(); b.insert(b.end(), m.begin(), m.end()); } return b; }
inline bool readName(const Bytes& m, int& bank, int& slot, std::string& name)      // F0 00 21 07 19 cmd bank slot ? name... F7
{
    if (m.size() < 10) return false; bank = m[6]; slot = m[7]; name = cleanName(std::string(m.begin() + 9, m.end() - 1)); return true;
}
inline FileResult readFile(const Bytes& b)
{
    FileResult r; size_t i = 0; if (b.empty()) { r.error = "The file is empty."; return r; }
    std::string early; int eb = -1, es = -1; Type et = Type::Patch;
    while (i < b.size())
    {
        if (b[i] != 0xF0) { r.error = "This is not a clean SysEx file."; r.presets.clear(); return r; }
        size_t e = i + 1; while (e < b.size() && b[e] != 0xF7) ++e;
        if (e >= b.size()) { r.error = "The file is cut off."; r.presets.clear(); return r; }
        const Bytes m(b.begin() + long(i), b.begin() + long(e) + 1); i = e + 1;
        if (! isCobalt(m)) { r.error = "This file holds messages for another device."; r.presets.clear(); return r; }
        for (Type t : { Type::Patch, Type::Sequence, Type::Fx })
        {
            const auto c = cmdFor(t);
            if (m[5] == c.data && m.size() > 9)
            {
                Preset p; p.type = t; p.bank = m[6]; p.slot = m[7]; p.data.assign(m.begin() + 8, m.end() - 1);
                if (! p.valid()) { r.error = "A " + std::string(typeName(t)) + " in the file has the wrong length."; r.presets.clear(); return r; }
                if (eb == p.bank && es == p.slot && et == t) p.name = early;
                eb = -1; r.presets.push_back(std::move(p));
            }
            else if (m[5] == c.name)
            {
                int bk = 0, sl = 0; std::string n; if (! readName(m, bk, sl, n)) continue;
                if (! r.presets.empty() && r.presets.back().type == t && r.presets.back().bank == bk && r.presets.back().slot == sl && r.presets.back().name.empty()) r.presets.back().name = n; else { early = n; eb = bk; es = sl; et = t; }
            }
        }
    }
    if (r.presets.empty()) r.error = "No Cobalt8 presets in this file."; return r;
}

class Link
{
public:
    using Done = std::function<void(bool, const std::string&)>;
    using Got = std::function<void(bool, const Preset&, const std::string&)>;
    explicit Link(std::function<void(const Bytes&)> out) : send(std::move(out)) {}

    std::function<void(const Preset&)> onCurrent;                          // the sound now playing, or a part of it, arrived without being asked for
    std::function<void(int bank, int slot, const std::string&)> onName;    // the synth says which patch it shows
    std::string firmware; int channel = 0;                                  // 0: not known yet

    void reset() { jobs.clear(); firmware.clear(); channel = 0; }
    size_t waiting() const { return jobs.size(); }
    bool answered() const { return heard; }

    // First contact: asks for the firmware version. Fails when nothing answers. (Commands 09 and 0A sent TO the synth would change it,
    // so they are never sent; the synth uses them to tell its firmware and MIDI channel.)
    void hello(Done done)
    {
        heard = false; Job j; j.out = { frame(0x01, { 0x01 }) }; j.timeout = 700;
        j.onMsg = [] (const Bytes& m) { return m[5] == 0x09 ? Step::Finished : Step::Ignore; };
        j.done = [this, done] (bool, const std::string&) { if (done) done(heard, heard ? "" : "no answer"); };
        jobs.push_back(std::move(j));
    }
    // The sound now playing (the edit buffer), with the slot it came from.
    void readCurrent(Got cb)
    {
        Job j; j.out = { frame(0x01, { 0x03 }) }; j.timeout = 900; auto p = std::make_shared<Preset>(); auto got = std::make_shared<int>(0);
        collect(j, Type::Patch, p, got, -1, -1);
        j.done = [p, got, cb] (bool, const std::string&) { const bool ok = (*got & 1) != 0 && p->valid(); cb(ok, *p, ok ? "" : "no answer"); };
        jobs.push_back(std::move(j));
    }
    void readSlot(Type t, int bank, int slot, Got cb) { jobs.push_back(readJob(t, bank, slot, std::move(cb))); }
    // Many slots in a row. progress(done, total) can return false to stop.
    void readRange(Type t, std::vector<std::pair<int, int>> slots, std::function<bool(int, int)> progress, std::function<void(bool, std::vector<Preset>, const std::string&)> cb)
    {
        auto all = std::make_shared<std::vector<Preset>>(); rangeStep(t, std::make_shared<std::vector<std::pair<int, int>>>(std::move(slots)), 0, all, std::move(progress), std::move(cb));
    }
    // Plays a patch without storing it.
    void sendPatch(const Patch& p) { Job j; Bytes b { 0, 0 }; const auto d = patchData(p); b.insert(b.end(), d.begin(), d.end()); j.out = { frame(0x02, b) }; j.timeout = 0; jobs.push_back(std::move(j)); }

    // ---- these change the synth's memory
    // Stores what is playing now in a slot, under this name, and reads the slot back.
    void store(Type t, int bank, int slot, const std::string& name, Bytes expect, Done done) { jobs.push_back(storeJob(t, bank, slot, name, std::move(expect), std::move(done))); }
    void rename(Type t, int bank, int slot, const std::string& name, Done done)
    {
        const auto n = cleanName(name); if (! okSlot(bank, slot) || n.empty()) { done(false, "bad name or slot"); return; }
        Bytes b { uint8_t(t), uint8_t(bank), uint8_t(slot) }; const auto nb = nameBytes(n); b.insert(b.end(), nb.begin(), nb.end());
        Job j; j.out = { frame(0x15, b) }; j.timeout = 250;
        j.done = [this, t, bank, slot, n, done] (bool, const std::string&)
        { jobs.push_front(readJob(t, bank, slot, [n, done] (bool ok, const Preset& p, const std::string& why) { done(ok && p.name == n, ! ok ? why : p.name == n ? "" : "the name read back as \"" + p.name + "\""); })); };
        jobs.push_back(std::move(j));
    }
    // Puts a whole preset into a slot: it goes to the synth's edit memory first, then the synth stores it. Reads it back.
    void write(const Preset& p, int bank, int slot, Done done)
    {
        if (! p.valid() || ! okSlot(bank, slot)) { done(false, "not a valid preset"); return; }
        Preset q = p; q.bank = bank; q.slot = slot; if (cleanName(q.name).empty()) q.name = "Untitled";
        Job j; j.out = { q.message() }; j.timeout = 150;                                         // time to take it in
        j.done = [this, q, done] (bool, const std::string&) { jobs.push_front(storeJob(q.type, q.bank, q.slot, q.name, q.data, done)); };
        jobs.push_back(std::move(j));
    }
    void writeAll(std::vector<Preset> v, std::function<bool(int, int)> progress, Done done) { writeStep(std::make_shared<std::vector<Preset>>(std::move(v)), 0, std::move(progress), std::move(done)); }

    void receive(const Bytes& m, uint64_t nowMs)
    {
        if (! isCobalt(m)) return;
        heard = true;
        if (m[5] == 0x09 && m.size() >= 9) firmware = std::to_string(m[6]) + "." + std::to_string(m[7]);
        if (m[5] == 0x0A && m.size() >= 8) channel = std::min(16, m[6] + 1);
        if (! jobs.empty() && jobs.front().sent && jobs.front().onMsg)
        {
            const Step s = jobs.front().onMsg(m);
            if (s == Step::Finished) { finish(true, ""); return; }
            if (s == Step::Used) { jobs.front().deadline = std::max(jobs.front().deadline, nowMs + 300); return; }
        }
        // not an answer: the user did something on the synth
        if (m[5] == 0x02 && m.size() == size_t(kPatchBytes) + 9 && onCurrent) { Preset p; p.bank = m[6]; p.slot = m[7]; p.data.assign(m.begin() + 8, m.end() - 1); onCurrent(p); }
        if (m[5] == 0x03 && onName) { int b = 0, s = 0; std::string n; if (readName(m, b, s, n)) onName(b, s, n); }
    }
    void tick(uint64_t nowMs)
    {
        for (int guard = 0; guard < 4 && ! jobs.empty(); ++guard)
        {
            auto& j = jobs.front();
            if (! j.sent) { j.sent = true; j.deadline = nowMs + j.timeout; for (auto& m : j.out) send(m); if (j.timeout > 0) return; }
            if (nowMs < j.deadline) return;
            finish(false, "no answer");
        }
    }
private:
    enum class Step { Ignore, Used, Finished };
    struct Job { std::vector<Bytes> out; uint64_t timeout = 1000, deadline = 0; bool sent = false; std::function<Step(const Bytes&)> onMsg; Done done; };
    static bool okSlot(int b, int s) { return b >= 0 && b < kBanks && s >= 0 && s < kSlots; }
    void finish(bool ok, const std::string& why) { auto d = std::move(jobs.front().done); jobs.pop_front(); if (d) d(ok, why); }

    // A preset comes as two messages, the data and the name, in either order. bank -1: whatever slot it says.
    static void collect(Job& j, Type t, std::shared_ptr<Preset> p, std::shared_ptr<int> got, int bank, int slot)
    {
        const auto c = cmdFor(t); p->type = t; p->bank = std::max(0, bank); p->slot = std::max(0, slot);
        j.onMsg = [c, p, got, bank, slot] (const Bytes& m)
        {
            if (m[5] != c.data && m[5] != c.name) return Step::Ignore;
            if (m.size() < 9 || (bank >= 0 && (m[6] != bank || m[7] != slot))) return Step::Ignore;
            if (m[5] == c.data) { Preset q = *p; q.data.assign(m.begin() + 8, m.end() - 1); if (! q.valid()) return Step::Ignore; p->data = q.data; if (! (*got & 2)) { p->bank = m[6]; p->slot = m[7]; } *got |= 1; }
            else { int b = 0, s = 0; std::string n; if (! readName(m, b, s, n)) return Step::Ignore; p->name = n; p->bank = b; p->slot = s; *got |= 2; }
            return *got == 3 ? Step::Finished : Step::Used;
        };
    }
    Job readJob(Type t, int bank, int slot, Got cb)
    {
        Job j; j.out = { frame(cmdFor(t).request, { uint8_t(bank), uint8_t(slot) }) }; j.timeout = 1500; auto p = std::make_shared<Preset>(); auto got = std::make_shared<int>(0);
        collect(j, t, p, got, bank, slot);
        j.done = [p, got, cb] (bool, const std::string&) { const bool ok = (*got & 1) != 0; cb(ok, *p, ok ? "" : "no answer"); };
        return j;
    }
    Job storeJob(Type t, int bank, int slot, const std::string& name, Bytes expect, Done done)
    {
        const auto n = cleanName(name); const auto c = cmdFor(t); Job j;
        if (! okSlot(bank, slot) || n.empty()) { j.timeout = 0; j.done = [done] (bool, const std::string&) { done(false, "bad name or slot"); }; return j; }
        Bytes b { 1, uint8_t(bank), uint8_t(slot) }; const auto nb = nameBytes(n); b.insert(b.end(), nb.begin(), nb.end());
        j.out = { frame(c.store, b) }; j.timeout = 2000;
        j.onMsg = [c] (const Bytes& m) { return m[5] == c.store ? Step::Finished : Step::Ignore; };
        j.done = [this, t, bank, slot, n, expect, done] (bool, const std::string&)                // answer or not: only reading it back counts
        {
            jobs.push_front(readJob(t, bank, slot, [n, expect, done] (bool ok, const Preset& p, const std::string& why)
            {
                if (! ok) { done(false, "could not read it back: " + why); return; }
                if (p.name != n) { done(false, "the slot still reads \"" + p.name + "\""); return; }
                if (! expect.empty() && p.data != expect) { done(false, "the slot read back differently"); return; }
                done(true, "");
            }));
        };
        return j;
    }
    void rangeStep(Type t, std::shared_ptr<std::vector<std::pair<int, int>>> s, size_t i, std::shared_ptr<std::vector<Preset>> all, std::function<bool(int, int)> progress, std::function<void(bool, std::vector<Preset>, const std::string&)> cb)
    {
        if (progress && ! progress(int(i), int(s->size()))) { cb(false, *all, "stopped"); return; }
        if (i >= s->size()) { cb(true, *all, ""); return; }
        jobs.push_back(readJob(t, (*s)[i].first, (*s)[i].second, [this, t, s, i, all, progress, cb] (bool ok, const Preset& p, const std::string& why)
        {
            if (! ok) { cb(false, *all, "slot " + std::to_string((*s)[i].first) + "-" + std::to_string((*s)[i].second) + ": " + why); return; }
            all->push_back(p); rangeStep(t, s, i + 1, all, progress, cb);
        }));
    }
    void writeStep(std::shared_ptr<std::vector<Preset>> v, size_t i, std::function<bool(int, int)> progress, Done done)
    {
        if (progress && ! progress(int(i), int(v->size()))) { done(false, "stopped after " + std::to_string(i) + " presets"); return; }
        if (i >= v->size()) { done(true, ""); return; }
        write((*v)[i], (*v)[i].bank, (*v)[i].slot, [this, v, i, progress, done] (bool ok, const std::string& why)
        { if (! ok) { done(false, "stopped at preset " + std::to_string(i + 1) + " of " + std::to_string(v->size()) + ": " + why); return; } writeStep(v, i + 1, progress, done); });
    }

    std::function<void(const Bytes&)> send; std::deque<Job> jobs; bool heard = false;
};
}
