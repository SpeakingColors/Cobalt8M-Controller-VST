// SynthMenu: the Cobalt8's own menu settings (its MIDI, keyboard, screen and output options). They belong to the synth, not to a sound
// or a project. A setting is sent only when the user changes it, and shows as "not read" until the synth has told it. Pure C++.
#pragma once
#include <array>
#include <string>
#include <vector>

namespace cobalt
{
struct Setting
{
    std::string id, name; int card;                 // card: 0 MIDI, 1 playing and output, 2 screen and MPE, 3 DIN filters
    std::vector<int> cmd;                           // the command, and for some the part it is about; the value follows
    std::vector<std::string> list; int lo, hi, shown; std::string tip;      // no list: a number from lo to hi, shown with "shown" added
    bool flip = false;                              // the synth counts the other way round (1 = blocked)
    bool reported() const { return cmd.size() == 1; }                       // the synth tells it with the same command
    std::string text(int v) const { if (v < lo || v > hi) return "?"; return list.empty() ? std::to_string(v + shown) : list[size_t(v - lo)]; }
};
inline const std::vector<Setting>& synthMenu()
{
    static const std::vector<Setting> all = [] {
        const std::vector<std::string> onoff { "Off", "On" }; std::vector<Setting> v;
        auto sw = [&] (int card, const char* id, const char* n, std::vector<int> c, const char* tip) { v.push_back({ id, n, card, std::move(c), onoff, 0, 1, 0, tip }); };
        auto li = [&] (int card, const char* id, const char* n, int c, std::vector<std::string> l, const char* tip) { const int hi = int(l.size()) - 1; v.push_back({ id, n, card, { c }, std::move(l), 0, hi, 0, tip }); };
        auto nu = [&] (int card, const char* id, const char* n, int c, int lo, int hi, int shown, const char* tip) { v.push_back({ id, n, card, { c }, {}, lo, hi, shown, tip }); };
        nu(0, "channel", "MIDI channel", 0x0A, 0, 15, 1, "The channel the synth listens and sends on. This plugin follows it.");
        sw(0, "local", "MIDI Local", { 0x2F }, "Off: the synth's own controls and keys no longer play its sound directly.");
        sw(0, "din_thru", "DIN Thru", { 0x0F, 0 }, "Passes on what comes in at the MIDI sockets. The synth does not tell this one.");
        sw(0, "usb_thru", "USB Thru", { 0x0F, 1 }, "Passes on what comes in over USB. The synth does not tell this one.");
        li(0, "clock", "Clock Source", 0x23, { "Internal", "MIDI", "Sync", "Auto", "Master" }, "Where the tempo of the arpeggiator and sequencer comes from.");
        sw(0, "transport", "Transport", { 0x21 }, "Start and stop messages.");
        li(0, "arpseq", "Arp/Seq Out", 0x3B, { "Off", "Arp", "Seq", "Both" }, "Sends the notes of the arpeggiator and sequencer over MIDI.");
        sw(0, "bend_out", "Pitch bend out", { 0x2D }, "Sends pitch bend over MIDI."); sw(0, "mod_out", "Mod wheel out", { 0x36 }, "Sends the mod wheel over MIDI.");
        sw(0, "octave_in", "In Oct Offset", { 0x3F }, "Uses the octave setting for notes that come in over MIDI too."); sw(0, "poly", "Polychain Master", { 0x19 }, "This unit leads another one that is chained to it.");
        li(1, "velo", "Velo Curve", 0x2A, { "V. Light", "Light", "Normal", "Heavy", "V. Heavy", "Fixed" }, "How hard you need to play."); li(1, "aft", "AftT Curve", 0x2B, { "Light", "Normal", "Heavy" }, "How hard you need to press for aftertouch.");
        li(1, "expr", "Expr Type", 0x34, { "TRS 1", "TRS 2", "TRS 3", "RTS 1", "RTS 2", "RTS 3" }, "The wiring of your expression pedal. Try the next one if the pedal does nothing or works backwards.");
        nu(1, "tuning", "Global Tuning", 0x3C, 0, 127, 0, "The tuning of the whole synth, as the number it uses itself. The synth's own screen shows what it means."); sw(1, "metro", "Metronome", { 0x1A }, "The click while recording a sequence."); li(1, "preroll", "Pre Roll", 0x3A, { "Off", "1 Bar", "2 Bar" }, "The count before recording starts.");
        li(1, "phones", "Headphone Level", 0x48, { "Low", "Normal", "High" }, "Mind your ears: turn the volume down before you choose High."); li(1, "boost", "Gain Boost", 0x47, { "Off", "Normal", "Saturate" }, "Extra level on the outputs. It can be a lot louder: turn your speakers down first.");
        sw(1, "autoload", "Auto Load", { 0x49 }, "As in the synth's own menu."); nu(1, "led", "LED Brightness", 0x27, 0, 127, 0, "The lights on the synth."); nu(1, "lcd", "Screen Brightness", 0x26, 0, 9, 0, "The screen of the synth.");
        li(2, "page", "Page Switch", 0x28, { "Regular (All)", "Regular (Panel)", "Regular (MIDI)", "Smart (All)", "Smart (Panel)", "Smart (MIDI)", "Off" }, "When the synth's screen jumps to the control you move. With Panel, moving things here leaves its screen alone.");
        li(2, "saver", "Screensaver", 0x29, { "10 seconds", "30 seconds", "1 minute", "2 minutes", "5 minutes", "10 minutes", "15 minutes" }, "When the synth's screen goes to rest.");
        sw(2, "mpe", "MPE", { 0x25 }, "For keyboards that send every note on its own channel."); li(2, "mpe_ch", "MPE Master Channel", 0x38, { "1", "16" }, "The channel for what counts for all notes."); nu(2, "mpe_n", "MPE Channels", 0x46, 1, 15, 0, "How many channels the notes use."); nu(2, "mpe_bend", "MPE Pitch Bend", 0x37, 0, 96, 0, "Range in semitones.");
        const char* kinds[] { "Notes", "CC", "Prog", "AftT", "PitchB", "Trans", "Clock", "Sysex" };
        for (int d = 0; d < 2; ++d) for (int k = 0; k < 8; ++k) { Setting s { std::string(d ? "dout" : "din") + std::to_string(k), kinds[k], 3, { 0x0D, d, k }, onoff, 0, 1, 0, std::string("On: ") + kinds[k] + " pass" + (d ? " out of" : " into") + " the synth at the MIDI sockets. The synth does not tell this one, so it shows only what you chose here." }; s.flip = true; v.push_back(s); }
        return v;
    }();
    return all;
}
inline const Setting* findSetting(const std::string& id) { for (auto& s : synthMenu()) if (s.id == id) return &s; return nullptr; }
}
