#include "audio/sound.hpp"

#include "libnxcodec/nxcodec.hpp"
#include "libnxformat/nxformat.hpp"
#include "libnxresample/nxresample.hpp"
#include "libnxutil/error.hpp"
#include "libnxutil/plugin.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>

#if defined(__APPLE__)
#include <mach-o/dyld.h>
#endif

namespace numen::audio {

namespace {

std::filesystem::path executableFolder() {
    std::error_code problem;
#if defined(__APPLE__)
    std::uint32_t size = 0;
    _NSGetExecutablePath(nullptr, &size);
    std::string path(size, '\0');
    if (_NSGetExecutablePath(path.data(), &size) != 0) return {};
    path.resize(std::strlen(path.c_str()));
    return std::filesystem::weakly_canonical(path, problem).parent_path();
#else
    return std::filesystem::read_symlink("/proc/self/exe", problem).parent_path();
#endif
}

bool holdsPlugins(const std::filesystem::path &folder) {
    std::error_code problem;
    if (folder.empty() || !std::filesystem::is_directory(folder, problem)) return false;
    for (const auto &entry : std::filesystem::directory_iterator(folder, problem)) {
        const std::string name = entry.path().filename().string();
        if (name.rfind("libnx", 0) == 0 && entry.path().extension() == ".so") return true;
    }
    return false;
}

std::string findPluginFolder() {
    if (const char *chosen = std::getenv("NUMEN_NXMPEG_PLUGINS"); chosen != nullptr && holdsPlugins(chosen)) return chosen;
    const auto here = executableFolder();
    for (const auto &candidate : {here / ".." / "PlugIns" / "nxmpeg", here / "nxmpeg" / "plugins"}) {
        if (holdsPlugins(candidate)) return std::filesystem::weakly_canonical(candidate).string();
    }
    return NUMEN_NXMPEG_PLUGIN_FOLDER;
}

void put16(std::ofstream &out, std::uint16_t v) {
    const char bytes[2] = {static_cast<char>(v & 0xff), static_cast<char>(v >> 8)};
    out.write(bytes, 2);
}

void put32(std::ofstream &out, std::uint32_t v) {
    const char bytes[4] = {static_cast<char>(v & 0xff), static_cast<char>((v >> 8) & 0xff), static_cast<char>((v >> 16) & 0xff),
                           static_cast<char>(v >> 24)};
    out.write(bytes, 4);
}

}

float Sound::at(int channel, std::int64_t frame) const {
    const auto &plane = samples[static_cast<std::size_t>(channel < channels ? channel : 0)];
    if (frame < 0 || frame >= static_cast<std::int64_t>(plane.size())) return 0.0f;
    return plane[static_cast<std::size_t>(frame)];
}

std::shared_ptr<Sound> makeSound(int sampleRate, int channels, std::span<const float> interleaved) {
    auto sound = std::make_shared<Sound>();
    sound->sampleRate = sampleRate;
    sound->channels = std::clamp(channels, 1, 2);
    const std::size_t frames = interleaved.size() / static_cast<std::size_t>(std::max(channels, 1));
    for (int c = 0; c < sound->channels; ++c) {
        auto &plane = sound->samples[static_cast<std::size_t>(c)];
        plane.resize(frames);
        for (std::size_t i = 0; i < frames; ++i) plane[i] = interleaved[i * static_cast<std::size_t>(channels) + static_cast<std::size_t>(c)];
    }
    return sound;
}

std::string pluginFolder() {
    static const std::string folder = findPluginFolder();
    return folder;
}

int loadPlugins() {
    static std::once_flag once;
    static int loaded = 0;
    std::call_once(once, [] { loaded = nx::load_plugins(pluginFolder()); });
    return loaded;
}

struct Decoder::State {
    std::string path;
    std::vector<std::uint8_t> bytes;
    bool memory = false;
    int rate = 48000;
    std::unique_ptr<nx::FormatContext> format;
    std::unique_ptr<nx::CodecContext> codec;
    std::unique_ptr<nx::ResampleContext> resampler;
    int stream = -1;
    int channels = 0;
    int sourceRate = 0;
    bool demuxed = false;
    bool drained = false;
    bool flushed = false;
    std::string error;
    std::string codecName;
    std::string formatName;

