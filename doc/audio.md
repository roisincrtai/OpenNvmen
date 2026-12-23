# Audio

The audio module, `src/numen/audio` (library `numen_audio`), plays a game's sound: a mixer with buses and effects, preloaded sounds with voice limits, streamed music with crossfades and loops, 3D positional sound and reverb zones. Every file is read, decoded and resampled by nxmpeg, the engine's multimedia framework, and the sound reaches the speakers through nxmpeg's `audiotoolbox` output device. The mixer can also render into a buffer without any device, so tests compare exact numbers.

## nxmpeg

nxmpeg is a git submodule at `submodules/nxmpeg`, built by `src/numen/audio/CMakeLists.txt` with `add_subdirectory`, without its player and its own tests. It provides:

| Library | Used for |
|---|---|
| `nxformat` | demuxing: `wav`, `mov` (MP4, M4A), `avi`, `mid`, `bink` |
| `nxcodec` | decoding: `pcm_*`, `aac`, `midi`, `binkaudio` |
| `nxresample` | sample rate, format and channel conversion; numen uses its Kaiser-windowed sinc filter |
| `nxdevice` | `audiotoolbox` (Core Audio, macOS) and `anull` outputs, in pull mode |

Demuxers and decoders are plugins (`libnx*_*.so`). `numen_audio` depends on the `nxmpeg_plugins` target, so they are built with it, and loads them once, the first time a sound is decoded, from the first folder that holds them:

1. the folder named by the environment variable `NUMEN_NXMPEG_PLUGINS`;
2. `../PlugIns/nxmpeg` beside the executable, as in an app bundle;
3. `nxmpeg/plugins` beside the executable;
4. the build's own plugin folder, `NXMPEG_PLUGIN_DIRECTORY`, compiled in.

`numen::audio::pluginFolder()` says which one was used.

## Pieces

| Header | Contents |
|---|---|
| `audio/sound.hpp` | `Sound` (planar float, loop points, voice limit, steal rule), `Decoder`, `decode()`, `writeWave()`, plugin loading |
| `audio/stream.hpp` | `MusicStream`: decodes on its own thread into a lock-free ring, loops between frames |
| `audio/dsp.hpp` | `Biquad` low-pass and high-pass, `Compressor` (and limiter), `Reverb` |
| `audio/spatial.hpp` | `Listener`, `Emitter`, distance models, equal-power panning, Doppler, occlusion, `ReverbZone` blending |
| `audio/queue.hpp` | `Queue<T>`: a single-reader, single-writer lock-free ring |
| `audio/mixer.hpp` | `Mixer`: voices, buses, music decks, reverb, meters, scheduling |
| `audio/engine.hpp` | `Engine`: a device, a mixer and named sounds; the `audio` control command. Swift imports it as `NumenAudio` |

## Threads

- The **game thread** calls the `Mixer`'s methods. Each one becomes a command in a lock-free queue and returns at once; `play()` returns the new voice's id straight away. Several game threads may send commands: they take a lock among themselves, never with the audio thread. When the queue (2048 commands) is full, further commands wait in order on the game side and go with the next command or `update()`; none is lost.
- The **audio thread** is the device's: `render()` takes the commands, mixes and publishes meters and counts through atomics. It never locks, allocates or waits.
- Each **music stream** has a thread that decodes ahead into a ring of 131072 frames (2.7 s at 48 kHz).
- Sounds and streams are owned by the mixer on the game thread. `forget(sound)` stops its voices; the audio thread answers through a second queue, and `update()`, called once a frame, lets the sound go. Ended music is let go the same way.

## Mixer

```cpp
numen::audio::Mixer mixer({.sampleRate = 48000, .maxVoices = 64, .blockSize = 256});
auto boom = numen::audio::decode("boom.wav", mixer.sampleRate());
boom->maxVoices = 4;
numen::audio::PlayOptions o;
o.bus = numen::audio::Bus::Effects;
o.emitter.enabled = true;
o.emitter.position = {3, 0, -10};
auto id = mixer.play(boom, o);
mixer.move(id, {2, 0, -9}, {-1, 0, 1});
mixer.render(buffer, 256, 2);
```

### Buses

`master`, `music`, `effects`, `voice` and `ambience`. Each bus has, in order:

