#include "motion.hpp"

#include "audio/thunder.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <vector>

namespace starfarer {

namespace {

constexpr float kTau = 2 * std::numbers::pi_v<float>;
constexpr float kMedium = nvmen::audio::kSpeedOfSound / kMetres;

struct Noise {
    std::uint32_t state = 1;
    float operator()() {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return static_cast<float>(static_cast<std::int32_t>(state)) * 4.656612873e-10f;
    }
};

struct Band {
    float low = 0, band = 0, g = 0.1f, k = 1, a = 1;
    void tune(float hertz, float q, float rate) {
        g = std::tan(std::numbers::pi_v<float> * std::clamp(hertz, 8.0f, rate * 0.44f) / rate);
        k = 1 / q;
        a = 1 / (1 + g * (g + k));
    }
    void step(float x) {
        const float v3 = x - low, v1 = a * (band + g * v3), v2 = low + g * v1;
        band = 2 * v1 - band;
        low = 2 * v2 - low;
        mid = v1;
        deep = v2;
    }
    float mid = 0, deep = 0;
};

struct Glide {
    float now = 0;
    float to(float goal, float keep) { return now = goal + (now - goal) * keep; }
};

struct Drive {
    std::atomic<float> throttle{0.9f}, aft{0}, metres{9000}, level{0};
};

struct Stone {
    std::atomic<float> size{20}, speed{0}, metres{900}, level{0};
};

}

struct State {
    std::array<std::array<Drive, kDrives>, 2> drives;
    std::array<Stone, kStones> stones;
};

namespace {

class Nozzle final : public nvmen::audio::Generator {
public:
    Nozzle(std::shared_ptr<State> state, int set, int index) : state_(std::move(state)), from_(state_->drives[static_cast<std::size_t>(set)][static_cast<std::size_t>(index)]), index_(index) {
        noise_.state = 0x9e3779b9u * static_cast<std::uint32_t>(index * 2 + set + 3) | 1u;
        for (std::size_t k = 0; k < phase_.size(); ++k) phase_[k] = 0.37f * static_cast<float>(k + 1) * static_cast<float>(index + 1);
    }

