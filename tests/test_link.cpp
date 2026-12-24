// Value names, patch layout, files and the conversation with a make-believe Cobalt8. No JUCE, no hardware.
#include <cstdio>
#include <fstream>
#include <set>
#include <sstream>
#include "../src/MidiCore.h"
#include "SimCobalt.h"
using namespace cobalt;
static int fails = 0, checks = 0;
#define CHECK(c) do { ++checks; if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)
struct Rig { SimCobalt sim; Link link { [this] (const Bytes& b) { sim.in(b); } }; uint64_t t = 1000;
    void run(int ms) { for (int i = 0; i < ms; i += 5) { t += 5; link.tick(t); while (! sim.out.empty()) { auto m = sim.out.front(); sim.out.pop_front(); link.receive(m, t); } } } };
int main(int argc, char** argv)
{
    // the map of this repo: every patch byte belongs to a real control, once
    std::ifstream f(argc > 1 ? argv[1] : "map/params.csv"); std::stringstream ss; ss << f.rdbuf(); const auto map = ctl::parseMap(ss.str()); CHECK(map.errors.empty() && map.params.size() == 147);
    std::set<std::string> ids; for (auto& p : map.params) ids.insert(p.id); int named = 0; std::set<std::string> used;
    for (auto* id : patchIds()) if (id) { ++named; CHECK(ids.count(id) == 1); CHECK(used.insert(id).second); } CHECK(named == 124);
    // names
    CHECK(algorithms().size() == 40 && fxTypes().size() == 27 && fxMenu().size() == 27 && choices("cc_42")->size() == 31 && choices("cc_108")->size() == 56 && choices("cc_100")->size() == 13);
    for (auto& p : map.params)
    {
        if (auto* c = choices(p.id)) { std::set<int> v; for (auto& e : *c) { CHECK(v.insert(e.value).second); CHECK(e.value >= p.minV && e.value <= p.maxV); CHECK(text(p.id, e.value) == e.name); int back = -1; CHECK(parse(p.id, e.name, back) && back == e.value); } }
        for (int v = p.minV; v <= p.maxV; ++v) CHECK(! text(p.id, v).empty());
    }
    CHECK(text("cc_14", 63) == "0" && text("cc_14", 0) == "-24" && text("cc_14", 127) == "+24"); for (int s = -24; s <= 24; ++s) CHECK(semitoneOf(tuneValue(s)) == s);
    for (int v = 1; v < 128; ++v) CHECK(semitoneOf(v) >= semitoneOf(v - 1));
    CHECK(centsOf(63) == 0 && centsOf(0) == -100 && centsOf(126) == 100); for (int c = -100; c <= 100; ++c) CHECK(std::abs(centsOf(fineValue(c)) - c) <= 1);
    CHECK(text("cc_9", 20) == "Poly" && text("cc_52", 5) == "LFO 1+3" && text("cc_88", 63) == "0" && text("cc_88", 0) == "-63" && text("cc_100", 127) == "-" && text("cc_40", 126) == "-2" && text("cc_53", 64) == "50%");
    int v = 0; CHECK(parse("cc_14", "+12", v) && semitoneOf(v) == 12); CHECK(parse("cc_88", "-10", v) && v == 53); CHECK(! parse("cc_88", "abc", v) && ! parse("cc_88", "", v) && ! parse("cc_88", "1e99", v) && ! parse("cc_88", "nan", v)); CHECK(parse("cc_53", "50%", v) && text("cc_53", v) == "50%"); for (const char* id : { "cc_39", "cc_52", "nr_182" }) for (int k = 0; k <= (std::string(id) == "cc_52" ? 7 : 99); ++k) CHECK(parse(id, text(id, k), v) && v == k);
    // effect rules
    CHECK(fxProblem(0, 11, { 1, 2, 3 }).empty()); CHECK(! fxProblem(0, 2, { 1, 2, 3 }).empty()); CHECK(! fxProblem(0, 14, { 1, 2, 3 }).empty()); CHECK(fxProblem(0, 14, { 1, 0, 3 }).empty()); CHECK(! fxProblem(1, 20, { 14, 0, 0 }).empty()); CHECK(fxProblem(0, 0, { 14, 0, 3 }).empty());
    // frames
    CHECK(frame(0x17, { 1, 2 }) == Bytes({ 0xF0, 0, 0x21, 7, 0x19, 0x17, 1, 2, 0xF7 })); CHECK(! isCobalt({ 0xF0, 0, 0x21, 7, 0x18, 0x17, 1, 0xF7 })); CHECK(! isCobalt({ 0xF0, 0, 0x21, 7, 0x19, 0x90, 1, 0xF7 })); CHECK(! isCobalt({}));
    CHECK(cleanName("  A\nB\xC3\xA9 ") == "AB" && cleanName(std::string(50, 'x')).size() == kMaxName);
    {   // reading, both orders of data and name
        for (bool nf : { false, true }) { Rig r; r.sim.nameFirst = nf; bool ok = false; Preset got; r.link.hello([&] (bool o, const std::string&) { ok = o; }); r.run(300); CHECK(ok && r.link.firmware == "2.1" && ! r.link.taken); CHECK(r.sim.seen.size() == 2 && r.sim.seen[0] == (Bytes { 0xF0, 0, 0x21, 7, 0x64, 1, 1, 0xF7 }) && r.sim.seen[1] == frame(0x01, { 4, 0x7E }) && Link::editorLeaves() == frame(0x01, { 4, 0 }));
            r.link.readSlot(Type::Patch, 2, 31, [&] (bool o, const Preset& p, const std::string&) { ok = o; got = p; }); ok = false; r.run(100); CHECK(ok && got.name == "P2-31" && got.bank == 2 && got.slot == 31 && got.data.size() == 128);
            r.sim.edit[0] = r.sim.mem[0][456]; ok = false; r.link.readCurrent([&] (bool o, const Preset& p, const std::string&) { ok = o; got = p; }); r.run(100); CHECK(ok && got.bank == 4 && got.slot == 56 && got.name == "P4-56"); }
    }
    {   // a synth that never says the name still gives the sound
        Rig r; r.sim.noName = true; bool ok = false; Preset got; r.link.readSlot(Type::Patch, 0, 5, [&] (bool o, const Preset& p, const std::string&) { ok = o; got = p; }); r.run(3000); CHECK(ok && got.name.empty() && got.data.size() == 128); }
    for (int old : { 1, 0x7E })
    {   // a session somebody never closed is closed first
        Rig r; r.sim.strict = true; r.sim.session = old; bool ok = false; r.link.hello([&] (bool o, const std::string&) { ok = o; }); r.run(300); CHECK(ok && r.link.taken == (old == 0x7E) && r.sim.seen.size() == 3 && r.sim.seen[1] == Link::editorLeaves() && r.sim.seen[2] == Link::editorHere() && r.sim.open && r.link.told.size() == 5); }
    {   // nobody there
        Rig r; r.sim.dead = true; bool called = false, ok = true; r.link.hello([&] (bool o, const std::string&) { called = true; ok = o; }); r.run(2000); CHECK(called && ! ok); CHECK(r.link.waiting() == 0); }
    {   // only reading commands go out while reading everything, and never the ones that change settings
        Rig r; std::vector<std::pair<int, int>> all; for (int b = 0; b < 5; ++b) for (int s = 0; s < 100; ++s) all.push_back({ b, s }); std::vector<Preset> got; bool ok = false; int last = 0;
        r.link.readRange(Type::Patch, all, [&] (int d, int) { last = d; return true; }, [&] (bool o, std::vector<Preset> v2, const std::string&) { ok = o; got = v2; }); r.run(20000); CHECK(ok && got.size() == 500 && last == 500 && r.sim.writes == 0);
        for (auto& m : r.sim.seen) CHECK(m[5] == 0x17);
        const auto file = fileOf(got); const auto back = readFile(file); CHECK(back.error.empty() && back.presets.size() == 500 && back.presets[333].name == "P3-33" && back.presets[333].data == got[333].data);
        for (size_t cut = 1; cut < 400; cut += 7) { Bytes b(file.begin(), file.begin() + long(cut)); const auto x = readFile(b); CHECK(x.presets.empty() == ! x.error.empty()); }
        Bytes bad = file; bad[5] = 0x44; bad[4] = 0x18; CHECK(! readFile(bad).error.empty()); CHECK(! readFile({ 1, 2, 3 }).error.empty()); CHECK(! readFile({}).error.empty());
    }
    {   // stop half way
        Rig r; std::vector<std::pair<int, int>> all; for (int s = 0; s < 100; ++s) all.push_back({ 0, s }); bool ok = true; size_t n = 0; r.link.readRange(Type::Patch, all, [] (int d, int) { return d < 10; }, [&] (bool o, std::vector<Preset> v2, const std::string&) { ok = o; n = v2.size(); }); r.run(3000); CHECK(! ok && n == 10); }
    for (bool noAck : { false, true })
    {   // store, rename, write
        Rig r; r.sim.noAck = noAck; bool ok = false; std::string why; auto done = [&] (bool o, const std::string& w) { ok = o; why = w; };
        Patch p {}; p[24] = 99; r.link.sendPatch(p); r.link.store(Type::Patch, 3, 7, "My Sound", patchData(p), done); r.run(4000); CHECK(ok && r.sim.mem[0][307].name == "My Sound" && r.sim.mem[0][307].data[24] == 99);
        ok = false; r.link.rename(Type::Patch, 3, 7, "Other", done); r.run(1000); CHECK(ok && r.sim.mem[0][307].name == "Other" && r.sim.mem[0][307].data[24] == 99);
        ok = false; auto q = r.sim.mem[2][123]; q.name = "FX x"; r.link.write(q, 4, 99, done); r.run(4000); CHECK(ok && r.sim.mem[2][499].name == "FX x" && r.sim.mem[2][499].data == q.data);
        ok = false; auto sq = r.sim.mem[1][5]; r.link.write(sq, 0, 50, done); r.run(4000); CHECK(ok && r.sim.mem[1][50].data == sq.data);
    }
    {   // what must fail does fail
        Rig r; bool ok = true; std::string why; auto done = [&] (bool o, const std::string& w) { ok = o; why = w; };
        r.sim.dropStore = true; r.link.store(Type::Patch, 0, 1, "Nope", {}, done); r.run(4000); CHECK(! ok); r.sim.dropStore = false;
        ok = true; r.sim.corrupt = true; r.link.write(r.sim.mem[0][9], 0, 2, done); r.run(4000); CHECK(! ok); r.sim.corrupt = false;
        const int w0 = r.sim.writes; ok = true; r.link.store(Type::Patch, 5, 1, "x", {}, done); r.run(200); CHECK(! ok); ok = true; r.link.store(Type::Patch, 0, 100, "x", {}, done); r.run(200); CHECK(! ok); ok = true; r.link.rename(Type::Patch, 0, 0, "   ", done); r.run(200); CHECK(! ok); Preset e; ok = true; r.link.write(e, 0, 0, done); r.run(200); CHECK(! ok); CHECK(r.sim.writes == w0);
    }
    {   // something happens on the synth itself
        Rig r; int cur = 0, nm = 0; r.link.onCurrent = [&] (const Preset&) { ++cur; }; r.link.onName = [&] (int b, int s, const std::string& n) { nm = b * 100 + s; CHECK(n == "P1-2"); };
        r.sim.answer(r.sim.mem[0][102]); r.run(20); CHECK(cur == 1 && nm == 102); r.link.receive(frame(0x0A, { 4 }), 0); CHECK(r.link.channel == 5); r.link.onName = nullptr;
        for (int i = 0; i < 20000; ++i) { Bytes b { 0xF0, 0, 0x21, 7, 0x19 }; const int n = std::rand() % 12; for (int k = 0; k < n; ++k) b.push_back(uint8_t(std::rand() % 128)); b.push_back(0xF7); r.link.receive(b, 0); }   // rubbish does no harm
    }
    {   // sequences come in two parts
        CHECK(kSeqBytes == 4120); Rig r; bool ok = false; Preset got; std::string why; auto& src = r.sim.mem[1][42]; for (size_t i = 0; i < src.data.size(); ++i) src.data[i] = uint8_t((i * 31 + i / 128) & 127);
        for (bool nf : { false, true }) { r.sim.nameFirst = nf; ok = false; r.link.readSlot(Type::Sequence, 0, 42, [&] (bool o, const Preset& p, const std::string&) { ok = o; got = p; }); r.run(300); CHECK(ok && got.data == src.data && got.name == "P0-42" && got.slot == 42 && got.bank == 0); }
        const auto m = got.messages(); CHECK(m.size() == 2 && m[0].size() == 3512 + 9 && m[1].size() == 608 + 9 && m[0][6] == 0 && m[1][6] == 1 && m[0][7] == 42 && m[1][7] == 42);
        auto two = got; two.slot = 43; two.name = "Second"; const auto file = fileOf({ got, two }); auto back = readFile(file); CHECK(back.error.empty() && back.presets.size() == 2 && back.presets[0].data == got.data && back.presets[1].name == "Second" && back.presets[1].slot == 43);
        { Bytes b = m[0]; CHECK(! readFile(b).error.empty()); b.insert(b.end(), m[0].begin(), m[0].end()); CHECK(! readFile(b).error.empty()); CHECK(! readFile(m[1]).error.empty()); Bytes c = m[0]; auto w = m[1]; w[7] = 9; c.insert(c.end(), w.begin(), w.end()); CHECK(! readFile(c).error.empty()); }
        { Bytes b = got.nameMessage(); b.insert(b.end(), m[0].begin(), m[0].end()); b.insert(b.end(), m[1].begin(), m[1].end()); const auto x = readFile(b); CHECK(x.error.empty() && x.presets.size() == 1 && x.presets[0].name == "P0-42"); }
        r.sim.half = true; ok = true; r.link.readSlot(Type::Sequence, 0, 42, [&] (bool o, const Preset&, const std::string& w) { ok = o; why = w; }); r.run(6000); CHECK(! ok && why == "only a part of it came"); r.sim.half = false;
        ok = true; r.link.readSlot(Type::Sequence, 0, 7, [&] (bool o, const Preset&, const std::string& w) { ok = o; why = w; }); r.link.tick(r.t); r.sim.out.clear(); r.link.receive(frame(0x10, Bytes(4000, 1)), r.t); r.run(6000); CHECK(! ok && why.find("does not know") != std::string::npos);
    }
    {   // the exact pieces of a real unit: 200 bytes each, 112 at the end of part 0, 8 at the end of part 1
        Rig r; auto s = r.sim.mem[1][3]; for (size_t i = 0; i < s.data.size(); ++i) s.data[i] = uint8_t((i * 13 + i / 200) & 127); const auto v = s.pieces(); CHECK(v.size() == 22 && v[0].size() == 209 && v[17].size() == 112 + 9 && v[17][6] == 0 && v[18][6] == 1 && v[21].size() == 17);
        Bytes f2; for (auto& m : v) f2.insert(f2.end(), m.begin(), m.end()); const auto n = s.nameMessage(); f2.insert(f2.end(), n.begin(), n.end()); auto x = readFile(f2); CHECK(x.error.empty() && x.presets.size() == 1 && x.presets[0].data == s.data && x.presets[0].name == s.name);
        Bytes gone(f2.begin(), f2.begin() + 209 * 5); gone.insert(gone.end(), f2.begin() + 209 * 6, f2.end()); CHECK(! readFile(gone).error.empty());          // one piece missing
        for (bool w : { false, true }) { r.sim.wantWhole = w; bool ok = false; r.link.write(s, 0, w ? 61 : 60, [&] (bool o, const std::string&) { ok = o; }); r.run(9000); CHECK(ok && r.sim.mem[1][w ? 61 : 60].data == s.data && r.sim.mem[1][w ? 61 : 60].name == s.name); } r.sim.wantWhole = false;
        r.sim.whole = true; bool ok = false; Preset g; r.link.readSlot(Type::Sequence, 0, 60, [&] (bool o, const Preset& p, const std::string&) { ok = o; g = p; }); r.run(500); CHECK(ok && g.data == s.data); }
    {   // the synth's own menu: asked for, told, changed; one message for one choice
        std::set<std::string> idset; for (auto& s : synthMenu()) { CHECK(idset.insert(s.id).second && s.lo <= s.hi && ! s.tip.empty() && s.cmd[0] != 0x09 && (s.cmd[0] < 0x41 || s.cmd[0] > 0x45)); CHECK(s.list.empty() || int(s.list.size()) == s.hi - s.lo + 1); for (int x = s.lo; x <= s.hi; ++x) CHECK(! s.text(x).empty() && s.text(x) != "?"); CHECK(s.text(s.hi + 1) == "?"); } CHECK(idset.size() == 44);
        Rig r; bool ok = false; r.link.readMenu([&] (bool o, const std::string&) { ok = o; }); r.run(1000); CHECK(ok && r.link.told.size() == 5 && r.link.told[0x2A] == 2 && r.link.channel == 1 && r.sim.seen.size() == 1 && r.sim.seen[0] == frame(0x01, { 4, 0x7E }));
        for (auto& s : synthMenu()) for (int x : { s.lo, s.hi }) { r.sim.seen.clear(); CHECK(r.link.setMenu(s, x)); r.run(20); CHECK(r.sim.seen.size() == 1 && isCobalt(r.sim.seen[0]) && int(r.sim.seen[0][5]) == s.cmd[0] && r.sim.seen[0].size() == 6 + s.cmd.size() + 1 && int(r.sim.seen[0][5 + s.cmd.size()]) == (s.flip ? s.hi + s.lo - x : x)); } CHECK(! r.link.setMenu(*findSetting("velo"), 6) && ! r.link.setMenu(*findSetting("mpe_n"), 0) && r.sim.writes == 0);
        r.link.receive(frame(0x2A, { 99 }), r.t); CHECK(r.link.told[0x2A] == 2);      // nonsense is not believed
        r.sim.dead = true; ok = true; r.link.readMenu([&] (bool o, const std::string&) { ok = o; }); r.run(1000); CHECK(! ok); r.link.reset(); CHECK(r.link.told.empty());
    }
    if (fails) std::printf("%d of %d link checks failed\n", fails, checks); else std::printf("all %d link checks passed\n", checks);
    return fails ? 1 : 0;
}
