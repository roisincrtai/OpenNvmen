#include "piece.hpp"
#include "show.hpp"

#include "audio/dsp.hpp"
#include "audio/sound.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <complex>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

namespace {

int failures = 0;

void check(bool ok, const char *what, double value) {
    std::printf("%s %s (%.4f)\n", ok ? "ok  " : "FAIL", what, value);
    if (!ok) ++failures;
}

using Stereo = std::vector<float>;
constexpr int kRate = resonance::kRate;

numen::audio::BiquadCoefficients shelf() {
    numen::audio::BiquadCoefficients c;
    c.b0 = 1.53512485958697;
    c.b1 = -2.69169618940638;
    c.b2 = 1.19839281085285;
    c.a1 = -1.69065929318241;
    c.a2 = 0.73248077421585;
    return c;
}

numen::audio::BiquadCoefficients pass() {
    numen::audio::BiquadCoefficients c;
    c.b0 = 1.0;
    c.b1 = -2.0;
    c.b2 = 1.0;
    c.a1 = -1.99004745483398;
    c.a2 = 0.99007225036621;
    return c;
}

double loudness(const Stereo &x, std::size_t from, std::size_t to) {
    std::array<std::array<numen::audio::Biquad, 2>, 2> f;
    for (auto &side : f) {
        side[0].set(shelf());
        side[1].set(pass());
    }
    const std::size_t block = 19200;
    std::vector<double> blocks;
    double sum = 0;
    std::size_t n = 0;
    for (std::size_t i = from; i < std::min(to, x.size() / 2); ++i) {
        for (std::size_t c = 0; c < 2; ++c) {
            const double y = f[c][1].process(f[c][0].process(x[i * 2 + c]));
            sum += y * y;
        }
        if (++n == block) {
            blocks.push_back(sum / static_cast<double>(block));
            sum = 0;
            n = 0;
        }
    }
    auto gated = [&](double floor) {
        double total = 0;
        int many = 0;
        for (double b : blocks)
            if (b > floor) {
                total += b;
                ++many;
            }
        return many ? total / many : 1e-12;
    };
    const double first = gated(std::pow(10.0, (-70.0 + 0.691) / 10.0));
    return -0.691 + 10.0 * std::log10(std::max(gated(first * 0.1), 1e-12));
}

void transform(std::vector<std::complex<float>> &a) {
    const std::size_t n = a.size();
    for (std::size_t i = 1, j = 0; i < n; ++i) {
        std::size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(a[i], a[j]);
    }
    for (std::size_t len = 2; len <= n; len <<= 1) {
        const float angle = -6.2831853f / static_cast<float>(len);
        const std::complex<float> w(std::cos(angle), std::sin(angle));
        for (std::size_t i = 0; i < n; i += len) {
            std::complex<float> u(1, 0);
            for (std::size_t k = 0; k < len / 2; ++k) {
                const auto p = a[i + k], q = a[i + k + len / 2] * u;
                a[i + k] = p + q;
                a[i + k + len / 2] = p - q;
                u *= w;
            }
        }
    }
}

void picture(const std::string &path, const Stereo &x, int width) {
    constexpr int size = 8192, rows = 300;
    const int height = rows * 2 + 80;
    std::vector<std::uint8_t> pixels(static_cast<std::size_t>(width * height * 3), 0);
    const std::size_t frames = x.size() / 2;
    auto put = [&](int px, int py, float r, float g, float b) {
        const auto at = static_cast<std::size_t>(((height - 1 - py) * width + px) * 3);
        pixels[at] = static_cast<std::uint8_t>(std::clamp(b, 0.0f, 1.0f) * 255);
        pixels[at + 1] = static_cast<std::uint8_t>(std::clamp(g, 0.0f, 1.0f) * 255);
        pixels[at + 2] = static_cast<std::uint8_t>(std::clamp(r, 0.0f, 1.0f) * 255);
    };
    for (int px = 0; px < width; ++px) {
        const std::size_t centre = frames * static_cast<std::size_t>(px) / static_cast<std::size_t>(width);
        for (int side = 0; side < 2; ++side) {
            std::vector<std::complex<float>> a(size);
            for (int i = 0; i < size; ++i) {
                const std::int64_t at = static_cast<std::int64_t>(centre) + i - size / 2;
                const float w = 0.5f - 0.5f * std::cos(6.2831853f * static_cast<float>(i) / size);
                a[static_cast<std::size_t>(i)] = at < 0 || at >= static_cast<std::int64_t>(frames) ? 0.0f : x[static_cast<std::size_t>(at) * 2 + static_cast<std::size_t>(side)] * w;
            }
            transform(a);
            for (int row = 0; row < rows; ++row) {
                const float low = 25.0f * std::pow(800.0f, static_cast<float>(row) / rows), high = 25.0f * std::pow(800.0f, static_cast<float>(row + 1) / rows);
                const int from = std::clamp(static_cast<int>(low * size / kRate), 1, size / 2 - 1), to = std::clamp(static_cast<int>(high * size / kRate), from, size / 2 - 1);
                float most = 0;
                for (int k = from; k <= to; ++k) most = std::max(most, std::abs(a[static_cast<std::size_t>(k)]));
                const float db = 20.0f * std::log10(most * 4.0f / size + 1e-9f);
                const float v = std::clamp((db + 92.0f) / 80.0f, 0.0f, 1.0f);
                put(px, side * (rows + 4) + rows - 1 - row, v * 1.9f - 0.25f, v * v * 1.3f, std::sin(v * 3.14f) * 0.75f + v * v * v * 0.6f);
            }
        }
        const std::size_t next = frames * static_cast<std::size_t>(px + 1) / static_cast<std::size_t>(width);
        float peak = 0;
        double sum = 0;
        for (std::size_t i = centre; i < next; ++i) {
            peak = std::max(peak, std::max(std::fabs(x[i * 2]), std::fabs(x[i * 2 + 1])));
            sum += static_cast<double>(x[i * 2] * x[i * 2] + x[i * 2 + 1] * x[i * 2 + 1]) * 0.5;
        }
        const float level = static_cast<float>(std::sqrt(sum / static_cast<double>(std::max<std::size_t>(next - centre, 1))));
        for (int k = 0; k < 64; ++k) {
            const float v = static_cast<float>(k) / 64.0f;
            if (v < peak) put(px, height - 1 - k, v < level ? 0.95f : 0.25f, v < level ? 0.85f : 0.45f, v < level ? 0.5f : 0.7f);
        }
    }
    const std::uint32_t row = static_cast<std::uint32_t>(width * 3 + 3) / 4 * 4;
    std::array<std::uint8_t, 54> head{};
    head[0] = 'B';
    head[1] = 'M';
    auto word = [&](std::size_t at, std::uint32_t v) {
        for (std::size_t k = 0; k < 4; ++k) head[at + k] = static_cast<std::uint8_t>(v >> (8 * k));
    };
    word(2, 54 + row * static_cast<std::uint32_t>(height));
    word(10, 54);
    word(14, 40);
    word(18, static_cast<std::uint32_t>(width));
    word(22, static_cast<std::uint32_t>(height));
    head[26] = 1;
    head[28] = 24;
    if (FILE *f = std::fopen(path.c_str(), "wb")) {
        std::fwrite(head.data(), 1, head.size(), f);
        const std::array<std::uint8_t, 4> pad{};
        for (int y = 0; y < height; ++y) {
            std::fwrite(pixels.data() + static_cast<std::size_t>(y) * static_cast<std::size_t>(width) * 3, 1, static_cast<std::size_t>(width) * 3, f);
            std::fwrite(pad.data(), 1, row - static_cast<std::uint32_t>(width) * 3, f);
        }
        std::fclose(f);
    }
}

struct Ears {
    double left = 0, right = 0;
    int lag = 0;
};

Ears ears(const Stereo &x, std::size_t from, std::size_t count) {
    Ears e;
    std::array<numen::audio::Biquad, 2> high;
    for (auto &h : high) h.set(numen::audio::BiquadCoefficients::highPass(kRate, 1800, 0.7071));
    for (std::size_t i = from; i < from + count; ++i) {
        const double l = high[0].process(x[i * 2]), r = high[1].process(x[i * 2 + 1]);
        e.left += l * l;
        e.right += r * r;
    }
    double best = -1;
    for (int lag = -48; lag <= 48; ++lag) {
        double sum = 0;
        for (std::size_t i = from + 48; i + 48 < from + count; ++i) sum += static_cast<double>(x[i * 2]) * x[(i + static_cast<std::size_t>(lag + 48) - 48) * 2 + 1];
        if (sum > best) {
            best = sum;
            e.lag = lag;
        }
    }
    return e;
}

}

