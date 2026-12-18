#pragma once
#include <juce_dsp/juce_dsp.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <memory>
#include <vector>

namespace velvet::dsp
{
static_assert (std::atomic<float>::is_always_lock_free && std::atomic<bool>::is_always_lock_free);
enum class CharacterMode { Smooth, Warm, Rich };
enum class MeterMode { Input, Output, Delta };
struct Parameters
{
    bool bypass = false, pad20dB = false, phaseInvert = false, loZImpedance = false;
    float preampGainDb = 20.0f;
    int hpfIndex = 0;
    float airDb = 0, bodyDb = 0;
    bool presenceOn = false;
    float velvetDrive = 0.38f;
    bool autoGain = true;
    CharacterMode character = CharacterMode::Warm;
    float mix = 1, outputTrimDb = 0;
    int oversampling = 2;
};

namespace detail
{
constexpr auto pi = juce::MathConstants<double>::pi;
inline float gain (float db) noexcept { return std::pow (10.0f, db * 0.05f); }
inline float interpolate (float a, float b, float t) noexcept
{
    if (t <= 0) return a;
    if (t >= 1) return b;
    return a + t * (b - a);
}
inline float preamp (float x) noexcept
{
    constexpr float bias = 0.04f;
    const float offset = std::tanh (bias);
    return (std::tanh (0.65f * x + bias) - offset) / (0.65f * (1.0f - offset * offset));
}

// Fixed-storage transposed direct form II. All designs are built during prepare.
struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void set (std::array<double, 6> c) noexcept
    {
        b0 = c[0] / c[3]; b1 = c[1] / c[3]; b2 = c[2] / c[3];
        a1 = c[4] / c[3]; a2 = c[5] / c[3];
    }
    void set (std::array<double, 4> c) noexcept { set ({ c[0], c[1], 0, c[2], c[3], 0 }); }
    void reset() noexcept { z1 = z2 = 0; }
    float tick (float x) noexcept
    {
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return static_cast<float> (y);
    }
};
struct DC
{
    double pole = 0, lastIn = 0, lastOut = 0;
    void prepare (double rate) noexcept { pole = std::exp (-2.0 * pi * 15.0 / rate); }
    void reset() noexcept { lastIn = lastOut = 0; }
    float tick (float x) noexcept
    {
        lastOut = (1.0 + pole) * 0.5 * (x - lastIn) + pole * lastOut;
        lastIn = x;
        return static_cast<float> (lastOut);
    }
};

// Ramps advance once per host sample, independent of channel count, mode and rate switch.
enum Field : size_t
{
    input, comp, sign, lowZ, body, airUp, airDown, presence, drive, automatic,
    mix, trim, active, smooth, warm, rich, hpf0, hpf1, hpf2, hpf3, hpf4, hpf5, count
};
using Frame = std::array<float, count>;
struct Controls
{
    std::array<juce::SmoothedValue<float>, count> ramps;
    std::array<float, 61> gainTable {}, trimTable {};
    void prepare (double rate)
    {
        for (size_t k = 0; k < count; ++k)
            ramps[k].reset (rate, k == active ? 0.010 : 0.020);

        // Static trim from the AC RMS of one reference cycle. Preserve attenuation below +20.
        for (size_t k = 0; k < trimTable.size(); ++k)
        {
            const float g = gain (static_cast<float> (k) - 10.0f);
            gainTable[k] = g;
            double sum = 0, energy = 0;
            constexpr int n = 256;
            for (int i = 0; i < n; ++i)
            {
                const auto v = preamp (g * 0.17803894f * static_cast<float> (std::sin (2 * pi * i / n)));
                sum += v; energy += v * v;
            }
            const double rms = std::sqrt (energy / n - (sum / n) * (sum / n));
            trimTable[k] = k <= 10 ? 1.0f : static_cast<float> (0.12589254 / rms);
        }
    }

