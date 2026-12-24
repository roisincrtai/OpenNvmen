import Foundation
import NumenHost
import NumenRender
import PlatformerPixels

final class ThemeSet {
    let theme: Slot
    let scenery: Slot
    var holds: Theme?

    init(theme: Slot, scenery: Slot, holds: Theme?) {
        self.theme = theme
        self.scenery = scenery
        self.holds = holds
    }
}

final class AtlasBox {
    var atlas: Atlas
    init(_ atlas: Atlas) { self.atlas = atlas }
}

func normalsOf(_ atlas: inout Atlas, _ relief: [Int32: Float], detail: Float) {
    var lifts = [Float](repeating: 1, count: Int(atlas.frames()))
    for (k, value) in relief where k >= 0 && Int(k) < lifts.count { lifts[Int(k)] = value }
    lifts.withUnsafeBufferPointer { platformer.normals(&atlas, $0.baseAddress, Int32($0.count), detail) }
}

final class Delivery {
    var atlases: [(Int, AtlasBox)] = []
    var finished = false
}

final class Library {
    let canvas: Canvas
    let sets: [ThemeSet]
    var job: (theme: Theme, set: Int, started: Date)?
    let mail = Locked(Delivery())
    var longestStep: Double = 0

    init(_ canvas: Canvas, current: ThemeSet, spare: ThemeSet) {
        self.canvas = canvas
        sets = [current, spare]
    }

    func set(for theme: Theme) -> ThemeSet? { sets.first { $0.holds == theme } }

    func ready(_ theme: Theme) -> Bool { set(for: theme) != nil }

    func start(_ theme: Theme, keeping: Theme) {
        let target = sets.firstIndex { $0.holds != keeping } ?? 1
        let set = sets[target]
        set.holds = nil
        job = (theme, target, Date())
        mail.set { $0 = Delivery() }
        let mail = self.mail
        let slots = [set.theme.colour, set.theme.normals, set.scenery.colour, set.scenery.normals]
        DispatchQueue.global(qos: .userInitiated).async {
            var a = paintThemeArt(theme)
            let colour = AtlasBox(a.sheet.atlas)
            a.sheet.atlas.dropImage()
            let normal = AtlasBox(colour.atlas)
            normalsOf(&normal.atlas, a.sheet.relief, detail: 3)
            mail.set { $0.atlases.append((slots[0], colour)); $0.atlases.append((slots[1], normal)) }
            var s = paintScenery(theme)
            let far = AtlasBox(s.sheet.atlas)
            s.sheet.atlas.dropImage()
            let farNormal = AtlasBox(far.atlas)
            normalsOf(&farNormal.atlas, s.sheet.relief, detail: 2)
            mail.set { $0.atlases.append((slots[2], far)); $0.atlases.append((slots[3], farNormal)); $0.finished = true }
        }
    }

    func poll(current: Theme, next: Theme?) {
        if let job {
            let began = Date()
            var item: (Int, AtlasBox)?
            var finished = false
            mail.set { box in
                if !box.atlases.isEmpty { item = box.atlases.removeFirst() }
                finished = box.finished && box.atlases.isEmpty
            }
            if let item {
                canvas.textures[item.0].replace(item.1.atlas)
                item.1.atlas.dropImage()
            }
            longestStep = max(longestStep, Date().timeIntervalSince(began))
            if finished {
                sets[job.set].holds = job.theme
                note(String(format: "platformer: painted the %@ in the background in %.2f s", String(describing: job.theme), Date().timeIntervalSince(job.started)))
                self.job = nil
            }
            return
        }
        if !ready(current) {
            start(current, keeping: current)
        } else if let next, next != current, !ready(next) {
            start(next, keeping: current)
        }
    }
}
