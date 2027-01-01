<p align="center"><b>Demo video:</b> <a href="https://youtu.be/LwQSCOnUaLA">https://youtu.be/LwQSCOnUaLA</a></p>

<p align="center"><b>English</b> | <a href="README.fr.md">Français</a> | <a href="README.zh-Hans.md">简体中文</a> | <a href="README.zh-Hant.md">繁體中文</a> | <a href="README.ja.md">日本語</a> | <a href="README.ko.md">한국어</a></p>

<p align="center"><img src="logos/01.svg" alt="Open Nvmen" width="200"></p>

# Open Nvmen

Open Nvmen is a general-purpose, open-source engine for 2D and 3D games, written from scratch in C++20 with a Swift host on macOS.

## The demo and what it tests

The video above is **Resonance** (`samples/resonance`), the first long test of the engine as a whole. The engine filmed it itself, live on an Apple M4 Mac with Metal, at 2500 x 1406 pixels, 22 to 48 frames a second from minute to minute. **Wear headphones**: the sound moves all around you. The video shows the whole piece, from the opening to its last note, in eleven and a half minutes.

You stand in a ruined, flooded Roman temple among eight giant drums, and leave it fourteen times for the world outside. No picture, model or sound is loaded from a file, apart from the logo and the system's own lettering: everything is computed.

| What is tested | Where to see or hear it |
|---|---|
| **Spatial audio** | drums, choir, fire and thunder each have a place around the listener, and arrive late with distance, bend in pitch as they pass and change with the turn of the head; flames catch one after another round the temple, and their sound goes round with them |
| **Music from code** | a written score of eight complete movements, about 12,000 cues, on synthesized drums, bells, choir, horns and strings, mixed live |
| **Water** | the temple's pool mirrors drums, flames and sky, and rain, drops and drum strokes send waves over it; open sea at dusk, noon, moonlight, storm and dawn |
| **Sky and light** | sun, moon and clouds from night to noon, two dawns, and northern lights that fold and drift 95 to 330 km up |
| **Land** | 22 km of dawn-lit mountains, desert and meadow, simpler with distance, under four-cascade sun shadows |
| **Forest** | eight kinds of trees grown branch by branch from seeds, varied in height, width, lean and age, green in the morning and gold in autumn |
| **Fire, storm and space** | flames, rain and lightning, and a galaxy that falls out of the sky with its meteors |
| **Particles** | words and titles gather out of embers, burn and blow away |
| **Recording** | the engine writes its own MP4, picture and sound together, while it plays |

| | |
|---|---|
| <img src="doc/screenshots/resonance-temple.jpg" width="400" alt="The temple with its drums and flames"> | <img src="doc/screenshots/resonance-northern-lights.jpg" width="400" alt="Northern lights over dark peaks"> |
| <img src="doc/screenshots/resonance-forest.jpg" width="400" alt="A forest on a green morning"> | <img src="doc/screenshots/resonance-autumn.jpg" width="400" alt="The same valley in autumn"> |
| <img src="doc/screenshots/resonance-falling-galaxy.jpg" width="400" alt="A galaxy and meteors fall over the temple in the rain"> | <img src="doc/screenshots/resonance-storm.jpg" width="400" alt="Lightning over a stormy sea"> |
| <img src="doc/screenshots/resonance-moonlit-sea.jpg" width="400" alt="The sea by moonlight"> | <img src="doc/screenshots/resonance-dawn.jpg" width="400" alt="Dawn over the mountains"> |

What stands behind it: `nvmen.sample.resonance.sound` renders the whole piece without a device and checks its loudness, that every movement is complete and that the sound follows the turn of the head. The pictures have been judged by eye, on Metal. The demo has not been checked on OpenGL yet, and its program tests, `nvmen.sample.resonance.metal` and `.opengl`, have not been run yet. To play it, build the engine and open `build/unsigned/Resonance.app`.

## Starfarer, an hour among the stars

**Starfarer** (`samples/starfarer`) follows one starship on a voyage of just over an hour past 73 real places: from Earth past all eight planets, through the asteroid belt, the Kuiper Belt and the Oort Cloud, to other suns, nebulas, black holes, the centre of the Milky Way and other galaxies, and home to a new dawn. Each place has its name on screen, and the ship's log gives the day, the year or the light-years flown. The ship and its log are fiction. The sights are drawn for the film, not to scale.

- **The camera** works as in a film: it starts from a far point of light, flies over the hull, skims the clouds and rings, circles, falls behind and looks back.
- **The ship** is ray traced on Metal: its burnished plates reflect the ship itself, the planets, the suns and the galaxies. `nvmen rays off` shows it without.
- **The music**, *The Long Light*, is an orchestra of 60 tracks. Every instrument is synthesized while it plays and has its own seat in the space around you.
- **The sounds** are computed from the motion: engines, rocks and thunder follow speed, distance and direction, with the pitch bending as things pass. Real space is silent; this is a film.