1. a biquad low-pass or high-pass (`setBusFilter`);
2. a compressor or limiter (`setBusCompressor`);
3. its volume, ramped over a given time (`setBusVolume`), its mute (`setBusMute`) and its ducking (`setDucking`);
4. its meter;
5. a send to the reverb (`setBusReverbSend`).

The four buses are summed into `master` with the reverb's return; `master` then has its own filter, compressor or limiter, volume, mute and meter. **Ducking** lowers a bus to `depth` while another bus (by default `voice`) plays above `threshold`, with its own attack and release; music under dialogue is the usual use.

**Meters** give, for each side of each bus after its fader, the peak and RMS of the last rendered buffer, and a held peak that falls 12 dB a second, for drawing.

### Voices

- A mono sound is panned at equal power: `left = cos θ`, `right = sin θ`, `θ = (pan + 1) π / 4`, so the centre is 3 dB down on each side. A stereo sound keeps its sides, with a balance control.
- Pitch, Doppler and a sound's own rate are played by moving through the sound in 32.32 fixed point with four-point cubic interpolation; at unity pitch the samples are copied exactly.
- Voice gains ramp over 64 frames when they change, so moving sounds and volume changes do not click; a new voice starts at its exact gain.
- **Loop points:** `Sound::loopStart` and `loopEnd`; a looping voice plays to `loopEnd` and goes on from `loopStart`, sample for sample.
- **Voice limits:** `Sound::maxVoices` limits one sound, `MixerSettings::maxVoices` the whole mixer. Over a sound's limit, `Steal::Oldest` takes its oldest voice, `Steal::Quietest` its quietest, `Steal::None` refuses the new one. Over the mixer's limit, the oldest voice of the lowest priority not above the new voice's is taken, or the new voice is refused. A stolen voice fades out in 5 ms in one of 16 spare slots, so it does not click.

### Scheduling

Every command takes a time, `at`, in frames of the mixer's clock (`now()`). The mixer cuts its buffer at each due command, so a voice starts or stops, a volume changes, or music begins on that exact frame, whatever the size of the device's buffers. A time of 0, or one already past, means the next buffer.

### 3D sound

- **Listener:** position, velocity, forward and up. **Emitter:** position, velocity, distance model, minimum and maximum distance, rolloff, occlusion and Doppler factor.
- **Distance models**, with `d` clamped between the minimum and maximum: `Inverse` `min / (min + rolloff (d - min))`, `Linear` `1 - rolloff (d - min) / (max - min)`, `Exponential` `(d / min)^-rolloff`, and `None`.
- **Panning** by the sound's direction across the listener's right-hand axis, at equal power.
- **Doppler:** `f' = f (c - D v_listener) / (c - D v_emitter)`, the speeds measured along the line from the emitter to the listener, `c = 343.3 m/s`.
- **Occlusion** from 0 to 1 is a low-pass whose cutoff falls from 20 kHz to 500 Hz on a logarithmic scale.

### Reverb

Our own design: a pre-delay, four Schroeder all-pass diffusers, then a feedback delay network of eight delay lines (31 to 74 ms, scaled by `size`) mixed by an 8 x 8 Hadamard matrix, each line with the gain that makes it fall 60 dB in `decay` seconds and a one-pole low-pass for `damping`. The two outputs take the lines with different signs, so they are decorrelated. Settings: `size`, `decay`, `damping`, `preDelay`, `wet`, `diffusion`.

**Reverb zones** each have a centre, an inner and an outer radius and reverb settings. A zone weighs 1 inside its inner radius, 0 beyond its outer one and a smoothstep between; at the listener's position the zones are averaged by weight and blended with the outside reverb (`setReverb`) by their total weight. Delay lengths glide to a new size over one block.

### Compressor and limiter

The compressor is feed-forward on the louder side, with threshold, ratio, soft knee, attack, release and make-up gain, smoothing the level in decibels. The limiter looks 1.5 ms ahead and takes the least gain needed anywhere in that window, so no sample ever passes its ceiling.

### Music

`MusicStream::open(path, rate)` starts decoding; `setLoop(true, start, end)` loops between two frames at the mixer's rate (0 for the end means the end of the file). At the loop's end the stream starts its decoder again and skips to `start`, so a loop is the same sample for sample every time. `playMusic(stream, fade, at, curve)` starts it on one of four decks and fades out the others over the same time, at equal power or linearly; `stopMusic(fade)` fades all out.

## Offline rendering