    void render(float *mono, int frames, int sampleRate) override {
        const float rate = static_cast<float>(sampleRate), keep = std::exp(-1 / (0.012f * rate));
        if (from_.level.load() <= 0 && level_.now < 1e-5f) {
            std::fill_n(mono, frames, 0.0f);
            level_.now = 0;
            power_.now = from_.throttle.load();
            kick_ = 0;
            return;
        }
        for (int done = 0; done < frames;) {
            const int count = std::min(frames - done, 32);
            const float wanted = from_.throttle.load();
            if (wanted < 0.1f) cold_ = true;
            if (cold_ && wanted > 0.25f && power_.now < 0.3f) {
                cold_ = false;
                kick_ = 1;
                thump_ = 0;
            }
            const float power = power_.to(wanted, std::exp(-32 / ((wanted > power_.now ? 0.02f : 0.07f) * rate))), kicking = std::exp(-1 / (0.42f * rate));
            const float behind = std::clamp(from_.aft.load(), -1.0f, 1.0f), far = from_.metres.load(), goal = from_.level.load();
            const float size = index_ == 0 ? 1.0f : 0.6f, base = (index_ == 0 ? 58.0f : 96.0f + 5.0f * static_cast<float>(index_)) * (0.6f + 0.45f * power);
            const float plume = 0.5f + 0.5f * std::exp(-(behind - 0.62f) * (behind - 0.62f) * 5), front = std::max(-behind, 0.0f);
            roar_.tune(base, 0.7f, rate);
            body_.tune(base * 3.1f, 0.6f, rate);
            tear_.tune(base * 13 * (1 + 0.4f * behind), 0.55f, rate);
            hiss_.tune(5200, 0.5f, rate);
            air_.tune(19000 / (1 + far / 420), 0.62f, rate);
            slow_.tune(9, 0.6f, rate);
            const float shaft = index_ == 0 ? 61.0f : 88.0f + 3.1f * static_cast<float>(index_);
            for (int i = 0; i < count; ++i) {
                const float level = level_.to(goal, keep), n = noise_();
                slow_.step(noise_());
                const float surge = 1 + std::clamp(slow_.deep * 16, -0.55f, 0.75f);
                roar_.step(n);
                body_.step(n + 0.3f * noise_());
                tear_.step(n);
                hiss_.step(noise_());
                const float jet = roar_.mid * 4.6f + body_.mid * 1.7f * plume + tear_.mid * 0.52f * plume;
                const float steep = std::max(tear_.mid * surge * 2.4f - 0.55f, 0.0f);
                float tone = 0;
                for (std::size_t k = 0; k < phase_.size(); ++k) {
                    constexpr std::array<float, 6> order{1, 2, 3, 7, 11, 16}, strength{0.42f, 0.30f, 0.20f, 0.07f, 0.045f, 0.03f};
                    phase_[k] += kTau * shaft * power * order[k] * (1 + 0.0015f * slow_.deep * 20) / rate;
                    if (phase_[k] > kTau) phase_[k] -= kTau;
                    tone += std::sin(phase_[k]) * strength[k] * (k < 3 ? 1.0f : 0.5f + 1.5f * front);
                }
                kick_ *= kicking;
                thump_ += kTau * (26 + 44 * kick_ * kick_) / rate;
                if (thump_ > kTau) thump_ -= kTau;
                const float blast = kick_ * (1.5f * std::sin(thump_) + kick_ * kick_ * (tear_.mid * 3.4f + roar_.mid * 5.0f));
                const float alive = std::min(power, 1.0f);
                float y = size * (jet * surge * power * power + (steep * steep * 0.9f + hiss_.mid * 0.10f) * plume * alive * alive + tone * 0.26f * alive + blast);
                air_.step(y);
                y = air_.deep;
                mono[done + i] = std::tanh(y * 0.8f) * level;
            }
            done += count;
        }
    }

private:
    std::shared_ptr<State> state_;
    Drive &from_;
    int index_;
    Noise noise_;
    Band roar_, body_, tear_, hiss_, air_, slow_;
    Glide level_, power_{0.9f};
    float kick_ = 0, thump_ = 0;
    bool cold_ = false;
    std::array<float, 6> phase_{};
};

class Hull final : public nvmen::audio::Generator {
public:
    Hull(std::shared_ptr<State> state, int set) : state_(std::move(state)), from_(state_->drives[static_cast<std::size_t>(set)][kDrives - 1]) { noise_.state = 77773u + static_cast<std::uint32_t>(set) * 991u; }

    void render(float *mono, int frames, int sampleRate) override {
        const float rate = static_cast<float>(sampleRate), keep = std::exp(-1 / (0.03f * rate)), goal = from_.level.load() / (1 + from_.metres.load() / 60);
        if (goal <= 0 && level_.now < 1e-5f) {
            std::fill_n(mono, frames, 0.0f);
            level_.now = 0;
            return;
        }
        constexpr std::array<float, 7> modes{41, 67, 103, 149, 211, 317, 463}, q{30, 34, 40, 36, 44, 50, 60}, gain{0.20f, 0.16f, 0.13f, 0.08f, 0.06f, 0.04f, 0.03f};
        for (std::size_t k = 0; k < modes.size(); ++k) ring_[k].tune(modes[k], q[k], rate);
        for (int i = 0; i < frames; ++i) {
            const float level = level_.to(goal, keep), n = noise_();
            float y = 0;
            for (std::size_t k = 0; k < modes.size(); ++k) {
                ring_[k].step(n);
                y += ring_[k].mid * gain[k];
            }
            phase_ += kTau * 0.31f / rate;
            if (phase_ > kTau) phase_ -= kTau;
            mono[i] = std::tanh(y * 5 * (1 + 0.25f * std::sin(phase_))) * level;
        }
    }

private:
    std::shared_ptr<State> state_;
    Drive &from_;
    Noise noise_;
    std::array<Band, 7> ring_;
    Glide level_;
    float phase_ = 0;
};

class Rock final : public nvmen::audio::Generator {
public:
    Rock(std::shared_ptr<State> state, int slot) : state_(std::move(state)), from_(state_->stones[static_cast<std::size_t>(slot)]) { noise_.state = 31337u + static_cast<std::uint32_t>(slot) * 7577u; }