| | |
|---|---|
| <img src="doc/screenshots/starfarer-earth.jpg" width="400" alt="The starship over Earth"> | <img src="doc/screenshots/starfarer-asteroids.jpg" width="400" alt="Through the asteroid belt"> |
| <img src="doc/screenshots/starfarer-saturn.jpg" width="400" alt="Saturn and its rings"> | <img src="doc/screenshots/starfarer-orion.jpg" width="400" alt="Low over the Orion Nebula"> |
| <img src="doc/screenshots/starfarer-black-hole.jpg" width="400" alt="At the edge of a black hole"> | <img src="doc/screenshots/starfarer-galactic-centre.jpg" width="400" alt="The heart of the Milky Way"> |
| <img src="doc/screenshots/starfarer-andromeda.jpg" width="400" alt="The Andromeda Galaxy"> | <img src="doc/screenshots/starfarer-dawn.jpg" width="400" alt="A new dawn"> |

What stands behind it: `nvmen.sample.starfarer.metal` and `.opengl` run the program, stop at eight places and check the picture, the music's timing and the moving camera; `nvmen.sample.starfarer.sound` renders the music without a device and measures it. These tests pass. Nobody has yet judged the whole hour by ear. Ray tracing is off on OpenGL. To play it, build the engine and open `build/unsigned/Starfarer.app`.

## Jurassic, a sunrise 150 million years ago

**Jurassic** (`samples/jurassic`, new: its pictures have been checked one by one, but nobody has watched it in motion yet) is a nature film of three and a half minutes. Four kinds of dinosaur that really lived together, Brachiosaurus, Stegosaurus, Dryosaurus and Allosaurus, cross a river plain among conifers, tree ferns, cycads and horsetails. Nothing in it is a downloaded model or a recording.

- **The animals** are grown from code: bones, muscles, scaled hide, teeth and plates. They walk by placing each foot on the ground, and their sizes follow the fossils.
- **The voices** are computed too, down to the katydid song known from a fossil wing. No birds sing: there were hardly any yet.
- **The music**, *First Light*, is written for this film and played live by the same orchestra of 60 tracks as Starfarer's. It falls silent for the hunter's roar.

| | |
|---|---|
| <img src="doc/screenshots/jurassic-dawn.jpg" width="400" alt="Mist over the river at sunrise"> | <img src="doc/screenshots/jurassic-brachiosaurus.jpg" width="400" alt="A Brachiosaurus from below"> |
| <img src="doc/screenshots/jurassic-stegosaurus.jpg" width="400" alt="A Stegosaurus with its plates"> | <img src="doc/screenshots/jurassic-herd.jpg" width="400" alt="Dryosaurus at the water"> |
| <img src="doc/screenshots/jurassic-eye.jpg" width="400" alt="The eye of an Allosaurus"> | <img src="doc/screenshots/jurassic-roar.jpg" width="400" alt="The hunter roars"> |
| <img src="doc/screenshots/jurassic-flight.jpg" width="400" alt="The herd bolts along the river"> | <img src="doc/screenshots/jurassic-morning.jpg" width="400" alt="The giants walk into the morning"> |

What stands behind it: `nvmen.sample.jurassic.valley` checks the animals' sizes, that planted feet stay put, that no two animals walk through each other, the camera's path, the voices and the music. It passes. `nvmen.sample.jurassic.metal` and `.opengl`, which check the pictures, have not been run yet. To play it, build the engine and open `build/unsigned/Jurassic.app`.

## What the engine holds

One codebase holds:

