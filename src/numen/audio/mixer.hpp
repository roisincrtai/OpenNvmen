#pragma once

#include "audio/dsp.hpp"
#include "audio/queue.hpp"
#include "audio/sound.hpp"
#include "audio/spatial.hpp"
#include "audio/stream.hpp"

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace numen::audio {

enum class Bus : std::uint8_t { Master, Music, Effects, Voice, Ambience };
constexpr int kBuses = 5;
constexpr int kMaxZones = 16;
constexpr int kDecks = 4;
constexpr int kGainRamp = 64;

std::string_view busName(Bus bus);
std::optional<Bus> busNamed(std::string_view name);

using Time = std::int64_t;
using VoiceId = std::uint32_t;

enum class Crossfade { EqualPower, Linear };

struct Ducking {
    bool enabled = false;
    Bus trigger = Bus::Voice;
    float depth = 0.3f;
    float threshold = 0.01f;
    float attack = 0.05f;
    float release = 0.4f;
};

struct PlayOptions {
    Bus bus = Bus::Effects;
    float volume = 1.0f;
    float pitch = 1.0f;
    float pan = 0.0f;
    bool loop = false;
    Time at = 0;
    float fadeIn = 0.0f;
    int priority = 0;
    float reverbSend = 0.0f;
    std::int64_t offset = 0;
    Emitter emitter;
};

struct MixerSettings {
    int sampleRate = 48000;
    int maxVoices = 64;
    int blockSize = 256;
    std::size_t queueSize = 2048;
    float stealFade = 0.005f;
    float speedOfSound = kSpeedOfSound;
    ReverbSettings outside{1.0f, 0.8f, 0.5f, 0.01f, 0.0f, 0.5f};
};

struct Meter {
    std::array<float, 2> peak{};
    std::array<float, 2> rms{};
    std::array<float, 2> hold{};
};

struct BusState {
    float volume = 1.0f;
    bool muted = false;
    float duck = 1.0f;
    float reduction = 0.0f;
    Meter meter;
};

struct MixerStatus {
    Time frames = 0;
    int sampleRate = 0;
    int voices = 0;
    int fading = 0;
    int maxVoices = 0;
    int decks = 0;
    std::int64_t started = 0;
    std::int64_t stolen = 0;
    std::int64_t rejected = 0;
    std::int64_t deferred = 0;
    double load = 0.0;
    double renderMicroseconds = 0.0;
    std::array<BusState, kBuses> buses;
    ReverbSettings reverb;
};

class Mixer {
public:
    explicit Mixer(const MixerSettings &settings = {});
    ~Mixer();
    Mixer(const Mixer &) = delete;
    Mixer &operator=(const Mixer &) = delete;

    VoiceId play(const std::shared_ptr<const Sound> &sound, const PlayOptions &options = {});
    void stop(VoiceId voice, float fade = 0.0f, Time at = 0);
    void stopAll(float fade = 0.0f, Time at = 0);
    void setVolume(VoiceId voice, float volume, Time at = 0);
    void setPitch(VoiceId voice, float pitch, Time at = 0);
    void setPan(VoiceId voice, float pan, Time at = 0);
    void setEmitter(VoiceId voice, const Emitter &emitter, Time at = 0);
    void move(VoiceId voice, Vec3 position, Vec3 velocity = {}, Time at = 0);
    void setOcclusion(VoiceId voice, float occlusion, Time at = 0);
    void setListener(const Listener &listener, Time at = 0);

    void setBusVolume(Bus bus, float volume, float ramp = 0.0f, Time at = 0);
    void setBusMute(Bus bus, bool muted, Time at = 0);
    void setBusFilter(Bus bus, FilterKind kind, float cutoff, float q = 0.70710678f, Time at = 0);
    void setBusCompressor(Bus bus, const CompressorSettings &settings, Time at = 0);
    void setBusReverbSend(Bus bus, float send, Time at = 0);
    void setDucking(Bus bus, const Ducking &ducking, Time at = 0);

    void setReverb(const ReverbSettings &outside, Time at = 0);
    void setZones(std::span<const ReverbZone> zones, Time at = 0);

    void playMusic(const std::shared_ptr<MusicStream> &stream, float fade = 0.0f, Time at = 0,
                   Crossfade curve = Crossfade::EqualPower, float volume = 1.0f);
    void stopMusic(float fade = 0.0f, Time at = 0);

    void forget(const std::shared_ptr<const Sound> &sound);
    void update();

    Time now() const { return clock_.load(std::memory_order_acquire); }
    int sampleRate() const { return settings_.sampleRate; }
    const MixerSettings &settings() const { return settings_; }
    MixerStatus status() const;
    bool playing(VoiceId voice) const;
    std::size_t held() const;

    void render(float *interleaved, int frames, int channels);

private:
    enum class Kind : std::uint8_t {
        Play, Stop, StopAll, Volume, Pitch, Pan, Emitter, Move, Occlusion, Listener, BusVolume, BusMute, BusFilter, BusCompressor,
        BusSend, Duck, Reverb, Zone, ZoneCount, Music, StopMusic, Forget
    };
    struct Command {
        Kind kind = Kind::Play;
        Time at = 0;
        VoiceId voice = 0;
        Bus bus = Bus::Master;
        const Sound *sound = nullptr;
        MusicStream *stream = nullptr;
        PlayOptions options;
        Listener listener;
        CompressorSettings compressor;
        Ducking ducking;
        ReverbZone zone;
        std::array<float, 4> values{};
        int index = 0;
    };
    enum class ReplyKind : std::uint8_t { Forgotten, MusicDone };
    struct Reply {
        ReplyKind kind = ReplyKind::Forgotten;
        const void *pointer = nullptr;
    };
    enum class VoiceState : std::uint8_t { Free, Playing, Stopping };
    struct Voice {
        VoiceId id = 0;
        VoiceState state = VoiceState::Free;
        const Sound *sound = nullptr;
        Bus bus = Bus::Effects;
        std::uint64_t position = 0;
        float volume = 1, pitch = 1, pan = 0, send = 0;
        bool loop = false;
        bool fresh = true;
        int priority = 0;
        std::int64_t serial = 0;
        Emitter emitter;
        float fade = 1, fadeStep = 0;
        float gainLeft = 0, gainRight = 0;
        float targetLeft = 0, targetRight = 0;
        float stepLeft = 0, stepRight = 0;
        int rampLeft = 0;
        float cutoff = 0;
        std::array<Biquad, 2> lowpass;
        float level = 0;
    };
    struct Deck {
        MusicStream *stream = nullptr;
        bool active = false;
        float volume = 1;
        float progress = 0;
        float step = 0;
        float target = 1;
        Crossfade curve = Crossfade::EqualPower;
    };
    struct BusMix {
        float volume = 1, target = 1, step = 0;
        int rampLeft = 0;
        bool muted = false;
        float send = 0;
        FilterKind filter = FilterKind::None;
        std::array<Biquad, 2> filters;
        Compressor compressor;
        Ducking ducking;
        float duck = 1;
        float trigger = 0;
        std::array<float, 2> peak{}, squares{}, hold{};
    };

    void send(const Command &command);
    void flush();
    void post(const Command &command);
    void apply(const Command &command);
    void startVoice(const Command &command);
    Voice *find(VoiceId id);
    Voice *claim(const Command &command);
    void release(Voice &voice, float seconds);
    void renderVoice(Voice &voice, int count);
    void renderDecks(int count);
    void mix(int count, float *out, int channels);
    void retune();
    void publish(int frames, double seconds);
    int active() const;

    MixerSettings settings_;
    Queue<Command> commands_;
    Queue<Reply> replies_;
    mutable std::mutex sending_;
    std::vector<std::shared_ptr<const Sound>> sounds_;
    std::vector<std::shared_ptr<const Sound>> forgotten_;
    std::vector<Command> overflow_;
    std::vector<std::shared_ptr<MusicStream>> streams_;
    VoiceId nextVoice_ = 1;
    std::atomic<VoiceId> handled_{0};

    std::vector<Command> pending_;
    std::vector<Voice> voices_;
    std::unique_ptr<std::atomic<VoiceId>[]> published_;
    std::array<Deck, kDecks> decks_;
    std::array<BusMix, kBuses> buses_;
    std::array<std::vector<float>, kBuses * 2> busBuffers_;
    std::array<std::vector<float>, 2> sendBuffer_, wetBuffer_, deckBuffer_;
    Reverb reverb_;
    ReverbSettings outside_;
    std::array<ReverbZone, kMaxZones> zones_;
    int zoneCount_ = 0;
    Listener listener_;
    std::int64_t serial_ = 0;

    std::atomic<Time> clock_{0};
    std::atomic<int> voicesActive_{0}, voicesFading_{0}, decksActive_{0};
    std::atomic<std::int64_t> started_{0}, stolen_{0}, rejected_{0}, deferred_{0};
    std::atomic<double> load_{0.0}, renderMicroseconds_{0.0};
    std::array<std::array<std::atomic<float>, 10>, kBuses> busPublished_{};
    std::array<std::atomic<float>, 6> reverbPublished_{};
};

}