    void update (const Parameters& p, bool snap) noexcept
    {
        Frame f {};
        // Ramp the dial in dB. Drive and inverse trim follow the same point on the curve.
        f[input] = 5.0f * static_cast<float> (std::clamp (juce::roundToInt ((p.preampGainDb - 10) / 5), 0, 12));
        f[comp] = gain ((p.loZImpedance ? 1.5f : 0.0f) - (p.pad20dB ? 20.0f : 0.0f));
        f[sign] = p.phaseInvert ? -1.0f : 1.0f;
        f[lowZ] = p.loZImpedance ? 1.0f : 0.0f;
        f[body] = gain (p.bodyDb) - 1.0f;
        f[airUp] = std::max (0.0f, gain (p.airDb) - 1.0f) / (gain (6) - 1.0f);
        f[airDown] = std::max (0.0f, 1.0f - gain (p.airDb)) / (1.0f - gain (-6));
        f[presence] = p.presenceOn ? 1.0f : 0.0f;
        f[drive] = std::clamp (p.velvetDrive, 0.0f, 1.0f);
        f[automatic] = p.autoGain ? 1.0f : 0.0f;
        f[mix] = std::clamp (p.mix, 0.0f, 1.0f);
        f[trim] = gain (p.outputTrimDb);
        f[active] = p.bypass ? 0.0f : 1.0f;
        f[smooth + static_cast<size_t> (std::clamp (static_cast<int> (p.character), 0, 2))] = 1;
        f[hpf0 + static_cast<size_t> (std::clamp (p.hpfIndex, 0, 5))] = 1;
        for (size_t i = 0; i < count; ++i)
            if (snap) ramps[i].setCurrentAndTargetValue (f[i]);
            else      ramps[i].setTargetValue (f[i]);
    }
    void next (Frame& f) noexcept
    {
        for (size_t i = 0; i < count; ++i) f[i] = ramps[i].getNextValue();
        const auto pos = std::clamp (f[input], 0.0f, 60.0f);
        const size_t k = std::min (static_cast<size_t> (pos), gainTable.size() - 2);
        const auto t = pos - static_cast<float> (k);
        f[input] = interpolate (gainTable[k], gainTable[k + 1], t) * f[comp];
        f[comp] = interpolate (trimTable[k], trimTable[k + 1], t);
    }
};

struct Channel
{
    Biquad silkAir, silkLows, chest, softTop, focus, tighten;
    Biquad load, bodyBand, presenceBell, bright, dark, emphasis, deemphasis;
    std::array<Biquad, 5> hpA, hpB;
    DC inputDc, driveDc;
    float flux = 0, slew = 0, fluxAlpha = 0, slewAlpha = 0;
    void prepare (double rate)
    {
        using C = juce::dsp::IIR::ArrayCoefficients<double>;
        const auto fc = [rate] (double hz) { return std::min (hz, rate * 0.45); };
        silkAir.set (C::makeHighShelf (rate, fc (7200), 0.707, gain (3.4f)));
        silkLows.set (C::makePeakFilter (rate, fc (125), 0.85, gain (0.9f)));
        chest.set (C::makePeakFilter (rate, fc (245), 0.94, gain (2.5f)));
        softTop.set (C::makeHighShelf (rate, fc (6500), 0.707, gain (-1.15f)));
        focus.set (C::makePeakFilter (rate, fc (2350), 0.80, gain (2.6f)));
        tighten.set (C::makeLowShelf (rate, fc (210), 0.707, gain (-2.0f)));
        load.set (C::makeHighShelf (rate, fc (8500), 0.65, gain (-1.8f)));
        constexpr std::array<double, 5> cutoffs { 50, 80, 120, 160, 240 };
        for (size_t i = 0; i < cutoffs.size(); ++i)
        {
            hpA[i].set (C::makeHighPass (rate, fc (cutoffs[i]), 0.88));
            hpB[i].set (C::makeFirstOrderHighPass (rate, fc (cutoffs[i])));
        }
        bodyBand.set (C::makeBandPass (rate, fc (220), 0.75));
        presenceBell.set (C::makePeakFilter (rate, fc (3200), 0.90, gain (2.5f)));
        bright.set (C::makeHighShelf (rate, fc (12000), 0.707, gain (6)));
        dark.set (C::makeHighShelf (rate, fc (12000), 0.707, gain (-6)));
        emphasis.set (C::makeHighShelf (rate, fc (2200), 0.707, gain (3.5f)));
        deemphasis.set (C::makeHighShelf (rate, fc (2200), 0.707, gain (-3.5f)));
        inputDc.prepare (rate); driveDc.prepare (rate);
        fluxAlpha = static_cast<float> (1 - std::exp (-2 * pi * 180 / rate));
        slewAlpha = static_cast<float> (1 - std::exp (-2 * pi * 14000 / rate));
        reset();
    }
    void reset() noexcept
    {
        for (auto* b : { &silkAir, &silkLows, &chest, &softTop, &focus, &tighten, &load, &bodyBand, &presenceBell, &bright, &dark, &emphasis, &deemphasis })
            b->reset();
        for (auto& b : hpA) b.reset();
        for (auto& b : hpB) b.reset();
        inputDc.reset(); driveDc.reset(); flux = slew = 0;
    }
    float tone (float x, const Frame& f) noexcept
    {
        x = interpolate (x, load.tick (x), f[lowZ]);
        x = inputDc.tick (preamp (x * f[input] * f[sign])) * f[comp];
        float y = x * f[hpf0];
        for (size_t k = 0; k < hpA.size(); ++k)
            y += hpB[k].tick (hpA[k].tick (x)) * f[hpf1 + k];
        y += f[body] * bodyBand.tick (y);
        y = interpolate (y, presenceBell.tick (y), f[presence]);
        return y + f[airUp] * (bright.tick (y) - y) + f[airDown] * (dark.tick (y) - y);
    }