- **Two graphics back ends**: Metal and OpenGL 4.1 behind one interface, plus a processor tracer that every GPU picture is checked against.
- **Real-time rendering**: physically based shading with textured surfaces (albedo, normal, ORM and emissive maps with sRGB-correct mipmaps and anisotropic filtering, loaded with ImageIO or computed in code for twelve materials), image-based lighting from the baked sky, point, spot, rectangle and disc lights with blackbody colours in a clustered light grid, four-cascade sun shadows with soft PCSS penumbrae, and spot and cube shadows for local lights, identical on Metal and OpenGL ([doc/render.md](doc/render.md)).
- **Light tracing**: raster, hybrid (traced shadows, reflections, refraction and one bounce of indirect light) and full path tracing. It uses its own bounding volume hierarchies, Metal hardware ray tracing where the GPU has it, and a spatiotemporal denoiser. Any 3D scene can turn it on with `scene.tracing` or the `light` command, on Metal and OpenGL: soft sun and lamp shadows, ambient occlusion, one bounce of indirect light with a cache of light probes, and reflections, all denoised inside the normal frame, or a path-traced picture of the whole scene. `nvmen.light.tracing` checks the traced shadows, occlusion, colour bleeding and reflections against a processor reference, and the GPU tests compare both back ends with it; in their last runs its processor and OpenGL tests passed, and two checks of the Metal test failed ([doc/light.md](doc/light.md)).
- **Procedural worlds and effects**: terrain, wind waves, water, clouds, atmosphere and space scenes, with lava, particles, volumes, lightning, heat haze and galaxy mergers computed from small recipes; northern lights, falling galaxies, flames, rain that rings the water, trees of eight kinds grown from seeds, and words that gather out of embers ([doc/effects.md](doc/effects.md)).
- **Particle systems**: GPU spawning and recycling, force fields (attractors, vortices, curl noise, wind volumes, drag), colour, size and spin over life, sub-emitters on death and collision, collisions with planes, spheres, boxes, distance fields and the scene depth, depth-sorted soft lit smoke with self-shadowing, motion-blurred sparks, position-based fluids with a screen-space surface, N-body gravity and flocking, on Metal and OpenGL.
- **Physics**: rigid bodies with contacts, friction and sleeping; compound shapes of any convex parts; cone-twist and six-axis joints with limits, drives and friction; breakable joints that report the force that broke them; ragdolls built from an animation skeleton that can go limp or follow an animation; ray, shape-cast and overlap queries, triggers and a capsule character; parallel island solving on the job system, bit for bit the same as single-threaded, and debug-draw lines for bodies, contacts and joints ([doc/physics.md](doc/physics.md)).
- **Soft bodies**: XPBD cloth with self-collision, wind and air drag, ropes, and tetrahedral jelly volumes, with pins and attachments coupled both ways to rigid bodies ([doc/physics.md](doc/physics.md)).
- **2D physics**: circles, capsules and rounded polygons; revolute, prismatic, weld, distance and mouse joints that can break; sleeping, sensors, and ray and shape casts; and a 2D character that handles slopes, steps, platforms and pushing ([doc/physics.md](doc/physics.md)).
- **Vehicles**: ray-cast wheels with spring and damper suspension, anti-roll bars, magic-formula tyres with slip and a friction circle, brakes and handbrake, an engine torque curve and an automatic gearbox.
- **Animation**: skeletons, clips, blending and layers, state machines, inverse kinematics and skinning ([doc/animation.md](doc/animation.md)).
- **Navigation**: steering behaviours, and navigation meshes built from triangles and heightfields (voxelized, filtered by slope, step and headroom, eroded by agent radius, monotone regions, convex polygons), tiled with runtime tile rebuilds around obstacles, and off-mesh links for jumps, ladders and doors; path queries on the mesh: A* with area costs, funnel paths through off-mesh links, raycasts, nearest points and sliding moves along walls; crowds of agents with path corridors, reciprocal velocity obstacle avoidance, separation and off-mesh jumps, ladders and doors; grid pathfinding with A*, jump point search, line of sight, smoothing and flow fields, plus waypoint graphs ([doc/navigation.md](doc/navigation.md)).
- **AI**: behaviour trees (memory and reactive sequences and selectors, parallel nodes, decorators, a blackboard), utility selection with response curves, and state machines, all loadable from JSON ([doc/navigation.md](doc/navigation.md)).
- **Sound in space**: voices follow nodes, entities, lights, particle emitters or the camera with no game code; distance delay at the speed of sound with Doppler from the delay, air absorption, curves and cones; computed binaural rendering for headphones; line, area and path sources (rivers, rain, bolts); early reflections from rooms and occlusion from physics rays; thunder synthesized from each bolt's channel ([doc/audio.md](doc/audio.md)).
- **Synthesized spatial audio**: a mixer with buses and effects, voice limits, streamed music with crossfades, 3D positional sound, occlusion and reverb zones. The samples compute their sounds in code. Measured performances can be rebuilt offline from their stereo spectra (`src/audio/spectral.hpp`) ([doc/audio.md](doc/audio.md)).
- **Large scenes**: terrain in tiles that grow coarser with distance, and thousands of plants or stones drawn as instances, with simpler shapes far away and, on Metal, only the groups that each view and each shadow map can see ([doc/effects.md](doc/effects.md)).
- **Recording**: any program can film itself to an MP4, HEVC picture at the window's own pixels with its finished sound ([doc/control.md](doc/control.md)).
- **Scenes and assets**: entities, components, transform hierarchies, prefabs, level streaming, and a glTF 2.0 reader with its own JSON reader ([doc/scene.md](doc/scene.md), [doc/assets.md](doc/assets.md)).
- **Control over a local socket**: every program can be driven, inspected and screenshotted from the `nvmen` command-line tool. This is how the tests play every sample and game ([doc/control.md](doc/control.md)).

