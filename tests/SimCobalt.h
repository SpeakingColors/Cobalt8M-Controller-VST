// A make-believe Cobalt8 for the tests: memory, edit buffer and answers as described in src/CobaltLink.h. It is not the real unit.
#pragma once
#include <deque>
#include <map>
#include "../src/CobaltLink.h"
struct SimCobalt
{
    using Bytes = cobalt::Bytes; using Preset = cobalt::Preset; using Type = cobalt::Type;
    std::map<int, Preset> mem[3]; Preset edit[3]; std::deque<Bytes> out; std::vector<Bytes> seen;
    bool dead = false, noAck = false, nameFirst = false, dropStore = false, corrupt = false, noName = false, half = false, strict = false, met = false, open = false, whole = false, wantWhole = false, mute = false; int session = 0, listen = 0, onSlot = 0; size_t have[2] { 0, 0 }; int writes = 0; std::map<int, int> menu { { 0x0A, 0 }, { 0x23, 1 }, { 0x2A, 2 }, { 0x46, 15 }, { 0x3C, 64 } };        // some of its own settings
    SimCobalt()
    {
        for (int t = 0; t < 3; ++t) for (int b = 0; b < cobalt::kBanks; ++b) for (int s = 0; s < cobalt::kSlots; ++s)
        { Preset p; p.type = Type(t); p.bank = b; p.slot = s; p.name = "P" + std::to_string(b) + "-" + std::to_string(s); p.data.assign(size_t(t == 0 ? 128 : t == 1 ? cobalt::kSeqBytes : 30), uint8_t((b * 7 + s) & 127)); mem[t][b * 100 + s] = p; }
        for (int t = 0; t < 3; ++t) edit[t] = mem[t][0];
    }
    static Type typeOf(uint8_t c, int which) { for (Type t : { Type::Patch, Type::Sequence, Type::Fx }) { const auto k = cobalt::cmdFor(t); if ((which == 0 ? k.request : which == 1 ? k.data : k.store) == c) return t; } return Type(9); }
    void answer(const Preset& p) { auto d = whole ? p.messages() : p.pieces(); const auto n = p.nameMessage(); if (corrupt) d.back()[20] ^= 1; if (half) d.resize(d.size() / 2); if (nameFirst && ! noName) out.push_back(n); for (auto& x : d) out.push_back(x); if (! nameFirst && ! noName) out.push_back(n); }
    void in(const Bytes& m)
    {
        seen.push_back(m); if (dead) return; if (m == Bytes { 0xF0, 0, 0x21, 7, 0x64, 1, 1, 0xF7 }) { met = true; out.push_back(cobalt::frame(0x01, { 2, uint8_t(session), 2 })); return; }
        if (! cobalt::isCobalt(m)) return; const uint8_t c = m[5];
        if (c == 0x01 && m[6] == 4 && (met || ! strict)) { session = m[7]; open = session == 0x7E; if (! open) return; } else if (strict && ! open && c == 0x01) return;      // a real unit reads out its slots to anyone, but tells what is playing only to an editor with a session number
        if (c == 0x01 && m[6] == 1) return;
        if (c == 0x01 && m[6] == 4) { out.push_back(cobalt::frame(0x09, { 2, 1 })); for (auto [k, v] : menu) out.push_back(cobalt::frame(uint8_t(k), { uint8_t(v) })); return; }
        for (auto& s : cobalt::synthMenu()) if (s.cmd[0] == c && s.reported()) { menu[c] = m[6]; return; }
        if (c == 0x01 && m[6] == 3) { if (mute) return; answer(edit[0]); return; }
        if (typeOf(c, 0) != Type(9)) { const auto t = typeOf(c, 0); const int k = m[6] * 100 + m[7]; if (mem[int(t)].count(k)) answer(mem[int(t)][k]); return; }
        if (c == 0x15) { ++writes; auto& p = mem[m[6]][m[7] * 100 + m[8]]; p.name = std::string(m.begin() + 9, m.end() - 1); return; }
        if (typeOf(c, 2) != Type(9) && m[6] == 1) { ++writes; const auto t = typeOf(c, 2); if (! dropStore) { Preset p = edit[int(t)]; p.bank = m[7]; p.slot = m[8]; p.name = std::string(m.begin() + 9, m.end() - 1); mem[int(t)][p.bank * 100 + p.slot] = p; } if (! noAck) out.push_back(cobalt::frame(c, { 2 })); return; }
        if (typeOf(c, 1) != Type(9)) { const auto t = typeOf(c, 1); if (t == Type::Sequence) { const size_t k = m[6], n = m.size() - 9; if (k > 1 || (wantWhole && n != cobalt::kSeqPart[k])) return; auto& at = have[k]; if (at + n > cobalt::kSeqPart[k]) at = 0; if (n > cobalt::kSeqPart[k]) return; std::copy(m.begin() + 8, m.end() - 1, edit[1].data.begin() + long((k ? cobalt::kSeqPart[0] : 0) + at)); at += n; if (at == cobalt::kSeqPart[k]) at = 0; return; } edit[int(t)].data.assign(m.begin() + 8, m.end() - 1); if (t == Type::Patch) { Bytes b { uint8_t(onSlot / 100), uint8_t(onSlot % 100) }; b.insert(b.end(), m.begin() + 8, m.end() - 1); out.push_back(cobalt::frame(0x02, b)); } return; }      // a real unit sends a copy back, with the slot it is on
    }
};