    // All three memories keep tracking the signal during character changes.
    float colour (float x, const Frame& f) noexcept
    {
        const float d = f[drive], g = 1 + 7.5f * d * d, v = x * g;
        const float bias = 0.12f * (0.3f + d);
        const float soft = std::tanh (v + bias) - std::tanh (bias);
        slew += slewAlpha * (soft - slew);
        flux += fluxAlpha * (v - flux);
        const float core = 0.63661977f * std::atan (1.15f * v) + 0.28f * d * std::tanh (1.45f * flux);
        const float a = 1 + d * 3.2f, b = 1 + d * 2.8f;
        const float first = std::tanh (a * emphasis.tick (x) + 0.08f) - std::tanh (0.08f);
        const float second = b * first;
        const float dense = deemphasis.tick (second / std::sqrt (1 + second * second));

        // Static loudness approximations near -18 dBFS RMS. There is no gain servo.
        const float ag = f[automatic];
        const float gs = interpolate (1, std::sqrt (1 + 0.016f * g * g) / g, ag);
        const float gw = interpolate (1, std::sqrt (1 + 0.018f * g * g) / (0.732f * g), ag);
        const float gr = interpolate (1, std::sqrt (1 + 0.019f * a * a * b * b) / (a * b), ag);
        // Voice the driven signal only. Keep the dry feed and automation IDs intact.
        const float weight = 0.56f + 0.44f * d;
        const float sheen = interpolate (slew, silkAir.tick (silkLows.tick (slew)), weight);
        const float mass = interpolate (core, softTop.tick (chest.tick (core)), weight);
        const float bite = interpolate (dense, focus.tick (tighten.tick (dense)), weight);
        // Fixed compensation curves derived from the six-tone reference in Tests/VoiceProbe.cpp.
        // Linear gain polynomials avoid per-sample logarithms and envelope pumping.
        const float smoothTrim = interpolate (1, 0.947f + 0.115f * d, ag);
        const float warmTrim = interpolate (1, 0.906f - 0.158f * d - 0.029f * d * d, ag);
        const float richTrim = interpolate (1, 1.063f + 0.68f * d - 0.53f * d * d, ag);
        const float wet = driveDc.tick (f[smooth] * gs * smoothTrim * sheen
                                      + f[warm] * gw * warmTrim * mass
                                      + f[rich] * gr * richTrim * bite);
        const float fade = std::min (1.0f, d * 10.0f);
        return interpolate (x, wet, fade * fade * (3.0f - 2.0f * fade));
    }
};

// Ring memory is sized once. A zero-delay line is an exact copy.
struct Delay
{
    std::vector<float> ring;
    size_t pos = 0;
    void prepare (int samples) { ring.assign (static_cast<size_t> (samples), 0.0f); pos = 0; }
    void reset() noexcept { std::fill (ring.begin(), ring.end(), 0.0f); pos = 0; }
    float tick (float x) noexcept
    {
        if (ring.empty()) return x;
        const auto y = ring[pos];
        ring[pos] = x;
        if (++pos == ring.size()) pos = 0;
        return y;
    }
};

class Lane
{
    using OS = juce::dsp::Oversampling<float>;
    std::unique_ptr<OS> oversampler;
    std::array<Channel, 2> channels;
    std::array<Delay, 2> align;
    size_t factor = 1;
    int channelCount = 1;
public:
    juce::AudioBuffer<float> buffer;
    std::vector<float> deltaPower;

