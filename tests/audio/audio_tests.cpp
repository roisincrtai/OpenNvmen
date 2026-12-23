#include "../check.hpp"

#include "audio/dsp.hpp"
#include "audio/engine.hpp"
#include "audio/mixer.hpp"
#include "audio/queue.hpp"
#include "audio/sound.hpp"
#include "audio/spatial.hpp"
#include "audio/stream.hpp"

#include <AudioToolbox/AudioToolbox.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <string>
#include <thread>
#include <unistd.h>
#include <vector>

using namespace numen;
using namespace numen::audio;
using numen::testing::check;

namespace {

constexpr int kRate = 48000;
constexpr double kTau = 6.28318530717958647692;

std::filesystem::path folder() {
    static const std::filesystem::path path = [] {
        auto p = std::filesystem::temp_directory_path() / ("numen-audio-tests-" + std::to_string(::getpid()));
        std::filesystem::create_directories(p);
        return p;
    }();
    return path;
}

std::string file(const std::string &name) { return (folder() / name).string(); }

std::shared_ptr<Sound> constant(int channels, float left, float right, int frames) {
    std::vector<float> data(static_cast<std::size_t>(frames * channels));
    for (int i = 0; i < frames; ++i) {
        data[static_cast<std::size_t>(i * channels)] = left;
        if (channels == 2) data[static_cast<std::size_t>(i * channels + 1)] = right;
    }
    return makeSound(kRate, channels, data);
}

std::shared_ptr<Sound> sine(double frequency, int frames, float amplitude = 0.5f, int rate = kRate) {
    std::vector<float> data(static_cast<std::size_t>(frames));
    for (int i = 0; i < frames; ++i) data[static_cast<std::size_t>(i)] = amplitude * static_cast<float>(std::sin(kTau * frequency * i / rate));
    return makeSound(rate, 1, data);
}

std::vector<float> render(Mixer &mixer, int frames, int block = 256) {
    std::vector<float> out(static_cast<std::size_t>(frames) * 2);
    for (int done = 0; done < frames; done += block) {
        const int n = std::min(block, frames - done);
        mixer.render(out.data() + static_cast<std::ptrdiff_t>(done) * 2, n, 2);
    }
    return out;
}

float left(const std::vector<float> &out, int frame) { return out[static_cast<std::size_t>(frame) * 2]; }
float right(const std::vector<float> &out, int frame) { return out[static_cast<std::size_t>(frame) * 2 + 1]; }

double rms(const std::vector<float> &out, int channel, int from, int to) {
    double sum = 0;
    for (int i = from; i < to; ++i) {
        const double v = out[static_cast<std::size_t>(i) * 2 + static_cast<std::size_t>(channel)];
        sum += v * v;
    }
    return std::sqrt(sum / std::max(to - from, 1));
}

double crossings(const std::vector<float> &out, int channel, int from, int to) {
    int count = 0;
    double first = -1, last = -1;
    for (int i = from + 1; i < to; ++i) {
        const float a = out[static_cast<std::size_t>(i - 1) * 2 + static_cast<std::size_t>(channel)];
        const float b = out[static_cast<std::size_t>(i) * 2 + static_cast<std::size_t>(channel)];
        if (a <= 0.0f && b > 0.0f) {
            const double at = (i - 1) + static_cast<double>(-a) / static_cast<double>(b - a);
            if (first < 0) first = at;
            last = at;
            ++count;
        }
    }
    if (count < 2) return 0;
    return (count - 1) / ((last - first) / kRate);
}

bool near(double a, double b, double tolerance) { return std::fabs(a - b) <= tolerance; }

std::string text(double v) {
    char s[32];
    std::snprintf(s, sizeof s, "%.9g", v);
    return s;
}

void queueTests() {
    Queue<int> q(5);
    check(q.capacity() == 8, "a queue rounds its capacity up to a power of two");
    for (int i = 0; i < 8; ++i) check(q.push(i), "the queue takes items up to its capacity");
    check(!q.push(99), "a full queue refuses an item");
    int v = -1;
    bool ordered = true;
    for (int i = 0; i < 8; ++i) ordered = ordered && q.pop(v) && v == i;
    check(ordered, "the queue gives items back in order");
    check(!q.pop(v), "an empty queue gives nothing");
    check(std::atomic<std::uint64_t>::is_always_lock_free, "the queue's counters are lock-free");

    Queue<std::uint64_t> shared(1024);
    constexpr std::uint64_t kCount = 200000;
    std::thread producer([&] {
        for (std::uint64_t i = 1; i <= kCount; ++i)
            while (!shared.push(i)) std::this_thread::yield();
    });
    std::uint64_t expected = 1, item = 0;
    bool inOrder = true;
    while (expected <= kCount) {
        if (shared.pop(item)) {
            inOrder = inOrder && item == expected;
            ++expected;
        }
    }
    producer.join();
    check(inOrder, "a queue between two threads keeps every item in order");
}

void mixingTests() {
    Mixer mixer;
    auto stereo = constant(2, 0.25f, 0.5f, 48000);
    auto mono = constant(1, 0.125f, 0.0f, 48000);
    PlayOptions a;
    a.volume = 0.5f;
    a.bus = Bus::Effects;
    PlayOptions b;
    b.bus = Bus::Voice;
    b.pan = -1.0f;
    mixer.play(stereo, a);
    mixer.play(mono, b);
    auto out = render(mixer, 1024);
    check(left(out, 0) == 0.25f && right(out, 0) == 0.25f, "two voices sum exactly: " + text(left(out, 0)) + " " + text(right(out, 0)));
    check(left(out, 1023) == 0.25f && right(out, 1023) == 0.25f, "the sum holds over the block");

    mixer.setBusVolume(Bus::Effects, 0.5f);
    out = render(mixer, 256);
    check(left(out, 10) == 0.0625f + 0.125f && right(out, 10) == 0.125f, "a bus volume scales only its bus");
    mixer.setBusMute(Bus::Voice, true);
    out = render(mixer, 256);
    check(left(out, 0) == 0.0625f && right(out, 0) == 0.125f, "a muted bus is silent");
    mixer.setBusVolume(Bus::Master, 2.0f);
    out = render(mixer, 256);
    check(left(out, 0) == 0.125f && right(out, 0) == 0.25f, "the master volume scales everything");
    auto status = mixer.status();
    check(status.buses[static_cast<int>(Bus::Effects)].meter.peak[0] == 0.0625f &&
              status.buses[static_cast<int>(Bus::Effects)].meter.peak[1] == 0.125f,
          "the effects meter reads its bus after the fader");
    check(near(status.buses[0].meter.rms[1], 0.25, 1e-6), "the master meter reads the output");
    check(status.buses[static_cast<int>(Bus::Voice)].meter.peak[0] == 0.0f, "a muted bus meters silence");
    check(status.voices == 2, "two voices play");

    Mixer centre;
    PlayOptions middle;
    centre.play(mono, middle);
    out = render(centre, 64);
    const PanGains g = equalPower(0.0f);
    check(left(out, 5) == 0.125f * g.left && right(out, 5) == 0.125f * g.right, "a centred mono voice is panned at equal power");

    auto take = [] {
        Mixer m;
        auto noise = constant(1, 0.3f, 0, 4000);
        PlayOptions o;
        o.emitter.enabled = true;
        o.emitter.position = {3, 1, -4};
        o.emitter.velocity = {5, 0, 2};
        o.reverbSend = 0.4f;
        m.setReverb({1.0f, 1.2f, 0.4f, 0.01f, 0.5f, 0.6f});
        m.play(noise, o);
        return render(m, 4096, 100);
    };
    const auto one = take();
    const auto two = take();
    check(one == two, "offline rendering is deterministic");
}

void scheduleTests() {
    Mixer mixer;
    std::vector<float> impulse{1.0f, 0.0f, 0.0f, 0.0f};
    auto click = makeSound(kRate, 1, impulse);
    PlayOptions o;
    o.pan = -1.0f;
    o.at = 1000;
    mixer.play(click, o);
    o.at = 1777;
    mixer.play(click, o);
    auto out = render(mixer, 3000, 300);
    int clicks = 0;
    bool placed = left(out, 1000) == 1.0f && left(out, 1777) == 1.0f;
    for (int i = 0; i < 3000; ++i)
        if (left(out, i) != 0.0f) ++clicks;
    check(placed && clicks == 2, "voices start on the exact frame they are scheduled for, across blocks of 300");

    Mixer timed;
    auto tone = constant(1, 0.5f, 0, 48000);
    PlayOptions p;
    p.pan = -1.0f;
    const VoiceId id = timed.play(tone, p);
    timed.setVolume(id, 0.25f, 2000);
    timed.stop(id, 0.0f, 4000);
    out = render(timed, 5000, 333);
    check(left(out, 1999) == 0.5f, "the volume holds until its change is due");
    check(left(out, 2000) < 0.5f && left(out, 2000) > 0.125f, "a volume change starts on its frame");
    check(left(out, 2000 + kGainRamp - 1) == 0.125f, "a volume change ramps in " + std::to_string(kGainRamp) + " frames: " +
                                                         text(left(out, 2000 + kGainRamp - 2)) + " " + text(left(out, 2000 + kGainRamp - 1)));
    check(left(out, 3999) == 0.125f && left(out, 4000) == 0.0f, "a voice stops on the exact frame it is scheduled for: " + text(left(out, 3999)) + " " +
                                                                    text(left(out, 4000)));
    check(!timed.playing(id), "a stopped voice no longer plays");
    check(timed.now() == 5000, "the mixer clock counts rendered frames");

    Mixer late;
    p.at = 0;
    late.play(tone, p);
    late.render(out.data(), 100, 2);
    p.at = 50;
    late.play(click, p);
    out.assign(200, 0);
    late.render(out.data(), 100, 2);
    check(near(left(out, 0), 1.5, 1e-6), "a command scheduled in the past plays at once");
}

void filterTests() {
    const auto low = BiquadCoefficients::lowPass(kRate, 1000, 0.70710678);
    const auto high = BiquadCoefficients::highPass(kRate, 1000, 0.70710678);
    auto db = [](double v) { return 20.0 * std::log10(v); };
    check(near(db(low.magnitude(kRate, 1000)), -3.0103, 0.01), "a low-pass is 3 dB down at its cutoff");
    check(near(db(low.magnitude(kRate, 50)), 0.0, 0.01), "a low-pass passes low frequencies");
    check(db(low.magnitude(kRate, 10000)) < -38.0, "a low-pass falls 12 dB per octave above its cutoff: " + text(db(low.magnitude(kRate, 10000))));
    check(near(db(high.magnitude(kRate, 1000)), -3.0103, 0.01), "a high-pass is 3 dB down at its cutoff");
    check(near(db(high.magnitude(kRate, 20000)), 0.0, 0.1), "a high-pass passes high frequencies");
    check(db(high.magnitude(kRate, 100)) < -38.0, "a high-pass falls below its cutoff");
    for (const auto &[coefficients, frequency] : {std::pair{low, 1000.0}, std::pair{low, 4000.0}, std::pair{high, 250.0}, std::pair{high, 1000.0}}) {
        Biquad filter;
        filter.set(coefficients);
        double in = 0, out = 0;
        for (int i = 0; i < kRate; ++i) {
            const float x = static_cast<float>(std::sin(kTau * frequency * i / kRate));
            const float y = filter.process(x);
            if (i >= kRate / 2) {
                in += static_cast<double>(x) * x;
                out += static_cast<double>(y) * y;
            }
        }
        const double measured = db(std::sqrt(out / in));
        const double expected = db(coefficients.magnitude(kRate, frequency));
        check(near(measured, expected, 0.02), "a filtered sine at " + text(frequency) + " Hz measures " + text(measured) + " dB, as computed " +
                                                    text(expected));
    }

    Mixer mixer;
    mixer.setBusFilter(Bus::Effects, FilterKind::LowPass, 1000);
    PlayOptions o;
    o.pan = -1;
    o.loop = true;
    mixer.play(sine(4000, 48000, 0.5f), o);
    auto out = render(mixer, 24000);
    const double expected = 0.5 / std::sqrt(2.0) * low.magnitude(kRate, 4000);
    check(near(rms(out, 0, 12000, 24000), expected, expected * 0.01), "a bus low-pass filters what plays on it");
}

void resampleTests() {
    const int source = 44100;
    std::vector<float> data(static_cast<std::size_t>(source * 2));
    for (int i = 0; i < source * 2; ++i) data[static_cast<std::size_t>(i)] = static_cast<float>(0.5 * std::sin(kTau * 1000.0 * i / source));
    check(writeWave(file("sine44k.wav"), source, 1, data, 32), "a 44.1 kHz float sine is written");
    std::string problem;
    auto sound = decode(file("sine44k.wav"), kRate, &problem);
    check(sound != nullptr, "the 44.1 kHz sine decodes through nxmpeg: " + problem);
    if (!sound) return;
    check(std::abs(sound->frames() - 2 * kRate) <= 2, "two seconds at 44.1 kHz become two seconds at 48 kHz: " + std::to_string(sound->frames()));
    double signal = 0, noise = 0;
    for (std::int64_t n = 2000; n + 2000 < sound->frames(); ++n) {
        const double ideal = 0.5 * std::sin(kTau * 1000.0 * static_cast<double>(n) / kRate);
        const double e = sound->at(0, n) - ideal;
        signal += ideal * ideal;
        noise += e * e;
    }
    const double snr = 10 * std::log10(signal / noise);
    std::printf("resampling 1 kHz from 44.1 kHz to 48 kHz: SNR %.1f dB\n", snr);
    check(snr > 90.0, "resampling 44.1 kHz to 48 kHz keeps a 1 kHz sine above 90 dB SNR: " + text(snr));

    std::vector<float> shorts(data.size());
    for (std::size_t i = 0; i < data.size(); ++i) shorts[i] = data[i];
    check(writeWave(file("sine44k16.wav"), source, 1, shorts, 16), "a 16-bit sine is written");
    auto quantized = decode(file("sine44k16.wav"), kRate, &problem);
    if (quantized) {
        signal = noise = 0;
        for (std::int64_t n = 2000; n + 2000 < quantized->frames(); ++n) {
            const double ideal = 0.5 * std::sin(kTau * 1000.0 * static_cast<double>(n) / kRate);
            signal += ideal * ideal;
            noise += (quantized->at(0, n) - ideal) * (quantized->at(0, n) - ideal);
        }
        const double snr16 = 10 * std::log10(signal / noise);
        check(snr16 > 85.0, "a 16-bit sine resampled to 48 kHz stays above 85 dB SNR: " + text(snr16));
    }
}

void panningTests() {
    for (float p = -1.0f; p <= 1.0f; p += 0.125f) {
        const PanGains g = equalPower(p);
        check(near(g.left * g.left + g.right * g.right, 1.0, 1e-6), "equal-power panning keeps the power at " + text(p));
    }
    check(equalPower(-1).left == 1.0f && equalPower(-1).right == 0.0f, "hard left is the left channel only");
    check(equalPower(1).left == 0.0f && equalPower(1).right == 1.0f, "hard right is the right channel only");
    check(near(equalPower(0).left, std::sqrt(0.5), 1e-7) && near(equalPower(0).right, std::sqrt(0.5), 1e-7), "the centre is 3 dB down on each side");
    check(near(equalPower(0.5f).right, std::sin(kTau * 3.0 / 16.0), 1e-6) && near(equalPower(0.5f).left, std::cos(kTau * 3.0 / 16.0), 1e-6),
          "half right is three eighths of the quarter turn");
    Listener listener;
    check(near(panOf(listener, {5, 0, 0}), 1.0, 1e-6), "a sound to the right pans right");
    check(near(panOf(listener, {-5, 0, 0}), -1.0, 1e-6), "a sound to the left pans left");
    check(near(panOf(listener, {0, 0, -5}), 0.0, 1e-6), "a sound ahead is centred");
    check(near(panOf(listener, {3, 0, -3}), std::sqrt(0.5), 1e-6), "a sound ahead and right pans by its angle");
    Listener turned;
    turned.forward = {1, 0, 0};
    check(near(panOf(turned, {0, 0, 5}), 1.0, 1e-6), "panning follows the listener's facing");

    Mixer mixer;
    PlayOptions o;
    o.emitter.enabled = true;
    o.emitter.model = Attenuation::None;
    o.emitter.position = {5, 0, 0};
    mixer.play(constant(1, 0.5f, 0, 4000), o);
    auto out = render(mixer, 256);
    check(left(out, 10) == 0.0f && right(out, 10) == 0.5f, "a positioned sound to the right plays on the right");
}

void attenuationTests() {
    check(attenuation(Attenuation::Inverse, 1, 1, 100, 1) == 1.0f, "inverse distance is unity at the minimum distance");
    check(near(attenuation(Attenuation::Inverse, 2, 1, 100, 1), 0.5, 1e-7), "inverse distance halves at twice the minimum");
    check(near(attenuation(Attenuation::Inverse, 4, 2, 100, 0.5f), 2.0 / 3.0, 1e-7), "rolloff slows inverse distance");
    check(near(attenuation(Attenuation::Inverse, 1000, 1, 100, 1), 1.0 / 100.0, 1e-7), "inverse distance stops falling at the maximum");
    check(attenuation(Attenuation::Inverse, 0.1f, 1, 100, 1) == 1.0f, "nearer than the minimum is unity");
    check(near(attenuation(Attenuation::Linear, 50.5f, 1, 100, 1), 0.5, 1e-6), "linear distance is half way at half way");
    check(attenuation(Attenuation::Linear, 100, 1, 100, 1) == 0.0f, "linear distance reaches silence at the maximum");
    check(near(attenuation(Attenuation::Exponential, 4, 1, 100, 1), 0.25, 1e-7), "exponential distance with rolloff 1 is 1/d");
    check(near(attenuation(Attenuation::Exponential, 4, 1, 100, 2), 1.0 / 16.0, 1e-7), "exponential distance with rolloff 2 is 1/d^2");
    check(attenuation(Attenuation::None, 50, 1, 100, 1) == 1.0f, "no attenuation is unity");
    float previous = 2.0f;
    bool falling = true;
    for (float d = 1; d <= 100; d += 1) {
        const float g = attenuation(Attenuation::Inverse, d, 1, 100, 1);
        falling = falling && g < previous;
        previous = g;
    }
    check(falling, "inverse distance falls all the way to the maximum");

    Mixer mixer;
    PlayOptions o;
    o.emitter.enabled = true;
    o.emitter.position = {0, 0, -2};
    mixer.play(constant(1, 0.5f, 0, 4000), o);
    auto out = render(mixer, 256);
    check(near(left(out, 10), 0.5 * 0.5 * std::sqrt(0.5), 1e-7), "a sound at twice its minimum distance plays at half amplitude");
}

void dopplerTests() {
    const double c = kSpeedOfSound;
    for (const auto &[speed, label] : {std::pair{34.33f, "approaching"}, std::pair{-34.33f, "receding"}}) {
        Mixer mixer;
        PlayOptions o;
        o.loop = true;
        o.emitter.enabled = true;
        o.emitter.model = Attenuation::None;
        o.emitter.position = {0, 0, -10};
        o.emitter.velocity = {0, 0, speed};
        mixer.play(sine(1000, 48000), o);
        auto out = render(mixer, 96000);
        const double measured = crossings(out, 0, 2000, 96000);
        const double expected = 1000.0 * c / (c - speed);
        check(near(measured, expected, expected * 0.001),
              std::string("a ") + label + " source is heard at " + text(measured) + " Hz, as Doppler gives " + text(expected));
    }
    Mixer mixer;
    Listener listener;
    listener.velocity = {0, 0, -34.33f};
    mixer.setListener(listener);
    PlayOptions o;
    o.loop = true;
    o.emitter.enabled = true;
    o.emitter.model = Attenuation::None;
    o.emitter.position = {0, 0, -10};
    mixer.play(sine(1000, 48000), o);
    auto out = render(mixer, 96000);
    const double expected = 1000.0 * (c + 34.33) / c;
    check(near(crossings(out, 0, 2000, 96000), expected, expected * 0.001), "a listener moving towards a source hears it higher");
    Emitter still;
    still.position = {0, 0, -10};
    check(dopplerPitch(Listener{}, still) == 1.0f, "nothing moving keeps the pitch");
    Emitter off = still;
    off.velocity = {0, 0, 100};
    off.doppler = 0;
    check(dopplerPitch(Listener{}, off) == 1.0f, "a Doppler factor of zero turns it off");
}

void occlusionTests() {
    check(occlusionCutoff(0) == 0.0f, "an open sound is not filtered");
    check(near(occlusionCutoff(1), kClosedCutoff, 0.5), "a fully occluded sound is filtered at 500 Hz");
    check(occlusionCutoff(0.25f) > occlusionCutoff(0.75f), "more occlusion filters lower");
    Mixer mixer;
    PlayOptions o;
    o.loop = true;
    o.emitter.enabled = true;
    o.emitter.model = Attenuation::None;
    o.emitter.position = {-1, 0, 0};
    o.emitter.occlusion = 1.0f;
    mixer.play(sine(4000, 48000, 0.5f), o);
    auto out = render(mixer, 24000);
    const double expected = 0.5 / std::sqrt(2.0) * BiquadCoefficients::lowPass(kRate, kClosedCutoff, 0.70710678).magnitude(kRate, 4000);
    check(near(rms(out, 0, 12000, 24000), expected, expected * 0.01), "occlusion is a low-pass: " + text(rms(out, 0, 12000, 24000)) + " " + text(expected));
}

void loopTests() {
    std::vector<float> ramp(300);
    for (int i = 0; i < 300; ++i) ramp[static_cast<std::size_t>(i)] = static_cast<float>(i) / 512.0f;
    auto sound = makeSound(kRate, 1, ramp);
    sound->loopStart = 100;
    sound->loopEnd = 200;
    Mixer mixer;
    PlayOptions o;
    o.pan = -1;
    o.loop = true;
    mixer.play(sound, o);
    auto out = render(mixer, 1000, 77);
    bool exact = true;
    for (int i = 0; i < 1000; ++i) {
        const int expected = i < 200 ? i : 100 + (i - 200) % 100;
        exact = exact && left(out, i) == static_cast<float>(expected) / 512.0f;
    }
    check(exact, "a looping sound repeats exactly between its loop points");

    Mixer once;
    o.loop = false;
    const VoiceId id = once.play(sound, o);
    out = render(once, 400);
    check(left(out, 299) == 299.0f / 512.0f && left(out, 300) == 0.0f && !once.playing(id), "a sound that does not loop ends after its last frame");

    std::vector<float> fileRamp(3000);
    for (int i = 0; i < 3000; ++i) fileRamp[static_cast<std::size_t>(i)] = static_cast<float>(i) / 4096.0f;
    check(writeWave(file("ramp.wav"), kRate, 1, fileRamp, 32), "a ramp is written for streaming");
    std::string problem;
    auto stream = MusicStream::open(file("ramp.wav"), kRate, &problem);
    check(stream != nullptr, "the ramp opens as a stream: " + problem);
    if (!stream) return;
    stream->setLoop(true, 1000, 2500);
    Mixer music;
    music.playMusic(stream);
    std::vector<float> all;
    for (int i = 0; i < 16; ++i) {
        stream->waitBuffered(512, 5000);
        auto chunk = render(music, 512);
        all.insert(all.end(), chunk.begin(), chunk.end());
    }
    exact = true;
    for (int i = 0; i < 8192; ++i) {
        const int expected = i < 2500 ? i : 1000 + (i - 2500) % 1500;
        exact = exact && all[static_cast<std::size_t>(i) * 2] == static_cast<float>(expected) / 4096.0f &&
                all[static_cast<std::size_t>(i) * 2 + 1] == static_cast<float>(expected) / 4096.0f;
    }
    check(exact, "streamed music loops exactly between its loop points");
    check(stream->loops() >= 4, "the stream went round its loop");
    check(stream->underruns() == 0, "the stream kept ahead of the mixer");

    auto ending = MusicStream::open(file("ramp.wav"), kRate, &problem);
    Mixer short_;
    short_.playMusic(ending);
    for (int i = 0; i < 8; ++i) {
        ending->waitBuffered(512, 5000);
        render(short_, 512);
    }
    check(short_.status().decks == 0, "music that does not loop ends");
    check(short_.held() == 1, "an ended stream waits for update to be let go");
    short_.update();
    check(short_.held() == 0, "update lets go of ended music");
}

void crossfadeTests() {
    std::vector<float> half(4800, 0.5f), quarter(4800, 0.25f);
    check(writeWave(file("half.wav"), kRate, 1, half, 32) && writeWave(file("quarter.wav"), kRate, 1, quarter, 32), "two constant pieces are written");
    for (Crossfade curve : {Crossfade::Linear, Crossfade::EqualPower}) {
        auto a = MusicStream::open(file("half.wav"), kRate);
        auto b = MusicStream::open(file("quarter.wav"), kRate);
        if (!a || !b) {
            check(false, "the constant pieces open");
            return;
        }
        a->setLoop(true);
        b->setLoop(true);
        Mixer mixer;
        mixer.playMusic(a, 0.0f, 0, curve);
        mixer.playMusic(b, 0.1f, 2000, curve);
        std::vector<float> out;
        for (int i = 0; i < 24; ++i) {
            a->waitBuffered(512, 5000);
            b->waitBuffered(512, 5000);
            auto chunk = render(mixer, 512);
            out.insert(out.end(), chunk.begin(), chunk.end());
        }
        const double mid = curve == Crossfade::Linear ? 0.375 : 0.75 * std::sqrt(0.5);
        const std::string name = curve == Crossfade::Linear ? "linear" : "equal-power";
        check(left(out, 1999) == 0.5f, name + ": the first piece plays alone before the crossfade");
        check(near(left(out, 2000 + 2400), mid, 2e-4), name + ": half way through the crossfade both play: " + text(left(out, 4400)));
        check(near(left(out, 2000 + 4800 + 10), 0.25, 1e-6), name + ": after the crossfade the second piece plays alone");
        check(mixer.status().decks == 1, name + ": the faded piece is let go");
    }
}

void stealingTests() {
    auto tone = constant(1, 0.1f, 0, 48000);
    tone->maxVoices = 2;
    tone->steal = Steal::Oldest;
    Mixer mixer;
    PlayOptions o;
    const VoiceId first = mixer.play(tone, o);
    render(mixer, 64);
    const VoiceId second = mixer.play(tone, o);
    render(mixer, 64);
    const VoiceId third = mixer.play(tone, o);
    render(mixer, 480);
    auto status = mixer.status();
    check(status.voices == 2, "a sound limited to two voices plays two");
    check(status.stolen == 1, "the third voice steals one");
    check(!mixer.playing(first) && mixer.playing(second) && mixer.playing(third), "the oldest voice is stolen");

    auto quiet = constant(1, 0.5f, 0, 48000);
    quiet->maxVoices = 2;
    quiet->steal = Steal::Quietest;
    Mixer q;
    o.volume = 0.9f;
    const VoiceId loud = q.play(quiet, o);
    o.volume = 0.1f;
    const VoiceId soft = q.play(quiet, o);
    render(q, 64);
    o.volume = 0.5f;
    const VoiceId newer = q.play(quiet, o);
    render(q, 480);
    check(q.playing(loud) && !q.playing(soft) && q.playing(newer), "the quietest voice is stolen");

    auto proud = constant(1, 0.5f, 0, 48000);
    proud->maxVoices = 1;
    proud->steal = Steal::None;
    Mixer n;
    const VoiceId kept = n.play(proud, o);
    const VoiceId refused = n.play(proud, o);
    render(n, 64);
    check(n.playing(kept) && !n.playing(refused) && n.status().rejected == 1, "a sound that does not steal refuses a voice over its limit");

    MixerSettings small;
    small.maxVoices = 4;
    Mixer limited(small);
    auto any = constant(1, 0.01f, 0, 48000);
    std::vector<VoiceId> ids;
    for (int i = 0; i < 4; ++i) {
        PlayOptions p;
        p.priority = i == 0 ? 5 : 0;
        ids.push_back(limited.play(any, p));
        render(limited, 16);
    }
    PlayOptions p;
    const VoiceId fifth = limited.play(any, p);
    render(limited, 480);
    check(limited.status().voices == 4, "the mixer keeps to its voice limit");
    check(limited.playing(ids[0]) && !limited.playing(ids[1]) && limited.playing(fifth), "the oldest voice of the lowest priority is stolen");
    p.priority = -1;
    const VoiceId lowly = limited.play(any, p);
    render(limited, 64);
    check(!limited.playing(lowly), "a voice of lower priority than all playing is refused");

    auto steady = constant(1, 0.5f, 0, 48000);
    steady->maxVoices = 1;
    Mixer fade;
    PlayOptions left1;
    left1.pan = -1;
    fade.play(steady, left1);
    render(fade, 100);
    fade.play(steady, left1);
    auto out = render(fade, 480);
    check(near(left(out, 0), 1.0, 1e-3) && near(left(out, 400), 0.5, 1e-6), "a stolen voice fades out over 5 ms instead of clicking");
}

void reverbTests() {
    Reverb reverb(kRate);
    ReverbSettings settings{1.0f, 1.0f, 0.0f, 0.0f, 1.0f, 0.6f};
    reverb.configure(settings);
    const int n = kRate * 2;
    std::vector<float> in(static_cast<std::size_t>(n), 0.0f), silent(in.size(), 0.0f), l(in.size()), r(in.size());
    in[0] = 1.0f;
    reverb.process(in.data(), in.data(), l.data(), r.data(), n);
    bool finite = true;
    double early = 0, late = 0, difference = 0;
    for (int i = 0; i < n; ++i) {
        const auto k = static_cast<std::size_t>(i);
        finite = finite && std::isfinite(l[k]) && std::isfinite(r[k]);
        const double e = static_cast<double>(l[k]) * l[k] + static_cast<double>(r[k]) * r[k];
        if (i >= kRate / 10 && i < kRate / 5) early += e;
        if (i >= kRate * 6 / 10 && i < kRate * 7 / 10) late += e;
        difference += std::fabs(l[k] - r[k]);
    }
    check(finite && early > 0, "the reverb rings after an impulse");
    const double decayDb = 10 * std::log10(late / early);
    const double expectedDb = -60.0 * 0.5 / settings.decay;
    check(near(decayDb, expectedDb, 6.0), "the reverb tail falls about 60 dB per decay time: " + text(decayDb) + " dB over 0.5 s");
    check(difference > 1.0, "the reverb's two sides differ");

    ReverbZone hall;
    hall.centre = {0, 0, 0};
    hall.inner = 5;
    hall.outer = 15;
    hall.settings = {2.0f, 3.0f, 0.3f, 0.05f, 0.6f, 0.7f};
    ReverbSettings outside{1.0f, 0.5f, 0.5f, 0.0f, 0.0f, 0.5f};
    std::vector<ReverbZone> zones{hall};
    check(blendZones(zones, {1, 0, 0}, outside).decay == 3.0f, "inside a zone its reverb is used");
    check(blendZones(zones, {20, 0, 0}, outside).decay == 0.5f, "outside every zone the outside reverb is used");
    const auto between = blendZones(zones, {10, 0, 0}, outside);
    check(near(between.decay, 1.75, 1e-5) && near(between.wet, 0.3, 1e-6), "half way out of a zone the reverbs are blended evenly");
    ReverbZone cave = hall;
    cave.centre = {4, 0, 0};
    cave.settings.decay = 5.0f;
    zones.push_back(cave);
    check(near(blendZones(zones, {2, 0, 0}, outside).decay, 4.0, 1e-5), "two zones that both hold the listener are averaged");

    Mixer mixer;
    mixer.setReverb(outside);
    mixer.setZones(std::vector<ReverbZone>{hall});
    Listener listener;
    listener.position = {30, 0, 0};
    mixer.setListener(listener);
    render(mixer, 64);
    check(mixer.status().reverb.wet == 0.0f, "far from the zone the mixer uses the outside reverb");
    listener.position = {0, 0, 0};
    mixer.setListener(listener);
    render(mixer, 64);
    check(mixer.status().reverb.decay == 3.0f && mixer.status().reverb.wet == 0.6f, "inside the zone the mixer uses the zone's reverb");
    PlayOptions o;
    o.reverbSend = 1.0f;
    o.pan = -1.0f;
    mixer.play(makeSound(kRate, 1, std::vector<float>{1.0f}), o);
    auto out = render(mixer, kRate);
    check(rms(out, 1, kRate / 10, kRate / 2) > 1e-4, "a sound sent to the reverb rings on both sides");
}

void compressorTests() {
    check(near(Compressor::curve(-6, -12, 4, 0), -10.5, 1e-5), "a 4:1 compressor turns 6 dB over into 1.5 dB over");
    check(Compressor::curve(-20, -12, 4, 0) == -20.0f, "below the threshold nothing changes");
    check(near(Compressor::curve(-12 + 3, -12, 4, 6), Compressor::curve(-12 + 3.0001f, -12, 4, 0), 1e-3), "the soft knee meets the hard curve");
    check(near(Compressor::curve(-12 - 3, -12, 4, 6), -15.0, 1e-5), "the soft knee meets the straight line");

    Compressor compressor;
    CompressorSettings settings;
    settings.enabled = true;
    settings.threshold = -12;
    settings.ratio = 4;
    settings.attack = 0.001f;
    settings.release = 0.05f;
    compressor.configure(settings, kRate);
    std::vector<float> l(kRate, 0.5f), r(kRate, 0.5f);
    compressor.process(l.data(), r.data(), kRate);
    const double level = 20 * std::log10(0.5);
    const double expected = std::pow(10.0, Compressor::curve(static_cast<float>(level), -12, 4, 0) / 20.0);
    check(near(l.back(), expected, 1e-4), "a steady level is compressed to the curve: " + text(l.back()) + " " + text(expected));
    check(near(compressor.reduction(), level - Compressor::curve(static_cast<float>(level), -12, 4, 0), 1e-2), "the compressor reports its gain reduction");

    Compressor limiter;
    CompressorSettings limit;
    limit.enabled = true;
    limit.limiter = true;
    limit.threshold = -1;
    limit.release = 0.05f;
    limiter.configure(limit, kRate);
    std::vector<float> a(kRate), b(kRate);
    for (int i = 0; i < kRate; ++i) {
        a[static_cast<std::size_t>(i)] = static_cast<float>(2.0 * std::sin(kTau * 100 * i / kRate) * (i % 4800 < 2400 ? 1.0 : 0.2));
        b[static_cast<std::size_t>(i)] = a[static_cast<std::size_t>(i)];
    }
    limiter.process(a.data(), b.data(), kRate);
    float most = 0;
    for (float v : a) most = std::max(most, std::fabs(v));
    const float ceiling = std::pow(10.0f, -1.0f / 20.0f);
    check(most <= ceiling + 1e-6f, "the limiter never lets a peak over its ceiling: " + text(most));
    check(most > ceiling * 0.95f, "the limiter still reaches its ceiling");
    check(limiter.latency() == 72, "the limiter looks 1.5 ms ahead");

    Mixer mixer;
    mixer.setBusCompressor(Bus::Master, limit);
    PlayOptions o;
    o.pan = -1.0f;
    o.volume = 3.0f;
    mixer.play(sine(200, 48000, 0.9f), o);
    auto out = render(mixer, 24000);
    float peak = 0;
    for (int i = 0; i < 24000; ++i) peak = std::max(peak, std::fabs(left(out, i)));
    check(peak <= ceiling + 1e-6f, "a limiter on the master keeps the output under its ceiling");
    check(mixer.status().buses[0].reduction > 6.0f, "the master reports its limiting");
}

void duckingTests() {
    Mixer mixer;
    Ducking duck;
    duck.enabled = true;
    duck.trigger = Bus::Voice;
    duck.depth = 0.25f;
    duck.attack = 0.01f;
    duck.release = 0.05f;
    mixer.setDucking(Bus::Music, duck);
    PlayOptions bed;
    bed.bus = Bus::Music;
    bed.loop = true;
    bed.pan = -1;
    mixer.play(constant(1, 0.5f, 0, 4800), bed);
    auto out = render(mixer, 4800);
    check(left(out, 4000) == 0.5f && mixer.status().buses[1].duck == 1.0f, "music plays undimmed while nobody speaks");
    PlayOptions line;
    line.bus = Bus::Voice;
    line.pan = 1;
    const VoiceId speech = mixer.play(constant(1, 0.3f, 0, 48000), line);
    out = render(mixer, 9600);
    check(near(mixer.status().buses[1].duck, 0.25, 1e-4), "music ducks under the voice bus: " + text(mixer.status().buses[1].duck));
    check(near(left(out, 9599), 0.125, 1e-4) && right(out, 9599) == 0.3f, "the ducked music is quieter and the voice is not");
    mixer.stop(speech);
    render(mixer, 24000);
    check(near(mixer.status().buses[1].duck, 1.0, 1e-4), "music comes back when the voice ends");
}

void meterTests() {
    Mixer mixer;
    PlayOptions o;
    o.bus = Bus::Ambience;
    const VoiceId id = mixer.play(constant(2, 0.5f, -0.25f, 48000), o);
    render(mixer, 512);
    auto s = mixer.status();
    const auto &m = s.buses[static_cast<int>(Bus::Ambience)].meter;
    check(m.peak[0] == 0.5f && m.peak[1] == 0.25f, "the bus meter reads the peak of each side");
    check(near(m.rms[0], 0.5, 1e-6) && near(m.rms[1], 0.25, 1e-6), "the bus meter reads the RMS of each side");
    check(s.buses[static_cast<int>(Bus::Effects)].meter.peak[0] == 0.0f, "an idle bus reads silence");
    mixer.stop(id);
    render(mixer, 4800);
    s = mixer.status();
    const auto &after = s.buses[static_cast<int>(Bus::Ambience)].meter;
    check(after.peak[0] == 0.0f, "the peak falls to nothing when the sound ends");
    check(after.hold[0] > 0.0f && after.hold[0] < 0.5f, "the held peak falls away slowly");
}

void decodeTests() {
    std::vector<float> data(2000 * 2);
    for (int i = 0; i < 2000; ++i) {
        data[static_cast<std::size_t>(i * 2)] = static_cast<float>((i % 200) - 100) / 128.0f;
        data[static_cast<std::size_t>(i * 2 + 1)] = static_cast<float>(-(i % 50)) / 64.0f;
    }
    check(writeWave(file("stereo16.wav"), kRate, 2, data, 16), "a 16-bit stereo WAV is written");
    std::string problem;
    auto sound = decode(file("stereo16.wav"), kRate, &problem);
    check(sound != nullptr, "the 16-bit WAV decodes: " + problem);
    if (sound) {
        bool same = sound->channels == 2 && sound->frames() == 2000;
        for (int i = 0; same && i < 2000; ++i)
            same = sound->at(0, i) == data[static_cast<std::size_t>(i * 2)] && sound->at(1, i) == data[static_cast<std::size_t>(i * 2 + 1)];
        check(same, "a WAV at the mixer's rate decodes sample for sample");
    }
    check(decode(file("missing.wav"), kRate, &problem) == nullptr && !problem.empty(), "a missing file is an error: " + problem);

    const std::string aac = file("tone.m4a");
    AudioStreamBasicDescription target{};
    target.mSampleRate = 44100;
    target.mFormatID = kAudioFormatMPEG4AAC;
    target.mChannelsPerFrame = 2;
    AudioStreamBasicDescription client{};
    client.mSampleRate = 44100;
    client.mFormatID = kAudioFormatLinearPCM;
    client.mFormatFlags = kAudioFormatFlagIsFloat | kAudioFormatFlagIsPacked;
    client.mChannelsPerFrame = 2;
    client.mBitsPerChannel = 32;
    client.mFramesPerPacket = 1;
    client.mBytesPerFrame = 8;
    client.mBytesPerPacket = 8;
    CFURLRef url = CFURLCreateFromFileSystemRepresentation(nullptr, reinterpret_cast<const UInt8 *>(aac.c_str()),
                                                           static_cast<CFIndex>(aac.size()), false);
    ExtAudioFileRef out = nullptr;
    bool written = ExtAudioFileCreateWithURL(url, kAudioFileM4AType, &target, nullptr, kAudioFileFlags_EraseFile, &out) == noErr;
    CFRelease(url);
    written = written && ExtAudioFileSetProperty(out, kExtAudioFileProperty_ClientDataFormat, sizeof(client), &client) == noErr;
    const int frames = 44100 * 2;
    std::vector<float> tone(static_cast<std::size_t>(frames) * 2);
    for (int i = 0; i < frames; ++i) {
        tone[static_cast<std::size_t>(i) * 2] = static_cast<float>(0.4 * std::sin(kTau * 440.0 * i / 44100));
        tone[static_cast<std::size_t>(i) * 2 + 1] = static_cast<float>(0.2 * std::sin(kTau * 660.0 * i / 44100));
    }
    if (written) {
        AudioBufferList list{};
        list.mNumberBuffers = 1;
        list.mBuffers[0].mNumberChannels = 2;
        list.mBuffers[0].mDataByteSize = static_cast<UInt32>(tone.size() * sizeof(float));
        list.mBuffers[0].mData = tone.data();
        written = ExtAudioFileWrite(out, static_cast<UInt32>(frames), &list) == noErr;
    }
    if (out != nullptr) ExtAudioFileDispose(out);
    check(written, "an AAC file is written with AudioToolbox");
    if (!written) return;
    Decoder decoder;
    check(decoder.open(aac, kRate), "the AAC file opens in nxmpeg: " + decoder.error());
    check(decoder.codec() == "aac" && decoder.format().rfind("mov", 0) == 0, "nxmpeg reads it with its mov demuxer and aac decoder: " + decoder.format() + " " + decoder.codec());
    check(decoder.sourceRate() == 44100 && decoder.channels() == 2, "the AAC file is 44.1 kHz stereo");
    auto decoded = decode(aac, kRate, &problem);
    check(decoded != nullptr, "the AAC file decodes: " + problem);
    if (!decoded) return;
    check(near(static_cast<double>(decoded->frames()) / kRate, 2.0, 0.1), "two seconds of AAC decode to about two seconds: " + text(decoded->frames()));
    std::vector<float> stereo(static_cast<std::size_t>(decoded->frames()) * 2);
    for (std::int64_t i = 0; i < decoded->frames(); ++i) {
        stereo[static_cast<std::size_t>(i) * 2] = decoded->at(0, i);
        stereo[static_cast<std::size_t>(i) * 2 + 1] = decoded->at(1, i);
    }
    const int end = static_cast<int>(decoded->frames()) - 8000;
    check(near(crossings(stereo, 0, 8000, end), 440.0, 0.5), "the AAC left side is the 440 Hz tone: " + text(crossings(stereo, 0, 8000, end)));
    check(near(crossings(stereo, 1, 8000, end), 660.0, 0.5), "the AAC right side is the 660 Hz tone: " + text(crossings(stereo, 1, 8000, end)));
    check(near(rms(stereo, 0, 8000, end), 0.4 / std::sqrt(2.0), 0.01), "the AAC left side keeps its level: " + text(rms(stereo, 0, 8000, end)));
    check(near(rms(stereo, 1, 8000, end), 0.2 / std::sqrt(2.0), 0.01), "the AAC right side keeps its level: " + text(rms(stereo, 1, 8000, end)));
}

void commandTests() {
    Mixer mixer;
    auto tone = constant(1, 0.1f, 0, 480000);
    PlayOptions o;
    o.emitter.enabled = true;
    o.loop = true;
    const VoiceId id = mixer.play(tone, o);
    std::atomic<bool> done{false};
    std::thread audio([&] {
        std::vector<float> out(512);
        while (!done.load()) mixer.render(out.data(), 256, 2);
    });
    for (int i = 0; i < 20000; ++i) {
        mixer.move(id, {std::sin(i * 0.01f) * 5, 0, std::cos(i * 0.01f) * 5}, {1, 0, 0});
        if (i % 64 == 0) std::this_thread::yield();
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    done.store(true);
    audio.join();
    check(mixer.status().frames > 0, "the game thread sends commands while the audio thread renders");
    std::printf("commands held back while the queue was full: %lld\n", static_cast<long long>(mixer.status().deferred));
    check(mixer.playing(id), "the voice moved by the game thread still plays");
    mixer.forget(tone);
    for (int i = 0; i < 20 && mixer.held() > 0; ++i) {
        render(mixer, 64);
        mixer.update();
    }
    check(!mixer.playing(id) && mixer.held() == 0, "a forgotten sound stops and is let go after update");
}

void engineTests() {
    Engine engine;
    check(engine.start("anull", 48000, 256), "the engine starts on the null device: " + engine.error());
    check(engine.device() == "anull" && engine.running(), "the engine names its device");
    std::vector<float> data(4800, 0.25f);
    writeWave(file("flat.wav"), kRate, 1, data, 16);
    check(engine.load("flat", file("flat.wav"), 4), "the engine loads a sound by name");
    check(!engine.load("none", file("none.wav"), 0), "the engine refuses a missing file");
    const std::string status = engine.answer({"status"});
    check(status.find("\"ok\":true") == 1 && status.find("\"device\":\"anull\"") != std::string::npos &&
              status.find("\"rate\":48000") != std::string::npos && status.find("\"master\":{") != std::string::npos &&
              status.find("\"sounds\":[\"flat\"]") != std::string::npos,
          "audio status reports the device, rate, buses and sounds: " + status);
    const std::string played = engine.answer({"play", "flat", "voice"});
    check(played.find("\"ok\":true,\"voice\":") == 1, "audio play answers the voice: " + played);
    bool heard = false;
    for (int i = 0; i < 100 && !heard; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
        heard = engine.meter("voice") > 0.1f;
    }
    check(heard, "the voice meter responds while the sound plays");
    check(engine.answer({"play", "nothing"}).find("no sound named nothing") != std::string::npos, "audio play names a missing sound");
    check(engine.answer({"play", "flat", "attic"}).find("no bus named attic") != std::string::npos, "audio play names a missing bus");
    check(engine.answer({"volume", "music", "0.5"}) == "{\"ok\":true}", "audio volume sets a bus volume");
    check(engine.answer({"volume", "music", "loud"}).find("\"ok\":false") == 1, "audio volume refuses a word: " + engine.answer({"volume", "music", "loud"}));
    check(engine.answer({"mute", "effects", "on"}) == "{\"ok\":true}", "audio mute mutes a bus");
    check(engine.answer({"stop", "all"}) == "{\"ok\":true}", "audio stop all stops everything");
    check(engine.answer({"fly"}).find("usage: audio") != std::string::npos, "an unknown audio command gives the usage");
    engine.stop();
    check(!engine.running(), "the engine stops");

    Engine real;
    real.setSilent(true);
    if (!real.start("audiotoolbox", 0, 256)) {
        std::printf("no audiotoolbox output here; the real device is not checked\n");
        return;
    }
    check(real.silent() && real.answer({"status"}).find("\"output\":0") != std::string::npos, "the real device is opened silent");
    real.load("flat", file("flat.wav"), 1);
    real.play("flat", "effects", 1.0f);
    bool moving = false, metered = false;
    for (int i = 0; i < 200 && !(moving && metered); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
        moving = real.mixer()->now() > 4800;
        metered = metered || real.meter("effects") > 0.1f;
    }
    check(moving, "the real device pulls frames from the mixer");
    check(metered, "the meters respond while the device plays silence");
    real.stop();
    check(!real.running(), "the real device stops");
}

}

int main() {
    std::printf("nxmpeg plugins: %d from %s\n", loadPlugins(), pluginFolder().c_str());
    check(loadPlugins() >= 4, "the nxmpeg plugins load");
    queueTests();
    mixingTests();
    scheduleTests();
    filterTests();
    resampleTests();
    panningTests();
    attenuationTests();
    dopplerTests();
    occlusionTests();
    loopTests();
    crossfadeTests();
    stealingTests();
    reverbTests();
    compressorTests();
    duckingTests();
    meterTests();
    decodeTests();
    commandTests();
    engineTests();
    std::error_code problem;
    std::filesystem::remove_all(folder(), problem);
    return numen::testing::finish("audio");
}
