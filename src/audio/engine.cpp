#include "audio/engine.hpp"

#include "audio/mixer.hpp"
#include "audio/space.hpp"
#include "audio/synth.hpp"
#include "audio/thunder.hpp"

#include "libnxdevice/nxdevice.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>

namespace nvmen::audio {

namespace {

std::string number(double value) {
    char text[32];
    std::snprintf(text, sizeof text, "%.6g", value);
    return text;
}

std::string quoted(const std::string &text) {
    std::string out = "\"";
    for (char c : text) {
        if (c == '"' || c == '\\') {
            out += '\\';
            out += c;
        } else if (static_cast<unsigned char>(c) < 0x20) {
            char escape[8];
            std::snprintf(escape, sizeof escape, "\\u%04x", static_cast<unsigned>(c));
            out += escape;
        } else {
            out += c;
        }
    }
    return out + "\"";
}

std::string pair(const std::array<float, 2> &v) { return "[" + number(v[0]) + "," + number(v[1]) + "]"; }
std::string triple(Vec3 v) { return "[" + number(v.x) + "," + number(v.y) + "," + number(v.z) + "]"; }

using Poses = std::map<std::uint32_t, Pose>;

Follow following(const std::shared_ptr<Poses> &poses, std::uint32_t target) {
    std::weak_ptr<Poses> weak = poses;
    return [weak, target]() -> std::optional<Pose> {
        auto held = weak.lock();
        if (!held) return std::nullopt;
        auto it = held->find(target);
        if (it == held->end()) return std::nullopt;
        return it->second;
    };
}

Emitter thunderEmitter() {
    Emitter e = worldEmitter(200.0f, 30000.0f);
    e.rolloff = 0.7f;
    return e;
}

std::string failure(const std::string &message) { return "{\"ok\":false,\"error\":" + quoted(message) + "}"; }

bool parse(const std::string &text, float &value) {
    if (text.empty()) return false;
    char *end = nullptr;
    const float parsed = std::strtof(text.c_str(), &end);
    if (end != text.c_str() + text.size() || !std::isfinite(parsed)) return false;
    value = parsed;
    return true;
}

constexpr const char *kUsage =
    "usage: audio status | audio play NAME [BUS] [VOLUME] | audio stop VOICE|all | audio volume BUS VALUE | "
    "audio mute BUS on|off | audio music NAME [FADE] | audio sounds | audio space | audio binaural on|off | audio speakers DEGREES";

}

struct Engine::State {
    std::unique_ptr<Mixer> mixer;
    std::atomic<Mixer *> live{nullptr};
    std::atomic<bool> silent{false};
    struct Tape {
        explicit Tape(std::size_t frames) : ring(frames * 2), frames(frames) {}
        std::vector<float> ring;
        std::size_t frames;
        std::atomic<std::uint64_t> written{0}, taken{0};
        std::atomic<std::int64_t> began{0};
    };
    std::vector<std::unique_ptr<Tape>> tapes;
    std::atomic<Tape *> tape{nullptr};

    static std::int64_t clock() {
        return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
    }

    void keep(const float *samples, int count, int channels) {
        Tape *t = tape.load(std::memory_order_acquire);
        if (t == nullptr || channels < 1) return;
        const std::uint64_t at = t->written.load(std::memory_order_relaxed);
        if (at == 0) t->began.store(clock(), std::memory_order_relaxed);
        for (int i = 0; i < count; ++i) {
            const std::size_t k = static_cast<std::size_t>((at + static_cast<std::uint64_t>(i)) % t->frames) * 2;
            t->ring[k] = samples[i * channels];
            t->ring[k + 1] = samples[i * channels + (channels > 1 ? 1 : 0)];
        }
        t->written.store(at + static_cast<std::uint64_t>(count), std::memory_order_release);
    }
    std::unique_ptr<nx::DeviceContext> device;
    std::string deviceName;
    std::string error;
    std::map<std::string, std::shared_ptr<Sound>> sounds;
    struct Music {
        std::string path;
        bool loop = false;
    };
    std::map<std::string, Music> music;
    std::vector<ReverbZone> zones;
    std::unique_ptr<Space> space;
    std::shared_ptr<Poses> poses = std::make_shared<Poses>();
    std::uint32_t nextTarget = 1;
    struct Thunder {
        std::string name;
        VoiceId voice = 0;
        std::shared_ptr<ThunderRoll> roll;
        std::chrono::steady_clock::time_point start;
        float spread = -1;
    };
    std::vector<Thunder> thunders;
    std::uint32_t thunderCount = 0;
    MixerSettings settings;
    std::chrono::steady_clock::time_point last;
    bool ticked = false;