    int prepare (int index, double rate, int blockSize, int nCh)
    {
        channelCount = nCh;
        factor = static_cast<size_t> (1 << index);
        buffer.setSize (nCh, blockSize);
        deltaPower.resize (static_cast<size_t> (blockSize));
        for (auto& ch : channels) ch.prepare (rate * static_cast<double> (factor));
        if (index == 0) return 0;
        oversampler = std::make_unique<OS> (static_cast<size_t> (nCh), static_cast<size_t> (index),
                                           OS::filterHalfBandPolyphaseIIR, true, true);
        oversampler->initProcessing (static_cast<size_t> (blockSize));
        return juce::roundToInt (oversampler->getLatencyInSamples());
    }
    void pad (int samples)
    {
        for (auto& line : align) line.prepare (samples);
    }
    void reset() noexcept
    {
        if (oversampler) oversampler->reset();
        for (auto& ch : channels) ch.reset();
        for (auto& delay : align) delay.reset();
    }
    void render (const juce::AudioBuffer<float>& raw, const Frame* frames, int n) noexcept
    {
        for (int c = 0; c < channelCount; ++c) buffer.copyFrom (c, 0, raw, c, 0, n);
        auto base = juce::dsp::AudioBlock<float> (buffer).getSubBlock (0, static_cast<size_t> (n));
        auto high = oversampler ? oversampler->processSamplesUp (base) : base;
        std::fill_n (deltaPower.data(), n, 0.0f);
        const auto inv = 1.0f / static_cast<float> (factor * high.getNumChannels());
        for (size_t c = 0; c < high.getNumChannels(); ++c)
        {
            auto* audio = high.getChannelPointer (c);
            auto& state = channels[c];
            for (size_t i = 0; i < high.getNumSamples(); ++i)
            {
                const auto s = i / factor;
                const auto& f = frames[s];
                const auto dry = state.tone (audio[i], f);
                const auto wet = state.colour (dry, f);
                const auto delta = wet - dry;
                deltaPower[s] += inv * delta * delta;
                // Both feeds encounter the identical up/down filters, even at 50% mix.
                audio[i] = interpolate (dry, wet, f[mix]);
            }
        }
        if (oversampler) oversampler->processSamplesDown (base);
        for (size_t c = 0; c < base.getNumChannels(); ++c)
        {
            auto* samples = base.getChannelPointer (c);
            for (int i = 0; i < n; ++i) samples[i] = align[c].tick (samples[i]);
        }
    }
};
} // namespace detail

class VelvetEngine
{
public:
    // Some hosts query latency immediately after construction, before the first prepare.
    static int initialLatency()
    {
        static const int result = []
        {
            using OS = juce::dsp::Oversampling<float>;
            int maximum = 0;
            for (size_t stage : { 1u, 2u })
            {
                OS filter (1, stage, OS::filterHalfBandPolyphaseIIR, true, true);
                filter.initProcessing (16);
                maximum = std::max (maximum, juce::roundToInt (filter.getLatencyInSamples()));
            }
            return maximum;
        }();
        return result;
    }
    void prepare (const juce::dsp::ProcessSpec& spec, const Parameters& p)
    {
        const double rate = spec.sampleRate > 0 ? spec.sampleRate : 44100.0;
        channelCount = std::clamp (static_cast<int> (spec.numChannels), 1, 2);
        capacity = std::clamp (static_cast<int> (spec.maximumBlockSize), 16, 8192);
        raw.setSize (channelCount, capacity);
        frames.resize (static_cast<size_t> (capacity));
        controls.prepare (rate);
        std::array<int, 3> native {};
        for (size_t k = 0; k < lanes.size(); ++k)
            native[k] = lanes[k].prepare (static_cast<int> (k), rate, capacity, channelCount);
        latency = *std::max_element (native.begin(), native.end());
        for (size_t k = 0; k < lanes.size(); ++k) lanes[k].pad (latency - native[k]);
        for (auto& line : rawDelay) line.prepare (latency);
        warmSamples = latency + juce::roundToInt (rate * 0.010);
        fadeSamples = std::max (1, juce::roundToInt (rate * 0.020));
        meterAlpha = 1 - std::exp (-1.0 / (rate * 0.300));
        reset (p);
    }

    int getLatencySamples() const noexcept { return latency; }
    void reset (const Parameters& p) noexcept
    {
        for (auto& lane : lanes) lane.reset();
        for (auto& line : rawDelay) line.reset();
        controls.update (p, true);
        current = target = static_cast<size_t> (std::clamp (p.oversampling, 0, 2));
        position = 0;
        power.fill (0);
        for (auto& v : meter) v.store (-90.0f, std::memory_order_relaxed);
        clipped.store (false, std::memory_order_relaxed);
    }