Nothing is borrowed. Open Nvmen uses standard C++20, the platform's own system frameworks, and code written for this project. Multimedia decoding comes from nxmpeg, a companion framework included as a git submodule. No sample stores a mesh, texture or sound file: every shape, picture and sound is computed when the program starts.

## Building

Open Nvmen builds with CMake alone. It requires CMake 3.25 and a C++20 compiler, and on macOS also Xcode with Swift 5.9 or later. macOS is the first platform; Windows and Linux will follow the same interfaces. Clone with `--recursive`, or run `git submodule update --init` in an existing clone, so that `submodules/nxmpeg` is present. Then:

```
cmake --preset default
cmake --build --preset default
ctest --preset default
```

| Preset | What it does |
|---|---|
| `cmake --preset default` | configures an Xcode build in `build/artifacts` |
| `cmake --build --preset default` | builds the Release configuration |
| `cmake --build --preset debug` | builds the Debug configuration |
| `ctest --preset default` | runs every unit, picture and program test of the Release build |

The samples and the `nvmen` tool are put in `build/unsigned` (the `NVMEN_RUNNABLE_DIRECTORY` cache variable moves them). Open Nvmen also builds inside another project with `add_subdirectory`.

The program tests open real windows. Each sample is started, driven and checked through its control socket, on Metal and on OpenGL.

## Samples

Every sample is a windowed program that runs live: each frame is simulated and drawn again. Each starts on Metal, or on OpenGL with `--graphics opengl`. The pictures below are `nvmen screenshot`s taken by the program tests, Metal on the left and OpenGL on the right, from a scene paused at the same instant on both back ends; those of Resonance stand at the top of this page.

Every sample plays sound computed at start-up; nothing is recorded. Ambient beds are endless rather than loops: random takes crossfade under slow random swells, and every call has 8 to 12 variants. In the 3D samples (ocean, lake, mountains, volcano, alien-star, battle-station, machine-world and star-battle), dragging with the left button orbits the camera around what it looks at while it keeps following its path. Scrolling or pinching zooms, and a right-click resets the view. `nvmen view` reports the turn, and `nvmen view reset` resets it. The sounds have tests of their own, which pass.

