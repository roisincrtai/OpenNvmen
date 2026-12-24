#include "show.hpp"

#include "piece.hpp"

#include "audio/engine.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <deque>
#include <mutex>
#include <optional>
#include <thread>

namespace resonance {

namespace {

using numen::audio::Mixer;
using numen::audio::PlayOptions;
using numen::audio::Rendering;
using numen::audio::Sound;
using numen::audio::Time;
using numen::audio::VoiceId;

constexpr double kAhead = 0.2;
constexpr int kGrid = 384;
constexpr int kVoices = 144;
constexpr int kLines = 128;
constexpr float kLongest = 0.6f;

struct Bank {
    explicit Bank(const Piece &piece) : ready(piece.recipes.size()), sounds(piece.recipes.size()) {}

    void make(const Piece &piece, std::atomic<bool> &quit) {
        std::vector<int> order(piece.recipes.size());
        for (std::size_t i = 0; i < order.size(); ++i) order[i] = static_cast<int>(i);
        std::stable_sort(order.begin(), order.end(), [&](int a, int b) {
            return piece.recipes[static_cast<std::size_t>(a)].wanted < piece.recipes[static_cast<std::size_t>(b)].wanted;
        });
        std::atomic<std::size_t> next{0};
        const unsigned many = std::max(2u, std::thread::hardware_concurrency()) - 1;
        std::vector<std::thread> workers;
        for (unsigned w = 0; w < many; ++w)
            workers.emplace_back([&] {
                while (!quit.load()) {
                    const std::size_t k = next.fetch_add(1);
                    if (k >= order.size()) return;
                    const auto i = static_cast<std::size_t>(order[k]);
                    const Samples samples = piece.recipes[i].make();
                    auto sound = numen::audio::makeSound(kRate, 1, samples);
                    if (sound) sound->name = piece.recipes[i].name;
                    sounds[i] = std::move(sound);
                    ready[i].store(true, std::memory_order_release);
                    done.fetch_add(1);
                }
            });
        for (auto &w : workers) w.join();
    }

    std::shared_ptr<const Sound> get(int index) const {
        const auto i = static_cast<std::size_t>(index);
        return ready[i].load(std::memory_order_acquire) ? sounds[i] : nullptr;
    }

    std::vector<std::atomic<bool>> ready;
    std::vector<std::shared_ptr<const Sound>> sounds;
    std::atomic<int> done{0};
};

void furnish(Mixer &mixer) {
    using numen::audio::ReverbZone;
    ReverbZone hall;
    hall.centre = {0, 18, 0};
    hall.inner = 60;
    hall.outer = 90;
    hall.settings = {2.7f, 5.6f, 0.16f, 0.04f, 0.6f, 0.72f, 0.0007f, 210.0f};
    hall.room = {27, 18, 27};
    hall.reflectivity = 0.36f;
    mixer.setZones(std::span<const ReverbZone>(&hall, 1));
    mixer.setBusReverbSend(Bus::Effects, 0.1f);
    mixer.setBusReverbSend(Bus::Music, 0.1f);
    mixer.setBusReverbSend(Bus::Ambience, 0.03f);
    mixer.setBusReverbSend(Bus::Voice, 0.02f);
    mixer.setBusVolume(Bus::Music, 0.56f);
    mixer.setBusVolume(Bus::Effects, 0.62f);
    mixer.setBusVolume(Bus::Ambience, 0.5f);
    mixer.setBusVolume(Bus::Voice, 0.8f);
    mixer.setBusVolume(Bus::Master, 0.9f);
    mixer.setBusCompressor(Bus::Effects, {true, -8.0f, 1.8f, 8.0f, 0.03f, 0.12f, 0.0f, false, 0.0015f});
    mixer.setBusCompressor(Bus::Music, {true, -12.0f, 2.0f, 8.0f, 0.03f, 0.25f, 0.0f, false, 0.0015f});
    mixer.setBusCompressor(Bus::Master, {true, -1.6f, 20.0f, 0.0f, 0.0012f, 0.12f, 0.0f, true, 0.0025f});
}

class Director {
public:
    Director(const Piece &piece, const Bank &bank, Mixer &mixer) : piece_(piece), bank_(bank), mixer_(mixer), rate_(mixer.sampleRate()) {}

