import Foundation
import NumenAudio
import NumenHost
import NumenSound

let picture = Picture(
    clear: Colour(18, 23, 41),
    triangles: [
        Triangle([-0.6, -0.5], [0.6, -0.5], [0.0, 0.6], colour: Colour(99, 102, 241)),
        Triangle([-0.6, -0.5], [-0.45, -0.5], [-0.525, -0.35], colour: Colour(34, 211, 238)),
    ])

let sound = Soundtrack()
let theme = numen.audio.compose(sound.mood(.Calm, root: 60, minor: false, tempo: 72, bars: 16, energy: 0.3, seed: 2))
sound.bed("music", numen.audio.render(theme, sound.rate), volume: 0.3, fade: 3, bus: "music")
sound.variants("chime", count: 4, voices: 2) { numen.audio.chime(sound.rate, 660, $0) }
sound.call("chime", volume: 0.5, pitch: 0.98...1.02)
let ticks = Timer.scheduledTimer(withTimeInterval: 0.05, repeats: true) { _ in sound.update() }

let host = Host(title: "Hello - Open Numen", picture: picture)
sound.attach(to: host)
host.run()