| Sample | Metal | OpenGL |
|---|---|---|
| **ocean** (`samples/ocean`, Ocean.app): a fleet of Renaissance ships (two galleons, a carrack and a caravel, all built in code) sails on wind waves at many scales. The ships pitch and roll with the swell, and the sea shows foam that builds and fades, sun glitter, drifting clouds and a moving sun<br>*Sound:* surf and wind; each ship carries its own moving bow wash and hull creaks; gulls above the camera | <img src="doc/screenshots/ocean-metal.png" width="400"> | <img src="doc/screenshots/ocean-opengl.png" width="400"> |
| **mountains** (`samples/mountains`, Mountains.app): snow peaks in a 22 km range under a day's sun, with drifting clouds and their moving shadows, haze, and a slow flight through the valleys<br>*Sound:* two wind layers blended by altitude, with gusts on the ridges; a valley stream near the ground; distant raptor cries | <img src="doc/screenshots/mountains-metal.png" width="400"> | <img src="doc/screenshots/mountains-opengl.png" width="400"> |
| **lake** (`samples/lake`, Lake.app): a mountain lake mirrors its peaks and clouds, with ripples, wind gusts, rain showers ringing the water and a rowing boat drifting on its mooring<br>*Sound:* lapping water, birdsong and a light breeze that never repeat the same way twice; when a shower passes, computed rain rises and the birds quieten; the boat slaps and knocks against the water, and the sound follows it as it drifts | <img src="doc/screenshots/lake-metal.png" width="400"> | <img src="doc/screenshots/lake-opengl.png" width="400"> |
| **volcano** (`samples/volcano`, Volcano.app): an island volcano at dusk. Lava runs down five channels into the sea and steams where it meets the water. A fountain of 3,500 sparks, lava bombs and 5,000 drifting embers rise into a lit ash plume, lightning flashes inside the plume, and heat haze shimmers over the crater and flows, all seen from a slow orbit<br>*Sound:* a deep rumble and wind; lava bubbles at the crater and crackles along the flows; thunder comes from each bolt's position, delayed by distance at 343 m/s; eruption blasts from the vent | <img src="doc/screenshots/volcano-metal.png" width="400"> | <img src="doc/screenshots/volcano-opengl.png" width="400"> |
| **storm** (`samples/storm`, Storm.app): a thunderstorm crossing a rainy plain, heard from the shore of a pond. Each strike lights the storm cloud from inside, and its thunder, made from that bolt's channel, arrives from the bolt's nearest point after the time sound takes to get there, then rolls along the bolt. Its test, which passes, checks the thunder's delay, side and motion against each bolt | *screenshot to come* | *screenshot to come* |
| **particles** (`samples/particles`, Particles.app, in progress: it runs, and some of its checks still fail): GPU particle systems with lasting state. Grinder sparks bounce off a steel wall and throw smaller sparks when they hit; lit, self-shadowed smoke and embers rise from a fire drum; water from a dam break settles in a tank and is drawn as a refracting liquid surface; and a 200,000-mote dust storm swirls past in the wind | *screenshot to come* | *screenshot to come* |
| **alien-star** (`samples/alien-star`, AlienStar.app): an orange star with a pulsing surface, a corona and seven plasma prominences; a banded, ringed gas giant with a rocky moon; a twelve-part asteroid belt; and a nebula and star field with bloom and lens flare<br>*Sound:* a deep drone; a plasma roar that grows near the star; the ringed giant hums as it moves; quiet space music | <img src="doc/screenshots/alien-star-metal.png" width="400"> | <img src="doc/screenshots/alien-star-opengl.png" width="400"> |
| **battle-station** (`samples/battle-station`, BattleStation.app): a moon-sized space station plated in machinery, with an equatorial trench, meridian ribs, thousands of surface blocks and a polar crown whose lens, core and plasma beam pulse as it charges. Patrol ships circle it in front of a planet with an atmosphere. The camera dives into the trench, runs along a rib and climbs over the pole<br>*Sound:* a space hum; a reactor whine that rises with the beam's 30-second charge; engine sound on the ten patrol ships; quiet space music | <img src="doc/screenshots/battle-station-metal.png" width="400"> | <img src="doc/screenshots/battle-station-opengl.png" width="400"> |
| **machine-world** (`samples/machine-world`, MachineWorld.app): a planet built of machinery under an atmosphere, turning through a two-minute day. It has a city of towers, glowing seams, turning gears, sliding plates and pistons, pipes and beacons, and an orbiting moon. The flight starts in orbit, drops between the towers and climbs back out, and detail appears with altitude<br>*Sound:* a works hum that fades with altitude as the high air grows; great wheels grinding in place; quiet space music | <img src="doc/screenshots/machine-world-metal.png" width="400"> | <img src="doc/screenshots/machine-world-opengl.png" width="400"> |
| **star-battle** (`samples/star-battle`, StarBattle.app): two fleets of 16 fighters each and their shielded capital ships fight above a planet. The fighters fly in formation, then pursue, evade and weave by steering behaviours and aim with lead. Bolts hit by ray tests, shields ripple where they are struck, and fighters explode into debris and launch again. The camera cuts between chase, over-the-shoulder, orbit and capital-ship shots<br>*Sound:* fighter zaps and turret booms from where they are fired; explosions at their positions; the engines of the four nearest fighters pitch with speed; the capital ships hum; action music | <img src="doc/screenshots/star-battle-metal.png" width="400"> | <img src="doc/screenshots/star-battle-opengl.png" width="400"> |
| **collision** (`samples/collision`, Collision.app, in progress: it runs, and some of its checks still fail): two spiral galaxies pass, throw out tidal tails and bridges, and merge. Their 1.5 million stars are simulated on the GPU as test particles in each other's halo, bulge and disc. Old yellow and young blue stars, pink star-forming knots, dust lanes and an HDR bulge with bloom sit in front of a star field of far galaxies. Dragging a galaxy with the mouse moves it, and its stars follow through the dynamics; dragging on empty space orbits, scrolling zooms, and R starts again. It answers `merger` and `audio`<br>*Sound:* a deep drone and rumble under the galaxies, with a second tonal swell that rises in volume and pitch with the tidal stress of the merger, so the sound builds as the galaxies tear into each other and settles as the remnant relaxes | <img src="doc/screenshots/collision-metal.png" width="400"> | <img src="doc/screenshots/collision-opengl.png" width="400"> |
| **palace** (`samples/palace`, Palace.app): a light-traced Roman atrium with fluted Corinthian columns, a rippling impluvium under an opening in the roof, fresco walls, a marble floor, flickering bronze braziers and cypresses beyond the arches. The sun crosses the sky while the camera walks. It switches between raster, hybrid and path tracing with `light mode`; the pictures show hybrid<br>*Sound:* water in the impluvium, garden birds, crackling braziers, a light breeze and a calm theme | <img src="doc/screenshots/light-palace-hybrid-metal.png" width="400"> | <img src="doc/screenshots/light-palace-hybrid-opengl.png" width="400"> |
| **pharaoh** (`samples/pharaoh`, Pharaoh.app): a light-traced Egyptian temple. Outside, in late-afternoon light, stand pylons with relief friezes, colossi, obelisks, swaying palms and walking figures. The camera then climbs into a hypostyle hall with papyrus columns, a star ceiling, lotus pools and a gilded throne, lit by lamps and by shafts of sun from roof slits. The pictures show the temple outside in raster mode<br>*Sound:* desert wind, oil lamps, lotus pools and a theme in the Phrygian dominant mode | <img src="doc/screenshots/pharaoh-metal.png" width="400"> | <img src="doc/screenshots/pharaoh-opengl.png" width="400"> |
| **resonance** (`samples/resonance`, Resonance.app): spatial audio as an eleven-minute suite, made for headphones. The listener stands in a flooded, ruined round temple, open to the sky on every side, with eight giant drums, hanging flame lamps, a ring of fire and a choir in the gallery around them, and leaves it fourteen times: under northern lights, over the sea at dusk, across a green morning, along ridges warm with dawn, over a desert, down a valley of beacons, over a noon sea and a moonlit one, through an autumn evening, past russet peaks in the first sun, through a storm at sea, into the dawn, over the morning sea, and last across still water in the glow of sunrise. In the storm a galaxy falls out of the sky behind the temple's broken dome. The opening's words and the movement titles gather out of embers and blow away again. Eight movements (Fire, Drums, Beacons, Oath, Bells, Storm, Dawn, Grace) each build to a climax and end before the next begins. Rain falls only in two episodes, and the last is calm: the storm is over, the dawn glows, and a choir sings the piece to its end. Turning the head, by dragging, turns the sound with it. The opening shows the engine's name in Roman capitals, asks for headphones and counts down. Every run from its start is recorded to an MP4 in Downloads, at the window's own pixels and with its sound; `--record off` turns that off<br>*Sound:* everything is synthesized: drums, bells, choir, horns, strings, fire, water, wind and thunder, placed in space with delay, Doppler, head-related filtering and a hall | <img src="doc/screenshots/resonance-temple.jpg" width="400"> | *not checked yet* |
| **starfarer** (`samples/starfarer`, Starfarer.app): a starship's voyage of just over an hour past 73 places, from Earth to the Andromeda Galaxy and back, filmed by moving cameras; described above. It answers `voyage` and `rays`<br>*Sound:* a live synthesized orchestra of 60 tracks, and engines, rocks and thunder computed from speed, distance and direction | <img src="doc/screenshots/starfarer-andromeda.jpg" width="400"> | <img src="doc/screenshots/starfarer-opengl.jpg" width="400"> |
| **jurassic** (`samples/jurassic`, Jurassic.app, new: not yet watched in motion): sixteen dinosaurs of four kinds on a river plain at sunrise, filmed in fifteen shots; described above. It answers `valley`<br>*Sound:* a live synthesized score of 60 tracks, computed animal voices, footfalls by weight, katydids and the river | <img src="doc/screenshots/jurassic-herd.jpg" width="400"> | *screenshot to come* |
| **soundscape** (`samples/soundscape`, Soundscape.app): spatial audio. A synthesized drone circles the listener with Doppler and is occluded as it passes behind a wall; chimes ring every four seconds over a computed wind bed and a computed theme on the music bus, in a reverb zone, and meters show each bus. It answers `audio` and `scene`, and its test checks the meters on every bus | <img src="doc/screenshots/soundscape-metal.png" width="400"> | <img src="doc/screenshots/soundscape-opengl.png" width="400"> |
| **hello** (`samples/hello`, Hello.app): the smallest program, a 2D picture of two triangles<br>*Sound:* a calm theme and a chime | <img src="doc/screenshots/hello-metal.png" width="400"> | <img src="doc/screenshots/hello-opengl.png" width="400"> |

