# Audio

The audio module, `src/audio` (library `nvmen_audio`), plays a game's sound: a mixer with buses and effects, preloaded sounds with voice limits, streamed music with crossfades and loops, 3D positional sound and reverb zones. Every file is read, decoded and resampled by nxmpeg, the engine's multimedia framework, and the sound reaches the speakers through nxmpeg's `audiotoolbox` output device. The mixer can also render into a buffer without any device, so tests compare exact numbers.

## nxmpeg

nxmpeg is a git submodule at `submodules/nxmpeg`, built by `src/audio/CMakeLists.txt` with `add_subdirectory`, without its player and its own tests. It provides:

| Library | Used for |
|---|---|
| `nxformat` | demuxing: `wav`, `mov` (MP4, M4A), `avi`, `mid`, `bink` |
| `nxcodec` | decoding: `pcm_*`, `aac`, `midi`, `binkaudio` |
| `nxresample` | sample rate, format and channel conversion; nvmen uses its Kaiser-windowed sinc filter |
| `nxdevice` | `audiotoolbox` (Core Audio, macOS) and `anull` outputs, in pull mode |

Demuxers and decoders are plugins (`libnx*_*.so`). `nvmen_audio` depends on the `nxmpeg_plugins` target, so they are built with it, and loads them once, the first time a sound is decoded, from the first folder that holds them:

1. the folder named by the environment variable `NVMEN_NXMPEG_PLUGINS`;
2. `../PlugIns/nxmpeg` beside the executable, as in an app bundle;
3. `nxmpeg/plugins` beside the executable;
4. the build's own plugin folder, `NXMPEG_PLUGIN_DIRECTORY`, compiled in.

`nvmen::audio::pluginFolder()` says which one was used.

## Pieces

| Header | Contents |
|---|---|
| `audio/sound.hpp` | `Sound` (planar float, loop points, voice limit, steal rule), `Decoder`, `decode()`, `writeWave()`, plugin loading |
| `audio/stream.hpp` | `MusicStream`: decodes on its own thread into a lock-free ring, loops between frames |
| `audio/dsp.hpp` | `Biquad` low-pass and high-pass, `Compressor` (and limiter), `Reverb` |
| `audio/spatial.hpp` | `Listener`, `Emitter`, distance models and curves, facing cones, air absorption, equal-power panning, Doppler, occlusion, line, area and path sources, `ReverbZone` blending and early reflections |
| `audio/binaural.hpp` | the computed head: interaural delay, head shadow and pinna notch per ear (`Ears`) |
| `audio/space.hpp` | `Space`: voices attached to anything that moves, a listener that follows the camera, occlusion by a callback |
| `audio/world.hpp` | `nvmen_audio_world`: `Space` adapters for scene nodes, entities, lights, the active camera, particle emitters, bolts and physics rays |
| `audio/thunder.hpp` | thunder synthesized from a bolt's channel, and the direction its roll is heard from |
| `audio/queue.hpp` | `Queue<T>`: a single-reader, single-writer lock-free ring |
| `audio/mixer.hpp` | `Mixer`: voices, buses, music decks, reverb, meters, scheduling |
| `audio/engine.hpp` | `Engine`: a device, a mixer and named sounds; the `audio` control command. Swift imports it as `NvmenAudio` |

## Threads

- The **game thread** calls the `Mixer`'s methods. Each one becomes a command in a lock-free queue and returns at once; `play()` returns the new voice's id straight away. Several game threads may send commands: they take a lock among themselves, never with the audio thread. When the queue (2048 commands) is full, further commands wait in order on the game side and go with the next command or `update()`; none is lost.
- The **audio thread** is the device's: `render()` takes the commands, mixes and publishes meters and counts through atomics. It never locks, allocates or waits.
- Each **music stream** has a thread that decodes ahead into a ring of 131072 frames (2.7 s at 48 kHz).
- Sounds and streams are owned by the mixer on the game thread. `forget(sound)` stops its voices; the audio thread answers through a second queue, and `update()`, called once a frame, lets the sound go. Ended music is let go the same way.