    void seek(double to) {
        silence(0.12f);
        origin_ = mixer_.now() + static_cast<Time>(0.15 * rate_) - frame(to);
        waiting_.clear();
        next_ = 0;
        while (next_ < piece_.cues.size() && piece_.cues[next_].emitted < to) {
            const Cue &c = piece_.cues[next_];
            const bool lasting = c.length > 0 ? c.emitted + c.length > to + 0.3 : to - c.emitted < 60.0;
            if (lasting) waiting_.push_back(next_);
            ++next_;
        }
        running_ = true;
    }

    void silence(float fade) {
        const Time now = mixer_.now();
        for (const Live &l : live_) {
            if (l.at > now) {
                mixer_.stop(l.voice, 0.0f, l.at);
            } else {
                mixer_.stop(l.voice, fade);
            }
        }
        live_.clear();
        running_ = false;
    }

    double time() const { return static_cast<double>(mixer_.now() - origin_) / rate_; }
    bool running() const { return running_; }

    void tick() {
        if (!running_) return;
        const double t = time();
        for (std::size_t i = 0; i < waiting_.size();) {
            if (begin(waiting_[i])) {
                waiting_.erase(waiting_.begin() + static_cast<std::ptrdiff_t>(i));
            } else {
                ++i;
            }
        }
        while (next_ < piece_.cues.size() && piece_.cues[next_].emitted < t + kAhead) {
            if (!begin(next_)) waiting_.push_back(next_);
            ++next_;
        }
        const Time now = mixer_.now();
        std::erase_if(live_, [&](const Live &l) { return l.at < now && !mixer_.playing(l.voice); });
        const Time until = now + static_cast<Time>(0.06 * rate_);
        for (Live &l : live_) {
            const Cue &c = piece_.cues[l.cue];
            if (c.mover == Mover::None) continue;
            while (l.moved < until) {
                l.moved = (l.moved / kGrid + 1) * kGrid;
                const double at = static_cast<double>(l.moved - origin_) / rate_;
                const Vec3 a = moverPlace(c.mover, at), b = moverPlace(c.mover, at + 0.004);
                mixer_.move(l.voice, a, (b - a) / 0.004f, l.moved);
            }
        }
        mixer_.update();
    }

private:
    struct Live {
        std::size_t cue = 0;
        VoiceId voice = 0;
        Time at = 0;
        Time moved = 0;
    };

    Time frame(double t) const { return static_cast<Time>(std::llround(t * rate_)); }

    bool begin(std::size_t index) {
        const Cue &c = piece_.cues[index];
        const auto sound = bank_.get(c.sound);
        if (!sound) return false;
        const bool loop = piece_.recipes[static_cast<std::size_t>(c.sound)].loop;
        PlayOptions o;
        o.at = origin_ + frame(c.emitted);
        o.fadeIn = c.fadeIn;
        const Time soonest = mixer_.now() + 512;
        if (o.at < soonest) {
            const double late = static_cast<double>(soonest - o.at) / rate_;
            if (c.length > 0 && late > c.length - 0.1) return true;
            o.offset = static_cast<std::int64_t>(late * static_cast<double>(c.pitch) * sound->sampleRate);
            if (loop) {
                o.offset %= std::max<std::int64_t>(sound->frames(), 1);
            } else if (o.offset >= sound->frames() - 4800) {
                return true;
            }
            o.at = soonest;
            o.fadeIn = late > 0.02 ? 0.08f : c.fadeIn;
        }
        o.bus = c.bus;
        o.volume = c.volume;
        o.pitch = c.pitch;
        o.loop = loop;
        o.priority = loop || sound->frames() > 8 * kRate ? 5 : 0;
        o.reverbSend = c.send;
        o.emitter.enabled = true;
        o.emitter.position = c.mover == Mover::None ? c.place : moverPlace(c.mover, static_cast<double>(o.at - origin_) / rate_);
        o.emitter.minDistance = c.near;
        o.emitter.maxDistance = 2000;
        o.emitter.rolloff = c.roll;
        o.emitter.spread = c.spread;
        o.emitter.air = c.air;
        o.emitter.delay = c.travels;
        const VoiceId voice = mixer_.play(sound, o);
        if (c.length > 0) mixer_.stop(voice, std::max(c.fadeOut, 0.02f), std::max(o.at + 1, origin_ + frame(c.emitted + c.length)));
        live_.push_back({index, voice, o.at, o.at});
        return true;
    }