### Light tracing

The palace and pharaoh samples draw the same scene in three ways, picked with `nvmen light mode`: raster (first hit, no shadows), hybrid (traced shadows, reflections and one bounce, denoised) and path (full path tracing, converging over frames).

| | Raster | Hybrid | Path |
|---|---|---|---|
| palace, Metal | <img src="doc/screenshots/light-palace-raster-metal.png" width="260"> | <img src="doc/screenshots/light-palace-hybrid-metal.png" width="260"> | <img src="doc/screenshots/light-palace-path-metal.png" width="260"> |
| palace, OpenGL | <img src="doc/screenshots/light-palace-raster-opengl.png" width="260"> | <img src="doc/screenshots/light-palace-hybrid-opengl.png" width="260"> | <img src="doc/screenshots/light-palace-path-opengl.png" width="260"> |
| pharaoh hall, Metal | <img src="doc/screenshots/light-pharaoh-hall-raster-metal.png" width="260"> | <img src="doc/screenshots/light-pharaoh-hall-hybrid-metal.png" width="260"> | <img src="doc/screenshots/light-pharaoh-hall-path-metal.png" width="260"> |
| pharaoh outside, Metal | <img src="doc/screenshots/pharaoh-metal.png" width="260"> | <img src="doc/screenshots/light-pharaoh-outside-hybrid-metal.png" width="260"> | <img src="doc/screenshots/light-pharaoh-outside-path-metal.png" width="260"> |

