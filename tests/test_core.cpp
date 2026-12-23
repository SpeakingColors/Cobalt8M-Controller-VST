#include "../src/MidiCore.h"
#include <cstdio>
#include <fstream>
#include <iostream>
#include <sstream>
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)
int main(int argc, char** argv)
{
    using namespace ctl;
    // CC encoding
    auto m = cc(1, 74, 100); CHECK(m.status == 0xB0 && m.d1 == 74 && m.d2 == 100);
    m = cc(16, 1, 300); CHECK(m.status == 0xBF && m.d2 == 127);
    m = cc(0, 1, -5); CHECK(m.status == 0xB0 && m.d2 == 0);
    // NRPN encoding
    auto n = nrpn(3, 0x22, 1, 4, 9); CHECK(n.size() == 4 && n[0].d1 == 99 && n[0].d2 == 0x22 && n[1].d1 == 98 && n[1].d2 == 1 && n[2].d1 == 38 && n[2].d2 == 9 && n[3].d1 == 6 && n[3].d2 == 4 && n[0].status == 0xB2);
    // parsing
    const char* csv = "id,group,name,kind,a,b,min,max,def,range_src,hw\n"
        "cc_5,Voice,Glide Time,cc,5,0,0,127,0,manual,0\n"
        "nrpn_0_2,Voice,Voice Mode,nrpn,0,2,0,4,3,manual,0\n"
        "cc14_14_46,Osc,Coarse,pair,14,46,0,127,0,assumed,0\n";
    auto r = parseMap(csv); CHECK(r.errors.empty()); CHECK(r.params.size() == 3);
    CHECK(r.params[1].kind == Kind::NRPN && r.params[1].maxV == 4);
    CHECK(encode(r.params[2], 1, 5).empty());                 // pairs are not sent
    CHECK(encode(r.params[1], 1, 99)[2].d2 == 4);             // clamped to the range
    // bad input is rejected, not crashed on
    CHECK(!parseMap("a,b\nx").errors.empty());
    CHECK(!parseMap("cc_1,g,n,cc,200,0,0,127,0,manual,0\n").errors.empty());
    CHECK(!parseMap("cc_1,g,n,cc,1,0,0,127,0,manual,0\ncc_2,g,n2,cc,1,0,0,127,0,manual,0\n").errors.empty());   // same address
    CHECK(!parseMap("cc_1,g,n,cc,1,0,5,3,0,manual,0\n").errors.empty());
    CHECK(!parseMap("cc_1,g,n,wat,1,0,0,127,0,manual,0\n").errors.empty());
    // decoding
    Decoder d(r.params);
    auto e = d.feedCC(5, 64); CHECK(e && e->paramIndex == 0 && e->value == 64);
    CHECK(!d.feedCC(99, 0)); CHECK(!d.feedCC(98, 2)); CHECK(!d.feedCC(6, 0)); e = d.feedCC(38, 2); CHECK(e && e->paramIndex == 1 && e->value == 2);   // part first
    CHECK(!d.feedCC(38, 1)); e = d.feedCC(6, 0); CHECK(e && e->paramIndex == 1 && e->value == 1);                                                     // value first, same address again
    CHECK(!d.feedCC(38, 1)); CHECK(!d.feedCC(6, 5));                                    // a part this map does not have
    { Decoder fresh(r.params); CHECK(!fresh.feedCC(6, 1)); CHECK(!fresh.feedCC(38, 1)); }   // no address selected: ignored
    CHECK(!d.feedCC(77, 1));                                  // unknown CC
    // round trip
    for (const auto& p : r.params) if (p.kind != Kind::Pair)
    {
        Decoder dd(r.params); std::optional<Event> last; for (auto& msg : encode(p, 1, p.maxV)) last = dd.feedCC(msg.d1, msg.d2);
        CHECK(last && r.params[size_t(last->paramIndex)].id == p.id && last->value == p.maxV);
    }
    // program change: bank then program, clamped
    { auto pc = programChange(2, 3, 56); CHECK(pc.size() == 2 && pc[0].b[0] == 0xB1 && pc[0].b[1] == 0 && pc[0].b[2] == 3 && pc[1].b[0] == 0xC1 && pc[1].b[1] == 56 && pc[1].len == 2);
      pc = programChange(1, 9, 500); CHECK(pc[0].b[2] == 4 && pc[1].b[1] == 99); }
    // loop guard
    { LoopGuard g; g.setWindow(100); const uint8_t on[3] = { 0x90, 60, 100 }, off[3] = { 0x80, 60, 0 }, cc7[3] = { 0xB0, 7, 90 };
      CHECK(!g.isEcho(on, 3, 0));                          // nothing sent yet
      g.sent(on, 3, 1000);
      CHECK(!g.isEcho(off, 3, 1010));                      // a different message is not an echo
      CHECK(!g.isEcho(on, 3, 1500));                       // too late: a real new message
      g.sent(on, 3, 2000); CHECK(g.isEcho(on, 3, 2050));   // the echo
      CHECK(!g.isEcho(on, 3, 2060));                       // only one echo per send
      g.sent(cc7, 3, 3000); CHECK(!g.isEcho(cc7, 3, 2999)); // an earlier message cannot be an echo of a later send
      CHECK(g.isEcho(cc7, 3, 3100));
      for (int i = 0; i < 200; ++i) { const uint8_t m[3] = { 0xB0, 1, uint8_t(i & 127) }; g.sent(m, 3, 5000 + i); }   // ring wraps without trouble
      const uint8_t last[3] = { 0xB0, 1, uint8_t(199 & 127) }; CHECK(g.isEcho(last, 3, 5250)); g.reset(); CHECK(!g.isEcho(last, 3, 5250)); }
    // channel filter
    CHECK(onChannel(0xB0, 1) && onChannel(0xBF, 16) && !onChannel(0xB1, 1) && !onChannel(0xF8, 1) && !onChannel(0x40, 1) && onChannel(0xB0, 0));
    // the real map of this repo
    if (argc > 1)
    {
        std::ifstream f(argv[1]); std::stringstream ss; ss << f.rdbuf(); auto real = parseMap(ss.str());
        for (auto& er : real.errors) std::printf("map error: %s\n", er.c_str());
        CHECK(real.errors.empty());
        int hw = 0, usable = 0; for (auto& p : real.params) { hw += p.hwVerified; usable += p.kind != Kind::Pair; }
        std::printf("map: %zu entries, %d usable, %d verified on hardware\n", real.params.size(), usable, hw);
        for (auto& p : real.params) if (p.kind != Kind::Pair)
        { Decoder dd(real.params); std::optional<Event> last; for (auto& msg : encode(p, 1, p.defV)) last = dd.feedCC(msg.d1, msg.d2); CHECK(last && real.params[size_t(last->paramIndex)].id == p.id); }
    }
    std::printf(fails ? "%d failures\n" : "all core tests passed\n", fails);
    return fails ? 1 : 0;
}