int main(int argc, char **argv) {
    using resonance::Piece, resonance::Cue, resonance::Hit, resonance::kMovements, resonance::kPivot, resonance::kRope, resonance::kHead;
    using resonance::pieceLength, resonance::movementStart, resonance::censerPlace, resonance::barAt, resonance::showLength, resonance::perform;
    std::string folder;
    for (int i = 1; i + 1 < argc; ++i)
        if (std::strcmp(argv[i], "--write") == 0) folder = argv[i + 1];

    const Piece piece;
    std::size_t together = 0;
    for (const Cue &c : piece.cues) {
        check(c.heard >= 0 && c.heard < pieceLength() + 1 ? true : false, "a cue lies in the piece", c.heard);
        ++together;
        if (failures > 5) return 1;
    }
    std::printf("%zu cues, %zu sounds\n", together, piece.recipes.size());

    const double pass = kPivot - kRope;
    check(pass > kHead + 0.5 && pass < kHead + 5.0, "the censers pass close over the head", pass - kHead);
    check(std::fabs(censerPlace(0, barAt(resonance::kCensing + 1)).x) < 0.05f, "the first censer is overhead on the bar", static_cast<double>(censerPlace(0, barAt(resonance::kCensing + 1)).x));
    check(std::fabs(censerPlace(1, barAt(resonance::kCensing + 2)).z) < 0.05f, "the second censer is overhead on the bar", static_cast<double>(censerPlace(1, barAt(resonance::kCensing + 2)).z));

    const auto began = std::chrono::steady_clock::now();
    constexpr int parts = 6;
    constexpr double lead = 8;
    std::array<Stereo, parts> mixed;
    perform(0, 0.1, true, 0);
    std::vector<std::thread> mixers;
    for (int k = 0; k < parts; ++k)
        mixers.emplace_back([&mixed, k] {
            const double from = barAt(std::floor(double(resonance::kBarsInAll) * k / parts)), to = k + 1 == parts ? showLength() : barAt(std::floor(double(resonance::kBarsInAll) * (k + 1) / parts));
            const double early = k == 0 ? 0.0 : lead;
            Stereo part = perform(from - early, to, true, 0);
            part.erase(part.begin(), part.begin() + static_cast<std::ptrdiff_t>(early * kRate) * 2);
            mixed[static_cast<std::size_t>(k)] = std::move(part);
        });
    for (std::thread &m : mixers) m.join();
    Stereo whole;
    for (const Stereo &part : mixed) whole.insert(whole.end(), part.begin(), part.end());
    const double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count();
    std::printf("made and mixed %.1f s of sound in %.1f s\n", showLength(), took);

    std::printf("bar: loudness / share of blocks at the limit / share of energy under 60, 200, 2000 Hz\n");
    for (int b = 0; b < resonance::kBarsInAll; b += 2) {
        const auto from = static_cast<std::size_t>(barAt(b) * kRate), to = std::min(static_cast<std::size_t>(barAt(b + 2) * kRate), whole.size() / 2);
        std::array<numen::audio::Biquad, 3> low;
        for (std::size_t k = 0; k < 3; ++k) low[k].set(numen::audio::BiquadCoefficients::lowPass(kRate, std::array<double, 3>{60, 200, 2000}[k], 0.7071));
        std::array<double, 4> energy{};
        int limited = 0, blocks = 0;
        for (std::size_t i = from; i < to;) {
            float most = 0;
            for (std::size_t k = 0; k < 480 && i < to; ++k, ++i) {
                const float v = whole[i * 2];
                most = std::max(most, std::max(std::fabs(v), std::fabs(whole[i * 2 + 1])));
                energy[3] += static_cast<double>(v) * v;
                for (std::size_t q = 0; q < 3; ++q) {
                    const double y = low[q].process(v);
                    energy[q] += y * y;
                }
            }
            ++blocks;
            if (most > 0.72f) ++limited;
        }
        std::printf("%2d %6.1f %4.2f   %4.2f %4.2f %4.2f\n", b, loudness(whole, from, to), static_cast<double>(limited) / std::max(blocks, 1), energy[0] / energy[3],
                    energy[1] / energy[3], energy[2] / energy[3]);
    }

    float peak = 0;
    bool finite = true;
    for (float v : whole) {
        finite = finite && std::isfinite(v);
        peak = std::max(peak, std::fabs(v));
    }
    check(finite, "every sample is a number", 1);
    const double peakLevel = 20.0 * std::log10(static_cast<double>(peak));
    check(peakLevel < -0.9 && peakLevel > -6.0, "the peak stays under full scale", peakLevel);
    const double all = loudness(whole, 0, whole.size() / 2);
    check(all > -20.0 && all < -13.0, "the whole piece is as loud as it should be", all);
    std::array<double, kMovements> levels{};
    for (int m = 0; m < kMovements; ++m) {
        levels[static_cast<std::size_t>(m)] = loudness(whole, static_cast<std::size_t>(movementStart(m) * kRate), static_cast<std::size_t>(movementStart(m + 1) * kRate));
        std::printf("movement %d: %.1f LUFS\n", m + 1, levels[static_cast<std::size_t>(m)]);
    }
    check(levels[5] > levels[7] + 3.0, "the storm is louder than the grace after it", levels[5] - levels[7]);
    check(levels[6] > levels[7] + 3.0, "peace falls after the dawn", levels[6] - levels[7]);

    struct Episode {
        const char *name;
        int from, last, next;
        int ending = 0;
    };
    for (const Episode &e : {Episode{"fire", 0, resonance::kFireEnd, resonance::kDrumsIn}, Episode{"drums", resonance::kDrumsIn, resonance::kRing, resonance::kSoar},
                             Episode{"beacons", resonance::kSoar, resonance::kLand, resonance::kChant}, Episode{"oath", resonance::kChant, resonance::kShout, resonance::kCensing},
                             Episode{"bells", resonance::kCensing, resonance::kAmen, resonance::kGather}, Episode{"storm", resonance::kGather, resonance::kEye, resonance::kDawn},
                             Episode{"dawn", resonance::kDawn, resonance::kEnd, resonance::kBarsInAll}, Episode{"grace", resonance::kEnd + 4, resonance::kEnd + 24, resonance::kBarsInAll, resonance::kEnd + 28}}) {
        const auto sample = [](double bar) { return static_cast<std::size_t>(barAt(bar) * kRate); };
        const double opening = loudness(whole, sample(e.from), sample(e.from + 4)), climax = loudness(whole, sample(e.last - 4), sample(e.last + 1));
        const double rest = loudness(whole, sample(e.last + 2), sample(std::min(e.last + 4, e.next)));
        std::array<double, 12> chroma{};
        for (int pitch = 38; pitch < 86; ++pitch) {
            const double step = 6.283185307179586 * 440.0 * std::pow(2.0, (pitch - 69) / 12.0) / kRate;
            std::complex<double> sum = 0, turn = 1;
            const std::complex<double> by(std::cos(step), std::sin(step));
            for (std::size_t k = sample(std::max(e.last, e.ending) + 0.25); k < sample(std::max(e.last, e.ending) + 1.25); ++k) {
                sum += static_cast<double>(whole[k * 2] + whole[k * 2 + 1]) * turn;
                turn *= by;
            }
            chroma[static_cast<std::size_t>(pitch % 12)] += std::norm(sum);
        }
        const double home = (chroma[2] + chroma[9]) / std::max(chroma[0] + chroma[1] + chroma[2] + chroma[3] + chroma[4] + chroma[5] + chroma[6] + chroma[7] + chroma[8] + chroma[9] + chroma[10] + chroma[11], 1e-12);
        const auto strongest = std::max_element(chroma.begin(), chroma.end()) - chroma.begin();
        std::printf("%s: opens at %.1f, climax %.1f, rest %.1f LUFS, strongest note %d, home %.2f\n", e.name, opening, climax, rest, static_cast<int>(strongest), home);
        check(climax > opening + 1.0, "the episode builds to its climax", climax - opening);
        check(rest < climax - 3.0 || e.last > resonance::kEnd, "the episode rings down before the next", climax - rest);
        check(strongest == 2 && home > 0.5, "the episode ends at home on D", home);
    }

    for (double b = resonance::kEye + 6; b < resonance::kBarsInAll; b += 0.5) check(resonance::downpour(barAt(b)) <= 0, "no rain falls once the dawn has come, bar", b);
    for (const auto &flash : piece.flashes) check(flash.at < barAt(resonance::kEye + 4), "no lightning after the storm, bar", flash.at / barAt(1));
    for (const auto &drum : piece.drums)
        for (const Hit &h : drum) check(h.at < barAt(resonance::kEnd + 1), "the drums rest in the last scene, bar", h.at / barAt(1));
    const double hymn = loudness(whole, static_cast<std::size_t>(barAt(resonance::kEnd + 12) * kRate), static_cast<std::size_t>(barAt(resonance::kEnd + 24) * kRate));
    const double last = loudness(whole, static_cast<std::size_t>(barAt(resonance::kBarsInAll - 2) * kRate), whole.size() / 2);
    check(hymn > -23 && hymn < -14, "the hymn is gentle but clear", hymn);
    check(last < hymn - 9, "the last chord fades away", last - hymn);

    std::vector<double> changes;
    for (const resonance::Trip &t : resonance::kTrips) {
        if (t.from > 0) changes.push_back(t.from);
        if (t.to < resonance::kBarsInAll) changes.push_back(t.to);
    }
    for (double change : changes) {
        const auto at = static_cast<std::size_t>(barAt(change) * kRate), half = static_cast<std::size_t>(1.5 * kRate);
        const double step = loudness(whole, at, at + half) - loudness(whole, at - half, at);
        check(step > -9.0, "the sound carries across a change of scene, in dB", step);
    }
    double steepest = 0;
    const std::size_t window = static_cast<std::size_t>(0.4 * kRate);
    for (std::size_t i = window; i + 2 * window < whole.size() / 2; i += window / 2) {
        const double before = loudness(whole, i - window, i), after = loudness(whole, i + window / 2, i + window + window / 2);
        if (before > -30) steepest = std::min(steepest, after - before);
    }
    check(steepest > -24.0, "no sound is cut off, steepest fall in dB", steepest);

    const std::size_t beat = static_cast<std::size_t>(barAt(resonance::kDrumsIn) * kRate);
    std::size_t onset = 0;
    float before = 0;
    for (std::size_t i = beat - 4800; i < beat - 960; ++i) before = std::max(before, std::fabs(whole[i * 2]));
    for (std::size_t i = beat - 960; i < beat + 4800; ++i)
        if (std::fabs(whole[i * 2]) > before * 1.3f + 0.05f) {
            onset = i;
            break;
        }
    const double error = (static_cast<double>(onset) - static_cast<double>(beat)) / kRate * 1000.0;
    check(std::fabs(error) < 15.0, "the first great drum is heard on the bar, in ms", error);

    const Stereo herald = resonance::performHerald();
    const auto moment = [](double seconds) { return static_cast<std::size_t>(seconds * kRate); };
    float loudest = 0;
    for (float v : herald) loudest = std::max(loudest, std::fabs(v));
    const double quiet = loudness(herald, moment(0.2), moment(1.4)), blow = loudness(herald, moment(resonance::kHeraldHit), moment(resonance::kHeraldHit + 1.5)),
                 dying = loudness(herald, moment(resonance::kHeraldLength - 0.6), moment(resonance::kHeraldLength));
    std::printf("opening: rises from %.1f to %.1f LUFS, ends at %.1f, peak %.2f\n", quiet, blow, dying, static_cast<double>(loudest));
    check(blow > quiet + 10, "the opening builds to its hit", blow - quiet);
    check(blow > -15, "the hit is as loud as the piece", blow);
    check(dying < blow - 10, "the opening dies away before the count", dying - blow);
    check(loudest < 0.9f, "the opening stays under full scale", static_cast<double>(loudest));

    const double hit = barAt(resonance::kDrumsIn + 1);
    const Stereo ahead = perform(hit - 0.5, hit + 0.4, true, 0), turned = perform(hit - 0.5, hit + 0.4, true, 1.5708f);
    const auto at = static_cast<std::size_t>(0.5 * kRate);
    const Ears front = ears(ahead, at, 2400), side = ears(turned, at, 2400);
    std::printf("drum behind: left %.3f right %.3f lag %d; head turned right: left %.3f right %.3f lag %d\n", front.left, front.right, front.lag, side.left, side.right, side.lag);
    check(side.right > side.left, "turning the head puts the rear drum at the right ear", side.right / std::max(side.left, 1e-9));
    check(side.lag < front.lag, "the right ear hears it first, in samples", side.lag - front.lag);

    if (!folder.empty()) {
        numen::audio::writeWave(folder + "/resonance.wav", kRate, 2, whole, 16);
        numen::audio::writeWave(folder + "/opening.wav", kRate, 2, herald, 16);
        picture(folder + "/opening.bmp", herald, 1200);
        picture(folder + "/whole.bmp", whole, 1800);
        for (int m = 0; m < kMovements; ++m) {
            const auto a = static_cast<std::size_t>(movementStart(m) * kRate) * 2, b = std::min(static_cast<std::size_t>(movementStart(m + 1) * kRate) * 2, whole.size());
            picture(folder + "/movement" + std::to_string(m + 1) + ".bmp", Stereo(whole.begin() + static_cast<std::ptrdiff_t>(a), whole.begin() + static_cast<std::ptrdiff_t>(b)), 1600);
        }
    }
    std::printf("%d failures\n", failures);
    return failures == 0 ? 0 : 1;
}
