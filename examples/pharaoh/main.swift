import Foundation
import Metal
import NumenHost
import NumenLight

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
host.run()