    void render(float *mono, int frames, int sampleRate) override {
        const float rate = static_cast<float>(sampleRate), keep = std::exp(-1 / (0.02f * rate));
        if (from_.level.load() <= 0 && level_.now < 1e-5f) {
            std::fill_n(mono, frames, 0.0f);
            level_.now = 0;
            return;
        }
        for (int done = 0; done < frames;) {
            const int count = std::min(frames - done, 64);
            const float size = std::max(from_.size.load(), 2.0f), speed = from_.speed.load(), goal = from_.level.load() * std::min(speed * speed / 640000, 2.2f);
            const float shed = std::clamp(0.21f * speed / size * 4, 22.0f, 900.0f);
            wake_.tune(shed, 1.3f, rate);
            deep_.tune(shed * 0.42f, 0.8f, rate);
            dust_.tune(shed * 9, 0.6f, rate);
            air_.tune(18000 / (1 + from_.metres.load() / 260), 0.62f, rate);
            tumble_.tune(3.5f, 0.7f, rate);
            for (int i = 0; i < count; ++i) {
                const float n = noise_();
                tumble_.step(noise_());
                wake_.step(n);
                deep_.step(n);
                dust_.step(n);
                const float turn = 1 + std::clamp(tumble_.deep * 22, -0.7f, 0.8f);
                air_.step((wake_.mid * 2.4f + deep_.mid * 3.6f + dust_.mid * 0.42f * turn) * turn);
                mono[done + i] = std::tanh(air_.deep) * level_.to(goal, keep);
            }
            done += count;
        }
    }

private:
    std::shared_ptr<State> state_;
    Stone &from_;
    Noise noise_;
    Band wake_, deep_, dust_, air_, tumble_;
    Glide level_;
};

}

Motion::Motion() : state_(std::make_shared<State>()) {}

std::shared_ptr<nvmen::audio::Generator> Motion::drive(int set, int index) const {
    set = std::clamp(set, 0, 1);
    if (index >= kDrives - 1) return std::make_shared<Hull>(state_, set);
    return std::make_shared<Nozzle>(state_, set, std::max(index, 0));
}

std::shared_ptr<nvmen::audio::Generator> Motion::stone(int slot) const { return std::make_shared<Rock>(state_, std::clamp(slot, 0, kStones - 1)); }

void Motion::setDrive(int set, int index, float throttle, float aft, float metres, float level) const {
    Drive &d = state_->drives[static_cast<std::size_t>(std::clamp(set, 0, 1))][static_cast<std::size_t>(std::clamp(index, 0, kDrives - 1))];
    d.throttle = throttle;
    d.aft = aft;
    d.metres = metres;
    d.level = level;
}

void Motion::setStone(int slot, float size, float speed, float metres, float level) const {
    Stone &s = state_->stones[static_cast<std::size_t>(std::clamp(slot, 0, kStones - 1))];
    s.size = size;
    s.speed = speed;
    s.metres = metres;
    s.level = level;
}

Samples bolt(float x, float y, float z, std::uint32_t seed) {
    const nvmen::Vec3 middle{x, y, z};
    const float reach = 0.35f * std::sqrt(x * x + y * y + z * z);
    const float turn = static_cast<float>(seed % 628) / 100;
    const nvmen::Vec3 way{std::cos(turn) * reach, (0.35f + 0.3f * std::sin(turn * 3)) * reach, std::sin(turn) * reach};
    const std::array<nvmen::Vec3, 3> rough{middle - way, middle + nvmen::Vec3{way.z, -way.x * 0.2f, way.y} * 0.3f, middle + way};
    const std::vector<nvmen::Vec3> path = nvmen::audio::tortuous(rough, 40, 0.35f, seed);
    Samples out = nvmen::audio::thunder(path, {0, 0, 0}, seed, 48000, 1.2f, 1.1f, true, kMedium);
    float peak = 1e-6f;
    for (float v : out) peak = std::max(peak, std::fabs(v));
    for (float &v : out) v *= 0.9f / peak;
    return out;
}

float boltDelay(float x, float y, float z) { return std::sqrt(x * x + y * y + z * z) * 0.8f / kMedium; }

}