## Mixer

```cpp
nvmen::audio::Mixer mixer({.sampleRate = 48000, .maxVoices = 64, .blockSize = 256});
auto boom = nvmen::audio::decode("boom.wav", mixer.sampleRate());
boom->maxVoices = 4;
nvmen::audio::PlayOptions o;
o.bus = nvmen::audio::Bus::Effects;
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
- **Curves:** the `Curve` model takes up to eight (distance, gain) points, joined linearly. A **cone** (`facing`, inner and outer angle, outer gain) makes a source louder in front of it.
- **Air absorption** (`air`, 1 for real air): high frequencies fall by about 1.5e-9 dB per metre per Hz squared, so a sound 1 km away is cut at about 1.4 kHz and thunder far off is only a rumble. The cutoff joins the occlusion's: the lower one is used.

## Sound in space

Everything here is automatic once a voice is attached: no game code moves sounds frame by frame.

### Speed of sound

An emitter with `delay` set is heard `distance / c` later, through a delay line of its own (`MixerSettings::delayLines`, 16 by default, each `maxDelay` 1.5 s long). Longer distances first wait in silence, then use the line for the rest, so a strike 5 km away is heard 14.6 s after its flash. The delay follows the retarded time, `distance / (c - closing speed)`, and is read with cubic interpolation and glides at most half a sample per sample. **Doppler therefore comes from the delay itself**, as in air: a source coming closer shortens its delay and its pitch rises, with no pitch control. A voice that stops while far away keeps sounding until its last sound has arrived. A voice with no free line is delayed only at its start and uses the old pitch-shift Doppler.

### Line, area and path sources

`Emitter::shape` is `Point`, `Line` (centre and half-vector `extentU`) or `Area` (centre and half-vectors `extentU` and `extentV`). A shaped source is heard from its point nearest the listener, and its **spread** is the angle it covers seen from the listener, over pi: a river beside you comes from everywhere, a road far away from one point. Spread pulls the panning and the binaural cues towards the middle. `Space::setPath` gives a polyline (a bolt, a coast): each update it is heard from its nearest segment.

### Binaural rendering

`Mixer::setRendering(Rendering::Binaural)` (`audio binaural on`) renders every spatial voice for headphones with our own model of a head, no measured data:

- **interaural delay** by Woodworth's formula, `(a / c)(theta + sin theta)` with a head radius `a` of 8.75 cm, at most about 0.66 ms, with fractional delays per ear;
- **head shadow**, Brown and Duda's one-pole, one-zero filter per ear, from a 2x boost in front of the ear to a tenth at 150 degrees away;
- a **pinna notch** that moves from 6 to 10 kHz with elevation, and a gentle shade for sounds behind.

Stereo (`Rendering::Stereo`) stays the default, for speakers.

### Rooms and early reflections

A `ReverbZone` with a `room` (half-sizes of a box) and a `reflectivity` adds the six first-order reflections of that box, by image sources: each is a tap of the voice's delay line, delayed by its own path and panned from its own direction, so the walls are heard before the reverb's tail.

### Space

`Space` owns the attachments. `attach(voice, follow, emitter, attachment)` takes a `Follow`, any function that returns the object's `Pose` (position, forward, up) or nothing once the object is gone. Each `update(seconds)` asks every follow for its pose, takes the velocity from the motion (smoothed, and ignored above `teleport` metres per second), turns the attachment's `offset` with the object, and sends the emitter. When an object is gone, `Lost::Stop` fades its voice out and `Lost::Stay` leaves it where it was; `detach` leaves it playing where it is. `listen(follow)` makes the listener follow the camera the same way, and `setOcclusion(occluder)` asks an occluder for each voice's occlusion, smoothed.

`nvmen_audio_world` connects it to the engine:

```cpp
Space space(mixer);
space.listen(audio::camera(scene));
space.attach(hum, audio::follow(scene, car), worldEmitter(1, 400));
space.attach(sparks, audio::origin(emitter, clock), worldEmitter());
space.setOcclusion(audio::occluder(world));
space.update(dt);
```

`follow(scene, entity)` works for nodes, entities and lights; `camera(scene)` follows the active camera; `origin(emitter, clock)` follows a particle emitter's moving origin, and `spanOf` turns its line, box, disc or sphere into a line or area source; `path(bolt)` gives a bolt's channel; `occluder(world)` counts physics hits between the listener and the source, each passing 55%.

### Thunder

`thunder(path, listener, seed, rate)` builds thunder from a bolt's channel as heard from one place, after Few's model: the channel is made tortuous at 3 m steps, each step sends an N-shaped pulse that arrives `(r - nearest) / c` after the first, louder when the step is seen side-on and wider the further it travels; steps within 300 m of the nearest point add the crack, and the energy arriving in each 5 ms shapes a low rumble. So a near strike cracks and a far one rumbles, a long bolt rolls for as long as its far end takes to be heard, and every strike sounds different. `rollOf` gives the direction the sound arrives from at each moment: the thunder starts from the bolt's nearest point and moves along the bolt as sound from further parts arrives.

### Generators

A `Generator` (`audio/generator.hpp`) makes sound live: the mixer calls its `render(mono, frames, sampleRate)` on the audio thread for each block it plays, so an engine, a fire or a wind can follow the game second by second. The game changes its parameters through atomics of its own. `Mixer::play(generator, options)` and `Engine::generate(generator, bus, volume, x, y, z, near, far)` return an ordinary voice: volume, moving, occlusion, attachment, delay, binaural rendering and stop all work as for a stored sound; pitch is the generator's own business. The mixer holds the generator until its voice has ended.

An ensemble of generators needs a common beginning and a place for each player. `Engine::now()` is the mixer's clock in frames, and `Engine::seat(generator, bus, volume, x, y, z, near, far, at)` starts a generator on the exact frame `at`, with a delay line of its own, so it is heard after the time sound takes from its seat and, inside a room, from that room's six walls as well. Seat every player with the same `at`, a little after `now()`, and they stay together to the sample. Each seat uses one voice and one delay line, so reserve enough of both before the engine starts; in Swift, `Soundtrack(voices: 96, delayLines: 48)` does it.

### Engine and Swift

The engine drives a `Space` in `update()`. Game code makes targets and poses them, or lets `SoundSpace` (in `NvmenSound`) pose them from meshes and closures:

```swift
let t = audio.target()
audio.pose(t, x, y, z, fx, fy, fz)
let engine = audio.carry(std.string("engine"), std.string("effects"), 1, t, true, 1, 500)
audio.thunder(points, seed, 1, 0)
audio.setBinaural(true)