    void process (juce::AudioBuffer<float>& audio, const Parameters& p) noexcept
    {
        juce::ScopedNoDenormals noDenormals;
        if (capacity == 0 || audio.getNumChannels() == 0 || audio.getNumSamples() == 0) return;
        const int nCh = std::min (channelCount, audio.getNumChannels());
        controls.update (p, false);
        int offset = 0;
        while (offset < audio.getNumSamples())
        {
            const auto requested = static_cast<size_t> (std::clamp (p.oversampling, 0, 2));
            if (target == current && requested != current)
            {
                target = requested;
                lanes[target].reset();
                position = -warmSamples;
            }
            // Finish one transition before servicing the latest automated request.
            int n = std::min (capacity, audio.getNumSamples() - offset);
            if (target != current) n = std::min (n, fadeSamples - position);
            for (int ch = 0; ch < channelCount; ++ch)
            {
                auto* dst = raw.getWritePointer (ch);
                if (ch >= nCh) { std::fill_n (dst, n, 0.0f); continue; }
                const auto* src = audio.getReadPointer (ch, offset);
                for (int i = 0; i < n; ++i) dst[i] = std::isfinite (src[i]) ? src[i] : 0.0f;
            }
            for (int i = 0; i < n; ++i) controls.next (frames[static_cast<size_t> (i)]);
            lanes[current].render (raw, frames.data(), n);
            if (current != target) lanes[target].render (raw, frames.data(), n);
            finish (audio, offset, n, nCh);
            if (target != current && position >= fadeSamples) current = target;
            offset += n;
        }
        for (size_t j = 0; j < power.size(); ++j)
        {
            const float db = static_cast<float> (10 * std::log10 (std::max (1e-12, power[j]))) + 18;
            meter[j].store (db, std::memory_order_relaxed);
        }
    }
    float getMeterValueVu (MeterMode m) const noexcept
    {
        return meter[static_cast<size_t> (m)].load (std::memory_order_relaxed);
    }
    bool consumeClipFlag() noexcept { return clipped.exchange (false, std::memory_order_relaxed); }

private:
    void finish (juce::AudioBuffer<float>& audio, int offset, int n, int nCh) noexcept
    {
        using namespace detail;
        auto& a = lanes[current];
        auto& b = lanes[target];
        bool hit = false;
        for (int i = 0; i < n; ++i)
        {
            const auto index = static_cast<size_t> (i);
            const auto& f = frames[index];
            float t = 0;
            if (current != target && ++position > 0)
            {
                t = static_cast<float> (position) / static_cast<float> (fadeSamples);
                t = t * t * (3 - 2 * t);
            }
            double in = 0, out = 0;
            for (int ch = 0; ch < nCh; ++ch)
            {
                const auto x = raw.getSample (ch, i);
                const auto dry = rawDelay[static_cast<size_t> (ch)].tick (x);
                const auto coloured = interpolate (a.buffer.getSample (ch, i), b.buffer.getSample (ch, i), t);
                const auto y = interpolate (dry, coloured * f[trim], f[active]);
                audio.setSample (ch, offset + i, y);
                in += static_cast<double> (x) * x;
                out += static_cast<double> (y) * y;
                hit |= std::abs (y) >= 1.0f;
            }
            const auto delta = interpolate (a.deltaPower[index], b.deltaPower[index], t);
            power[0] += meterAlpha * (in / nCh - power[0]);
            power[1] += meterAlpha * (out / nCh - power[1]);
            power[2] += meterAlpha * (delta - power[2]);
        }
        if (hit) clipped.store (true, std::memory_order_relaxed);
    }
    int capacity = 0, latency = 0, channelCount = 0, position = 0, warmSamples = 0, fadeSamples = 1;
    size_t current = 0, target = 0;
    std::array<detail::Lane, 3> lanes;
    std::array<detail::Delay, 2> rawDelay;
    detail::Controls controls;
    std::vector<detail::Frame> frames;
    juce::AudioBuffer<float> raw;
    double meterAlpha = 0;
    std::array<double, 3> power {};
    std::array<std::atomic<float>, 3> meter { -90.0f, -90.0f, -90.0f };
    std::atomic<bool> clipped { false };
};
} // namespace velvet::dsp
