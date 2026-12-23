#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace numen::audio {

enum class Steal { Oldest, Quietest, None };

struct Sound {
    std::string name;
    int sampleRate = 48000;
    int channels = 1;
    std::array<std::vector<float>, 2> samples;
    std::int64_t loopStart = 0;
    std::int64_t loopEnd = 0;
    int maxVoices = 0;
    Steal steal = Steal::Oldest;

    std::int64_t frames() const { return static_cast<std::int64_t>(samples[0].size()); }
    std::int64_t loopEndFrame() const { return loopEnd > loopStart && loopEnd <= frames() ? loopEnd : frames(); }
    float at(int channel, std::int64_t frame) const;
};

std::shared_ptr<Sound> makeSound(int sampleRate, int channels, std::span<const float> interleaved);

int loadPlugins();
std::string pluginFolder();

class Decoder {
public:
    Decoder();
    ~Decoder();
    Decoder(const Decoder &) = delete;
    Decoder &operator=(const Decoder &) = delete;

    bool open(const std::string &path, int sampleRate);
    bool open(std::vector<std::uint8_t> bytes, const std::string &name, int sampleRate);
    bool rewind();
    bool read(std::array<std::vector<float>, 2> &out, std::size_t wanted);
    bool finished() const;

    int channels() const;
    int sourceRate() const;
    std::string codec() const;
    std::string format() const;
    const std::string &error() const;

private:
    struct State;
    std::unique_ptr<State> state_;
};

std::shared_ptr<Sound> decode(const std::string &path, int sampleRate, std::string *error = nullptr);
std::shared_ptr<Sound> decode(std::vector<std::uint8_t> bytes, const std::string &name, int sampleRate, std::string *error = nullptr);

bool writeWave(const std::string &path, int sampleRate, int channels, std::span<const float> interleaved, int bits = 16);

}