Each window shows its frame rate in its top-left corner. `nvmen overlay off` hides it, and it never appears in a screenshot.

Live frame rate on a 60 Hz display, read from `nvmen status` (`fps` and `gpu_ms`) on an Apple M4 Mac shared with other work. Resonance was measured on 24 December 2026 at 1250x703 points (2500x1406 pixels), Starfarer on 29 December 2026 at 960x540 points (1920x1080 pixels) while two other programs were drawing on the same graphics chip, and the others on 23 December 2026 at 1280x720 points:

| Sample | Metal | OpenGL |
|---|---|---|
| ocean | 60 fps, GPU 7.5 to 11.5 ms | 58 to 60 fps, GPU 11 to 13 ms |
| mountains | 60 fps, GPU 7 to 10 ms | 59 to 60 fps, GPU 10 to 11.5 ms |
| lake | 60 fps, GPU 3.5 to 13 ms | 60 fps, GPU 10.5 to 12.5 ms |
| hello | 60 fps, GPU 0.3 ms | 60 fps, GPU 0.2 ms |
| resonance, over the sea | 60 fps, GPU 14 to 15 ms | not measured |
| resonance, over land | 26 to 47 fps, GPU 14 to 36 ms | not measured |
| resonance, in the temple | 24 to 32 fps, GPU 26 to 49 ms | not measured |
| starfarer | 26 to 60 fps, GPU 14 to 40 ms | not measured |

## Games

The demo games show what the engine can do in a whole game: play, physics, effects and synthesized sound together. Like the samples, they compute everything they show and play.

| Game | Controls | Metal | OpenGL |
|---|---|---|---|
| <img src="games/saltmere/icon.svg" width="48" align="left"> **Saltmere** (`games/saltmere`, Saltmere.app, in progress: its newest version has not been run yet): a third-person island game. A skinned hiker with foot inverse kinematics and a physics character controller roams a 700 m procedural island to gather ten glass fishing floats and light the summit beacon before sunset. The island has a wind-wave sea with shore foam, a sun that moves from afternoon to dusk with stars after dark, and fire, smoke and ember particles. The coast is textured sand, turf and cracked, lichen-crusted rock, with grass tufts and beach pebbles, and the hiker wears ripstop cloth with folds. All its sound is computed: surf at the nearest shore, wind that rises with altitude, birds by day and crickets at dusk, footsteps on sand, grass, rock or water, glass clinks and adaptive music. It answers `game`, `game start` and `game demo on` or `off` | W, A, S and D move; shift runs; space jumps; return starts; the arrows turn and tilt the camera; P pauses. Dragging orbits the camera, and scrolling or pinching zooms | <img src="doc/screenshots/saltmere-metal.png" width="300"> | <img src="doc/screenshots/saltmere-opengl.png" width="300"> |
| <img src="games/dustline/icon.svg" width="48" align="left"> **Dustline** (`games/dustline`, Dustline.app, in progress: it runs, and some of its checks still fail): a gravel rally stage. Two laps through an old limestone quarry against a six-minute clock, in a four-wheel-drive hatchback on the ray-cast vehicle (suspension, tyre slip, six-speed gearbox). Straw bales, oil drums, pallets and post-and-rail fences are rigid bodies on breakable joints, and knocking them down scores. Dust, gravel spray, sparks and splinters are GPU particles. The engine, gearbox whine, gravel and impacts are synthesized | W throttles; S brakes and reverses; A and D steer; space is the handbrake; R recovers the car; C changes the camera; return starts; P pauses. Dragging orbits the camera, and scrolling zooms | *screenshot to come* | *screenshot to come* |
| <img src="games/farlight/icon.svg" width="48" align="left"> **Farlight** (`games/farlight`, Farlight.app, in progress: it runs, and some of its checks still fail): space combat. You defend a spinning ring station above an ocean planet from five waves of raider skiffs and missile-firing lancers. The raiders fly on the navigation steering; wrecks break into rigid bodies that bounce off the ring in zero gravity; explosions are GPU fire, smoke and sparks with a point light each. All sound is synthesized and placed in space. Shadows are raster, not ray traced | the arrows pitch and yaw; A and D roll; W and S set the throttle; space fires the cannon; X fires a missile; Z picks the next target; C changes the view; return starts; P pauses. Dragging orbits the camera, and scrolling zooms | *screenshot to come* | *screenshot to come* |
| <img src="games/tidewick/icon.svg" width="48" align="left"> **Tidewick** (`games/tidewick`, Tidewick.app, in progress: it runs, and some of its checks still fail): a lamplighter crosses a rain-soaked harbour town on a stormy night, over five nights: The Quay, The Slate Roofs, The Cannery, The Cliff Stair and The Lighthouse. He has a glide coat, a grapnel line and a revealing lantern. Gas lamps are checkpoints, oil vials score (every 100 gives an extra life), and shore crabs, leaping drain eels, iron diving-bell walkers and lampmoths stand in the way, until the Dredgemaw boss, whose stuck claw is stomped four times. All art, music and sound are computed in code; the only file is its icon. Its tests are `nvmen.game.tidewick.metal` and `.opengl` | the arrows or A and D move; space or Z jumps, and holding it in the air glides; shift runs; X or C throws the grapnel, up or W and down or S shorten and lengthen the line, and jumping lets go; P or escape pauses; return confirms; a gamepad stick also moves. In play a left click throws the grapnel toward the pointer or lets go; in the menus, hovering selects and clicking chooses | *screenshot to come* | *screenshot to come* |
| <img src="games/platformer/icon.svg" width="48" align="left"> **Sorrel** (`games/platformer`, Platformer.app, in progress: it runs, and some of its checks still fail): a red fox's four-level journey home through a dusk forest, a crystal cave, a mountain stream and a torch-lit ruin with a boar at the end, with a trail map, checkpoints, an ending and credits. Everything is painted and sounded in code | left and right or A and D move; shift or X runs; space, up, W or Z jumps; escape or P pauses; R restarts. The mouse clicks the buttons on the title, map, pause and credits screens | *screenshot to come* | *screenshot to come* |