let space = SoundSpace(sound, scene: scene)
space.carry("hum", to: mesh, near: 2, far: 200)
space.thunder(boltPoints, seed: 7)
```

`lose(target)` ends a target's voices; `attach`, `detach`, `listenTo`, `line`, `area`, `path` and `addRoom` do the rest. `engine.thunder` synthesizes the thunder of the given channel as heard from the listener, plays it from the bolt with the speed of sound, and moves it along the bolt as its roll arrives. `audio space` reports the listener, the delay lines and each spatial voice: its delay, distance, spread, gains, levels, cutoff, the point it is heard from, and the frames at which it started and was first heard.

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

`nvmen::audio::Engine` opens a device (by default `audiotoolbox`, else `anull`) at the hardware's rate, makes a mixer at that rate, keeps named sounds and music, and answers the `audio` control command (see [control.md](control.md)). Its methods take plain numbers and strings so Swift can call it:

```swift
import NvmenAudio
var audio = nvmen.audio.Engine()
audio.start(std.string(""), 0, 256)
audio.load(std.string("chime"), std.string(path), 6)
let voice = audio.playAt(std.string("chime"), std.string("effects"), 1, x, 0, z, false)
host.handle("audio") { arguments in
    var words = nvmen.audio.Words()
    for word in arguments { words.push_back(std.string(word)) }
    return String(audio.answer(words))
}
```

### Tape

`Engine::record(seconds)` keeps the last seconds of the finished mix in a ring that the device's callback fills, after the limiter and before silent mode mutes the output. `Engine::recorded(samples, frames)` reads the stereo frames written since the last read, and `Engine::recordedFor()` says how long the tape has run. The host's recorder reads it, so a recorded film carries the same samples that were heard.

`Engine::reserve(voices, delayLines, maxDelay)`, called before the engine starts, sets how many voices and delay lines the mixer allocates, and how far away in time a delayed source may be.

### Silent mode

`Engine::setSilent(true)`, or the environment variable `NVMEN_AUDIO_SILENT=1` when the engine starts, keeps the device running and the mixer, its meters and its clock going, but sends zeros to the device from its first buffer, whatever volumes are set later. `audio status` then reports `"silent":true,"output":0`. Every test runs silent: CTest sets the variable for the audio tests, and the soundscape test starts the example with it and checks it. A person running the example hears it.

## The soundscape example

`samples/soundscape` is a windowed program: a drone circles the listener eight metres away every six seconds, with Doppler and an occluding wall it passes behind; a chime rings from it every four seconds; wind plays on the ambience bus, and a theme, written at 44.1 kHz, is streamed and resampled on the music bus. The listener stands in a reverb zone. The window draws the listener, the orbit, the zone, the wall, the drone glowing with the effects meter, a ring for each chime, and the five bus meters. Besides `audio`, it answers `scene` with the drone's position, angle, occlusion and the number of chimes.

```
build/unsigned/Soundscape.app/Contents/MacOS/Soundscape --session sound &
build/unsigned/nvmen --session sound audio status
build/unsigned/nvmen --session sound audio play chime voice
build/unsigned/nvmen --session sound scene
```

## The resonance example

`samples/resonance` plays a written score of 254 bars, about 12,000 cues, through the spatial engine. `plan.hpp` holds the timeline in bars, `piece.cpp` the score, `instruments.cpp` the synthesized instruments, and `show.cpp` schedules each cue early enough for its sound to travel and still land on the beat. `nvmen.sample.resonance.sound` renders the whole piece without a device and checks its peak and loudness, that each movement builds to a climax, ends on its home note and rings down before the next, that nothing is cut off, that the sound carries across each change of scene, that the opening fanfare builds to its hit and dies away before the count, that no rain, lightning or drum is left in the last movement, and that turning the head moves a drum to the other ear.

## The Starfarer example's orchestra

`samples/starfarer` plays The Long Light, an hour of music for 60 tracks and about 170 players and singers, and synthesizes all of it while it plays. `longlight.cpp` writes the score a section at a time from twenty themes and their chords: counter melodies with suspensions, horn calls that answer each other, runs into the climaxes, drums that travel around the listener, and a held breath before the greatest arrivals. In `orchestra.cpp` three worker threads turn those notes into sound about 0.4 s ahead, player by player:

- A bowed string has a bow position, bow changes, rosin noise and the resonances of its own wooden body.
- A singer has five formants, breath, and consonants made with the lips, the tongue or the teeth.
- A brass tone steepens inside the tube as it grows louder, so it brightens as real brass does.
- A flute has an edge tone with breath in it; an oboe and a bassoon have a reed that closes for a part of each cycle; a clarinet has a reed that bends the bore's odd harmonics.
- Struck and plucked notes are made from their modes up to a second before they are due.

The orchestra plays any `Sheet`: a number of eight-bar sections, the length of a beat, the notes of each track in each section, and the force at each moment. `arranged(Composition)` makes one from a tempo, themes with their chords, scenes (which players lead, how strong the drums, the choir and the organ are) and the order of the scenes; `hushes` silence everyone for a few beats. `samples/jurassic/music.cpp` writes First Light that way, in eight sections that last exactly as long as its film.

Every track has a ring that its `Generator` empties on the audio thread without a lock or an allocation. `Orchestra::seatOf` gives each track's seat around the listener, and `Orchestra::follow` keeps the music at the voyage's time, through pauses and leaps. Each track needs a voice and a delay line. `nvmen.sample.starfarer.sound` checks the written pages, two sections of every track, the return to the beat after a leap, the pause, and that the hall gives the two ears different sound.

## The storm example

`samples/storm` stands on the shore of a pond in heavy rain, with a thunderstorm moving across the plain 5 to 8 km away. Each strike lights the storm cloud from inside; its thunder, made from that bolt's own channel, comes from the bolt's nearest point after the time sound takes to get there, and then rolls along the bolt, from the cloud base or across the sky for a bolt that crawls through the anvil. Drag to look around: the thunder stays where the bolt was. Besides `audio`, it answers `storm` with the last strike's voice, its nearest point and distance, and the delay to expect.

## Tests

| Test | What it checks |
|---|---|
| `nvmen.audio` | the queue; exact sums and gains; scheduling on exact frames; biquad response at known frequencies, computed and measured; 44.1 to 48 kHz resampling of a 1 kHz sine above 90 dB SNR (about 115 dB); the panning law; distance models; Doppler measured by zero crossings within 0.1%; occlusion; loop points for sounds and streams; linear and equal-power crossfades; voice stealing by age, loudness, refusal and priority; the reverb's decay, zones and their blending; compressor curve and limiter ceiling; ducking; meters; decoding a WAV and an AAC file the test writes (the AAC through AudioToolbox, read back by nxmpeg's mov and aac plugins); commands sent while another thread renders; the `audio` command; the real `audiotoolbox` device opened silent, pulling frames while the meters respond |
| `nvmen.audio.space` | a sound 0.1 s and 1 s away is first heard on that frame, with and without delay lines, and a far voice stopped keeps sounding until its last sound arrives; Doppler from the delay is 1111.1 and 909.1 Hz for a 1 kHz source at 34.33 m/s; curves, cones and air absorption; Woodworth's delay, head shadow, pinna notch and the rendered interaural delay; line, area and bolt sources heard from their nearest point with their spread; attached voices follow position, velocity and turning offsets, the listener follows its camera, lost objects fade or stay, occlusion; room reflections; thunder that is repeatable by seed, different between strikes, as long as its roll, that cracks near and rumbles far, and whose roll moves along the bolt |
| `nvmen.audio.budget` | 64 moving voices with Doppler, occlusion, reverb sends, a compressor, a limiter and ducking, rendered in 256-frame blocks for ten seconds; the processor time must stay under a quarter of one core |
| `nvmen.sample.storm` | starts the storm silent and keeps its picture; for each strike its thunder is a delayed voice attached to the bolt, heard first from the bolt's nearest point, silent with the flash, arriving after the nearest distance over the speed of sound, on the bolt's side, and moving across the sky as the roll arrives |
| `nvmen.sample.soundscape` | starts the example silent, with its window shown at the normal level; `audio status` reports `output` 0 throughout; the device runs and plays frames; the meters of the wind and music move; the voice bus is silent until `audio play chime voice`, then its meter rises and later falls; a muted bus meters silence; the drone moves; the listener is drawn |

The library is compiled with `-O2` in every build type, so the mixer keeps up with the device in a debug build too.

## Speed and latency

On an Apple M4, `nvmen.audio.budget` takes about 4.4% of one core for 64 voices (about 230 µs of processor time per 5.3 ms block). The mixer adds no latency of its own beyond the device's buffer, except a limiter's 1.5 ms look-ahead (72 frames at 48 kHz): with 256-frame buffers that is 6.8 ms before the device's own latency, which `audio status` reports (a few milliseconds for built-in speakers, much more for Bluetooth).

## Not done yet

- Output is stereo or binaural; more speakers get silence beyond the first two.
- Rooms are boxes with first-order reflections; occlusion counts physics hits but does not find paths around obstacles.
- Looping a stream decodes again from the start of the file up to the loop's start, which costs time on long files with a late loop start.
- Only one listener.
