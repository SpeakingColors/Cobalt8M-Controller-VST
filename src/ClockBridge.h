// ClockBridge: brings the synth's sound from the audio interface's clock to the DAW's clock. Pure C++ (from our MX400 Controller).
#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <vector>

namespace cobalt
{
constexpr double kPiD = 3.14159265358979323846;
// Moves sound from one clock to another (the DAW's and the audio interface's may differ). One writer, one reader, no locks.
// A 32 tap windowed sinc reads the ring; the reading speed follows the fill level very slowly, so drift never clicks.
template <int Chans> class ClockBridge
{
public:
    static constexpr int kRing = 1 << 16, kTaps = 32, kPhases = 256;
    void prepare(double sourceRate, double targetRate, int sourceBlock, int targetBlock)
    {
        ratio = sourceRate / targetRate; const double cut = std::min(1.0, targetRate / sourceRate) * 0.96;
        for (auto& r : ring) r.assign(size_t(kRing), 0.0f);
        table.assign(size_t((kPhases + 1) * kTaps), 0.0f);
        for (int p = 0; p <= kPhases; ++p)
        {
            double total = 0; float* t = &table[size_t(p * kTaps)];
            for (int k = 0; k < kTaps; ++k)
            {
                const double x = double(k - kTaps / 2 + 1) - double(p) / kPhases, w = x / (kTaps / 2), win = std::abs(w) >= 1.0 ? 0.0 : 0.42 + 0.5 * std::cos(kPiD * w) + 0.08 * std::cos(2 * kPiD * w);
                const double s = std::abs(x) < 1e-9 ? cut : std::sin(kPiD * x * cut) / (kPiD * x); t[k] = float(s * win); total += t[k];
            }
            for (int k = 0; k < kTaps; ++k) t[k] = float(t[k] / total);
        }
        target = double(std::max(sourceBlock, int(std::ceil(targetBlock * ratio)))) + sourceBlock * 1.6 + kTaps + 32; rate = sourceRate;
        written.store(0); pos = sum = time = trim = 0; counted = 0; running = settled = false; smooth = target; gain = 0; underruns = 0;
    }
    void write(const float* const* in, int n)
    {
        const uint64_t w = written.load(std::memory_order_relaxed);
        for (int c = 0; c < Chans; ++c) for (int i = 0; i < n; ++i) ring[size_t(c)][size_t((w + uint64_t(i)) & (kRing - 1))] = in[c] ? in[c][i] : 0.0f;
        written.store(w + uint64_t(n), std::memory_order_release);
    }
    void read(float* const* out, int n)
    {
        for (int c = 0; c < Chans; ++c) std::fill(out[c], out[c] + n, 0.0f);
        if (table.empty()) return;
        const double w = double(written.load(std::memory_order_acquire)), fill = w - pos;
        if (! running)
        {   // first listen to how full the ring is on average, silently, then jump once to the right place: the delay is the same every time
            if (settled) { if (fill < target) return; pos = w - target; smooth = target; running = true; gain = 0; return; }      // after a dropout: go on at once, the servo does the rest
            if (w < target * 2) return;
            if (counted == 0) pos = w - target;
            sum += w - pos; ++counted; time += n * ratio / rate; pos += n * ratio;
            if (time < 0.8) return;
            pos += sum / counted - target; smooth = target; running = true; gain = 0; sum = time = 0; counted = 0; settled = true; return;
        }
        if (fill > kRing / 2) { running = false; pos = w; trim = 0; ++underruns; return; }                       // one side stood still for a while: start again
        smooth += (fill - smooth) * std::min(1.0, n * ratio / rate / 0.8);
        const double e = (smooth - target) / rate; trim = std::clamp(trim + e / 36.0 * n * ratio / rate, -0.003, 0.003);     // learns the difference between the two clocks
        const double step = ratio * (1.0 + std::clamp(e / 3.0 + trim, -0.004, 0.004)); const float fade = float(1.0 / (0.01 * rate / ratio));
        for (int i = 0; i < n; ++i)
        {
            const int64_t at = int64_t(pos);
            if (double(at) + kTaps / 2 + 1 >= w) { running = false; pos = w; ++underruns; break; }                // nothing left: wait until there is enough again
            const double fr = (pos - double(at)) * kPhases; const int p = int(fr); const float mix = float(fr - p); const float *a = &table[size_t(p * kTaps)], *b = a + kTaps;
            gain = std::min(1.0f, gain + fade);
            for (int c = 0; c < Chans; ++c) { float s = 0; for (int k = 0; k < kTaps; ++k) s += (a[k] + (b[k] - a[k]) * mix) * ring[size_t(c)][size_t((at + k - kTaps / 2 + 1) & (kRing - 1))]; out[c][i] = s * gain; }
            pos += step;
        }
    }
    std::atomic<int> underruns { 0 };
private:
    std::array<std::vector<float>, size_t(Chans)> ring; std::vector<float> table; std::atomic<uint64_t> written { 0 }; double ratio = 1, pos = 0, target = 0, smooth = 0, rate = 48000, sum = 0, time = 0, trim = 0; int counted = 0; bool running = false, settled = false; float gain = 0;
};
}
