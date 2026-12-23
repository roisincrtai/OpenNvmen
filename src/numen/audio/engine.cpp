#include "audio/engine.hpp"

#include "audio/mixer.hpp"
#include "audio/synth.hpp"

#include "libnxdevice/nxdevice.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>

namespace numen::audio {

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
    "audio mute BUS on|off | audio music NAME [FADE] | audio sounds";

}

struct Engine::State {
    std::unique_ptr<Mixer> mixer;
    std::atomic<Mixer *> live{nullptr};
    std::atomic<bool> silent{false};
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

    ~State() {
        device.reset();
        live.store(nullptr);
    }

    int rate() const { return mixer ? mixer->sampleRate() : 48000; }
};

Engine::Engine() : state_(std::make_shared<State>()) {}

bool Engine::start(const std::string &device, int sampleRate, int bufferFrames) {
    State &s = *state_;
    if (s.device) return true;
    if (const char *quiet = std::getenv("NUMEN_AUDIO_SILENT"); quiet != nullptr && std::string(quiet) == "1") s.silent.store(true);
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
    MixerSettings settings;
    settings.sampleRate = status.sample_rate > 0 ? status.sample_rate : 48000;
    settings.blockSize = std::max(64, std::min(bufferFrames > 0 ? bufferFrames : 256, 1024));
    s.mixer = std::make_unique<Mixer>(settings);
    s.mixer->setBusReverbSend(Bus::Effects, 0.25f);
    s.mixer->setBusReverbSend(Bus::Ambience, 0.15f);
    s.mixer->setBusReverbSend(Bus::Voice, 0.1f);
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
}

void Engine::setListener(float x, float y, float z, float forwardX, float forwardY, float forwardZ) {
    if (!state_->mixer) return;
    Listener listener;
    listener.position = {x, y, z};
    listener.forward = {forwardX, forwardY, forwardZ};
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
    if (state_->mixer) state_->mixer->update();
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