    ~State() {
        device.reset();
        live.store(nullptr);
    }

    int rate() const { return mixer ? mixer->sampleRate() : 48000; }
};

Engine::Engine() : state_(std::make_shared<State>()) {}

void Engine::reserve(int voices, int delayLines, float maxDelay) {
    State &s = *state_;
    if (s.device) return;
    s.settings.maxVoices = std::clamp(voices, 1, 1024);
    s.settings.delayLines = std::clamp(delayLines, 0, 256);
    s.settings.maxDelay = std::clamp(maxDelay, 0.05f, 30.0f);
}

bool Engine::start(const std::string &device, int sampleRate, int bufferFrames) {
    State &s = *state_;
    if (s.device) return true;
    if (const char *quiet = std::getenv("NVMEN_AUDIO_SILENT"); quiet != nullptr && std::string(quiet) == "1") s.silent.store(true);
    loadPlugins();
    nx::DeviceParameters parameters;
    parameters.type = nx::MediaType::AUDIO;
    parameters.sample_rate = std::max(sampleRate, 0);
    parameters.sample_fmt = nx::SampleFormat::FLT;
    parameters.ch_layout = nx::channel_layout_default(2);
    parameters.buffer_size = std::max(bufferFrames, 0);
    State *raw = &s;
    parameters.render = [raw](float *samples, int frames, int channels) {
        Mixer *m = raw->live.load(std::memory_order_acquire);
        if (m == nullptr) {
            std::fill(samples, samples + static_cast<std::ptrdiff_t>(frames) * channels, 0.0f);
            return;
        }
        m->render(samples, frames, channels);
        raw->keep(samples, frames, channels);
        if (raw->silent.load(std::memory_order_relaxed)) std::fill(samples, samples + static_cast<std::ptrdiff_t>(frames) * channels, 0.0f);
    };
    std::vector<std::string> names;
    if (device.empty()) {
        names = {"audiotoolbox", "anull"};
    } else {
        names = {device};
    }
    for (const auto &name : names) {
        const nx::Device *found = nx::find_device(name);
        if (found == nullptr || found->type != nx::MediaType::AUDIO) {
            s.error = "no audio device " + name;
            continue;
        }
        if (nx::DeviceContext::open(s.device, found, parameters) == 0) {
            s.deviceName = name;
            break;
        }
        s.error = "the audio device " + name + " did not open";
    }
    if (!s.device) return false;
    const nx::DeviceStatus status = s.device->status();
    MixerSettings settings = s.settings;
    settings.sampleRate = status.sample_rate > 0 ? status.sample_rate : 48000;
    settings.blockSize = std::max(64, std::min(bufferFrames > 0 ? bufferFrames : 256, 1024));
    s.mixer = std::make_unique<Mixer>(settings);
    s.mixer->setBusReverbSend(Bus::Effects, 0.25f);
    s.mixer->setBusReverbSend(Bus::Ambience, 0.15f);
    s.mixer->setBusReverbSend(Bus::Voice, 0.1f);
    s.space = std::make_unique<Space>(*s.mixer);
    s.live.store(s.mixer.get(), std::memory_order_release);
    s.error.clear();
    return true;
}

void Engine::stop() {
    State &s = *state_;
    s.device.reset();
    s.live.store(nullptr);
}

void Engine::setSilent(bool silent) { state_->silent.store(silent); }
bool Engine::silent() const { return state_->silent.load(); }

void Engine::record(double seconds) {
    State &s = *state_;
    if (seconds <= 0) {
        s.tape.store(nullptr);
        return;
    }
    const double frames = std::clamp(seconds, 0.1, 60.0) * s.rate();
    s.tapes.push_back(std::make_unique<State::Tape>(static_cast<std::size_t>(frames)));
    s.tape.store(s.tapes.back().get(), std::memory_order_release);
}

int Engine::recorded(float *samples, int frames) {
    State::Tape *t = state_->tape.load(std::memory_order_acquire);
    if (t == nullptr || samples == nullptr || frames <= 0) return 0;
    const std::uint64_t written = t->written.load(std::memory_order_acquire), taken = t->taken.load(std::memory_order_relaxed);
    const int count = static_cast<int>(std::min<std::uint64_t>(written - taken, static_cast<std::uint64_t>(frames)));
    const bool lost = written - taken > t->frames;
    for (int i = 0; i < count; ++i) {
        const std::size_t k = static_cast<std::size_t>((taken + static_cast<std::uint64_t>(i)) % t->frames) * 2;
        samples[i * 2] = lost ? 0.0f : t->ring[k];
        samples[i * 2 + 1] = lost ? 0.0f : t->ring[k + 1];
    }
    t->taken.store(taken + static_cast<std::uint64_t>(count), std::memory_order_relaxed);
    return count;
}

double Engine::recordedFor() const {
    const State::Tape *t = state_->tape.load(std::memory_order_acquire);
    if (t == nullptr || t->written.load(std::memory_order_acquire) == 0) return -1;
    return static_cast<double>(State::clock() - t->began.load(std::memory_order_relaxed)) * 1e-9;
}

bool Engine::running() const { return state_->device && state_->device->status().running; }
std::string Engine::device() const { return state_->deviceName; }
std::string Engine::error() const { return state_->error; }
int Engine::sampleRate() const { return state_->rate(); }
Mixer *Engine::mixer() const { return state_->mixer.get(); }

bool Engine::load(const std::string &name, const std::string &path, int maxVoices) {
    State &s = *state_;
    std::string problem;
    auto sound = decode(path, s.rate(), &problem);
    if (!sound) {
        s.error = problem;
        return false;
    }
    sound->name = name;
    sound->maxVoices = std::max(maxVoices, 0);
    s.sounds[name] = sound;
    return true;
}

bool Engine::synthesize(const std::string &name, const Tones &tones, int maxVoices) {
    State &s = *state_;
    std::vector<float> samples = audio::synthesize(tones, s.rate());
    auto sound = makeSound(s.rate(), 1, samples);
    if (!sound) {
        s.error = "the sound could not be made";
        return false;
    }
    sound->name = name;
    sound->maxVoices = std::max(maxVoices, 0);
    s.sounds[name] = sound;
    return true;
}

bool Engine::store(const std::string &name, const std::vector<float> &samples, int maxVoices) {
    State &s = *state_;
    auto sound = makeSound(s.rate(), 1, samples);
    if (!sound) {
        s.error = "the sound could not be made";
        return false;
    }
    sound->name = name;
    sound->maxVoices = std::max(maxVoices, 0);
    s.sounds[name] = sound;
    return true;
}

void Engine::forget(const std::string &name) {
    State &s = *state_;
    auto found = s.sounds.find(name);
    if (found == s.sounds.end()) return;
    if (s.mixer) s.mixer->forget(found->second);
    s.sounds.erase(found);
}

std::uint32_t Engine::loop(const std::string &name, const std::string &bus, float volume, float fadeIn) {
    State &s = *state_;
    auto found = s.sounds.find(name);
    const auto target = busNamed(bus.empty() ? "ambience" : bus);
    if (!s.mixer || found == s.sounds.end() || !target) return 0;
    PlayOptions options;
    options.bus = *target;
    options.volume = volume;
    options.loop = true;
    options.fadeIn = std::max(fadeIn, 0.0f);
    return s.mixer->play(found->second, options);
}

std::uint32_t Engine::emit(const std::string &name, const std::string &bus, float volume, float x, float y, float z, bool loop, float near, float far) {
    State &s = *state_;
    auto found = s.sounds.find(name);
    const auto target = busNamed(bus.empty() ? "effects" : bus);
    if (!s.mixer || found == s.sounds.end() || !target) return 0;
    PlayOptions options;
    options.bus = *target;
    options.volume = volume;
    options.loop = loop;
    options.emitter.enabled = true;
    options.emitter.position = {x, y, z};
    options.emitter.minDistance = std::max(near, 0.001f);
    options.emitter.maxDistance = std::max(far, options.emitter.minDistance * 1.01f);
    return s.mixer->play(found->second, options);
}

std::uint32_t Engine::generate(std::shared_ptr<Generator> source, const std::string &bus, float volume, float x, float y, float z, float near,
                               float far) {
    State &s = *state_;
    const auto target = busNamed(bus.empty() ? "effects" : bus);
    if (!s.mixer || !source || !target) return 0;
    PlayOptions options;
    options.bus = *target;
    options.volume = volume;
    options.emitter.enabled = true;
    options.emitter.position = {x, y, z};
    options.emitter.minDistance = std::max(near, 0.001f);
    options.emitter.maxDistance = std::max(far, options.emitter.minDistance * 1.01f);
    return s.mixer->play(source, options);
}

std::uint32_t Engine::generate(std::shared_ptr<Generator> source, const std::string &bus, float volume) {
    State &s = *state_;
    const auto target = busNamed(bus.empty() ? "effects" : bus);
    if (!s.mixer || !source || !target) return 0;
    PlayOptions options;
    options.bus = *target;
    options.volume = volume;
    return s.mixer->play(source, options);
}

std::uint32_t Engine::seat(std::shared_ptr<Generator> source, const std::string &bus, float volume, float x, float y, float z, float near, float far,
                           std::int64_t at, bool walls) {
    State &s = *state_;
    const auto target = busNamed(bus.empty() ? "effects" : bus);
    if (!s.mixer || !source || !target) return 0;
    PlayOptions options;
    options.bus = *target;
    options.volume = volume;
    options.at = std::max<std::int64_t>(at, 0);
    options.priority = 100;
    options.emitter.enabled = true;
    options.emitter.delay = true;
    options.emitter.walls = walls;
    options.emitter.position = {x, y, z};
    options.emitter.minDistance = std::max(near, 0.001f);
    options.emitter.maxDistance = std::max(far, options.emitter.minDistance * 1.01f);
    return s.mixer->play(source, options);
}

std::int64_t Engine::now() const { return state_->mixer ? state_->mixer->now() : 0; }

void Engine::stop(std::uint32_t voice, float fade) {
    if (state_->mixer && voice != 0) state_->mixer->stop(voice, std::max(fade, 0.0f));
}

void Engine::setVolume(std::uint32_t voice, float volume) {
    if (state_->mixer && voice != 0) state_->mixer->setVolume(voice, volume);
}

void Engine::setPitch(std::uint32_t voice, float pitch) {
    if (state_->mixer && voice != 0) state_->mixer->setPitch(voice, pitch);
}

bool Engine::loadMusic(const std::string &name, const std::string &path, bool loop) {
    State &s = *state_;
    std::string problem;
    if (!MusicStream::open(path, s.rate(), &problem)) {
        s.error = problem;
        return false;
    }
    s.music[name] = {path, loop};
    return true;
}

std::uint32_t Engine::play(const std::string &name, const std::string &bus, float volume) {
    State &s = *state_;
    auto found = s.sounds.find(name);
    const auto target = busNamed(bus.empty() ? "effects" : bus);
    if (!s.mixer || found == s.sounds.end() || !target) return 0;
    PlayOptions options;
    options.bus = *target;
    options.volume = volume;
    return s.mixer->play(found->second, options);
}

std::uint32_t Engine::playAt(const std::string &name, const std::string &bus, float volume, float x, float y, float z, bool loop) {
    State &s = *state_;
    auto found = s.sounds.find(name);
    const auto target = busNamed(bus.empty() ? "effects" : bus);
    if (!s.mixer || found == s.sounds.end() || !target) return 0;
    PlayOptions options;
    options.bus = *target;
    options.volume = volume;
    options.loop = loop;
    options.emitter.enabled = true;
    options.emitter.position = {x, y, z};
    options.emitter.minDistance = 1.0f;
    options.emitter.maxDistance = 60.0f;
    return s.mixer->play(found->second, options);
}

void Engine::move(std::uint32_t voice, float x, float y, float z, float vx, float vy, float vz) {
    if (state_->mixer) state_->mixer->move(voice, {x, y, z}, {vx, vy, vz});
}

void Engine::occlude(std::uint32_t voice, float occlusion) {
    if (state_->mixer) state_->mixer->setOcclusion(voice, occlusion);
    if (state_->space) state_->space->occlude(voice, occlusion);
}

void Engine::setListener(float x, float y, float z, float forwardX, float forwardY, float forwardZ) {
    if (!state_->mixer) return;
    Listener listener;
    listener.position = {x, y, z};
    listener.forward = {forwardX, forwardY, forwardZ};
    if (state_->space)
        state_->space->listenAt(listener);
    else
        state_->mixer->setListener(listener);
}

void Engine::addZone(float x, float y, float z, float inner, float outer, float size, float decay, float wet) {
    State &s = *state_;
    if (!s.mixer) return;
    ReverbZone zone;
    zone.centre = {x, y, z};
    zone.inner = inner;
    zone.outer = outer;
    zone.settings.size = size;
    zone.settings.decay = decay;
    zone.settings.wet = wet;
    s.zones.push_back(zone);
    s.mixer->setZones(s.zones);
}

void Engine::setBusVolume(const std::string &bus, float volume) {
    const auto target = busNamed(bus);
    if (state_->mixer && target) state_->mixer->setBusVolume(*target, volume, 0.02f);
}

void Engine::setBusReverbSend(const std::string &bus, float send) {
    const auto target = busNamed(bus);
    if (state_->mixer && target) state_->mixer->setBusReverbSend(*target, send);
}

bool Engine::music(const std::string &name, float fade) {
    State &s = *state_;
    auto found = s.music.find(name);
    if (!s.mixer || found == s.music.end()) return false;
    std::string problem;
    auto stream = MusicStream::open(found->second.path, s.rate(), &problem);
    if (!stream) {
        s.error = problem;
        return false;
    }
    stream->setLoop(found->second.loop);
    s.mixer->playMusic(stream, fade);
    return true;
}

void Engine::update() {
    State &s = *state_;
    if (!s.mixer) return;
    s.mixer->update();
    const auto now = std::chrono::steady_clock::now();
    const double seconds = s.ticked ? std::chrono::duration<double>(now - s.last).count() : 0.0;
    s.last = now;
    s.ticked = true;
    if (s.space) s.space->update(std::min(seconds, 0.25));
    for (std::size_t i = 0; i < s.thunders.size();) {
        State::Thunder &t = s.thunders[i];
        if (s.mixer->playing(t.voice)) {
            if (t.roll && s.space) {
                const float heard = static_cast<float>(std::chrono::duration<double>(now - t.start).count()) - t.roll->nearest / s.mixer->settings().speedOfSound;
                const float spread = std::max(rollSpread(*t.roll, heard), 0.15f);
                if (std::fabs(spread - t.spread) > 0.02f) {
                    t.spread = spread;
                    Emitter e = thunderEmitter();
                    e.spread = spread;
                    s.space->setEmitter(t.voice, e);
                }
            }
            ++i;
            continue;
        }
        auto found = s.sounds.find(t.name);
        if (found != s.sounds.end()) {
            s.mixer->forget(found->second);
            s.sounds.erase(found);
        }
        s.thunders.erase(s.thunders.begin() + static_cast<std::ptrdiff_t>(i));
    }
}

std::uint32_t Engine::target() {
    State &s = *state_;
    const std::uint32_t id = s.nextTarget++;
    (*s.poses)[id] = Pose{};
    return id;
}

void Engine::pose(std::uint32_t target, float x, float y, float z, float forwardX, float forwardY, float forwardZ) {
    State &s = *state_;
    auto it = s.poses->find(target);
    if (it == s.poses->end()) return;
    Pose p;
    p.position = {x, y, z};
    const Vec3 forward{forwardX, forwardY, forwardZ};
    if (length(forward) > 1e-9f) p.forward = normalize(forward);
    if (length(cross(p.forward, p.up)) < 1e-4f) p.up = {0, 0, 1};
    it->second = p;
}

void Engine::lose(std::uint32_t target) { state_->poses->erase(target); }

std::uint32_t Engine::carry(const std::string &name, const std::string &bus, float volume, std::uint32_t target, bool loop, float near, float far) {
    State &s = *state_;
    auto found = s.sounds.find(name);
    const auto targetBus = busNamed(bus.empty() ? "effects" : bus);
    if (!s.mixer || !s.space || found == s.sounds.end() || !targetBus) return 0;
    auto pose = s.poses->find(target);
    if (pose == s.poses->end()) return 0;
    PlayOptions options;
    options.bus = *targetBus;
    options.volume = volume;
    options.loop = loop;
    options.emitter = worldEmitter(near, far);
    options.emitter.position = pose->second.position;
    const VoiceId voice = s.mixer->play(found->second, options);
    if (voice != 0) s.space->attach(voice, following(s.poses, target), options.emitter);
    return voice;
}

bool Engine::attach(std::uint32_t voice, std::uint32_t target, float offsetX, float offsetY, float offsetZ) {
    State &s = *state_;
    if (!s.space || voice == 0 || s.poses->find(target) == s.poses->end()) return false;
    Attachment attachment;
    attachment.offset = {offsetX, offsetY, offsetZ};
    const Emitter emitter = s.space->emitter(voice).value_or(worldEmitter());
    s.space->attach(voice, following(s.poses, target), emitter, attachment);
    return true;
}

void Engine::detach(std::uint32_t voice) {
    if (state_->space) state_->space->detach(voice);
}

void Engine::listenTo(std::uint32_t target) {
    State &s = *state_;
    if (s.space && s.poses->find(target) != s.poses->end()) s.space->listen(following(s.poses, target));
}

void Engine::line(std::uint32_t voice, float ax, float ay, float az, float bx, float by, float bz) {
    State &s = *state_;
    if (!s.space || voice == 0) return;
    if (!s.space->attached(voice)) s.space->place(voice, {});
    s.space->setPath(voice, {{ax, ay, az}, {bx, by, bz}});
}

void Engine::area(std::uint32_t voice, float ux, float uy, float uz, float vx, float vy, float vz) {
    State &s = *state_;
    if (s.space && s.space->attached(voice)) s.space->setShape(voice, Shape::Area, {ux, uy, uz}, {vx, vy, vz});
}

void Engine::path(std::uint32_t voice, const std::vector<float> &points) {
    State &s = *state_;
    if (!s.space || voice == 0 || points.size() < 3) return;
    std::vector<Vec3> list;
    for (std::size_t i = 0; i + 2 < points.size(); i += 3) list.push_back({points[i], points[i + 1], points[i + 2]});
    if (!s.space->attached(voice)) s.space->place(voice, {});
    s.space->setPath(voice, std::move(list));
}

std::uint32_t Engine::thunder(const std::vector<float> &points, std::uint32_t seed, float volume, std::uint32_t target) {
    State &s = *state_;
    if (!s.mixer || !s.space || points.size() < 3) return 0;
    Vec3 base;
    const bool carried = target != 0;
    if (carried) {
        auto pose = s.poses->find(target);
        if (pose == s.poses->end()) return 0;
        base = pose->second.position;
    }
    std::vector<Vec3> relative, world;
    for (std::size_t i = 0; i + 2 < points.size(); i += 3) {
        relative.push_back({points[i], points[i + 1], points[i + 2]});
        world.push_back(base + relative.back());
    }
    const Vec3 listener = s.space->listener().position;
    std::vector<float> samples = audio::thunder(world, listener, seed, s.rate(), 1.0f, 1.0f, false, s.mixer->settings().speedOfSound);
    auto sound = makeSound(s.rate(), 1, samples);
    if (!sound) return 0;
    const std::string name = "thunder." + std::to_string(++s.thunderCount);
    sound->name = name;
    s.sounds[name] = sound;
    PlayOptions options;
    options.bus = Bus::Effects;
    options.volume = volume;
    options.emitter = alongPath(thunderEmitter(), world, listener);
    const VoiceId voice = s.mixer->play(sound, options);
    if (voice == 0) return 0;
    Attachment attachment;
    attachment.rotate = false;
    if (carried) {
        s.space->attach(voice, following(s.poses, target), thunderEmitter(), attachment);
        s.space->setPath(voice, std::move(relative));
        s.thunders.push_back({name, voice, nullptr, std::chrono::steady_clock::now(), -1});
    } else {
        auto roll = std::make_shared<ThunderRoll>(rollOf(world, listener, 0.05f, s.mixer->settings().speedOfSound));
        const auto start = std::chrono::steady_clock::now();
        const float c = s.mixer->settings().speedOfSound;
        Space *space = s.space.get();
        Emitter e = thunderEmitter();
        e.spread = std::max(rollSpread(*roll, 0), 0.15f);
        s.space->attach(voice, [roll, start, c, space]() -> std::optional<Pose> {
            const float since = static_cast<float>(std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count());
            Pose pose;
            pose.position = space->listener().position + rollDirection(*roll, since - roll->nearest / c) * roll->nearest;
            return pose;
        }, e, attachment);
        s.thunders.push_back({name, voice, roll, start, e.spread});
    }
    return voice;
}

void Engine::setBinaural(bool on) {
    if (state_->mixer) state_->mixer->setRendering(on ? Rendering::Binaural : Rendering::Stereo);
}

void Engine::setBusCompressor(const std::string &bus, float threshold, float ratio, float attack, float release, float makeup) {
    const auto target = busNamed(bus);
    if (!state_->mixer || !target) return;
    CompressorSettings c;
    c.enabled = true;
    c.threshold = threshold;
    c.ratio = std::max(ratio, 1.0f);
    c.knee = 8;
    c.attack = attack;
    c.release = release;
    c.makeup = makeup;
    state_->mixer->setBusCompressor(*target, c);
}

void Engine::setBusLimiter(const std::string &bus, float threshold) {
    const auto target = busNamed(bus);
    if (!state_->mixer || !target) return;
    CompressorSettings c;
    c.enabled = true;
    c.limiter = true;
    c.threshold = threshold;
    c.attack = 0.0015f;
    c.release = 0.12f;
    state_->mixer->setBusCompressor(*target, c);
}

void Engine::setSpeakers(float halfAngleDegrees) {
    if (state_->mixer) state_->mixer->setSpeakers(std::clamp(halfAngleDegrees, 0.0f, 45.0f) * kPi / 180.0f);
}

bool Engine::binaural() const { return state_->mixer && state_->mixer->rendering() == Rendering::Binaural; }

void Engine::shapeRoom(float damping, float preDelay, float diffusion, float drift, float lowCut) {
    State &s = *state_;
    if (!s.mixer || s.zones.empty()) return;
    ReverbSettings &settings = s.zones.back().settings;
    settings.damping = damping;
    settings.preDelay = preDelay;
    settings.diffusion = diffusion;
    settings.drift = drift;
    settings.lowCut = lowCut;
    s.mixer->setZones(s.zones);
}

void Engine::addRoom(float x, float y, float z, float inner, float outer, float size, float decay, float wet, float halfX, float halfY, float halfZ,
                     float reflectivity) {
    State &s = *state_;
    if (!s.mixer) return;
    ReverbZone zone;
    zone.centre = {x, y, z};
    zone.inner = inner;
    zone.outer = outer;
    zone.settings.size = size;
    zone.settings.decay = decay;
    zone.settings.wet = wet;
    zone.room = {halfX, halfY, halfZ};
    zone.reflectivity = reflectivity;
    s.zones.push_back(zone);
    s.mixer->setZones(s.zones);
}

std::string Engine::space() const {
    const State &s = *state_;
    if (!s.mixer) return failure("the audio device is not running");
    const MixerStatus m = s.mixer->status();
    const Listener listener = s.space ? s.space->listener() : Listener{};
    std::string out = "{\"ok\":true,\"rendering\":" + quoted(m.rendering == Rendering::Binaural ? "binaural" : "stereo");
    out += ",\"speakers\":" + number(s.mixer->speakers() * 180.0f / kPi);
    out += ",\"rate\":" + std::to_string(m.sampleRate) + ",\"frames\":" + std::to_string(m.frames);
    out += ",\"speed\":" + number(s.mixer->settings().speedOfSound);
    out += ",\"listener\":" + triple(listener.position) + ",\"forward\":" + triple(listener.forward);
    out += ",\"lines\":" + std::to_string(m.delayLines) + ",\"linesUsed\":" + std::to_string(m.delayLinesUsed);
    out += ",\"attached\":" + std::to_string(s.space ? s.space->size() : 0) + ",\"voices\":[";
    bool first = true;
    for (const VoiceStatus &v : s.mixer->spatialVoices()) {
        out += first ? "" : ",";
        first = false;
        out += "{\"voice\":" + std::to_string(v.id);
        out += ",\"attached\":" + std::string(s.space && s.space->attached(v.id) ? "true" : "false");
        out += ",\"following\":" + std::string(s.space && s.space->following(v.id) ? "true" : "false");
        out += ",\"delayed\":" + std::string(v.delayed ? "true" : "false");
        out += ",\"delay\":" + number(v.delay) + ",\"distance\":" + number(v.distance) + ",\"spread\":" + number(v.spread);
        out += ",\"gain\":" + pair({v.gainLeft, v.gainRight}) + ",\"level\":" + pair({v.levelLeft, v.levelRight});
        out += ",\"cutoff\":" + number(v.cutoff) + ",\"heard\":" + triple(v.heard);
        out += ",\"started\":" + std::to_string(v.startedAt) + ",\"arrived\":" + std::to_string(v.arrivedAt);
        out += ",\"reflections\":" + std::to_string(v.reflections) + "}";
    }
    return out + "]}";
}

float Engine::meter(const std::string &bus) const {
    const auto target = busNamed(bus);
    if (!state_->mixer || !target) return 0.0f;
    const auto status = state_->mixer->status();
    const auto &hold = status.buses[static_cast<std::size_t>(*target)].meter.hold;
    return std::max(hold[0], hold[1]);
}

int Engine::voices() const { return state_->mixer ? state_->mixer->status().voices : 0; }

std::string Engine::answer(const Words &words) {
    State &s = *state_;
    if (words.empty()) return failure(kUsage);
    const std::string &verb = words[0];
    if (verb == "status" && words.size() == 1) {
        std::string out = "{\"ok\":true,\"device\":" + quoted(s.deviceName);
        nx::DeviceStatus device;
        if (s.device) device = s.device->status();
        out += ",\"endpoint\":" + quoted(device.endpoint);
        out += ",\"running\":" + std::string(device.running ? "true" : "false");
        out += ",\"silent\":" + std::string(s.silent.load() ? "true" : "false");
        out += ",\"output\":" + std::string(s.silent.load() ? "0" : "1");
        out += ",\"rate\":" + std::to_string(device.sample_rate);
        out += ",\"channels\":" + std::to_string(device.channels);
        out += ",\"buffer\":" + std::to_string(device.buffer_size);
        out += ",\"latency\":" + number(device.latency);
        out += ",\"played\":" + std::to_string(device.frames);
        out += ",\"underruns\":" + std::to_string(device.underruns);
        if (s.mixer) {
            const MixerStatus m = s.mixer->status();
            out += ",\"frames\":" + std::to_string(m.frames);
            out += ",\"voices\":" + std::to_string(m.voices);
            out += ",\"fading\":" + std::to_string(m.fading);
            out += ",\"maxVoices\":" + std::to_string(m.maxVoices);
            out += ",\"started\":" + std::to_string(m.started);
            out += ",\"stolen\":" + std::to_string(m.stolen);
            out += ",\"rejected\":" + std::to_string(m.rejected);
            out += ",\"music\":" + std::to_string(m.decks);
            out += ",\"load\":" + number(m.load);
            out += ",\"buses\":{";
            for (int b = 0; b < kBuses; ++b) {
                const BusState &bus = m.buses[static_cast<std::size_t>(b)];
                if (b > 0) out += ",";
                out += quoted(std::string(busName(static_cast<Bus>(b)))) + ":{\"volume\":" + number(bus.volume) +
                       ",\"muted\":" + (bus.muted ? "true" : "false") + ",\"duck\":" + number(bus.duck) + ",\"peak\":" + pair(bus.meter.peak) +
                       ",\"rms\":" + pair(bus.meter.rms) + ",\"hold\":" + pair(bus.meter.hold) + "}";
            }
            out += "},\"reverb\":{\"size\":" + number(m.reverb.size) + ",\"decay\":" + number(m.reverb.decay) +
                   ",\"wet\":" + number(m.reverb.wet) + "}";
        }
        out += ",\"sounds\":[";
        bool first = true;
        for (const auto &[name, sound] : s.sounds) {
            out += (first ? "" : ",") + quoted(name);
            first = false;
        }
        return out + "]}";
    }
    if (verb == "sounds" && words.size() == 1) {
        std::string out = "{\"ok\":true,\"sounds\":[";
        bool first = true;
        for (const auto &[name, sound] : s.sounds) {
            out += (first ? "" : ",") + quoted(name);
            first = false;
        }
        out += "],\"music\":[";
        first = true;
        for (const auto &[name, music] : s.music) {
            out += (first ? "" : ",") + quoted(name);
            first = false;
        }
        return out + "]}";
    }
    if (!s.mixer) return failure("the audio device is not running");
    if (verb == "space" && words.size() == 1) return space();
    if (verb == "binaural" && words.size() == 2 && (words[1] == "on" || words[1] == "off")) {
        setBinaural(words[1] == "on");
        return "{\"ok\":true,\"rendering\":" + quoted(words[1] == "on" ? "binaural" : "stereo") + "}";
    }
    if (verb == "speakers" && words.size() == 2) {
        float degrees = 0;
        if (!parse(words[1], degrees) || degrees < 0 || degrees > 45) return failure("the half angle between the speakers is 0 to 45 degrees, 0 turns the widening off");
        setSpeakers(degrees);
        return "{\"ok\":true,\"speakers\":" + number(degrees) + "}";
    }
    if (verb == "play" && words.size() >= 2 && words.size() <= 4) {
        if (s.sounds.find(words[1]) == s.sounds.end()) return failure("no sound named " + words[1]);
        const std::string bus = words.size() >= 3 ? words[2] : "effects";
        if (!busNamed(bus) || bus == "master") return failure("no bus named " + bus);
        float volume = 1.0f;
        if (words.size() == 4 && (!parse(words[3], volume) || volume < 0.0f)) return failure("a volume is a number from 0");
        return "{\"ok\":true,\"voice\":" + std::to_string(play(words[1], bus, volume)) + ",\"at\":" + std::to_string(s.mixer->now()) + "}";
    }
    if (verb == "stop" && words.size() == 2) {
        if (words[1] == "all") {
            s.mixer->stopAll(0.02f);
            return "{\"ok\":true}";
        }
        float id = 0;
        if (!parse(words[1], id) || id < 1) return failure("usage: audio stop VOICE|all");
        s.mixer->stop(static_cast<VoiceId>(id), 0.02f);
        return "{\"ok\":true}";
    }
    if (verb == "volume" && words.size() == 3) {
        float volume = 0;
        if (!busNamed(words[1])) return failure("no bus named " + words[1]);
        if (!parse(words[2], volume) || volume < 0.0f) return failure("a volume is a number from 0");
        setBusVolume(words[1], volume);
        return "{\"ok\":true}";
    }
    if (verb == "mute" && words.size() == 3 && (words[2] == "on" || words[2] == "off")) {
        const auto bus = busNamed(words[1]);
        if (!bus) return failure("no bus named " + words[1]);
        s.mixer->setBusMute(*bus, words[2] == "on");
        return "{\"ok\":true}";
    }
    if (verb == "music" && (words.size() == 2 || words.size() == 3)) {
        float fade = 1.0f;
        if (words.size() == 3 && (!parse(words[2], fade) || fade < 0.0f)) return failure("a fade is a number of seconds");
        if (s.music.find(words[1]) == s.music.end()) return failure("no music named " + words[1]);
        if (!music(words[1], fade)) return failure(s.error);
        return "{\"ok\":true}";
    }
    return failure(kUsage);
}

}
