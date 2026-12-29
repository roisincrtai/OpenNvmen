#pragma once

#include "generator.hpp"
#include "synth.hpp"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace nvmen::audio {

class Mixer;

using Words = std::vector<std::string>;

class Engine {
public:
    Engine();

    void reserve(int voices, int delayLines, float maxDelay);
    bool start(const std::string &device, int sampleRate, int bufferFrames);
    void stop();
    bool running() const;
    void setSilent(bool silent);
    bool silent() const;
    void record(double seconds);
    int recorded(float *samples, int frames);
    double recordedFor() const;
    std::string device() const;
    std::string error() const;
    int sampleRate() const;

    bool load(const std::string &name, const std::string &path, int maxVoices);
    bool loadMusic(const std::string &name, const std::string &path, bool loop);
    bool synthesize(const std::string &name, const Tones &tones, int maxVoices);
    bool store(const std::string &name, const std::vector<float> &samples, int maxVoices);
    void forget(const std::string &name);
    std::uint32_t loop(const std::string &name, const std::string &bus, float volume, float fadeIn);
    std::uint32_t emit(const std::string &name, const std::string &bus, float volume, float x, float y, float z, bool loop, float near, float far);
    std::uint32_t generate(std::shared_ptr<Generator> source, const std::string &bus, float volume, float x, float y, float z, float near,
                           float far);
    std::uint32_t generate(std::shared_ptr<Generator> source, const std::string &bus, float volume);
    std::uint32_t seat(std::shared_ptr<Generator> source, const std::string &bus, float volume, float x, float y, float z, float near, float far,
                       std::int64_t at, bool walls = true);
    std::int64_t now() const;
    void stop(std::uint32_t voice, float fade);
    void setVolume(std::uint32_t voice, float volume);
    void setPitch(std::uint32_t voice, float pitch);
    std::uint32_t play(const std::string &name, const std::string &bus, float volume);
    std::uint32_t playAt(const std::string &name, const std::string &bus, float volume, float x, float y, float z, bool loop);
    void move(std::uint32_t voice, float x, float y, float z, float vx, float vy, float vz);
    void occlude(std::uint32_t voice, float occlusion);
    void setListener(float x, float y, float z, float forwardX, float forwardY, float forwardZ);
    void addZone(float x, float y, float z, float inner, float outer, float size, float decay, float wet);
    void setBusVolume(const std::string &bus, float volume);
    void setBusReverbSend(const std::string &bus, float send);
    bool music(const std::string &name, float fade);
    void update();

    std::uint32_t target();
    void pose(std::uint32_t target, float x, float y, float z, float forwardX, float forwardY, float forwardZ);
    void lose(std::uint32_t target);
    std::uint32_t carry(const std::string &name, const std::string &bus, float volume, std::uint32_t target, bool loop, float near, float far);
    bool attach(std::uint32_t voice, std::uint32_t target, float offsetX, float offsetY, float offsetZ);
    void detach(std::uint32_t voice);
    void listenTo(std::uint32_t target);
    void line(std::uint32_t voice, float ax, float ay, float az, float bx, float by, float bz);
    void area(std::uint32_t voice, float ux, float uy, float uz, float vx, float vy, float vz);
    void path(std::uint32_t voice, const std::vector<float> &points);
    std::uint32_t thunder(const std::vector<float> &points, std::uint32_t seed, float volume, std::uint32_t target);
    void setBinaural(bool on);
    bool binaural() const;
    void setBusCompressor(const std::string &bus, float threshold, float ratio, float attack, float release, float makeup);
    void setBusLimiter(const std::string &bus, float threshold);
    void setSpeakers(float halfAngleDegrees);
    void addRoom(float x, float y, float z, float inner, float outer, float size, float decay, float wet, float halfX, float halfY, float halfZ,
                 float reflectivity);
    void shapeRoom(float damping, float preDelay, float diffusion, float drift, float lowCut);
    std::string space() const;

    float meter(const std::string &bus) const;
    int voices() const;
    std::string answer(const Words &words);

    Mixer *mixer() const;

private:
    struct State;
    std::shared_ptr<State> state_;
};

}