Each new game under `games/` will be listed here with its controls and screenshots.

## Driving a program from the command line

Every program built with Open Nvmen listens on a local Unix socket named by its session, and the `nvmen` tool talks to it. A request is one line of text and the answer is one line of JSON. Every program answers `status`, `screenshot`, `pixel`, `resize`, `key` and `quit`. Scenes also answer `pause`, `resume`, `time`, `step`, `camera`, `sun` and `features`, canvases answer `pause`, `resume`, `time` and `step`, and the light-traced samples answer `light`.

```
build/unsigned/Ocean.app/Contents/MacOS/Ocean --session demo --graphics opengl &
build/unsigned/nvmen --session demo status
build/unsigned/nvmen --session demo pause
build/unsigned/nvmen --session demo screenshot ocean.png
build/unsigned/nvmen --session demo quit
```

Programs take `--session NAME`, `--graphics metal|opengl`, `--size WIDTHxHEIGHT`, `--resolution points|retina` and `--render-scale full|adaptive`. The commands, options and answers are described in [doc/control.md](doc/control.md).

## Layout

```
CMakeLists.txt      build definition (standalone or add_subdirectory)
CMakePresets.json   the configure, build and test presets
src/                the engine, one folder per module
samples/            small programs that show and test the engine
games/              the demo games, each with its own icon
tests/              unit, picture and program tests
doc/                design, guides and the screenshots
logos/              the engine's logo, on its own; its name in carved Roman capitals is a separate file
scripts/macos/      deploy.sh, which signs and packs the built apps (cmake targets nvmen_sign and nvmen_deploy)
submodules/nxmpeg   the multimedia framework that audio decodes with
```

## Documentation

| Document | Contents |
|---|---|
| [architecture.md](doc/architecture.md) | the design: modules, dependencies, rules, testing and build order |
| [core.md](doc/core.md) | memory, jobs, containers, names, numbers, logging, reflection, serialization, files and time |
| [scene.md](doc/scene.md) | entities, components, transforms, cameras, lights, prefabs, streaming and the scene format |
| [render.md](doc/render.md) | real-time shading, textures, lights, the light grid and shadows |
| [text.md](doc/text.md) | vector fonts: reading outlines, letters at any size, lines of text |
| [assets.md](doc/assets.md) | the glTF 2.0 reader and mesh preparation |
| [animation.md](doc/animation.md) | clips, poses, blending, state machines, inverse kinematics and skinning |
| [physics.md](doc/physics.md) | rigid bodies, collision, joints, queries, triggers, the character, ragdolls and vehicles |
| [navigation.md](doc/navigation.md) | steering, navigation meshes, path queries, crowds, grid search and decision making |
| [light.md](doc/light.md) | ray tracing, path tracing, the denoiser and the palace and pharaoh samples |
| [effects.md](doc/effects.md) | natural phenomena computed from recipes, lettering, trees and particle systems |
| [audio.md](doc/audio.md) | the mixer, sounds, music, spatial and binaural sound, reverb and the score of Resonance |
| [control.md](doc/control.md) | sessions, the control socket, every command, recording and the `nvmen` tool |

## License

MIT. See [LICENSE](LICENSE).