    const Piece &piece_;
    const Bank &bank_;
    Mixer &mixer_;
    double rate_;
    Time origin_ = 0;
    std::size_t next_ = 0;
    std::vector<std::size_t> waiting_;
    std::vector<Live> live_;
    bool running_ = false;
};

float smooth(double x) {
    const float t = static_cast<float>(std::clamp(x, 0.0, 1.0));
    return t * t * (3.0f - 2.0f * t);
}

const Hit *latest(const std::vector<Hit> &hits, double t) {
    auto it = std::upper_bound(hits.begin(), hits.end(), t, [](double v, const Hit &h) { return v < h.at; });
    return it == hits.begin() ? nullptr : &*(it - 1);
}

const Hit *coming(const std::vector<Hit> &hits, double t) {
    auto it = std::upper_bound(hits.begin(), hits.end(), t, [](double v, const Hit &h) { return v < h.at; });
    return it == hits.end() ? nullptr : &*it;
}

float number(const std::string &text, float otherwise) {
    char *end = nullptr;
    const float v = std::strtof(text.c_str(), &end);
    return end == text.c_str() || !std::isfinite(v) ? otherwise : v;
}

}

struct Show::State {
    std::atomic<int> opening{0};
    Piece piece;
    Bank bank{piece};
    numen::audio::Engine engine;
    std::unique_ptr<Director> director;
    mutable std::mutex lock;
    std::thread maker, runner;
    std::atomic<bool> quit{false};
    std::atomic<bool> playing{false}, paused{false};
    std::atomic<double> latency{0.012};
    double wanted = -1;
    double held = 0;
    double anchor = 0;
    std::chrono::steady_clock::time_point anchored;
    std::array<std::deque<Hit>, kDrums> ownDrums;
    std::array<std::deque<Hit>, kBells> ownBells;
    std::chrono::steady_clock::time_point born = std::chrono::steady_clock::now();

    ~State() {
        quit.store(true);
        if (runner.joinable()) runner.join();
        if (maker.joinable()) maker.join();
        engine.stop();
    }

    double wall() const { return std::chrono::duration<double>(std::chrono::steady_clock::now() - born).count(); }

    bool enough(double from) const {
        for (std::size_t i = 0; i < piece.recipes.size(); ++i)
            if (!bank.ready[i].load(std::memory_order_acquire) && piece.recipes[i].wanted < from + 24.0) return false;
        return true;
    }

    double timeNow() const {
        if (paused.load()) return held;
        if (!playing.load()) return 0;
        const double since = std::chrono::duration<double>(std::chrono::steady_clock::now() - anchored).count();
        return std::max(anchor + std::min(since, 0.25) - latency.load(), 0.0);
    }

    void run() {
        while (!quit.load()) {
            {
                std::lock_guard guard(lock);
                if (wanted >= 0 && enough(wanted)) {
                    director->seek(wanted);
                    anchor = wanted - 0.15;
                    anchored = std::chrono::steady_clock::now();
                    wanted = -1;
                    paused.store(false);
                    playing.store(true);
                }
                director->tick();
                if (director->running()) {
                    const auto now = std::chrono::steady_clock::now();
                    const double guess = anchor + std::chrono::duration<double>(now - anchored).count();
                    const double truth = director->time();
                    anchor = std::fabs(truth - guess) > 0.08 ? truth : guess + (truth - guess) * 0.05;
                    anchored = now;
                    if (truth > pieceLength() + 3.0) wanted = 0;
                }
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(8));
        }
    }

