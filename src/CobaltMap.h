// CobaltMap: what the numbers of a Cobalt8 mean. Pure C++ (no JUCE): names and units for every control, and where each control sits
// inside a 128 byte patch. The parameter values of the plugin are the values the synth uses, so nothing is lost in either direction.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>

namespace cobalt
{
constexpr int kPatchBytes = 128, kBanks = 5, kSlots = 100;
using Patch = std::array<uint8_t, kPatchBytes>;

struct Choice { int value; const char* name; };
using Choices = std::vector<Choice>;

struct Algorithm { const char* name; const char* a; const char* b; };
inline const std::vector<Algorithm>& algorithms()      // what the two knobs of an oscillator do depends on its algorithm
{
    static const std::vector<Algorithm> v {
        { "VA Sweep", "Shape", "Spread" }, { "VA Crushed", "Shape", "Crush" }, { "Spread Saw", "Weight", "Spread" }, { "Spread Sqr", "Weight", "Spread" }, { "Spread Tri", "Weight", "Spread" },
        { "PWM", "Width", "Spread" }, { "PWM Dual", "Width", "Spread" }, { "PWM Tri Sqr", "Width", "Asym" }, { "PWM Saw Erase", "Width", "Asym" }, { "PWM Tri Pinch", "Width", "Asym" },
        { "H-Sync Saw", "Sync", "Sub" }, { "H-Sync Sqr", "Sync", "Sub" }, { "H-Sync Tri", "Sync", "Sub" }, { "Fractal Saw", "Sync", "Asym" }, { "Fractal Sqr", "Sync", "Asym" }, { "Fractal Tri", "Sync", "Asym" },
        { "Reverse Saw", "Ratio", "Asym" }, { "Reverse Sqr", "Ratio", "Asym" }, { "Reverse Tri", "Ratio", "Asym" }, { "Win Amp Sync", "Sync", "Wind Shape" }, { "Metal Saw", "Sync", "Carrier" }, { "Metal Sqr", "Sync", "Carrier" }, { "Metal Tri", "Sync", "Carrier" },
        { "RM Saw", "RM Coarse", "RM Fine" }, { "RM Sqr", "RM Coarse", "RM Fine" }, { "RM Tri", "RM Coarse", "RM Fine" }, { "RM Tri Sqr", "RM Coarse", "RM Fine" }, { "RM Saw Sqr", "RM Coarse", "RM Fine" }, { "RM Saw Tri", "RM Coarse", "RM Fine" },
        { "FM Saw Sqr", "FM Depth", "Mod Freq" }, { "FM Sqr Sqr", "FM Depth", "Mod Freq" }, { "FM Tri Sqr", "FM Depth", "Mod Freq" }, { "Noise AM Saw", "AM Depth", "Filter" }, { "Noise AM Sqr", "AM Depth", "Filter" }, { "Noise AM Tri", "AM Depth", "Filter" },
        { "Chaos Saw", "Ratio", "Rand" }, { "Chaos Sqr", "Ratio", "Rand" }, { "Chaos Tri", "Ratio", "Rand" }, { "Fold Tri", "Fold", "DC Offset" }, { "Filt Noise", "Cutoff", "Morph" } };
    return v;
}

struct FxType { const char* name; std::array<const char*, 6> knob; bool twoSlots; };
inline const std::vector<FxType>& fxTypes()            // index = the number the synth uses
{
    static const std::vector<FxType> v {
        { "None", {}, false },
        { "Chorus", { "Dry:Wet", "Mod Depth", "Mod Rate", "Time", "Feedback", "Phase" }, false }, { "Phaser", { "Dry:Wet", "Mod Depth", "Mod Rate", "Frequency", "Feedback", "Phase" }, false },
        { "Flanger Pos", { "Dry:Wet", "Mod Depth", "Mod Rate", "Frequency", "Feedback", "Phase" }, false }, { "Flanger Neg", { "Dry:Wet", "Mod Depth", "Mod Rate", "Frequency", "Feedback", "Phase" }, false },
        { "Tremolo", { "Dry:Wet", "Phase", "Rate", "Shape" }, false }, { "LoFi", { "Redux Amount", "SR Redux", "Bitcrush", "BC Amount", "Noise" }, false }, { "Rotary", { "Dry:Wet", "LFO Rate", "Vibrato", "Balance", "Width" }, false },
        { "Stereo Delay", { "Dry:Wet", "Time", "Feedback", "LPF", "HPF" }, false }, { "Ping-Pong Delay", { "Dry:Wet", "Time", "Feedback", "LPF", "HPF", "Width Reduce" }, false }, { "X-Over Delay", { "Dry:Wet", "Time", "Feedback", "LPF", "HPF" }, false },
        { "Reverb", { "Dry:Wet", "Time", "Size", "Dampening", "Pre-Delay", "Modulation" }, false }, { "Chorus V2", { "Dry:Wet", "Mod Depth", "Mod Rate", "Feedback" }, false }, { "Phaser V2", { "Dry:Wet", "Mod Depth", "Mod Rate", "Frequency", "Resonance", "Pole Count" }, false },
        { "+ Reverb V2", { "Dry:Wet", "Time", "Brightness", "HPF", "Modulation", "Pre-Delay" }, true }, { "Unisoniser", { "Dry:Wet", "Detune", "Stack Count", "Width Reduce" }, false },
        { "Mono Drive Hard", { "Dry:Wet", "Drive", "Output Gain" }, false }, { "Mono Drive Soft", { "Dry:Wet", "Drive", "Output Gain" }, false }, { "Mono Drive Rectify", { "Dry:Wet", "Drive", "Output Gain" }, false }, { "Mono Drive Fold", { "Dry:Wet", "Drive", "Output Gain" }, false },
        { "+ Stereo Drive Hard", { "Dry:Wet", "Drive", "Output Gain" }, true }, { "+ Stereo Drive Soft", { "Dry:Wet", "Drive", "Output Gain" }, true }, { "+ Stereo Drive Rectify", { "Dry:Wet", "Drive", "Output Gain" }, true }, { "+ Stereo Drive Fold", { "Dry:Wet", "Drive", "Output Gain" }, true },
        { "Utility", { "Gain", "Pan", "Width", "Bass Mono", "Low Cut" }, false }, { "Compressor", { "Dry:Wet", "Threshold", "Ratio", "Attack", "Release", "Makeup Gain" }, false }, { "Three Band EQ", { "Low Gain", "Low Freq", "Mid Gain", "High Gain", "High Freq" }, false } };
    return v;
}
// The order that is pleasant to read in a menu.
inline const std::vector<int>& fxMenu() { static const std::vector<int> v { 0, 1, 12, 2, 13, 3, 4, 15, 5, 6, 7, 8, 9, 10, 11, 14, 26, 25, 24, 16, 17, 18, 19, 20, 21, 22, 23 }; return v; }
// The synth accepts each effect once, and one effect that needs two slots. Empty text: this type may go in this slot.
inline std::string fxProblem(int slot, int type, const std::array<int, 3>& now)
{
    if (type <= 0 || type >= int(fxTypes().size())) return {};
    for (int s = 0; s < 3; ++s)
    {
        if (s == slot || now[size_t(s)] <= 0 || now[size_t(s)] >= int(fxTypes().size())) continue;
        if (now[size_t(s)] == type) return std::string(fxTypes()[size_t(type)].name) + " is already in FX" + std::to_string(s + 1) + ". Each effect can be used once.";
        if (fxTypes()[size_t(type)].twoSlots && fxTypes()[size_t(now[size_t(s)])].twoSlots) return "Only one effect with a + can be used at a time (it takes two slots).";
    }
    if (fxTypes()[size_t(type)].twoSlots && now[size_t((slot + 1) % 3)] > 0 && now[size_t((slot + 2) % 3)] > 0) return "An effect with a + needs two slots: set one of the others to None first.";
    return {};
}

inline const Choices* choices(const std::string& id)
{
    static const auto table = []
    {
        std::map<std::string, Choices> m;
        Choices algo; for (size_t i = 0; i < algorithms().size(); ++i) algo.push_back({ int(i), algorithms()[i].name });
        m["cc_62"] = m["cc_63"] = algo;
        const char* filt[] { "Reso LP", "Balanced LP", "Balanced HP", "Balanced Phase", "SVF LP/BP/HP", "SVF LP/Notch/HP", "Ladder 24 dB LP", "Ladder 18 dB LP", "Ladder 12 dB LP", "Ladder 6 dB LP", "Ladder 24 dB HP", "Ladder 18 dB HP", "Ladder 12 dB HP", "Ladder 6 dB HP",
            "Ladder 12/12 dB BP", "Ladder 6/6 dB BP", "Ladder 6/12 dB BP", "Ladder 12/6 dB BP", "Ladder 6/18 dB BP", "Ladder 18/6 dB BP", "Ladder Notch", "Ladder Notch Alt", "Ladder LP+Notch", "Ladder LP+Notch Alt", "Ladder LP+Notch+Reso", "Ladder BP+Notch", "Ladder BP+Notch+Reso", "Ladder Phaser", "Ladder HP+Notch", "Ladder HP+Notch+Reso", "Ladder Peaking" };
        for (int i = 0; i < 31; ++i) m["cc_42"].push_back({ i, filt[i] });
        const Choices eg { { 0, "Expo" }, { 1, "Snappy" }, { 2, "Soft" }, { 3, "Linear" }, { 4, "Expo Long" }, { 5, "Snappy Long" }, { 6, "Soft Long" }, { 7, "Linear Long" } };
        m["cc_80"] = m["cc_81"] = m["cc_82"] = eg;
        const Choices lfo { { 0, "Retrig" }, { 42, "Free" }, { 84, "Single" } };
        m["cc_54"] = m["cc_56"] = m["cc_57"] = lfo;
        m["cc_9"] = { { 0, "Mono" }, { 16, "Poly" }, { 32, "Unison-2" }, { 48, "Unison-4" }, { 64, "Unison-8" }, { 80, "Stack-2" }, { 96, "Stack-4" } };
        m["cc_61"] = { { 0, "1/32" }, { 1, "1/24" }, { 2, "1/16" }, { 3, "1/12" }, { 4, "3/32" }, { 5, "1/8" }, { 6, "1/6" }, { 7, "3/16" }, { 8, "1/4" }, { 9, "5/16" }, { 10, "1/3" }, { 11, "3/8" }, { 12, "1/2" }, { 13, "2/3" }, { 14, "3/4" }, { 15, "1/1" } };
        m["cc_60"] = { { 0, "Forward" }, { 1, "Backward" }, { 2, "Pendulum" }, { 3, "Pendulum 2" }, { 4, "Rev Pendulum" }, { 5, "Rev Pendulum 2" }, { 6, "Shuffle" }, { 7, "Random" }, { 8, "Chord" }, { 9, "Note Forward" }, { 10, "Note Backward" }, { 11, "Note Pendulum" }, { 12, "Note Pendulum 2" }, { 13, "Note Rev Pend" }, { 14, "Note Rev Pend 2" } };
        m["cc_59"] = { { 0, "1" }, { 1, "2" }, { 2, "3" }, { 3, "4" } };
        m["cc_40"] = { { 125, "-3" }, { 126, "-2" }, { 127, "-1" }, { 0, "0" }, { 1, "+1" }, { 2, "+2" }, { 3, "+3" }, { 4, "+4" } };
        m["cc_41"] = { { 0, "Colour" }, { 1, "Clean" }, { 2, "Long" } };
        const Choices onOff { { 0, "Off" }, { 127, "On" } };
        for (auto* id2 : { "cc_55", "cc_58", "cc_64", "cc_96", "cc_69", "cc_70", "cc_71", "cc_72", "nr_149", "nr_153", "nr_154" }) m[id2] = onOff;
        { int n = 0; for (auto* t : { "Off", "Oct 1 : 1", "Oct 1 : 2", "Oct 1 : 3", "Oct 1 : 4", "Oct 1 : 5", "Oct 1 : 6", "Oct 1 : 7", "Oct 1 : 8", "Oct 2 : 1", "Oct 2 : 2", "Oct 2 : 3", "Oct 2 : 4", "Oct 2 : 5", "Oct 2 : 6", "Oct 2 : 7", "Oct 2 : 8", "Even 1 : 1", "Even 1 : 2", "Even 1 : 3", "Even 1 : 4", "Even 2 : 1", "Even 2 : 2", "Even 2 : 3", "Even 2 : 4", "Odd 1 : 1", "Odd 1 : 2", "Odd 1 : 3", "Odd 1 : 4", "Odd 2 : 1", "Odd 2 : 2", "Odd 2 : 3", "Odd 2 : 4", "Shuffle 1", "Shuffle 2", "Shuffle 3", "Shuffle 4" }) m["nr_189"].push_back({ n++, t }); }
        m["nr_195"] = { { 0, "Off" }, { 1, "On" } }; m["nr_197"] = { { 0, "Legacy" }, { 1, "Relative" }, { 2, "Bipolar" } };
        Choices src { { 127, "-" } }; const char* sn[] { "LFO-1", "LFO-2", "LFO-3", "MEG", "Note", "Velo", "Expr", "AftT", "X+", "X-", "Y+", "Y-" }; for (int i = 0; i < 12; ++i) src.push_back({ i, sn[i] });
        for (int i = 100; i < 108; ++i) m["cc_" + std::to_string(i)] = src;
        const char* dn[] { "-", "Cutoff", "Reso", "Morph", "Osc1 A", "Osc1 B", "Osc1 Pitch", "Osc2 A", "Osc2 B", "Osc2 Pitch", "Mix", "Glide", "LFO1-Depth", "LFO1-Rate", "LFO1-Shape", "LFO2-Depth", "LFO2-Rate", "LFO2-Shape", "LFO3-Depth", "LFO3-Rate", "LFO3-Shape",
            "FEG-Depth", "FEG-Attack", "FEG-Decay", "FEG-Sustain", "FEG-Release", "AEG-Depth", "AEG-Attack", "AEG-Decay", "AEG-Sustain", "AEG-Release", "MEG-Depth", "MEG-Attack", "MEG-Decay", "MEG-Sustain", "MEG-Release",
            "FX1-A", "FX1-B", "FX1-C", "FX1-D", "FX1-E", "FX1-F", "FX2-A", "FX2-B", "FX2-C", "FX2-D", "FX2-E", "FX2-F", "FX3-A", "FX3-B", "FX3-C", "FX3-D", "FX3-E", "FX3-F", "FX Amount", "Global Pitch" };
        const int dv[] { 55, 16, 17, 18, 0, 3, 5, 1, 4, 6, 2, 34, 13, 7, 10, 14, 8, 11, 15, 9, 12, 23, 19, 20, 21, 22, 28, 24, 25, 26, 27, 33, 29, 30, 31, 32, 37, 38, 39, 40, 41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51, 52, 53, 54, 36, 35 };
        Choices dst; for (int i = 0; i < 56; ++i) dst.push_back({ dv[i], dn[i] });
        for (int i = 108; i < 116; ++i) m["cc_" + std::to_string(i)] = dst;
        Choices fx; for (int t : fxMenu()) fx.push_back({ t, fxTypes()[size_t(t)].name });
        for (auto* id2 : { "nr_128", "nr_135", "nr_142" }) m[id2] = fx;
        return m;
    }();
    const auto it = table.find(id); return it == table.end() ? nullptr : &it->second;
}
// The entry a value belongs to: the exact one, or the closest one below (the synth's own knobs step through ranges). -1: none.
inline int choiceIndex(const Choices& c, int value)
{
    int best = -1, far = 1000; for (size_t i = 0; i < c.size(); ++i) { if (c[i].value == value) return int(i); if (c[i].value < value && value - c[i].value < far) { far = value - c[i].value; best = int(i); } }
    return best;
}

inline bool bipolar(const std::string& id)      // shown as -63 to +64 around the middle
{
    static const std::vector<std::string> v { "cc_5", "cc_18", "cc_32", "cc_49", "cc_37", "cc_48", "cc_13", "cc_78", "cc_88", "cc_89", "cc_90", "cc_91", "cc_92", "cc_93", "cc_94", "cc_95", "nr_155", "nr_156", "nr_157", "nr_158", "nr_159", "nr_160", "nr_161", "nr_162", "nr_163", "nr_165" };
    return std::find(v.begin(), v.end(), id) != v.end();
}

// Oscillator tune: the synth splits 0..127 in 49 semitones of uneven width. First value of every semitone (-24 to +24).
constexpr std::array<int, 50> kTuneStart { 0, 4, 6, 8, 11, 14, 17, 19, 22, 24, 27, 29, 31, 35, 37, 39, 42, 45, 48, 50, 53, 55, 58, 60, 62, 66, 68, 70, 73, 76, 79, 81, 84, 86, 89, 91, 93, 97, 99, 101, 104, 107, 110, 112, 115, 117, 120, 122, 124, 128 };
inline int semitoneOf(int v) { v = std::clamp(v, 0, 127); int s = 0; while (s < 48 && v >= kTuneStart[size_t(s + 1)]) ++s; return s - 24; }
inline int tuneValue(int semitone) { const int s = std::clamp(semitone, -24, 24) + 24; return s == 24 ? 63 : (kTuneStart[size_t(s)] + kTuneStart[size_t(s + 1)] - 1) / 2; }
inline int centsOf(int v) { return std::clamp(int(std::lround(v * 200.0 / 126.0 - 100.0)), -100, 100); }
inline int fineValue(int cents) { return std::clamp(int(std::lround((cents + 100) * 126.0 / 200.0)), 0, 126); }

inline const std::array<const char*, 7>& lfoShapes() { static const std::array<const char*, 7> a { "Sine", "Tri", "Square", "Ramp Up", "Ramp Down", "S&H", "Slewed S&H" }; return a; }
inline std::string text(const std::string& id, int v)
{
    auto sign = [] (int x) { return (x > 0 ? "+" : "") + std::to_string(x); };
    if (auto* c = choices(id)) { const int i = choiceIndex(*c, v); return i < 0 ? std::to_string(v) : (*c)[size_t(i)].name; }
    if (id == "cc_14" || id == "cc_30") return sign(semitoneOf(v));
    if (id == "cc_15" || id == "cc_31") return sign(centsOf(v));
    if (id == "cc_53") return std::to_string(std::clamp(int(std::lround(v * 100.0 / 127.0)), 1, 100)) + "%";
    if (id == "cc_75") return sign(v / 2 - 24);
    if (id == "cc_119") return std::to_string(int(std::lround(v * 200.0 / 127.0))) + "%";
    if (id == "cc_39" || id == "cc_50" || id == "cc_21") { const int k = std::clamp(v / 18, 0, 6); return std::string(lfoShapes()[size_t(k)]) + (v > k * 18 ? "+" + std::to_string(v - k * 18) : ""); }      // the shapes blend: "Tri+9" is half way to Square
    if (id == "cc_52") { std::string s; for (int i = 0; i < 3; ++i) if (v & (1 << i)) s += (s.empty() ? "" : "+") + std::to_string(i + 1); return s.empty() ? "Off" : "LFO " + s; }
    if (id == "nr_182") return v >= 100 ? "Off" : std::to_string(v);
    if (bipolar(id)) return sign(v - 63);
    return std::to_string(v);
}
// The other way round, for typed values. Returns false when the text makes no sense.
inline bool parse(const std::string& id, const std::string& in, int& v)
{
    std::string t; for (char ch : in) if (ch != ' ' && ch != '%') t += char(std::tolower(static_cast<unsigned char>(ch)));
    if (t.empty()) return false;
    if (auto* c = choices(id)) for (auto& e : *c) { std::string n; for (const char* p = e.name; *p; ++p) if (*p != ' ' && *p != '%') n += char(std::tolower(static_cast<unsigned char>(*p))); if (n == t) { v = e.value; return true; } }
    if (id == "cc_39" || id == "cc_50" || id == "cc_21") for (int i = 6; i >= 0; --i)
    {
        std::string n; for (const char* p = lfoShapes()[size_t(i)]; *p; ++p) if (*p != ' ') n += char(std::tolower(static_cast<unsigned char>(*p)));
        if (t.compare(0, n.size(), n) == 0) { int more = 0; if (t.size() > n.size() + 1 && t.size() < n.size() + 4 && t[n.size()] == '+') more = std::atoi(t.c_str() + n.size() + 1); v = std::clamp(i * 18 + more, 0, 127); return true; }
    }
    if (id == "cc_52") { if (t == "off") { v = 0; return true; } if (t.compare(0, 3, "lfo") == 0) { v = 0; for (char ch : t) if (ch >= '1' && ch <= '3') v |= 1 << (ch - '1'); return true; } }
    if (id == "nr_182" && t == "off") { v = 127; return true; }
    char* end = nullptr; const double d = std::strtod(t.c_str(), &end); if (end == t.c_str() || *end != 0 || ! std::isfinite(d) || std::abs(d) > 100000) return false; const int n = int(std::lround(d));
    if (id == "cc_14" || id == "cc_30") v = tuneValue(n); else if (id == "cc_15" || id == "cc_31") v = fineValue(n); else if (id == "cc_53") v = std::clamp(int(std::lround(n * 1.27)), 1, 127);
    else if (id == "cc_75") v = std::clamp((n + 24) * 2, 0, 120); else if (id == "cc_119") v = std::clamp(int(std::lround(n * 0.635)), 0, 127); else if (bipolar(id)) v = std::clamp(n + 63, 0, 127); else v = n;
    return true;
}

// Where the controls live in the 128 bytes of a patch. Bytes without a name (100 to 103) are kept as they came from the synth.
inline const std::array<const char*, kPatchBytes>& patchIds()
{
    static const std::array<const char*, kPatchBytes> a {
        "cc_5", "cc_9", "nr_195", "cc_14", "cc_15", "nr_151", "cc_16", "cc_17", "cc_18", "cc_19", "cc_20", "cc_13", "cc_22", "cc_23", "cc_24", "cc_25",
        "cc_26", "cc_27", "cc_28", "cc_29", "cc_30", "cc_31", "cc_32", "cc_33", "cc_34", "cc_35", "cc_36", "cc_37", "cc_51", "cc_39", "cc_40", "cc_43",
        "cc_44", "cc_45", "cc_46", "cc_47", "cc_48", "cc_49", "cc_50", "cc_52", "cc_54", "cc_55", "cc_56", "cc_57", "cc_58", "cc_59", "cc_60", "cc_61",
        "cc_78", "cc_62", "cc_63", "cc_42", "cc_80", "cc_81", "cc_82", "cc_73", "nr_189", "cc_119", "cc_41", "nr_128", "nr_129", "nr_130", "nr_131", "nr_132",
        "nr_133", "nr_134", "nr_135", "nr_136", "nr_137", "nr_138", "nr_139", "nr_140", "nr_141", "nr_142", "nr_143", "nr_144", "nr_145", "nr_146", "nr_147", "nr_148",
        "nr_155", "nr_156", "nr_158", "nr_157", "nr_159", "nr_160", "nr_161", "nr_162", "nr_163", "nr_164", "nr_165", "nr_166", "cc_53", "nr_153", "nr_152", "nr_182",
        "cc_3", "cc_21", "nr_196", "nr_197", nullptr, nullptr, nullptr, nullptr, "cc_100", "cc_108", "cc_88", "cc_101", "cc_109", "cc_89", "cc_102", "cc_110",
        "cc_90", "cc_103", "cc_111", "cc_91", "cc_104", "cc_112", "cc_92", "cc_105", "cc_113", "cc_93", "cc_106", "cc_114", "cc_94", "cc_107", "cc_115", "cc_95" };
    return a;
}
}
