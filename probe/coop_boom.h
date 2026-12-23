#pragma once
// What P2's gun is missing. The game plays the shots of anybody but P1 as something heard from the outside: in a clip
// with both, P2's pistol had about 10 dB less low end than P1's, was gone twice as fast and sat to one side. This makes
// the missing part, to go under the game's own shot: a thump, some body and a tail. Only the sound itself, no engine
// calls and nothing of Windows; coop_split_boom.inl plays it.

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "coop_feel.h"

namespace coop_boom {

inline constexpr int kRate = 48000;
inline constexpr char setting[] = "p2_gun_punch";
inline constexpr std::array<const char*, 4> keys{"off", "soft", "medium", "strong"}, labels{"Off", "Soft", "Medium", "Strong"};
inline constexpr std::array<float, 4> loudness{0.0f, 0.40f, 0.70f, 1.05f};

struct Voice {
    float from, to;       // The thump falls from one pitch to the other, in Hz.
    float thump, thumpS;  // How loud, and how many seconds until it is a third.
    float body, bodyS, bodyHz;
    float crack, crackS;
    float tail, tailS;
    float length;         // Seconds.
};
constexpr Voice voice(coop_feel::Gun gun) {
    using coop_feel::Gun;
    switch (gun) {
        case Gun::Pistol:  return {165, 52, 0.24f, 0.060f, 0.38f, 0.060f, 760, 0.17f, 0.014f, 0.210f, 0.17f, 0.65f};
        case Gun::Smg:     return {150, 58, 0.19f, 0.036f, 0.29f, 0.040f, 800, 0.13f, 0.010f, 0.095f, 0.11f, 0.38f};
        case Gun::Shotgun: return {130, 38, 0.42f, 0.105f, 0.52f, 0.090f, 520, 0.18f, 0.018f, 0.300f, 0.27f, 0.95f};
        case Gun::Sniper:  return {140, 40, 0.40f, 0.095f, 0.50f, 0.075f, 620, 0.22f, 0.016f, 0.320f, 0.34f, 1.15f};
        case Gun::Heavy:   return {135, 46, 0.26f, 0.050f, 0.34f, 0.048f, 620, 0.14f, 0.011f, 0.130f, 0.14f, 0.45f};
        default:           return {150, 48, 0.24f, 0.048f, 0.35f, 0.048f, 720, 0.16f, 0.012f, 0.140f, 0.15f, 0.50f};
    }
}

// One shot, from -1 to 1. `take` changes the noise a little, so that two in a row are never the same.
// `whole`: with the crack that the game plays itself when P1 is near.
inline std::vector<float> make(coop_feel::Gun gun, unsigned take, bool whole = false) {
    auto v = voice(gun);
    if (whole) v.crack *= 3.2f, v.crackS *= 2.4f, v.body *= 1.35f, v.tail *= 1.5f;
    std::vector<float> out(static_cast<std::size_t>(v.length * kRate));
    std::uint32_t seed = 0x9E3779B9u * (take + 1) ^ (static_cast<std::uint32_t>(gun) * 7919u + 17u);
    const auto noise = [&] {
        seed ^= seed << 13, seed ^= seed >> 17, seed ^= seed << 5;
        return static_cast<float>(seed) / 2147483648.0f - 1.0f;
    };
    const float detune = 1.0f + 0.04f * (static_cast<float>(take % 5) - 2.0f) * 0.5f;
    float phase = 0.0f, low1 = 0.0f, low2 = 0.0f, floor1 = 0.0f, slow1 = 0.0f, slow2 = 0.0f, last = 0.0f;
    const auto pole = [](float hz) { return 1.0f - std::exp(-6.2831853f * hz / static_cast<float>(kRate)); };
    const float body = pole(v.bodyHz), under = pole(130.0f), away = pole(260.0f);
    for (std::size_t i = 0; i < out.size(); ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kRate), white = noise();
        phase += 6.2831853f * detune * (v.to + (v.from - v.to) * std::exp(-t / 0.030f)) / static_cast<float>(kRate);
        low1 += (white - low1) * body, low2 += (low1 - low2) * body;
        floor1 += (low2 - floor1) * under;
        slow1 += (white - slow1) * away, slow2 += (slow1 - slow2) * away;
        const float bite = white - last;
        last = white;
        const float thump = std::sin(phase) * v.thump * std::exp(-t / v.thumpS);
        const float middle = (low2 - floor1) * 5.0f * v.body * std::exp(-t / v.bodyS);
        const float crack = bite * v.crack * std::exp(-t / v.crackS);
        const float tail = slow2 * 9.0f * v.tail * std::exp(-t / v.tailS) * std::min(t / 0.012f, 1.0f);
        const float in = std::min(static_cast<float>(i) / 24.0f, 1.0f), end = std::min(static_cast<float>(out.size() - i) / 960.0f, 1.0f);
        out[i] = std::tanh((thump + middle + crack + tail) * 1.15f) * in * end;
    }
    return out;
}