    float motion(const std::vector<Hit> &score, const std::deque<Hit> &own, float decay) const {
        const double t = timeNow();
        float out = 0;
        if (playing.load())
            if (const Hit *h = latest(score, t)) out = h->force * static_cast<float>(std::exp(-(t - h->at) / static_cast<double>(decay)));
        const double w = wall();
        for (const Hit &h : own) out = std::max(out, h.force * static_cast<float>(std::exp(-(w - h.at) / static_cast<double>(decay))));
        return out;
    }

    void tap(int sound, Vec3 place, float near, float volume, float send) {
        Mixer *mixer = engine.mixer();
        const auto s = bank.get(sound);
        if (mixer == nullptr || !s) return;
        PlayOptions o;
        o.volume = volume;
        o.reverbSend = send;
        o.emitter.enabled = true;
        o.emitter.position = place;
        o.emitter.minDistance = near;
        o.emitter.maxDistance = 2000;
        o.emitter.air = 1;
        o.emitter.delay = true;
        mixer->play(s, o);
    }
};

Show::Show() : state_(std::make_shared<State>()) {}

bool Show::start() {
    State &s = *state_;
    if (s.runner.joinable()) return true;
    s.engine.reserve(kVoices, kLines, kLongest);
    if (!s.engine.start("", kRate, 256)) return false;
    Mixer &mixer = *s.engine.mixer();
    furnish(mixer);
    mixer.setRendering(Rendering::Binaural);
    setHead(0, 0);
    s.director = std::make_unique<Director>(s.piece, s.bank, mixer);
    State *raw = &s;
    s.maker = std::thread([raw] { raw->bank.make(raw->piece, raw->quit); });
    s.runner = std::thread([raw] { raw->run(); });
    return true;
}

void Show::stop() {
    State &s = *state_;
    std::lock_guard guard(s.lock);
    if (s.director) s.director->silence(0.2f);
    s.playing.store(false);
}

float Show::prepared() const { return static_cast<float>(state_->bank.done.load()) / static_cast<float>(std::max<std::size_t>(state_->piece.recipes.size(), 1)); }
std::string Show::error() const { return state_->engine.error(); }

void Show::play(double from) {
    std::lock_guard guard(state_->lock);
    state_->wanted = std::clamp(from, 0.0, pieceLength());
}

void Show::jump(int movement) { play(movementStart(std::clamp(movement, 0, kMovements - 1))); }

void Show::pause(bool on) {
    State &s = *state_;
    std::lock_guard guard(s.lock);
    if (on == s.paused.load() || !s.director || !s.playing.load()) return;
    if (on) {
        s.held = s.timeNow();
        s.paused.store(true);
        s.director->silence(0.5f);
    } else {
        s.wanted = s.held;
    }
}

bool Show::paused() const { return state_->paused.load(); }
bool Show::playing() const { return state_->playing.load(); }

double Show::time() const {
    std::lock_guard guard(state_->lock);
    return state_->timeNow();
}

int Show::movement() const {
    const double t = time();
    int m = 0;
    while (m + 1 < kMovements && t >= movementStart(m + 1)) ++m;
    return m;
}

void Show::setLatency(double seconds) { state_->latency.store(std::clamp(seconds, 0.0, 0.6)); }

void Show::setHead(float yaw, float pitch) {
    if (Mixer *mixer = state_->engine.mixer()) {
        numen::audio::Listener ear;
        ear.position = {0, kHead, 0};
        ear.forward = {std::sin(yaw) * std::cos(pitch), std::sin(pitch), -std::cos(yaw) * std::cos(pitch)};
        ear.up = {-std::sin(yaw) * std::sin(pitch), std::cos(pitch), std::cos(yaw) * std::sin(pitch)};
        mixer->setListener(ear);
    }
}

void Show::setHeadphones(bool on) {
    if (Mixer *mixer = state_->engine.mixer()) mixer->setRendering(on ? Rendering::Binaural : Rendering::Stereo);
}

bool Show::headphones() const {
    const Mixer *mixer = state_->engine.mixer();
    return mixer != nullptr && mixer->rendering() == Rendering::Binaural;
}

void Show::hitDrum(int drum) {
    State &s = *state_;
    if (drum < 0 || drum >= kDrums) return;
    std::lock_guard guard(s.lock);
    const auto d = static_cast<std::size_t>(drum);
    s.tap(s.piece.drumSounds[drum][4 + s.ownDrums[d].size() % 2], drumPlace(drum), 13, 0.95f, 0.15f);
    s.ownDrums[d].push_back({s.wall(), 1.0f});
    if (s.ownDrums[d].size() > 4) s.ownDrums[d].pop_front();
}

void Show::hitBell(int bell) {
    State &s = *state_;
    if (bell < 0 || bell >= kBells) return;
    std::lock_guard guard(s.lock);
    const auto b = static_cast<std::size_t>(bell);
    s.tap(s.piece.bellSounds[bell], bellPlace(bell), 17, 0.62f, 0.3f);
    s.ownBells[b].push_back({s.wall(), 1.0f});
    if (s.ownBells[b].size() > 4) s.ownBells[b].pop_front();
}

float Show::drumMotion(int drum) const {
    std::lock_guard guard(state_->lock);
    const auto d = static_cast<std::size_t>(std::clamp(drum, 0, kDrums - 1));
    return state_->motion(state_->piece.drums[d], state_->ownDrums[d], 0.22f);
}

float Show::drumGlow(int drum) const {
    std::lock_guard guard(state_->lock);
    const auto d = static_cast<std::size_t>(std::clamp(drum, 0, kDrums - 1));
    return state_->motion(state_->piece.drums[d], state_->ownDrums[d], 0.09f);
}

float Show::drumArm(int drum) const {
    State &s = *state_;
    std::lock_guard guard(s.lock);
    const auto d = static_cast<std::size_t>(std::clamp(drum, 0, kDrums - 1));
    const double t = s.timeNow(), w = s.wall();
    float back = 0.55f;
    if (s.playing.load()) {
        if (const Hit *h = latest(s.piece.drums[d], t)) back *= smooth((t - h->at) / 0.3);
        if (const Hit *h = coming(s.piece.drums[d], t)) {
            const double u = (h->at - t) / 0.16;
            if (u < 1.0) back = std::min(back, (0.55f + 0.45f * h->force) * static_cast<float>(1.0 - (1.0 - u) * (1.0 - u)));
            else if (u < 3.0) back += 0.45f * h->force * (back / 0.55f) * smooth((3.0 - u) / 2.0);
        }
    }
    if (!s.ownDrums[d].empty()) back = std::min(back, 0.55f * smooth((w - s.ownDrums[d].back().at) / 0.35));
    return back;
}

float Show::bellMotion(int bell) const {
    std::lock_guard guard(state_->lock);
    const auto b = static_cast<std::size_t>(std::clamp(bell, 0, kBells - 1));
    const double t = state_->timeNow(), w = state_->wall();
    float swing = 0;
    if (state_->playing.load())
        if (const Hit *h = latest(state_->piece.bells[b], t)) swing += h->force * static_cast<float>(std::sin((t - h->at) * 2.6) * std::exp(-(t - h->at) / 4.5));
    for (const Hit &h : state_->ownBells[b]) swing += static_cast<float>(std::sin((w - h.at) * 2.6) * std::exp(-(w - h.at) / 4.5));
    return swing;
}

float Show::bowlFlame(int bowl) const {
    const double t = time();
    const float turn = (static_cast<float>(bowl) + 0.5f) / kBowls;
    const float lit = smooth((troughTurn(t) - turn) * 14.0f);
    const float out = 1.0f - smooth((snuffTurn(t) - turn) * 9.0f);
    return lit * out * blaze(t);
}

float Show::troughFlame(int tongue) const {
    const double t = time();
    const float turn = static_cast<float>(tongue) / kTongues;
    const float reach = troughTurn(t);
    if (reach <= turn) return 0;
    const float front = std::exp(-(reach - turn) * 22.0f);
    const float out = 1.0f - smooth((snuffTurn(t) - turn) * 12.0f);
    return std::min(1.0f, (reach - turn) * 60.0f) * (0.55f + 1.6f * front) * out * blaze(t);
}

float Show::crownFlame(int tongue) const {
    const double t = time();
    const float turn = static_cast<float>(tongue) / kTongues;
    const float reach = crownTurn(t);
    if (reach <= turn) return 0;
    const float front = std::exp(-(reach - turn) * 22.0f);
    const float out = 1.0f - smooth((snuffTurn(t) - turn) * 12.0f);
    return std::min(1.0f, (reach - turn) * 60.0f) * (0.6f + 1.5f * front) * out * blaze(t);
}

float Show::censerFlame(int censer) const {
    const double t = time();
    const double lit = (kCensing - 1.5 + 0.5 * censer) * kBar, end = (kEnd + 2.4 + 0.4 * censer) * kBar;
    return smooth((t - lit) / 0.5) * (1.0f - smooth((t - end) / 1.2));
}

float Show::flash() const {
    const double t = time();
    float out = 0;
    for (const Hit &h : state_->piece.flashes) {
        const double s = t - h.at;
        if (s < 0 || s > 1.4) continue;
        const double flicker = 0.62 + 0.38 * std::sin(s * 61.0 + h.at * 7.0) * std::sin(s * 23.0);
        out = std::max(out, h.force * static_cast<float>((std::exp(-s / 0.09) + 0.75 * std::exp(-std::fabs(s - 0.17) / 0.05) + 0.5 * std::exp(-std::fabs(s - 0.36) / 0.08)) * flicker));
    }
    return out;
}

int Show::flashCount() const {
    const double t = time();
    int n = 0;
    for (const Hit &h : state_->piece.flashes)
        if (h.at <= t) ++n;
    return n;
}

bool Show::outside() const { return resonance::outside(time()); }

bool Show::ready() const { return state_->enough(0); }

namespace {

void proclaim(const Piece &piece, const Bank &bank, Mixer &mixer, Time from) {
    for (const Cue &c : piece.herald) {
        const auto sound = bank.get(c.sound);
        if (!sound) continue;
        PlayOptions o;
        o.at = from + static_cast<Time>(c.emitted * mixer.sampleRate());
        o.bus = c.bus;
        o.volume = c.volume;
        o.reverbSend = c.send;
        o.priority = 5;
        o.emitter.enabled = true;
        o.emitter.position = c.place;
        o.emitter.minDistance = c.near;
        o.emitter.maxDistance = 2000;
        o.emitter.spread = c.spread;
        o.emitter.delay = false;
        mixer.play(sound, o);
    }
}

}

void Show::tick(int count) const {
    State &s = *state_;
    std::lock_guard guard(s.lock);
    const float side = count == 3 ? 0.75f : count == 2 ? 0.25f : 0.0f;
    s.tap(s.piece.tickSound, ringAt(1.6f, kHead, side), 1.6f, 0.8f, 0.25f);
    const int drum = count == 3 ? 6 : count == 2 ? 2 : 0;
    s.tap(s.piece.drumSounds[drum][4], drumPlace(drum), 13, 0.5f + 0.15f * static_cast<float>(3 - count), 0.3f);
}

void Show::setOpening(int stage) const { state_->opening.store(stage); }

bool Show::heralded() const {
    const State &s = *state_;
    return std::all_of(s.piece.herald.begin(), s.piece.herald.end(), [&](const Cue &c) { return s.bank.ready[static_cast<std::size_t>(c.sound)].load(std::memory_order_acquire); });
}

void Show::herald() const {
    State &s = *state_;
    std::lock_guard guard(s.lock);
    Mixer *mixer = s.engine.mixer();
    if (mixer == nullptr) return;
    const Time from = mixer->now() + static_cast<Time>(0.1 * mixer->sampleRate());
    proclaim(s.piece, s.bank, *mixer, from);
}

float Show::rain() const {
    return downpour(time());
}

int Show::dropCount() const { return static_cast<int>(state_->piece.drops.size()); }
numen::Vec3 Show::dropPlace(int index) const { return state_->piece.drops[static_cast<std::size_t>(index)].place; }
double Show::dropTime(int index) const { return state_->piece.drops[static_cast<std::size_t>(index)].at; }
void Show::record(double seconds) const { state_->engine.record(seconds); }
int Show::recorded(float *samples, int frames) const { return state_->engine.recorded(samples, frames); }
double Show::recordedFor() const { return state_->engine.recordedFor(); }
float Show::loudness() const { return state_->engine.meter("master"); }

std::string Show::answer(const Words &words) { return state_->engine.answer(words); }

std::string Show::command(const Words &words) {
    const std::string verb = words.empty() ? "status" : words[0];
    const std::string value = words.size() > 1 ? words[1] : "";
    if (verb == "at") {
        play(static_cast<double>(number(value, 0)));
    } else if (verb == "bar") {
        play(static_cast<double>(number(value, 0)) * kBar);
    } else if (verb == "go") {
        jump(static_cast<int>(number(value, 1)) - 1);
    } else if (verb == "pause") {
        pause(true);
    } else if (verb == "resume") {
        pause(false);
    } else if (verb == "drum") {
        hitDrum(static_cast<int>(number(value, 1)) - 1);
    } else if (verb == "bell") {
        hitBell(static_cast<int>(number(value, 1)) - 1);
    } else if (verb == "headphones" || verb == "speakers") {
        setHeadphones(verb == "headphones");
    } else if (verb != "status") {
        return "{\"ok\":false,\"error\":\"usage: show status | show go 1-8 | show bar N | show at SECONDS | show pause | show resume | show drum 1-8 | show bell 1-5 | "
               "show headphones | show speakers\"}";
    }
    numen::audio::MixerStatus m;
    if (const Mixer *mixer = state_->engine.mixer()) m = mixer->status();
    char text[512];
    std::snprintf(text, sizeof text,
                  "{\"ok\":true,\"opening\":\"%s\",\"place\":\"%s\",\"playing\":%s,\"paused\":%s,\"prepared\":%.3f,\"time\":%.3f,\"length\":%.3f,\"movement\":%d,\"rendering\":\"%s\",\"voices\":%d,\"lines\":%d,"
                  "\"stolen\":%lld,\"rejected\":%lld,\"load\":%.3f,\"level\":%.3f}",
                  std::array<const char *, 5>{"waiting", "splash", "notice", "count", "done"}[static_cast<std::size_t>(std::clamp(state_->opening.load(), 0, 4))],
                  placeName(tripAt(time())), playing() ? "true" : "false", paused() ? "true" : "false", static_cast<double>(prepared()), time(), pieceLength(), movement() + 1,
                  headphones() ? "binaural" : "stereo", m.voices, m.delayLinesUsed, static_cast<long long>(m.stolen), static_cast<long long>(m.rejected), m.load,
                  static_cast<double>(loudness()));
    return text;
}

int drums() { return kDrums; }
int bells() { return kBells; }
int bowls() { return kBowls; }
int tongues() { return kTongues; }
numen::Vec3 drumAt(int drum) { return drumPlace(drum); }
numen::Vec3 bellAt(int bell) { return bellPlace(bell); }
numen::Vec3 bowlAt(int bowl) { return bowlPlace(bowl); }
float censerTilt(int censer, double time) { return censerAngle(censer, time); }
numen::Vec3 censerAt(int censer, double time) { return censerPlace(censer, time); }
float pivotHeight() { return kPivot; }
float headHeight() { return kHead; }
double barAt(double index) { return index * kBar; }
int tripAt(double time) {
    const double b = time / kBar;
    for (int k = 0; k < kTripCount; ++k)
        if (b >= kTrips[k].from && b < kTrips[k].to) return k;
    return -1;
}

Place tripPlace(int trip) { return trip < 0 || trip >= kTripCount ? Place::Hall : kTrips[trip].place; }
double tripFrom(int trip) { return trip < 0 || trip >= kTripCount ? 0 : barAt(kTrips[trip].from); }
double tripTo(int trip) { return trip < 0 || trip >= kTripCount ? 0 : barAt(kTrips[trip].to); }

const char *placeName(int trip) {
    switch (tripPlace(trip)) {
    case Place::Hall: return "hall";
    case Place::Night: return "night";
    case Place::SeaDusk: return "sea at dusk";
    case Place::Ridge: return "ridge";
    case Place::Meadow: return "green morning";
    case Place::Desert: return "desert";
    case Place::SeaNoon: return "sea at noon";
    case Place::Autumn: return "autumn evening";
    case Place::Valley: return "valley";
    case Place::SeaNight: return "sea at night";
    case Place::Day: return "day";
    case Place::SeaStorm: return "storm at sea";
    case Place::Dawn: return "dawn";
    case Place::SeaDawn: return "sea at dawn";
    case Place::Glow: return "dawn glow";
    }
    return "";
}

double showLength() { return pieceLength(); }

namespace {

std::pair<const Piece &, Bank &> offline() {
    static const Piece piece;
    static Bank bank(piece);
    static std::once_flag made;
    std::call_once(made, [] {
        std::atomic<bool> quit{false};
        bank.make(piece, quit);
    });
    return {piece, bank};
}

}

std::vector<float> performHerald() {
    const auto [piece, bank] = offline();
    numen::audio::MixerSettings settings;
    settings.maxVoices = kVoices;
    settings.delayLines = kLines;
    settings.maxDelay = kLongest;
    settings.sampleRate = kRate;
    settings.rendering = Rendering::Binaural;
    Mixer mixer(settings);
    furnish(mixer);
    numen::audio::Listener ear;
    ear.position = {0, kHead, 0};
    ear.forward = {0, 0, -1};
    mixer.setListener(ear);
    proclaim(piece, bank, mixer, 0);
    std::vector<float> out(static_cast<std::size_t>(kHeraldLength * kRate) * 2);
    for (std::size_t i = 0; i < out.size() / 2; i += 480) mixer.render(out.data() + i * 2, static_cast<int>(std::min<std::size_t>(480, out.size() / 2 - i)), 2);
    return out;
}

std::vector<float> perform(double from, double to, bool headphones, float yaw) {
    const Piece &piece = offline().first;
    const Bank &bank = offline().second;
    numen::audio::MixerSettings settings;
    settings.maxVoices = kVoices;
    settings.delayLines = kLines;
    settings.maxDelay = kLongest;
    settings.sampleRate = kRate;
    settings.rendering = headphones ? Rendering::Binaural : Rendering::Stereo;
    Mixer mixer(settings);
    furnish(mixer);
    numen::audio::Listener ear;
    ear.position = {0, kHead, 0};
    ear.forward = {std::sin(yaw), 0, -std::cos(yaw)};
    mixer.setListener(ear);
    Director director(piece, bank, mixer);
    director.seek(from);
    const auto lead = static_cast<std::size_t>(0.15 * kRate), length = static_cast<std::size_t>((to - from) * kRate);
    std::vector<float> out((lead + length) * 2);
    constexpr std::size_t block = 480;
    for (std::size_t i = 0; i < lead + length; i += block) {
        director.tick();
        mixer.render(out.data() + i * 2, static_cast<int>(std::min(block, lead + length - i)), 2);
    }
    out.erase(out.begin(), out.begin() + static_cast<std::ptrdiff_t>(lead * 2));
    return out;
}

}
