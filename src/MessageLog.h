// MessageLog: the last messages between the plugin and the synth, for the report the user can make when something is odd. It stays in
// memory; a file is written only when the user asks for one. The audio thread never comes here.
#pragma once
#include <deque>
#include <juce_core/juce_core.h>

class MessageLog
{
public:
    void add(bool out, const juce::uint8* d, int n)
    {
        if (n < 1 || n > 65536) return; const juce::ScopedLock l(lock); lines.push_back({ juce::Time::getMillisecondCounter(), out, juce::MemoryBlock(d, size_t(n)) }); bytes += size_t(n);
        while (lines.size() > 2000 || bytes > 400000) { bytes -= lines.front().data.getSize(); lines.pop_front(); }
    }
    juce::uint32 now() const { return juce::Time::getMillisecondCounter(); }
    juce::String text() const
    {
        const juce::ScopedLock l(lock); juce::String s; if (lines.empty()) return "(nothing yet)\n"; const auto t0 = lines.front().at;
        for (auto& x : lines) s << juce::String(x.at - t0).paddedLeft(' ', 7) << (x.out ? "  to synth    " : "  from synth  ") << juce::String::toHexString(x.data.getData(), int(x.data.getSize()), 1) << "\n"; return s;
    }
private:
    struct Line { juce::uint32 at; bool out; juce::MemoryBlock data; };
    juce::CriticalSection lock; std::deque<Line> lines; size_t bytes = 0;
};
