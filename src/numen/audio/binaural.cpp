#include "audio/binaural.hpp"

#include <algorithm>
#include <cmath>

namespace numen::audio {

Direction directionOf(const Listener &listener, Vec3 position) {
    Direction d;
    const Vec3 offset = position - listener.position;
    const float distance = length(offset);
    if (distance < 1e-6f) return d;
    const Vec3 forward = normalize(listener.forward);
    const Vec3 right = normalize(cross(forward, normalize(listener.up)));
    const Vec3 up = cross(right, forward);
    const Vec3 dir = offset / distance;
    const float x = dot(dir, right), y = dot(dir, up), z = dot(dir, forward);
    d.azimuth = std::atan2(x, z);
    d.elevation = std::asin(std::clamp(y, -1.0f, 1.0f));
    d.lateral = std::asin(std::clamp(x, -1.0f, 1.0f));
    d.front = z;
    return d;
}

float interauralDelay(const Head &head, float lateral) {
    const float theta = std::clamp(std::fabs(lateral), 0.0f, kPi / 2.0f);
    return head.radius / head.speedOfSound * (theta + std::sin(theta));
}

float headShadow(const Head &head, float angleFromEar) {
    const float floor = std::clamp(head.shadowFloor, 0.01f, 1.0f);
    const float theta = std::clamp(angleFromEar, 0.0f, kPi);
    const float limit = std::clamp(head.shadowAngle, 0.1f, kPi);
    const float phase = std::min(theta / limit, 1.0f) * kPi;
    return (1.0f + floor / 2.0f) + (1.0f - floor / 2.0f) * std::cos(phase);
}

float pinnaNotch(float elevation) {
    const float e = std::clamp(elevation, -kPi / 2.0f, kPi / 2.0f);
    return std::clamp(8000.0f + 2000.0f * e / (kPi / 4.0f), 5000.0f, 12000.0f);
}

BinauralCues binaural(const Head &head, const Direction &direction, float spread) {
    BinauralCues cues;
    const float s = 1.0f - std::clamp(spread, 0.0f, 1.0f);
    const float itd = interauralDelay(head, direction.lateral) * s;
    const float x = std::sin(direction.lateral);
    const float toRight = std::acos(std::clamp(x, -1.0f, 1.0f));
    const float toLeft = std::acos(std::clamp(-x, -1.0f, 1.0f));
    const float rear = std::clamp(-direction.front, 0.0f, 1.0f) * std::clamp(head.rearShade, 0.0f, 1.0f);
    const float shade = 1.0f - rear * s;
    cues.left.shadow = (1.0f + (headShadow(head, toLeft) - 1.0f) * s) * shade;
    cues.right.shadow = (1.0f + (headShadow(head, toRight) - 1.0f) * s) * shade;
    if (direction.lateral >= 0.0f) {
        cues.left.delay = itd;
    } else {
        cues.right.delay = itd;
    }
    cues.notch = pinnaNotch(direction.elevation);
    cues.notchDepth = head.notchDepth * std::clamp(0.5f + 0.5f * direction.front, 0.0f, 1.0f) * s;
    return cues;
}

BiquadCoefficients notchFilter(double sampleRate, double frequency, double depth, double q) {
    const double f = std::clamp(frequency, 20.0, sampleRate * 0.45);
    const double a = std::pow(10.0, -std::max(depth, 0.0) / 40.0);
    const double w = 2.0 * 3.14159265358979323846 * f / sampleRate;
    const double alpha = std::sin(w) / (2.0 * std::max(q, 0.1));
    const double c = std::cos(w);
    const double a0 = 1.0 + alpha / a;
    BiquadCoefficients k;
    k.b0 = (1.0 + alpha * a) / a0;
    k.b1 = -2.0 * c / a0;
    k.b2 = (1.0 - alpha * a) / a0;
    k.a1 = -2.0 * c / a0;
    k.a2 = (1.0 - alpha / a) / a0;
    return k;
}

void HeadShadow::set(const Head &head, double sampleRate, float alpha) {
    const double tau = head.radius / (2.0 * head.speedOfSound);
    const double k = 2.0 * sampleRate * tau;
    const double norm = 1.0 / (k + 1.0);
    b0_ = static_cast<float>((alpha * k + 1.0) * norm);
    b1_ = static_cast<float>((1.0 - alpha * k) * norm);
    a1_ = static_cast<float>((1.0 - k) * norm);
}

float HeadShadow::magnitude(double sampleRate, double frequency) const {
    const double w = 2.0 * 3.14159265358979323846 * frequency / sampleRate;
    const double nr = b0_ + b1_ * std::cos(w), ni = -b1_ * std::sin(w);
    const double dr = 1.0 + a1_ * std::cos(w), di = -a1_ * std::sin(w);
    return static_cast<float>(std::sqrt((nr * nr + ni * ni) / (dr * dr + di * di)));
}

void Ears::configure(const Head &head, double sampleRate) {
    head_ = head;
    rate_ = sampleRate;
    reset();
}

void Ears::reset() {
    history_.fill(0.0f);
    cursor_ = 0;
    for (auto &s : shadow_) s.reset();
    for (auto &n : notch_) n.reset();
    notchDepth_ = -1;
    fresh_ = true;
}

void Ears::place(const BinauralCues &cues, int frames) {
    const std::array<EarCue, 2> ears{cues.left, cues.right};
    const float limit = static_cast<float>(kEarFrames - 4);
    for (std::size_t e = 0; e < 2; ++e) {
        delayTarget_[e] = std::clamp(ears[e].delay * static_cast<float>(rate_), 0.0f, limit);
        if (fresh_) delay_[e] = delayTarget_[e];
        delayStep_[e] = frames > 0 ? (delayTarget_[e] - delay_[e]) / static_cast<float>(frames) : 0.0f;
        shadow_[e].set(head_, rate_, ears[e].shadow);
    }
    if (std::fabs(cues.notch - notchFrequency_) > 20.0f || std::fabs(cues.notchDepth - notchDepth_) > 0.1f) {
        notchFrequency_ = cues.notch;
        notchDepth_ = cues.notchDepth;
        const auto k = notchFilter(rate_, notchFrequency_, notchDepth_, 2.0);
        for (auto &n : notch_) n.set(k);
    }
    fresh_ = false;
}

void Ears::process(float x, float &left, float &right) {
    history_[static_cast<std::size_t>(cursor_)] = x;
    std::array<float, 2> out{};
    for (std::size_t e = 0; e < 2; ++e) {
        const float d = delay_[e];
        delay_[e] += delayStep_[e];
        const int whole = static_cast<int>(d);
        const float f = d - static_cast<float>(whole);
        const auto at = [&](int back) { return history_[static_cast<std::size_t>((cursor_ - back + kEarFrames) % kEarFrames)]; };
        const float y = at(whole) + (at(whole + 1) - at(whole)) * f;
        out[e] = static_cast<float>(notch_[e].process(shadow_[e].process(y)));
    }
    cursor_ = (cursor_ + 1) % kEarFrames;
    left = out[0];
    right = out[1];
}

}
