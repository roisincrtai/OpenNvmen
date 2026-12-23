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

let show = LightShow(.pharaoh)
let host = Host(title: "Pharaoh", stage: .custom(Showing(show)))
host.handle("light") { answer(show.light($0)) }
host.handle("pause") { _ in answer(show.pause()) }
host.handle("resume") { _ in answer(show.resume()) }
host.handle("time") { answer(show.setTime($0)) }
let sound = Soundtrack()
sound.endless("desert", volume: 0.28) { numen.audio.wind(sound.rate, 14, 0.35, $0) }
sound.endless("lamps", volume: 0.22) { numen.audio.crackle(sound.rate, 10, $0) }
sound.endless("pools", volume: 0.1) { numen.audio.lapping(sound.rate, 10, $0) }
sound.music(sound.mood(.Desert, root: 52, minor: true, tempo: 76, bars: 16, energy: 0.35, seed: 5), volume: 0.18)
let ticks = Timer.scheduledTimer(withTimeInterval: 0.05, repeats: true) { _ in sound.update() }
sound.attach(to: host)
host.run()