`Mixer::render(buffer, frames, channels)` is the whole mixer; a device just calls it. Tests and tools call it directly: the result depends only on the commands and their times, so two renders are identical and every gain can be checked exactly.

## Engine

`numen::audio::Engine` opens a device (by default `audiotoolbox`, else `anull`) at the hardware's rate, makes a mixer at that rate, keeps named sounds and music, and answers the `audio` control command (see [control.md](control.md)). Its methods take plain numbers and strings so Swift can call it:

```swift
import NumenAudio
var audio = numen.audio.Engine()
audio.start(std.string(""), 0, 256)
audio.load(std.string("chime"), std.string(path), 6)
let voice = audio.playAt(std.string("chime"), std.string("effects"), 1, x, 0, z, false)
host.handle("audio") { arguments in
    var words = numen.audio.Words()
    for word in arguments { words.push_back(std.string(word)) }
    return String(audio.answer(words))
}
```

### Silent mode

`Engine::setSilent(true)`, or the environment variable `NUMEN_AUDIO_SILENT=1` when the engine starts, keeps the device running and the mixer, its meters and its clock going, but sends zeros to the device from its first buffer, whatever volumes are set later. `audio status` then reports `"silent":true,"output":0`. Every test runs silent: CTest sets the variable for the audio tests, and the soundscape test starts the example with it and checks it. A person running the example hears it.

## The soundscape example

`examples/soundscape` is a windowed program: a drone circles the listener eight metres away every six seconds, with Doppler and an occluding wall it passes behind; a chime rings from it every four seconds; wind plays on the ambience bus, and a theme, written at 44.1 kHz, is streamed and resampled on the music bus. The listener stands in a reverb zone. The window draws the listener, the orbit, the zone, the wall, the drone glowing with the effects meter, a ring for each chime, and the five bus meters. Besides `audio`, it answers `scene` with the drone's position, angle, occlusion and the number of chimes.

```
build/examples/soundscape/Release/soundscape --session sound &
build/src/numen/tools/Release/numen --session sound audio status
build/src/numen/tools/Release/numen --session sound audio play chime voice
build/src/numen/tools/Release/numen --session sound scene
```

## Tests

| Test | What it checks |
|---|---|
| `numen.audio` | the queue; exact sums and gains; scheduling on exact frames; biquad response at known frequencies, computed and measured; 44.1 to 48 kHz resampling of a 1 kHz sine above 90 dB SNR (about 115 dB); the panning law; distance models; Doppler measured by zero crossings within 0.1%; occlusion; loop points for sounds and streams; linear and equal-power crossfades; voice stealing by age, loudness, refusal and priority; the reverb's decay, zones and their blending; compressor curve and limiter ceiling; ducking; meters; decoding a WAV and an AAC file the test writes (the AAC through AudioToolbox, read back by nxmpeg's mov and aac plugins); commands sent while another thread renders; the `audio` command; the real `audiotoolbox` device opened silent, pulling frames while the meters respond |
| `numen.audio.budget` | 64 moving voices with Doppler, occlusion, reverb sends, a compressor, a limiter and ducking, rendered in 256-frame blocks for ten seconds; the processor time must stay under a quarter of one core |
| `numen.example.soundscape` | starts the example silent, with its window shown, never active and below other windows; `audio status` reports `output` 0 throughout; the device runs and plays frames; the meters of the wind and music move; the voice bus is silent until `audio play chime voice`, then its meter rises and later falls; a muted bus meters silence; the drone moves; the listener is drawn |

The library is compiled with `-O2` in every build type, so the mixer keeps up with the device in a debug build too.

## Speed and latency

On an Apple M4, `numen.audio.budget` takes about 4.4% of one core for 64 voices (about 230 µs of processor time per 5.3 ms block). The mixer adds no latency of its own beyond the device's buffer, except a limiter's 1.5 ms look-ahead (72 frames at 48 kHz): with 256-frame buffers that is 6.8 ms before the device's own latency, which `audio status` reports (a few milliseconds for built-in speakers, much more for Bluetooth).

## Not done yet

- Output is stereo; more speakers get silence beyond the first two, and there is no HRTF.
- Reverb zones are spheres; there is no geometry-based occlusion or propagation yet, so the game sets each voice's occlusion.
- Looping a stream decodes again from the start of the file up to the loop's start, which costs time on long files with a late loop start.
- Only one listener.