// Mixes what is playing. `add` comes from the game's thread and `mix` from the sound's: one writer, one reader.
class Mixer {
public:
    static constexpr std::size_t kVoices = 12;
    // Every sound there is, made beforehand.
    void prepare() {
        for (std::size_t g = 0; g < shots_.size(); ++g)
            for (unsigned take = 0; take < kTakes; ++take) {
                shots_[g][take] = make(static_cast<coop_feel::Gun>(g), take);
                whole_[g][take] = make(static_cast<coop_feel::Gun>(g), take + kTakes, true);
            }
        ready_ = true;
    }
    bool ready() const { return ready_.load(); }
    // `pan` from -1, left, to 1, right.
    void add(coop_feel::Gun gun, float loud, float pan, bool whole = false) {
        if (!ready_.load() || !(loud > 0.0f)) return;
        const auto write = written_.load(std::memory_order_relaxed);
        if (write - read_.load(std::memory_order_acquire) >= queue_.size()) return;
        queue_[write % queue_.size()] = {&(whole ? whole_ : shots_)[static_cast<std::size_t>(gun)][take_++ % kTakes], 0, std::min(loud, 2.0f), std::clamp(pan, -1.0f, 1.0f)};
        written_.store(write + 1, std::memory_order_release);
    }
    // Adds to `out`, `channels` numbers for every moment. True while something still sounds.
    bool mix(float* out, std::size_t frames, int channels) {
        for (auto read = read_.load(std::memory_order_relaxed); read != written_.load(std::memory_order_acquire); read_.store(++read, std::memory_order_release)) {
            // The oldest makes room.
            auto* slot = &playing_[0];
            for (auto& p : playing_) {
                if (!p.sound) {
                    slot = &p;
                    break;
                }
                if (p.at > slot->at) slot = &p;
            }
            *slot = queue_[read % queue_.size()];
        }
        bool any = false;
        for (auto& p : playing_) {
            if (!p.sound) continue;
            const std::size_t left = p.sound->size() - p.at, now = std::min(left, frames);
            const float l = p.loud * std::min(1.0f, 1.0f - p.pan), r = p.loud * std::min(1.0f, 1.0f + p.pan);
            for (std::size_t i = 0; i < now; ++i) {
                const float s = (*p.sound)[p.at + i];
                if (channels == 1) out[i] += s * p.loud;
                else out[i * static_cast<std::size_t>(channels)] += s * l, out[i * static_cast<std::size_t>(channels) + 1] += s * r;
            }
            p.at += now;
            if (p.at >= p.sound->size()) p = {};
            else any = true;
        }
        return any;
    }

private:
    static constexpr unsigned kTakes = 4;
    struct Playing {
        const std::vector<float>* sound = nullptr;
        std::size_t at = 0;
        float loud = 0.0f, pan = 0.0f;
    };
    std::array<std::array<std::vector<float>, kTakes>, 6> shots_{}, whole_{};
    std::array<Playing, kVoices> playing_{};
    std::array<Playing, 16> queue_{};
    std::atomic<std::size_t> written_{0}, read_{0};
    std::atomic<bool> ready_{false};
    unsigned take_ = 0;
};

// How loud at this distance from whoever listens, who is always P1. P2 hears his own gun as if he stood there.
inline float at_distance(float metres) { return std::isfinite(metres) ? std::clamp(1.0f - (metres - 25.0f) / 160.0f, 0.55f, 1.0f) : 1.0f; }

} // namespace coop_boom
