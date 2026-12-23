import Foundation
import Metal
import NumenAudio
import NumenHost
import NumenLight
import NumenSound

final class Showing: Drawing {
    let show: LightShow
    init(_ show: LightShow) { self.show = show }
    var name: String { show.name }
    func advance(by seconds: Double) { show.advance(by: seconds) }
    func draw(into texture: MTLTexture, commands: MTLCommandBuffer) { show.draw(into: texture, commands: commands) }
    func drawOpenGL(width: Int, height: Int) { show.drawOpenGL(width: width, height: height) }
}

func answer(_ reply: LightReply) -> String {
    switch reply {
    case .done(let fields): return success(fields)
    case .refused(let message): return failure(message)
    }
}

let show = LightShow(.palace)
let host = Host(title: "Palace", stage: .custom(Showing(show)))
host.handle("light") { answer(show.light($0)) }
host.handle("pause") { _ in answer(show.pause()) }
host.handle("resume") { _ in answer(show.resume()) }
host.handle("time") { answer(show.setTime($0)) }
let sound = Soundtrack()
sound.endless("water", volume: 0.18) { numen.audio.lapping(sound.rate, 10, $0) }
sound.endless("garden", volume: 0.22) { numen.audio.birds(sound.rate, 20, $0) }
sound.endless("braziers", volume: 0.3) { numen.audio.crackle(sound.rate, 10, $0) }
sound.endless("breeze", volume: 0.12) { numen.audio.wind(sound.rate, 12, 0.15, $0) }
sound.music(sound.mood(.Calm, root: 55, minor: false, tempo: 66, bars: 16, energy: 0.25, seed: 7), volume: 0.16)
let ticks = Timer.scheduledTimer(withTimeInterval: 0.05, repeats: true) { _ in sound.update() }
sound.attach(to: host)
host.run()