    bool start() {
        resampler.reset();
        codec.reset();
        format.reset();
        demuxed = drained = flushed = false;
        if (loadPlugins() <= 0) {
            error = "no nxmpeg plugins in " + pluginFolder();
            return false;
        }
        int ret = memory ? nx::FormatContext::open_input(format, nx::IOContext::from_memory(bytes, path))
                         : nx::FormatContext::open_input(format, path);
        if (ret < 0) {
            error = "cannot open " + path + ": " + nx::err2str(ret);
            return false;
        }
        format->find_stream_info();
        stream = format->find_best_stream(nx::MediaType::AUDIO);
        if (stream < 0) {
            error = path + " has no sound";
            return false;
        }
        const nx::Stream &st = *format->streams[static_cast<std::size_t>(stream)];
        const nx::Codec *found = nx::find_decoder(st.codecpar.codec_id);
        if (found == nullptr) {
            error = "no decoder for " + std::string(nx::codec_get_name(st.codecpar.codec_id));
            return false;
        }
        codec = nx::CodecContext::alloc_context3(found);
        nx::parameters_to_context(*codec, st.codecpar);
        codec->pkt_timebase = st.time_base;
        if ((ret = codec->open2()) < 0) {
            error = "cannot decode " + path + ": " + nx::err2str(ret);
            return false;
        }
        codecName = found->name;
        formatName = format->iformat != nullptr ? format->iformat->name : "";
        sourceRate = codec->sample_rate > 0 ? codec->sample_rate : st.codecpar.sample_rate;
        const int sourceChannels = codec->ch_layout.nb_channels > 0 ? codec->ch_layout.nb_channels : st.codecpar.ch_layout.nb_channels;
        channels = std::clamp(sourceChannels, 1, 2);
        return true;
    }

    bool convert(const nx::Frame *frame, std::array<std::vector<float>, 2> &out) {
        if (!resampler) {
            if (frame == nullptr) return true;
            const int inRate = frame->sample_rate > 0 ? frame->sample_rate : sourceRate;
            nx::ChannelLayout inLayout = frame->ch_layout.nb_channels > 0 ? frame->ch_layout : nx::channel_layout_default(channels);
            resampler = nx::ResampleContext::alloc_set_opts2(nx::channel_layout_default(channels), nx::SampleFormat::FLTP, rate, inLayout,
                                                             static_cast<nx::SampleFormat>(frame->format), inRate);
            if (inRate != rate) resampler->set_filter(nx::ResampleFilter::SINC, 32, 0.9);
            if (resampler->init() < 0) {
                error = "cannot convert the sound of " + path;
                return false;
            }
        }
        nx::Frame converted;
        const int made = resampler->convert_frame(converted, frame);
        if (made < 0) {
            error = "cannot convert the sound of " + path;
            return false;
        }
        for (int c = 0; c < channels; ++c) {
            const auto *plane = reinterpret_cast<const float *>(converted.data[static_cast<std::size_t>(c)].data());
            auto &dest = out[static_cast<std::size_t>(c)];
            dest.insert(dest.end(), plane, plane + made);
        }
        return true;
    }

