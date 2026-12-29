#include "audio/mixer.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <thread>

namespace nvmen::audio {

namespace {

constexpr std::array<std::string_view, kBuses> kBusNames{"master", "music", "effects", "voice", "ambience"};
constexpr double kOne = 4294967296.0;
constexpr std::size_t kPendingCapacity = 1024;
constexpr float kHalfPi = 1.57079632679489661923f;
constexpr float kCentre = 0.70710678f;
constexpr float kHeard = 1e-5f;
constexpr float kDelaySlew = 0.5f;

float cubic(float xm1, float x0, float x1, float x2, float f) {
    return x0 + 0.5f * f * (x1 - xm1 + f * (2.0f * xm1 - 5.0f * x0 + 4.0f * x1 - x2 + f * (3.0f * (x0 - x1) + x2 - xm1)));
}

float onePole(float seconds, int rate) {
    if (seconds <= 0.0f) return 0.0f;
    return std::exp(-1.0f / (seconds * static_cast<float>(rate)));
}

float deckGain(Crossfade curve, float progress) {
    return curve == Crossfade::Linear ? progress : std::sin(progress * kHalfPi);
}

}

std::string_view busName(Bus bus) { return kBusNames[static_cast<std::size_t>(bus)]; }

std::optional<Bus> busNamed(std::string_view name) {
    for (std::size_t i = 0; i < kBusNames.size(); ++i)
        if (kBusNames[i] == name) return static_cast<Bus>(i);
    return std::nullopt;
}

Mixer::Mixer(const MixerSettings &settings)
    : settings_(settings), commands_(settings.queueSize), replies_(settings.queueSize), reverb_(settings.sampleRate),
      outside_(settings.outside) {
    settings_.blockSize = std::clamp(settings_.blockSize, 16, 4096);
    settings_.maxVoices = std::clamp(settings_.maxVoices, 1, 4096);
    pending_.reserve(kPendingCapacity);
    voices_.resize(static_cast<std::size_t>(settings_.maxVoices + 16));
    published_ = std::make_unique<std::atomic<VoiceId>[]>(voices_.size());
    for (std::size_t i = 0; i < voices_.size(); ++i) published_[i].store(0);
    const auto block = static_cast<std::size_t>(settings_.blockSize);
    for (auto &b : busBuffers_) b.assign(block, 0.0f);
    generated_.assign(block, 0.0f);
    {
        std::vector<float> silence(block, 0.0f);
        auto carrier = makeSound(settings_.sampleRate, 1, silence);
        if (carrier) {
            carrier->name = "generator";
            carrier->loopStart = 0;
            carrier->maxVoices = 0;
        }
        carrier_ = carrier;
    }
    for (auto *group : {&sendBuffer_, &wetBuffer_, &deckBuffer_})
        for (auto &b : *group) b.assign(block, 0.0f);
    for (auto &bus : buses_) bus.compressor.configure({}, settings_.sampleRate);
    for (auto &bus : busPublished_)
        for (auto &v : bus) v.store(0.0f);
    rendering_ = settings_.rendering;
    renderingPublished_.store(static_cast<int>(rendering_));
    const int lines = std::clamp(settings_.delayLines, 0, 256);
    lineFrames_ = std::max(static_cast<int>(std::lround(std::clamp(settings_.maxDelay, 0.05f, 30.0f) * static_cast<float>(settings_.sampleRate))), 64);
    lines_.resize(static_cast<std::size_t>(lines));
    for (auto &line : lines_) line.assign(static_cast<std::size_t>(lineFrames_), 0.0f);
    lineBusy_.assign(static_cast<std::size_t>(lines), false);
    spatialPublished_ = std::make_unique<Published[]>(voices_.size());
    retune();
}

Mixer::~Mixer() = default;

void Mixer::flush() {
    std::size_t sent = 0;
    while (sent < overflow_.size() && commands_.push(overflow_[sent])) ++sent;
    overflow_.erase(overflow_.begin(), overflow_.begin() + static_cast<std::ptrdiff_t>(sent));
}

void Mixer::send(const Command &command) {
    if (!overflow_.empty()) flush();
    if (overflow_.empty() && commands_.push(command)) return;
    overflow_.push_back(command);
    deferred_.fetch_add(1);
}

VoiceId Mixer::play(const std::shared_ptr<const Sound> &sound, const PlayOptions &options) {
    if (!sound || sound->frames() == 0) return 0;
    std::lock_guard lock(sending_);
    if (std::find(sounds_.begin(), sounds_.end(), sound) == sounds_.end()) sounds_.push_back(sound);
    Command c;
    c.kind = Kind::Play;
    c.at = options.at;
    c.voice = nextVoice_++;
    c.sound = sound.get();
    c.bus = options.bus;
    c.options = options;
    send(c);
    return c.voice;
}

VoiceId Mixer::play(const std::shared_ptr<Generator> &generator, const PlayOptions &options) {
    if (!generator || !carrier_) return 0;
    std::lock_guard lock(sending_);
    Command c;
    c.kind = Kind::Play;
    c.at = options.at;
    c.voice = nextVoice_++;
    c.sound = carrier_.get();
    c.generator = generator.get();
    c.bus = options.bus;
    c.options = options;
    c.options.loop = true;
    c.options.offset = 0;
    generators_.emplace_back(c.voice, generator);
    send(c);
    return c.voice;
}

void Mixer::post(const Command &command) {
    std::lock_guard lock(sending_);
    send(command);
}

void Mixer::stop(VoiceId voice, float fade, Time at) { post({.kind = Kind::Stop, .at = at, .voice = voice, .values = {fade}}); }
void Mixer::stopAll(float fade, Time at) { post({.kind = Kind::StopAll, .at = at, .values = {fade}}); }
void Mixer::setVolume(VoiceId voice, float volume, Time at) { post({.kind = Kind::Volume, .at = at, .voice = voice, .values = {volume}}); }
void Mixer::setPitch(VoiceId voice, float pitch, Time at) { post({.kind = Kind::Pitch, .at = at, .voice = voice, .values = {pitch}}); }
void Mixer::setPan(VoiceId voice, float pan, Time at) { post({.kind = Kind::Pan, .at = at, .voice = voice, .values = {pan}}); }

void Mixer::setEmitter(VoiceId voice, const Emitter &emitter, Time at) {
    Command c{.kind = Kind::Emitter, .at = at, .voice = voice};
    c.options.emitter = emitter;
    post(c);
}

void Mixer::move(VoiceId voice, Vec3 position, Vec3 velocity, Time at) {
    Command c{.kind = Kind::Move, .at = at, .voice = voice};
    c.options.emitter.position = position;
    c.options.emitter.velocity = velocity;
    post(c);
}

void Mixer::setOcclusion(VoiceId voice, float occlusion, Time at) {
    post({.kind = Kind::Occlusion, .at = at, .voice = voice, .values = {occlusion}});
}

void Mixer::setListener(const Listener &listener, Time at) { post({.kind = Kind::Listener, .at = at, .listener = listener}); }

void Mixer::setRendering(Rendering rendering, Time at) {
    renderingPublished_.store(static_cast<int>(rendering));
    post({.kind = Kind::Rendering, .at = at, .index = static_cast<int>(rendering)});
}

VoiceStatus Mixer::statusAt(std::size_t i) const {
    const Published &p = spatialPublished_[i];
    VoiceStatus out;
    out.id = published_[i].load(std::memory_order_relaxed);
    const int flags = p.flags.load();
    out.spatial = (flags & 1) != 0;
    out.delayed = (flags & 2) != 0;
    out.delay = p.delay.load();
    out.distance = p.distance.load();
    out.spread = p.spread.load();
    out.gainLeft = p.gainLeft.load();
    out.gainRight = p.gainRight.load();
    out.levelLeft = p.levelLeft.load();
    out.levelRight = p.levelRight.load();
    out.cutoff = p.cutoff.load();
    out.heard = {p.x.load(), p.y.load(), p.z.load()};
    out.startedAt = p.startedAt.load();
    out.arrivedAt = p.arrivedAt.load();
    out.reflections = p.reflections.load();
    return out;
}

std::optional<VoiceStatus> Mixer::voiceStatus(VoiceId voice) const {
    if (voice == 0) return std::nullopt;
    for (std::size_t i = 0; i < voices_.size(); ++i) {
        if (published_[i].load(std::memory_order_relaxed) != voice) continue;
        VoiceStatus out = statusAt(i);
        if (out.id == voice) return out;
    }
    return std::nullopt;
}

std::vector<VoiceStatus> Mixer::spatialVoices() const {
    std::vector<VoiceStatus> out;
    for (std::size_t i = 0; i < voices_.size(); ++i) {
        if (published_[i].load(std::memory_order_relaxed) == 0) continue;
        VoiceStatus v = statusAt(i);
        if (v.id != 0 && v.spatial) out.push_back(v);
    }
    std::sort(out.begin(), out.end(), [](const VoiceStatus &a, const VoiceStatus &b) { return a.id < b.id; });
    return out;
}

void Mixer::setBusVolume(Bus bus, float volume, float ramp, Time at) {
    post({.kind = Kind::BusVolume, .at = at, .bus = bus, .values = {volume, ramp}});
}

void Mixer::setBusMute(Bus bus, bool muted, Time at) {
    post({.kind = Kind::BusMute, .at = at, .bus = bus, .values = {muted ? 1.0f : 0.0f}});
}

void Mixer::setBusFilter(Bus bus, FilterKind kind, float cutoff, float q, Time at) {
    post({.kind = Kind::BusFilter, .at = at, .bus = bus, .values = {cutoff, q}, .index = static_cast<int>(kind)});
}

void Mixer::setBusCompressor(Bus bus, const CompressorSettings &settings, Time at) {
    post({.kind = Kind::BusCompressor, .at = at, .bus = bus, .compressor = settings});
}

void Mixer::setBusReverbSend(Bus bus, float amount, Time at) { post({.kind = Kind::BusSend, .at = at, .bus = bus, .values = {amount}}); }
void Mixer::setDucking(Bus bus, const Ducking &ducking, Time at) { post({.kind = Kind::Duck, .at = at, .bus = bus, .ducking = ducking}); }

void Mixer::setReverb(const ReverbSettings &outside, Time at) {
    Command c{.kind = Kind::Reverb, .at = at};
    c.zone.settings = outside;
    post(c);
}

void Mixer::setZones(std::span<const ReverbZone> zones, Time at) {
    const int count = std::min(static_cast<int>(zones.size()), kMaxZones);
    std::lock_guard lock(sending_);
    for (int i = 0; i < count; ++i) {
        Command c;
        c.kind = Kind::Zone;
        c.at = at;
        c.index = i;
        c.zone = zones[static_cast<std::size_t>(i)];
        send(c);
    }
    Command c;
    c.kind = Kind::ZoneCount;
    c.at = at;
    c.index = count;
    send(c);
}

void Mixer::playMusic(const std::shared_ptr<MusicStream> &stream, float fade, Time at, Crossfade curve, float volume) {
    if (!stream) return;
    std::lock_guard lock(sending_);
    streams_.push_back(stream);
    Command c;
    c.kind = Kind::Music;
    c.at = at;
    c.stream = stream.get();
    c.values[0] = fade;
    c.values[1] = volume;
    c.index = static_cast<int>(curve);
    send(c);
}

void Mixer::stopMusic(float fade, Time at) { post({.kind = Kind::StopMusic, .at = at, .values = {fade}}); }

void Mixer::forget(const std::shared_ptr<const Sound> &sound) {
    if (!sound) return;
    std::lock_guard lock(sending_);
    auto it = std::find(sounds_.begin(), sounds_.end(), sound);
    if (it == sounds_.end()) return;
    forgotten_.push_back(*it);
    sounds_.erase(it);
    Command c;
    c.kind = Kind::Forget;
    c.sound = sound.get();
    send(c);
}

void Mixer::update() {
    std::lock_guard lock(sending_);
    flush();
    std::erase_if(generators_, [&](const auto &g) { return !playing(g.first); });
    Reply reply;
    while (replies_.pop(reply)) {
        if (reply.kind == ReplyKind::Forgotten) {
            auto it = std::find_if(forgotten_.begin(), forgotten_.end(), [&](const auto &s) { return s.get() == reply.pointer; });
            if (it != forgotten_.end()) forgotten_.erase(it);
        } else {
            auto it = std::find_if(streams_.begin(), streams_.end(), [&](const auto &s) { return s.get() == reply.pointer; });
            if (it != streams_.end()) streams_.erase(it);
        }
    }
}

std::size_t Mixer::held() const {
    std::lock_guard lock(sending_);
    return sounds_.size() + forgotten_.size() + streams_.size();
}

bool Mixer::playing(VoiceId voice) const {
    if (voice == 0) return false;
    while (true) {
        const std::uint64_t edition = edition_.load();
        if (edition % 2 != 0) {
            std::this_thread::yield();
            continue;
        }
        bool found = voice > handled_.load();
        for (std::size_t i = 0; !found && i < waiting_.size(); ++i) found = waiting_[i].load() == voice;
        for (std::size_t i = 0; !found && i < voices_.size(); ++i) found = published_[i].load() == voice;
        if (edition_.load() == edition) return found;
    }
}

MixerStatus Mixer::status() const {
    MixerStatus s;
    s.frames = now();
    s.sampleRate = settings_.sampleRate;
    s.voices = voicesActive_.load();
    s.fading = voicesFading_.load();
    s.maxVoices = settings_.maxVoices;
    s.decks = decksActive_.load();
    s.started = started_.load();
    s.stolen = stolen_.load();
    s.rejected = rejected_.load();
    s.deferred = deferred_.load();
    s.load = load_.load();
    s.renderMicroseconds = renderMicroseconds_.load();
    for (std::size_t b = 0; b < kBuses; ++b) {
        const auto &p = busPublished_[b];
        BusState &out = s.buses[b];
        out.volume = p[0].load();
        out.muted = p[1].load() != 0.0f;
        out.duck = p[2].load();
        out.reduction = p[3].load();
        out.meter.peak = {p[4].load(), p[5].load()};
        out.meter.rms = {p[6].load(), p[7].load()};
        out.meter.hold = {p[8].load(), p[9].load()};
    }
    s.reverb = {reverbPublished_[0].load(), reverbPublished_[1].load(), reverbPublished_[2].load(),
                reverbPublished_[3].load(), reverbPublished_[4].load(), reverbPublished_[5].load()};
    s.rendering = rendering();
    s.delayLines = static_cast<int>(lines_.size());
    s.delayLinesUsed = linesUsed_.load();
    return s;
}

Mixer::Voice *Mixer::find(VoiceId id) {
    if (id == 0) return nullptr;
    for (auto &v : voices_)
        if (v.id == id && v.state != VoiceState::Free) return &v;
    return nullptr;
}

int Mixer::active() const {
    int n = 0;
    for (const auto &v : voices_)
        if (v.state == VoiceState::Playing) ++n;
    return n;
}

void Mixer::release(Voice &voice, float seconds) {
    if (seconds <= 0.0f || voice.fade <= 0.0f) {
        voice.state = VoiceState::Free;
        return;
    }
    voice.state = VoiceState::Stopping;
    voice.fadeStep = -1.0f / (seconds * static_cast<float>(settings_.sampleRate));
}

Mixer::Voice *Mixer::claim(const Command &command) {
    const Sound *sound = command.sound;
    if (sound->maxVoices > 0) {
        Voice *victim = nullptr;
        int count = 0;
        for (auto &v : voices_) {
            if (v.state != VoiceState::Playing || v.sound != sound) continue;
            ++count;
            const bool better = victim == nullptr ||
                                (sound->steal == Steal::Quietest ? (v.level < victim->level || (v.level == victim->level && v.serial < victim->serial))
                                                                 : v.serial < victim->serial);
            if (better) victim = &v;
        }
        if (count >= sound->maxVoices) {
            if (sound->steal == Steal::None || victim == nullptr) return nullptr;
            release(*victim, settings_.stealFade);
            stolen_.fetch_add(1);
        }
    }
    if (active() >= settings_.maxVoices) {
        Voice *victim = nullptr;
        for (auto &v : voices_) {
            if (v.state != VoiceState::Playing || v.priority > command.options.priority) continue;
            if (victim == nullptr || v.priority < victim->priority || (v.priority == victim->priority && v.serial < victim->serial)) victim = &v;
        }
        if (victim == nullptr) return nullptr;
        release(*victim, settings_.stealFade);
        stolen_.fetch_add(1);
    }
    Voice *slot = nullptr;
    for (auto &v : voices_) {
        if (v.state == VoiceState::Free) {
            slot = &v;
            break;
        }
        if (v.state == VoiceState::Stopping && (slot == nullptr || v.fade < slot->fade)) slot = &v;
    }
    return slot;
}

void Mixer::startVoice(const Command &c) {
    reached_ = std::max(reached_, c.voice);
    Voice *slot = claim(c);
    if (slot == nullptr) {
        rejected_.fetch_add(1);
        return;
    }
    Voice &v = *slot;
    const PlayOptions &o = c.options;
    freeLine(v);
    v = Voice{};
    v.ears.configure(settings_.head, settings_.sampleRate);
    v.id = c.voice;
    v.state = VoiceState::Playing;
    v.sound = c.sound;
    v.generator = c.generator;
    v.bus = o.bus == Bus::Master ? Bus::Effects : o.bus;
    const std::int64_t start = std::clamp<std::int64_t>(o.offset, 0, std::max<std::int64_t>(c.sound->frames() - 1, 0));
    v.position = static_cast<std::uint64_t>(start) << 32;
    v.volume = o.volume;
    v.pitch = std::max(o.pitch, 0.0f);
    v.pan = std::clamp(o.pan, -1.0f, 1.0f);
    v.send = std::max(o.reverbSend, 0.0f);
    v.loop = o.loop;
    v.priority = o.priority;
    v.serial = ++serial_;
    v.emitter = o.emitter;
    if (o.fadeIn > 0.0f) {
        v.fade = 0.0f;
        v.fadeStep = 1.0f / (o.fadeIn * static_cast<float>(settings_.sampleRate));
    }
    started_.fetch_add(1);
}

void Mixer::retune() {
    const ReverbSettings target = blendZones(std::span<const ReverbZone>(zones_.data(), static_cast<std::size_t>(zoneCount_)),
                                             listener_.position, outside_);
    reverb_.configure(target);
    const std::span<const ReverbZone> zones(zones_.data(), static_cast<std::size_t>(zoneCount_));
    room_ = roomOf(zones, listener_.position);
    roomWeight_ = room_ >= 0 ? zoneWeight(zones_[static_cast<std::size_t>(room_)], listener_.position) : 0.0f;
    const ReverbSettings &r = reverb_.settings();
    reverbPublished_[0].store(r.size);
    reverbPublished_[1].store(r.decay);
    reverbPublished_[2].store(r.damping);
    reverbPublished_[3].store(r.preDelay);
    reverbPublished_[4].store(r.wet);
    reverbPublished_[5].store(r.diffusion);
}

void Mixer::apply(const Command &c) {
    switch (c.kind) {
    case Kind::Play: startVoice(c); return;
    case Kind::Stop:
        if (Voice *v = find(c.voice)) {
            if (c.values[0] > 0.0f && v->placed && v->emitter.delay && v->state == VoiceState::Playing && v->fade > 0.0f && !v->sourceDone) {
                v->state = VoiceState::Stopping;
                v->stopStep = -1.0f / (c.values[0] * static_cast<float>(settings_.sampleRate));
                v->stopAfter = std::max<std::int64_t>(1, static_cast<std::int64_t>(std::llround(v->base + v->lineDelay)));
            } else {
                release(*v, c.values[0]);
            }
        }
        return;
    case Kind::StopAll:
        for (auto &v : voices_)
            if (v.state != VoiceState::Free) release(v, c.values[0]);
        return;
    case Kind::Volume:
        if (Voice *v = find(c.voice)) v->volume = c.values[0];
        return;
    case Kind::Pitch:
        if (Voice *v = find(c.voice)) v->pitch = std::max(c.values[0], 0.0f);
        return;
    case Kind::Pan:
        if (Voice *v = find(c.voice)) v->pan = std::clamp(c.values[0], -1.0f, 1.0f);
        return;
    case Kind::Emitter:
        if (Voice *v = find(c.voice)) v->emitter = c.options.emitter;
        return;
    case Kind::Move:
        if (Voice *v = find(c.voice)) {
            v->emitter.position = c.options.emitter.position;
            v->emitter.velocity = c.options.emitter.velocity;
        }
        return;
    case Kind::Occlusion:
        if (Voice *v = find(c.voice)) v->emitter.occlusion = std::clamp(c.values[0], 0.0f, 1.0f);
        return;
    case Kind::Listener:
        listener_ = c.listener;
        retune();
        return;
    case Kind::BusVolume: {
        BusMix &b = buses_[static_cast<std::size_t>(c.bus)];
        b.target = std::max(c.values[0], 0.0f);
        b.rampLeft = static_cast<int>(std::lround(std::max(c.values[1], 0.0f) * static_cast<float>(settings_.sampleRate)));
        if (b.rampLeft <= 0) {
            b.volume = b.target;
            b.step = 0;
        } else {
            b.step = (b.target - b.volume) / static_cast<float>(b.rampLeft);
        }
        return;
    }
    case Kind::BusMute: buses_[static_cast<std::size_t>(c.bus)].muted = c.values[0] != 0.0f; return;
    case Kind::BusFilter: {
        BusMix &b = buses_[static_cast<std::size_t>(c.bus)];
        const auto kind = static_cast<FilterKind>(c.index);
        if (kind != b.filter) {
            for (auto &f : b.filters) f.reset();
        }
        b.filter = kind;
        const auto coefficients = BiquadCoefficients::make(kind, settings_.sampleRate, c.values[0], c.values[1]);
        for (auto &f : b.filters) f.set(coefficients);
        return;
    }
    case Kind::BusCompressor: buses_[static_cast<std::size_t>(c.bus)].compressor.configure(c.compressor, settings_.sampleRate); return;
    case Kind::BusSend: buses_[static_cast<std::size_t>(c.bus)].send = std::max(c.values[0], 0.0f); return;
    case Kind::Duck: buses_[static_cast<std::size_t>(c.bus)].ducking = c.ducking; return;
    case Kind::Reverb:
        outside_ = c.zone.settings;
        retune();
        return;
    case Kind::Zone:
        if (c.index >= 0 && c.index < kMaxZones) zones_[static_cast<std::size_t>(c.index)] = c.zone;
        return;
    case Kind::ZoneCount:
        zoneCount_ = std::clamp(c.index, 0, kMaxZones);
        retune();
        return;
    case Kind::Music: {
        const float fade = c.values[0];
        const float step = fade > 0.0f ? 1.0f / (fade * static_cast<float>(settings_.sampleRate)) : 0.0f;
        Deck *slot = nullptr;
        for (auto &d : decks_) {
            if (!d.active) {
                if (slot == nullptr) slot = &d;
                continue;
            }
            d.target = 0.0f;
            d.step = step;
            if (step == 0.0f) {
                d.active = false;
                replies_.push({ReplyKind::MusicDone, d.stream});
            }
        }
        if (slot == nullptr) {
            slot = &decks_[0];
            for (auto &d : decks_)
                if (d.progress < slot->progress) slot = &d;
            replies_.push({ReplyKind::MusicDone, slot->stream});
        }
        *slot = Deck{c.stream, true, c.values[1], step > 0.0f ? 0.0f : 1.0f, step, 1.0f, static_cast<Crossfade>(c.index)};
        return;
    }
    case Kind::StopMusic: {
        const float fade = c.values[0];
        for (auto &d : decks_) {
            if (!d.active) continue;
            d.target = 0.0f;
            d.step = fade > 0.0f ? 1.0f / (fade * static_cast<float>(settings_.sampleRate)) : 0.0f;
            if (d.step == 0.0f) {
                d.active = false;
                replies_.push({ReplyKind::MusicDone, d.stream});
            }
        }
        return;
    }
    case Kind::Forget:
        for (auto &v : voices_)
            if (v.sound == c.sound) v.state = VoiceState::Free;
        replies_.push({ReplyKind::Forgotten, c.sound});
        return;
    case Kind::Rendering: rendering_ = static_cast<Rendering>(std::clamp(c.index, 0, 1)); return;
    }
}

void Mixer::renderVoice(Voice &v, int count) {
    const Sound &s = *v.sound;
    float gain = v.volume;
    float pitch = v.pitch;
    float left = 1, right = 1;
    float cutoff = 0;
    const bool spatial = v.emitter.enabled;
    if (spatial) {
        const Placement p = place(listener_, v.emitter, settings_.speedOfSound);
        v.placement = p;
        gain *= p.gain;
        pitch *= p.pitch;
        left = p.pan.left;
        right = p.pan.right;
        cutoff = p.cutoff;
    } else if (s.channels == 1) {
        const PanGains p = equalPower(v.pan);
        left = p.left;
        right = p.right;
    } else {
        left = v.pan <= 0.0f ? 1.0f : 1.0f - v.pan;
        right = v.pan >= 0.0f ? 1.0f : 1.0f + v.pan;
    }
    const float targetLeft = gain * left, targetRight = gain * right;
    if (v.fresh) {
        v.gainLeft = v.targetLeft = targetLeft;
        v.gainRight = v.targetRight = targetRight;
        v.rampLeft = 0;
        v.fresh = false;
    } else if (targetLeft != v.targetLeft || targetRight != v.targetRight) {
        v.targetLeft = targetLeft;
        v.targetRight = targetRight;
        v.rampLeft = kGainRamp;
        v.stepLeft = (targetLeft - v.gainLeft) / static_cast<float>(kGainRamp);
        v.stepRight = (targetRight - v.gainRight) / static_cast<float>(kGainRamp);
    }
    if (cutoff > 0.0f) {
        if (std::fabs(cutoff - v.cutoff) > 0.5f) {
            const auto coefficients = BiquadCoefficients::lowPass(settings_.sampleRate, cutoff, 0.70710678);
            for (auto &f : v.lowpass) f.set(coefficients);
            v.cutoff = cutoff;
        }
    } else if (v.cutoff != 0.0f) {
        v.cutoff = 0.0f;
        for (auto &f : v.lowpass) f.reset();
    }
    const bool filtered = v.cutoff > 0.0f;
    if (v.generator) {
        std::fill(generated_.begin(), generated_.begin() + count, 0.0f);
        v.generator->render(generated_.data(), count, settings_.sampleRate);
        pitch = 1.0f;
    }
    const auto step = static_cast<std::uint64_t>(std::llround(static_cast<double>(pitch) * s.sampleRate / settings_.sampleRate * kOne));
    const std::int64_t end = v.loop ? s.loopEndFrame() : s.frames();
    const std::int64_t loopStart = std::clamp<std::int64_t>(s.loopStart, 0, std::max<std::int64_t>(end - 1, 0));
    const std::int64_t loopLength = end - loopStart;
    const bool stereo = s.channels == 2;
    const float *planeLeft = s.samples[0].data();
    const float *planeRight = stereo ? s.samples[1].data() : planeLeft;
    const std::int64_t frames = s.frames();
    auto fetch = [&](const float *plane, std::int64_t i) {
        if (v.loop && i >= end) i -= loopLength;
        if (i < 0 || i >= frames) return 0.0f;
        return plane[static_cast<std::size_t>(i)];
    };
    const std::size_t b = static_cast<std::size_t>(v.bus) * 2;
    float *outLeft = busBuffers_[b].data();
    float *outRight = busBuffers_[b + 1].data();
    float *sendLeft = sendBuffer_[0].data();
    float *sendRight = sendBuffer_[1].data();
    const float voiceSend = v.send;
    float gl = v.gainLeft, gr = v.gainRight;
    float peak = 0.0f;
    for (int i = 0; i < count; ++i) {
        const auto index = static_cast<std::int64_t>(v.position >> 32);
        const auto fraction = static_cast<std::uint32_t>(v.position & 0xffffffffu);
        float a, c;
        if (fraction == 0) {
            a = fetch(planeLeft, index);
            c = stereo ? fetch(planeRight, index) : a;
        } else {
            const float f = static_cast<float>(fraction / kOne);
            a = cubic(fetch(planeLeft, index - 1), fetch(planeLeft, index), fetch(planeLeft, index + 1), fetch(planeLeft, index + 2), f);
            c = stereo ? cubic(fetch(planeRight, index - 1), fetch(planeRight, index), fetch(planeRight, index + 1), fetch(planeRight, index + 2), f)
                       : a;
        }
        if (spatial && stereo) a = c = 0.5f * (a + c);
        if (v.generator) a = c = generated_[static_cast<std::size_t>(i)];
        if (filtered) {
            a = v.lowpass[0].process(a);
            c = stereo && !spatial ? v.lowpass[1].process(c) : a;
        }
        const float envelope = v.fade;
        if (v.fadeStep != 0.0f) {
            v.fade += v.fadeStep;
            if (v.fade >= 1.0f) {
                v.fade = 1.0f;
                v.fadeStep = 0.0f;
            }
        }
        if (v.rampLeft > 0) {
            if (--v.rampLeft == 0) {
                gl = v.targetLeft;
                gr = v.targetRight;
            } else {
                gl += v.stepLeft;
                gr += v.stepRight;
            }
        }
        const float l = a * gl * envelope;
        const float r = c * gr * envelope;
        outLeft[i] += l;
        outRight[i] += r;
        if (voiceSend > 0.0f) {
            sendLeft[i] += l * voiceSend;
            sendRight[i] += r * voiceSend;
        }
        peak = std::max(peak, std::max(std::fabs(l), std::fabs(r)));
        if (v.state == VoiceState::Stopping && v.fade <= 0.0f) {
            v.state = VoiceState::Free;
            break;
        }
        v.position += step;
        if (static_cast<std::int64_t>(v.position >> 32) >= end) {
            if (v.loop && loopLength > 0) {
                v.position -= static_cast<std::uint64_t>(loopLength) << 32;
            } else {
                v.state = VoiceState::Free;
                break;
            }
        }
    }
    v.gainLeft = gl;
    v.gainRight = gr;
    v.level = peak;
}

bool Mixer::advanced(const Voice &v) const {
    return v.emitter.enabled && (v.emitter.delay || rendering_ == Rendering::Binaural || v.line >= 0 || v.wait > 0 || v.sourceDone);
}

int Mixer::claimLine() {
    for (std::size_t i = 0; i < lines_.size(); ++i) {
        if (lineBusy_[i]) continue;
        lineBusy_[i] = true;
        std::fill(lines_[i].begin(), lines_[i].end(), 0.0f);
        linesUsed_.fetch_add(1);
        return static_cast<int>(i);
    }
    return -1;
}

void Mixer::freeLine(Voice &v) {
    if (v.line < 0) return;
    lineBusy_[static_cast<std::size_t>(v.line)] = false;
    linesUsed_.fetch_sub(1);
    v.line = -1;
}

void Mixer::renderSpatial(Voice &v, int count) {
    const Sound &s = *v.sound;
    const float rate = static_cast<float>(settings_.sampleRate);
    const Placement p = place(listener_, v.emitter, settings_.speedOfSound);
    v.placement = p;
    const float desired = p.delay * rate;
    const float longest = static_cast<float>(lineFrames_ - 4);
    if (!v.placed) {
        v.placed = true;
        v.startedAt = mixFrame_;
        if (v.emitter.delay && v.line < 0) v.line = claimLine();
        if (v.line >= 0) {
            const float margin = std::min(desired, 0.5f * static_cast<float>(lineFrames_));
            v.wait = static_cast<std::int64_t>(std::floor(desired - margin));
        } else {
            v.wait = v.emitter.delay ? static_cast<std::int64_t>(std::llround(desired)) : 0;
        }
        v.base = static_cast<double>(v.wait);
        v.lineDelay = std::clamp(desired - static_cast<float>(v.base), 2.0f, longest);
    }
    const bool lined = v.line >= 0;
    const float slew = kDelaySlew * static_cast<float>(std::max(count, 1));
    const float targetDelay = std::clamp(std::clamp(desired - static_cast<float>(v.base), 2.0f, longest), v.lineDelay - slew, v.lineDelay + slew);
    const float delayStep = (targetDelay - v.lineDelay) / static_cast<float>(std::max(count, 1));
    const bool binauralMode = rendering_ == Rendering::Binaural;
    float gain = v.volume * p.gain;
    float left, right;
    if (binauralMode) {
        left = right = gain * kCentre;
        v.ears.place(binaural(settings_.head, directionOf(listener_, p.heard), p.spread), count);
    } else {
        left = gain * p.pan.left;
        right = gain * p.pan.right;
    }
    if (v.fresh) {
        v.gainLeft = v.targetLeft = left;
        v.gainRight = v.targetRight = right;
        v.rampLeft = 0;
        v.fresh = false;
    } else if (left != v.targetLeft || right != v.targetRight) {
        v.targetLeft = left;
        v.targetRight = right;
        v.rampLeft = kGainRamp;
        v.stepLeft = (left - v.gainLeft) / static_cast<float>(kGainRamp);
        v.stepRight = (right - v.gainRight) / static_cast<float>(kGainRamp);
    }
    const float cutoff = p.cutoff;
    if (cutoff > 0.0f) {
        if (std::fabs(cutoff - v.cutoff) > 0.5f) {
            const auto coefficients = BiquadCoefficients::lowPass(settings_.sampleRate, cutoff, 0.70710678);
            for (auto &f : v.lowpass) f.set(coefficients);
            v.cutoff = cutoff;
        }
    } else if (v.cutoff != 0.0f) {
        v.cutoff = 0.0f;
        for (auto &f : v.lowpass) f.reset();
    }
    const bool filtered = v.cutoff > 0.0f;
    v.taps = 0;
    if (lined && room_ >= 0 && v.emitter.walls) {
        std::array<Reflection, kReflections> found;
        const int n = reflections(zones_[static_cast<std::size_t>(room_)], roomWeight_, listener_.position, p.heard, settings_.speedOfSound, found);
        for (int k = 0; k < n; ++k) {
            const Reflection &r = found[static_cast<std::size_t>(k)];
            const float d = r.delay * rate - static_cast<float>(v.base);
            if (d < 2.0f || d > longest - 64.0f) continue;
            const auto t = static_cast<std::size_t>(v.taps++);
            v.tapDelay[t] = d;
            v.tapLag[t] = 0.0f;
            if (binauralMode) {
                const BinauralCues cues = binaural(settings_.head, directionOf(listener_, r.image), 0.0f);
                v.tapLag[t] = (cues.right.delay - cues.left.delay) * rate;
                v.tapLeft[t] = gain * r.gain * kCentre * std::sqrt(0.5f * cues.left.shadow);
                v.tapRight[t] = gain * r.gain * kCentre * std::sqrt(0.5f * cues.right.shadow);
            } else {
                const PanGains pan = equalPower(panOf(listener_, r.image));
                v.tapLeft[t] = gain * r.gain * pan.left;
                v.tapRight[t] = gain * r.gain * pan.right;
            }
        }
    }
    if (v.generator) {
        std::fill(generated_.begin(), generated_.begin() + count, 0.0f);
        v.generator->render(generated_.data(), count, settings_.sampleRate);
    }
    const float pitch = v.generator ? 1.0f : v.pitch * (lined ? 1.0f : p.pitch);
    const auto step = static_cast<std::uint64_t>(std::llround(static_cast<double>(pitch) * s.sampleRate / settings_.sampleRate * kOne));
    const std::int64_t end = v.loop ? s.loopEndFrame() : s.frames();
    const std::int64_t loopStart = std::clamp<std::int64_t>(s.loopStart, 0, std::max<std::int64_t>(end - 1, 0));
    const std::int64_t loopLength = end - loopStart;
    const bool stereo = s.channels == 2;
    const float *planeLeft = s.samples[0].data();
    const float *planeRight = stereo ? s.samples[1].data() : planeLeft;
    const std::int64_t frames = s.frames();
    auto fetch = [&](const float *plane, std::int64_t i) {
        if (v.loop && i >= end) i -= loopLength;
        if (i < 0 || i >= frames) return 0.0f;
        return plane[static_cast<std::size_t>(i)];
    };
    float *buffer = lined ? lines_[static_cast<std::size_t>(v.line)].data() : nullptr;
    const auto size = static_cast<std::int64_t>(lineFrames_);
    auto tap = [&](float delay) {
        const double position = static_cast<double>(v.lineCursor) - static_cast<double>(delay);
        const double whole = std::floor(position);
        const auto i = static_cast<std::int64_t>(whole);
        const float f = static_cast<float>(position - whole);
        auto at = [&](std::int64_t k) {
            if (k < 0) k += size;
            if (k >= size) k -= size;
            return buffer[static_cast<std::size_t>(k)];
        };
        return cubic(at(i - 1), at(i), at(i + 1), at(i + 2), f);
    };
    const std::size_t b = static_cast<std::size_t>(v.bus) * 2;
    float *outLeft = busBuffers_[b].data();
    float *outRight = busBuffers_[b + 1].data();
    float *sendLeft = sendBuffer_[0].data();
    float *sendRight = sendBuffer_[1].data();
    const float voiceSend = v.send;
    float gl = v.gainLeft, gr = v.gainRight;
    float peakLeft = 0.0f, peakRight = 0.0f;
    for (int i = 0; i < count; ++i) {
        float x = 0.0f, extraLeft = 0.0f, extraRight = 0.0f;
        if (v.wait > 0) {
            --v.wait;
        } else {
            float a = 0.0f;
            if (!v.sourceDone) {
                const auto index = static_cast<std::int64_t>(v.position >> 32);
                const auto fraction = static_cast<std::uint32_t>(v.position & 0xffffffffu);
                if (fraction == 0) {
                    a = fetch(planeLeft, index);
                    if (stereo) a = 0.5f * (a + fetch(planeRight, index));
                } else {
                    const float f = static_cast<float>(fraction / kOne);
                    a = cubic(fetch(planeLeft, index - 1), fetch(planeLeft, index), fetch(planeLeft, index + 1), fetch(planeLeft, index + 2), f);
                    if (stereo)
                        a = 0.5f * (a + cubic(fetch(planeRight, index - 1), fetch(planeRight, index), fetch(planeRight, index + 1),
                                              fetch(planeRight, index + 2), f));
                }
                if (v.generator) a = generated_[static_cast<std::size_t>(i)];
                v.position += step;
                if (static_cast<std::int64_t>(v.position >> 32) >= end) {
                    if (v.loop && loopLength > 0) {
                        v.position -= static_cast<std::uint64_t>(loopLength) << 32;
                    } else {
                        v.sourceDone = true;
                        float reach = lined ? v.lineDelay : 0.0f;
                        for (int k = 0; k < v.taps; ++k) reach = std::max(reach, v.tapDelay[static_cast<std::size_t>(k)]);
                        v.drain = static_cast<std::int64_t>(std::ceil(reach)) + kEarFrames + 8;
                    }
                }
            }
            if (lined) {
                buffer[v.lineCursor] = a;
                x = tap(v.lineDelay);
                for (int k = 0; k < v.taps; ++k) {
                    const auto t = static_cast<std::size_t>(k);
                    const float lag = v.tapLag[t];
                    if (lag == 0.0f) {
                        const float r = tap(v.tapDelay[t]);
                        extraLeft += r * v.tapLeft[t];
                        extraRight += r * v.tapRight[t];
                    } else {
                        extraLeft += tap(v.tapDelay[t] + std::max(-lag, 0.0f)) * v.tapLeft[t];
                        extraRight += tap(v.tapDelay[t] + std::max(lag, 0.0f)) * v.tapRight[t];
                    }
                }
                v.lineCursor = (v.lineCursor + 1) % static_cast<std::size_t>(lineFrames_);
                v.lineDelay += delayStep;
            } else {
                x = a;
            }
            if (filtered) x = v.lowpass[0].process(x);
        }
        if (v.stopAfter > 0 && --v.stopAfter == 0) v.fadeStep = v.stopStep;
        const float envelope = v.fade;
        if (v.fadeStep != 0.0f) {
            v.fade += v.fadeStep;
            if (v.fade >= 1.0f) {
                v.fade = 1.0f;
                v.fadeStep = 0.0f;
            }
        }
        if (v.rampLeft > 0) {
            if (--v.rampLeft == 0) {
                gl = v.targetLeft;
                gr = v.targetRight;
            } else {
                gl += v.stepLeft;
                gr += v.stepRight;
            }
        }
        float l, r;
        if (binauralMode) {
            float el = 0.0f, er = 0.0f;
            v.ears.process(x, el, er);
            l = el * gl * envelope;
            r = er * gr * envelope;
        } else {
            l = x * gl * envelope;
            r = x * gr * envelope;
        }
        l += extraLeft * envelope;
        r += extraRight * envelope;
        outLeft[i] += l;
        outRight[i] += r;
        if (voiceSend > 0.0f) {
            sendLeft[i] += l * voiceSend;
            sendRight[i] += r * voiceSend;
        }
        peakLeft = std::max(peakLeft, std::fabs(l));
        peakRight = std::max(peakRight, std::fabs(r));
        if (v.arrivedAt < 0 && std::fabs(l) + std::fabs(r) > kHeard) v.arrivedAt = mixFrame_ + i;
        if (v.state == VoiceState::Stopping && v.fade <= 0.0f) {
            v.state = VoiceState::Free;
            break;
        }
        if (v.sourceDone && --v.drain <= 0) {
            v.state = VoiceState::Free;
            break;
        }
    }
    v.gainLeft = gl;
    v.gainRight = gr;
    v.levelLeft = peakLeft;
    v.levelRight = peakRight;
    v.level = std::max(peakLeft, peakRight);
}

void Mixer::renderDecks(int count) {
    float *outLeft = busBuffers_[static_cast<std::size_t>(Bus::Music) * 2].data();
    float *outRight = busBuffers_[static_cast<std::size_t>(Bus::Music) * 2 + 1].data();
    float *l = deckBuffer_[0].data();
    float *r = deckBuffer_[1].data();
    for (auto &d : decks_) {
        if (!d.active) continue;
        d.stream->read(l, r, count);
        for (int i = 0; i < count; ++i) {
            const float g = deckGain(d.curve, d.progress) * d.volume;
            outLeft[i] += l[i] * g;
            outRight[i] += r[i] * g;
            if (d.progress < d.target) {
                d.progress = std::min(d.target, d.progress + d.step);
            } else if (d.progress > d.target) {
                d.progress = std::max(d.target, d.progress - d.step);
            }
        }
        if ((d.target == 0.0f && d.progress <= 0.0f) || d.stream->ended()) {
            d.active = false;
            replies_.push({ReplyKind::MusicDone, d.stream});
        }
    }
}

void Mixer::mix(int count, float *out, int channels) {
    for (auto &b : busBuffers_) std::fill(b.begin(), b.begin() + count, 0.0f);
    for (auto &b : sendBuffer_) std::fill(b.begin(), b.begin() + count, 0.0f);
    for (auto &v : voices_) {
        if (v.state == VoiceState::Free) continue;
        if (advanced(v)) {
            renderSpatial(v, count);
        } else {
            renderVoice(v, count);
            v.levelLeft = v.levelRight = v.level;
        }
    }
    for (auto &v : voices_)
        if (v.state == VoiceState::Free && v.line >= 0) freeLine(v);
    renderDecks(count);

    const int rate = settings_.sampleRate;
    for (std::size_t b = 1; b < kBuses; ++b) {
        BusMix &bus = buses_[b];
        float *l = busBuffers_[b * 2].data();
        float *r = busBuffers_[b * 2 + 1].data();
        if (bus.filter != FilterKind::None) {
            bus.filters[0].process(l, count);
            bus.filters[1].process(r, count);
        }
        bus.compressor.process(l, r, count);
        float peak = 0.0f;
        for (int i = 0; i < count; ++i) peak = std::max(peak, std::max(std::fabs(l[i]), std::fabs(r[i])));
        bus.trigger = bus.muted ? 0.0f : peak * bus.volume;
    }
    float *masterLeft = busBuffers_[0].data();
    float *masterRight = busBuffers_[1].data();
    for (std::size_t b = 1; b < kBuses; ++b) {
        BusMix &bus = buses_[b];
        float *l = busBuffers_[b * 2].data();
        float *r = busBuffers_[b * 2 + 1].data();
        float duckTarget = 1.0f;
        float attack = 0.0f, release = 0.0f;
        if (bus.ducking.enabled && bus.ducking.trigger != static_cast<Bus>(b) && bus.ducking.trigger != Bus::Master) {
            if (buses_[static_cast<std::size_t>(bus.ducking.trigger)].trigger > bus.ducking.threshold) duckTarget = bus.ducking.depth;
            attack = onePole(bus.ducking.attack, rate);
            release = onePole(bus.ducking.release, rate);
        }
        const float mute = bus.muted ? 0.0f : 1.0f;
        for (int i = 0; i < count; ++i) {
            if (bus.duck != duckTarget) {
                const float k = duckTarget < bus.duck ? attack : release;
                bus.duck = duckTarget + (bus.duck - duckTarget) * k;
                if (std::fabs(bus.duck - duckTarget) < 1e-6f) bus.duck = duckTarget;
            }
            if (bus.rampLeft > 0) {
                bus.volume += bus.step;
                if (--bus.rampLeft == 0) bus.volume = bus.target;
            }
            const float g = bus.volume * mute * bus.duck;
            const float x = l[i] * g, y = r[i] * g;
            bus.peak[0] = std::max(bus.peak[0], std::fabs(x));
            bus.peak[1] = std::max(bus.peak[1], std::fabs(y));
            bus.squares[0] += x * x;
            bus.squares[1] += y * y;
            masterLeft[i] += x;
            masterRight[i] += y;
            if (bus.send > 0.0f) {
                sendBuffer_[0][static_cast<std::size_t>(i)] += x * bus.send;
                sendBuffer_[1][static_cast<std::size_t>(i)] += y * bus.send;
            }
        }
    }
    if (reverb_.settings().wet > 0.0f) {
        reverb_.process(sendBuffer_[0].data(), sendBuffer_[1].data(), wetBuffer_[0].data(), wetBuffer_[1].data(), count);
        for (int i = 0; i < count; ++i) {
            masterLeft[i] += wetBuffer_[0][static_cast<std::size_t>(i)];
            masterRight[i] += wetBuffer_[1][static_cast<std::size_t>(i)];
        }
    }
    BusMix &master = buses_[0];
    if (master.filter != FilterKind::None) {
        master.filters[0].process(masterLeft, count);
        master.filters[1].process(masterRight, count);
    }
    if (const float wanted = rendering_ == Rendering::Binaural ? 0.0f : speakersWanted_.load(std::memory_order_relaxed); wanted != speakersAt_) {
        speakersAt_ = wanted;
        speakers_.set(settings_.head, settings_.sampleRate, wanted);
    }
    if (!speakers_.resting())
        for (int i = 0; i < count; ++i) speakers_.process(masterLeft[i], masterRight[i]);
    master.compressor.process(masterLeft, masterRight, count);
    const float mute = master.muted ? 0.0f : 1.0f;
    for (int i = 0; i < count; ++i) {
        if (master.rampLeft > 0) {
            master.volume += master.step;
            if (--master.rampLeft == 0) master.volume = master.target;
        }
        const float g = master.volume * mute;
        const float x = masterLeft[i] * g, y = masterRight[i] * g;
        master.peak[0] = std::max(master.peak[0], std::fabs(x));
        master.peak[1] = std::max(master.peak[1], std::fabs(y));
        master.squares[0] += x * x;
        master.squares[1] += y * y;
        float *frame = out + static_cast<std::ptrdiff_t>(i) * channels;
        if (channels == 1) {
            frame[0] = 0.5f * (x + y);
        } else {
            frame[0] = x;
            frame[1] = y;
            for (int k = 2; k < channels; ++k) frame[k] = 0.0f;
        }
    }
}

void Mixer::publish(int frames, double seconds) {
    const float fall = std::pow(10.0f, -12.0f / 20.0f * static_cast<float>(frames) / static_cast<float>(settings_.sampleRate));
    for (std::size_t b = 0; b < kBuses; ++b) {
        BusMix &bus = buses_[b];
        auto &p = busPublished_[b];
        p[0].store(bus.volume);
        p[1].store(bus.muted ? 1.0f : 0.0f);
        p[2].store(bus.duck);
        p[3].store(bus.compressor.reduction());
        for (std::size_t c = 0; c < 2; ++c) {
            bus.hold[c] = std::max(bus.peak[c], bus.hold[c] * fall);
            p[4 + c].store(bus.peak[c]);
            p[6 + c].store(std::sqrt(bus.squares[c] / static_cast<float>(std::max(frames, 1))));
            p[8 + c].store(bus.hold[c]);
            bus.peak[c] = 0.0f;
            bus.squares[c] = 0.0f;
        }
    }
    edition_.fetch_add(1);
    VoiceId settled = reached_;
    std::size_t waiting = 0;
    for (const Command &p : pending_) {
        if (p.kind != Kind::Play) continue;
        if (waiting < waiting_.size()) waiting_[waiting++].store(p.voice);
        else settled = std::min(settled, p.voice - 1);
        reached_ = std::max(reached_, p.voice);
    }
    while (waiting < waiting_.size()) waiting_[waiting++].store(0);
    int playing = 0, fading = 0;
    for (std::size_t i = 0; i < voices_.size(); ++i) {
        const Voice &v = voices_[i];
        if (v.state == VoiceState::Playing) ++playing;
        if (v.state == VoiceState::Stopping) ++fading;
        Published &out = spatialPublished_[i];
        if (v.state != VoiceState::Free) {
            out.flags.store((v.emitter.enabled ? 1 : 0) | (v.line >= 0 ? 2 : 0));
            out.delay.store(v.placement.delay);
            out.distance.store(v.placement.distance);
            out.spread.store(v.placement.spread);
            out.gainLeft.store(v.targetLeft);
            out.gainRight.store(v.targetRight);
            out.levelLeft.store(v.levelLeft);
            out.levelRight.store(v.levelRight);
            out.cutoff.store(v.cutoff);
            out.x.store(v.placement.heard.x);
            out.y.store(v.placement.heard.y);
            out.z.store(v.placement.heard.z);
            out.startedAt.store(v.startedAt);
            out.arrivedAt.store(v.arrivedAt);
            out.reflections.store(v.taps);
        }
        published_[i].store(v.state == VoiceState::Free ? 0 : v.id);
    }
    handled_.store(std::max(handled_.load(), settled));
    edition_.fetch_add(1);
    voicesActive_.store(playing);
    voicesFading_.store(fading);
    int decks = 0;
    for (const auto &d : decks_)
        if (d.active) ++decks;
    decksActive_.store(decks);
    const double budget = static_cast<double>(frames) / settings_.sampleRate;
    const double load = budget > 0 ? seconds / budget : 0.0;
    const double previous = load_.load(std::memory_order_relaxed);
    load_.store(previous == 0.0 ? load : previous * 0.95 + load * 0.05);
    renderMicroseconds_.store(seconds * 1e6);
}

void Mixer::render(float *interleaved, int frames, int channels) {
    const auto began = std::chrono::steady_clock::now();
    if (channels < 1 || frames <= 0) return;
    Time t = clock_.load(std::memory_order_relaxed);
    Command c;
    while (commands_.pop(c)) {
        if (c.at > t && pending_.size() < kPendingCapacity) {
            pending_.push_back(c);
        } else {
            apply(c);
        }
    }
    int done = 0;
    while (done < frames) {
        for (std::size_t i = 0; i < pending_.size();) {
            if (pending_[i].at <= t) {
                const Command due = pending_[i];
                pending_.erase(pending_.begin() + static_cast<std::ptrdiff_t>(i));
                apply(due);
            } else {
                ++i;
            }
        }
        Time next = t + std::min(settings_.blockSize, frames - done);
        for (const auto &p : pending_) next = std::min(next, p.at);
        const int count = static_cast<int>(next - t);
        mixFrame_ = t;
        mix(count, interleaved + static_cast<std::ptrdiff_t>(done) * channels, channels);
        t = next;
        done += count;
    }
    clock_.store(t, std::memory_order_release);
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count();
    publish(frames, seconds);
}

}
