#include "../check.hpp"

#include "audio/mixer.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <vector>

using namespace numen;
using namespace numen::audio;
using numen::testing::check;

int main() {
    constexpr int kRate = 48000;
    constexpr int kVoices = 64;
    constexpr int kBlock = 256;
    constexpr int kSeconds = 10;
    MixerSettings settings;
    settings.sampleRate = kRate;
    settings.maxVoices = kVoices;
    settings.blockSize = kBlock;
    Mixer mixer(settings);
    mixer.setReverb({1.4f, 2.0f, 0.4f, 0.02f, 0.35f, 0.6f});
    mixer.setBusReverbSend(Bus::Effects, 0.3f);
    mixer.setBusFilter(Bus::Ambience, FilterKind::HighPass, 120);
    CompressorSettings comp;
    comp.enabled = true;
    mixer.setBusCompressor(Bus::Effects, comp);
    CompressorSettings limit;
    limit.enabled = true;
    limit.limiter = true;
    limit.threshold = -1;
    mixer.setBusCompressor(Bus::Master, limit);
    Ducking duck;
    duck.enabled = true;
    mixer.setDucking(Bus::Music, duck);

    std::vector<std::shared_ptr<Sound>> sounds;
    for (int s = 0; s < 8; ++s) {
        std::vector<float> data(static_cast<std::size_t>(kRate) * 2 * 2);
        for (int i = 0; i < kRate * 2; ++i) {
            const double t = static_cast<double>(i) / kRate;
            data[static_cast<std::size_t>(i) * 2] = static_cast<float>(0.2 * std::sin(6.2831853 * (110.0 + 37.0 * s) * t));
            data[static_cast<std::size_t>(i) * 2 + 1] = static_cast<float>(0.2 * std::sin(6.2831853 * (165.0 + 41.0 * s) * t));
        }
        sounds.push_back(makeSound(kRate, s % 2 == 0 ? 1 : 2, data));
    }
    std::vector<VoiceId> ids;
    for (int v = 0; v < kVoices; ++v) {
        PlayOptions o;
        o.loop = true;
        o.bus = static_cast<Bus>(1 + v % 4);
        o.pitch = 0.75f + 0.01f * static_cast<float>(v);
        o.emitter.enabled = true;
        o.emitter.occlusion = v % 2 == 0 ? 0.5f : 0.0f;
        o.reverbSend = 0.2f;
        ids.push_back(mixer.play(sounds[static_cast<std::size_t>(v) % sounds.size()], o));
    }
    std::vector<float> out(static_cast<std::size_t>(kBlock) * 2);
    const int blocks = kSeconds * kRate / kBlock;
    double worst = 0, total = 0;
    auto cpu = [] {
        timespec t{};
        clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t);
        return static_cast<double>(t.tv_sec) + static_cast<double>(t.tv_nsec) * 1e-9;
    };
    double used = 0;
    for (int b = 0; b < blocks; ++b) {
        const float t = static_cast<float>(b) * kBlock / kRate;
        for (int v = 0; v < kVoices; ++v) {
            const float a = t * (0.3f + 0.01f * static_cast<float>(v)) + static_cast<float>(v);
            const float r = 3.0f + static_cast<float>(v % 8);
            mixer.move(ids[static_cast<std::size_t>(v)], {std::sin(a) * r, 0, std::cos(a) * r}, {std::cos(a) * r, 0, -std::sin(a) * r});
        }
        const auto began = std::chrono::steady_clock::now();
        const double cpuBegan = cpu();
        mixer.render(out.data(), kBlock, 2);
        used += cpu() - cpuBegan;
        const double spent = std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count();
        total += spent;
        worst = std::max(worst, spent);
    }
    const double load = used / kSeconds;
    const double budget = static_cast<double>(kBlock) / kRate;
    std::printf("64 spatial voices with Doppler, occlusion, reverb, compressor and limiter, %d-frame blocks at %d Hz:\n", kBlock, kRate);
    std::printf("  %.2f%% of one core in processor time, %.1f us of processor time per block, %.1f us of wall time per block on average,"
                " %.1f us at worst, block budget %.1f us\n",
                load * 100.0, used / blocks * 1e6, total / blocks * 1e6, worst * 1e6, budget * 1e6);
    std::printf("  mixer latency: %d frames of block plus %d frames of limiter look-ahead = %.2f ms before the device\n", kBlock,
                static_cast<int>(std::lround(limit.lookahead * kRate)), (kBlock + std::lround(limit.lookahead * kRate)) * 1000.0 / kRate);
    check(mixer.status().voices == kVoices, "64 voices play");
    check(load < 0.25, "64 voices cost less than a quarter of one core");
    check(used / blocks < budget * 0.25, "an average block takes less than a quarter of its time budget in processor time");
    return numen::testing::finish("audio budget");
}