    bool drain(std::array<std::vector<float>, 2> &out) {
        nx::Frame frame;
        int ret = 0;
        while ((ret = codec->receive_frame(frame)) >= 0) {
            if (!convert(&frame, out)) return false;
        }
        if (ret == nx::ERROR_EOF) drained = true;
        return ret == nx::ERROR_EAGAIN || ret == nx::ERROR_EOF;
    }
};

Decoder::Decoder() : state_(std::make_unique<State>()) {}
Decoder::~Decoder() = default;

bool Decoder::open(const std::string &path, int sampleRate) {
    state_->path = path;
    state_->memory = false;
    state_->rate = sampleRate;
    return state_->start();
}

bool Decoder::open(std::vector<std::uint8_t> bytes, const std::string &name, int sampleRate) {
    state_->path = name;
    state_->bytes = std::move(bytes);
    state_->memory = true;
    state_->rate = sampleRate;
    return state_->start();
}

bool Decoder::rewind() { return state_->start(); }

bool Decoder::finished() const { return state_->flushed; }

bool Decoder::read(std::array<std::vector<float>, 2> &out, std::size_t wanted) {
    State &s = *state_;
    if (!s.codec || s.flushed) return false;
    const std::size_t start = out[0].size();
    nx::Packet packet;
    while (out[0].size() - start < wanted && !s.flushed) {
        if (!s.demuxed) {
            if (s.format->read_frame(packet) < 0) {
                s.demuxed = true;
                s.codec->send_packet(nullptr);
            } else if (packet.stream_index == s.stream) {
                if (s.codec->send_packet(&packet) < 0) continue;
            } else {
                continue;
            }
            if (!s.drain(out)) return false;
        } else if (!s.drained) {
            if (!s.drain(out)) return false;
            s.drained = true;
        } else {
            if (!s.convert(nullptr, out)) return false;
            s.flushed = true;
        }
    }
    return true;
}

int Decoder::channels() const { return state_->channels; }
int Decoder::sourceRate() const { return state_->sourceRate; }
std::string Decoder::codec() const { return state_->codecName; }
std::string Decoder::format() const { return state_->formatName; }
const std::string &Decoder::error() const { return state_->error; }

namespace {

std::shared_ptr<Sound> finish(Decoder &decoder, const std::string &name, int sampleRate, std::string *error) {
    auto sound = std::make_shared<Sound>();
    sound->name = name;
    sound->sampleRate = sampleRate;
    sound->channels = decoder.channels();
    while (!decoder.finished()) {
        if (!decoder.read(sound->samples, 1 << 16)) {
            if (error != nullptr) *error = decoder.error();
            return nullptr;
        }
    }
    if (sound->channels == 2 && sound->samples[1].size() != sound->samples[0].size()) sound->samples[1].resize(sound->samples[0].size());
    return sound;
}

}

std::shared_ptr<Sound> decode(const std::string &path, int sampleRate, std::string *error) {
    Decoder decoder;
    if (!decoder.open(path, sampleRate)) {
        if (error != nullptr) *error = decoder.error();
        return nullptr;
    }
    return finish(decoder, std::filesystem::path(path).stem().string(), sampleRate, error);
}

std::shared_ptr<Sound> decode(std::vector<std::uint8_t> bytes, const std::string &name, int sampleRate, std::string *error) {
    Decoder decoder;
    if (!decoder.open(std::move(bytes), name, sampleRate)) {
        if (error != nullptr) *error = decoder.error();
        return nullptr;
    }
    return finish(decoder, std::filesystem::path(name).stem().string(), sampleRate, error);
}

bool writeWave(const std::string &path, int sampleRate, int channels, std::span<const float> interleaved, int bits) {
    if (channels < 1 || (bits != 16 && bits != 32)) return false;
    std::ofstream out(path, std::ios::binary);
    if (!out) return false;
    const auto bytesPerSample = static_cast<std::uint32_t>(bits / 8);
    const auto data = static_cast<std::uint32_t>(interleaved.size()) * bytesPerSample;
    out.write("RIFF", 4);
    put32(out, 36 + data);
    out.write("WAVEfmt ", 8);
    put32(out, 16);
    put16(out, bits == 32 ? 3 : 1);
    put16(out, static_cast<std::uint16_t>(channels));
    put32(out, static_cast<std::uint32_t>(sampleRate));
    put32(out, static_cast<std::uint32_t>(sampleRate) * static_cast<std::uint32_t>(channels) * bytesPerSample);
    put16(out, static_cast<std::uint16_t>(static_cast<std::uint32_t>(channels) * bytesPerSample));
    put16(out, static_cast<std::uint16_t>(bits));
    out.write("data", 4);
    put32(out, data);
    for (float v : interleaved) {
        if (bits == 32) {
            std::uint32_t word = 0;
            std::memcpy(&word, &v, 4);
            put32(out, word);
        } else {
            const auto s = static_cast<std::int16_t>(std::lrint(std::clamp(v, -1.0f, 32767.0f / 32768.0f) * 32768.0f));
            put16(out, static_cast<std::uint16_t>(s));
        }
    }
    return static_cast<bool>(out);
}

}
