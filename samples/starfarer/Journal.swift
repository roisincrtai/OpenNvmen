import Foundation

enum Stamp {
    case day(Double)
    case year(Double)
    case light(Double)
    case words(String)

    var text: String {
        switch self {
        case .day(let d): return "DAY \(Stamp.grouped(d.rounded()))"
        case .year(let y): return "YEAR \(Stamp.grouped(y.rounded(.down)))"
        case .light(let l): return l >= 1e6 ? "LIGHT-YEAR \(Stamp.short(l / 1e6)) MILLION" : "LIGHT-YEAR \(l < 100 ? Stamp.short(l) : Stamp.grouped(l))"
        case .words(let w): return w
        }
    }

    static func grouped(_ x: Double) -> String {
        var digits = String(Int(x)), out = ""
        while digits.count > 3 {
            out = "," + digits.suffix(3) + out
            digits = String(digits.dropLast(3))
        }
        return digits + out
    }

    static func short(_ x: Double) -> String { x == x.rounded() ? String(Int(x)) : String(format: "%.1f", x) }

    func toward(_ next: Stamp, _ u: Double) -> Stamp {
        switch (self, next) {
        case (.day(let a), .day(let b)): return .day(a + (b - a) * u)
        case (.year(let a), .year(let b)): return .year(a + (b - a) * u)
        default: return self
        }
    }
}

struct Page {
    var stamp: Stamp
    var arrival: String
    var middle: String
}

let pages: [String: Page] = [
    "EARTH": Page(stamp: .day(0), arrival: "Earth, home of Homo sapiens", middle: "Eight billion lights go quiet behind us"),
    "VENUS": Page(stamp: .day(94), arrival: "Reaching Venus", middle: "Lightning in clouds of acid, fifty kilometres deep"),
    "MERCURY": Page(stamp: .day(151), arrival: "Reaching Mercury", middle: "One day here outlasts two of its years"),
    "THE SUN": Page(stamp: .day(189), arrival: "Skimming the Sun", middle: "Hull at 1,370 degrees. Gravity throws us outward"),
    "MARS": Page(stamp: .day(402), arrival: "Reaching Mars", middle: "Dust storms over dry rivers"),
    "THE ASTEROID BELT": Page(stamp: .day(611), arrival: "Entering the asteroid belt", middle: "Ice, iron, salt, and blue and violet organics"),
    "CERES": Page(stamp: .day(668), arrival: "Reaching Ceres", middle: "Bright salt from a buried sea"),
    "JUPITER": Page(stamp: .day(1094), arrival: "Reaching Jupiter", middle: "Heavier than all the other planets together"),
    "IO": Page(stamp: .day(1102), arrival: "Reaching Io", middle: "Four hundred volcanoes, never silent"),
    "EUROPA": Page(stamp: .day(1109), arrival: "Reaching Europa", middle: "Under the ice, an ocean older than fish"),
    "SATURN": Page(stamp: .day(1988), arrival: "Reaching Saturn", middle: "It would float on water"),
    "THE RINGS OF SATURN": Page(stamp: .day(1991), arrival: "Crossing the rings", middle: "Ten metres thick, wider than twenty Earths"),
    "TITAN": Page(stamp: .day(2003), arrival: "Reaching Titan", middle: "Rain of methane, rivers of methane"),
    "ENCELADUS": Page(stamp: .day(2011), arrival: "Reaching Enceladus", middle: "Flying through a fountain of ice"),
    "URANUS": Page(stamp: .year(9), arrival: "Reaching Uranus", middle: "A world that rolls along its orbit"),
    "NEPTUNE": Page(stamp: .year(14), arrival: "Reaching Neptune, the last planet", middle: "Winds faster than sound"),
    "TRITON": Page(stamp: .year(14.2), arrival: "Reaching Triton", middle: "A captured moon, circling backwards"),
    "PLUTO": Page(stamp: .year(18), arrival: "Reaching Pluto", middle: "The Sun is only a star now"),
    "THE KUIPER BELT": Page(stamp: .year(21), arrival: "Entering the Kuiper Belt", middle: "Frozen leftovers of the birth of the planets"),
    "THE OORT CLOUD": Page(stamp: .light(0.8), arrival: "Entering the Oort Cloud", middle: "The Sun's last hold on us lets go"),
    "INTERSTELLAR SPACE": Page(stamp: .light(2.1), arrival: "Between the stars", middle: "No one has ever been this alone"),
    "ALPHA CENTAURI": Page(stamp: .light(4.4), arrival: "Reaching Alpha Centauri", middle: "Two suns rise together"),
    "PROXIMA CENTAURI": Page(stamp: .light(4.2), arrival: "Reaching Proxima Centauri", middle: "It will burn for four trillion years"),
    "PROXIMA B": Page(stamp: .light(4.2), arrival: "Reaching Proxima b", middle: "The nearest other world"),
    "BARNARD'S STAR": Page(stamp: .light(6), arrival: "Reaching Barnard's Star", middle: "The fastest star in our sky"),
    "SIRIUS": Page(stamp: .light(8.6), arrival: "Reaching Sirius", middle: "Its small companion is a star already dead"),
    "EPSILON ERIDANI": Page(stamp: .light(10.5), arrival: "Reaching Epsilon Eridani", middle: "Like home, when home was young"),
    "THE BELT OF VEGA": Page(stamp: .light(25), arrival: "Entering the belt of Vega", middle: "Worlds are being made here"),
    "ARCTURUS": Page(stamp: .light(37), arrival: "Reaching Arcturus", middle: "An old sun, swollen and gold"),
    "ALDEBARAN": Page(stamp: .light(65), arrival: "Reaching Aldebaran", middle: "Forty-four times as wide as the Sun"),
    "THE PLEIADES": Page(stamp: .light(440), arrival: "Reaching the Pleiades", middle: "Seven sisters, a thousand brothers"),
    "POLARIS": Page(stamp: .light(430), arrival: "Reaching Polaris", middle: "It led every sailor home"),
    "RIGEL": Page(stamp: .light(860), arrival: "Reaching Rigel", middle: "A hundred thousand times brighter than the Sun"),
    "BETELGEUSE": Page(stamp: .light(550), arrival: "Reaching Betelgeuse", middle: "It may already be gone"),
    "ANTARES": Page(stamp: .light(550), arrival: "Reaching Antares", middle: "Mars would orbit inside it"),
    "THE ORION NEBULA": Page(stamp: .light(1340), arrival: "Entering the Orion Nebula", middle: "Newborn stars light their own cradle"),
    "THE HORSEHEAD NEBULA": Page(stamp: .light(1375), arrival: "Passing the Horsehead", middle: "Dust, holding back the light"),
    "THE FLAME NEBULA": Page(stamp: .light(1350), arrival: "Entering the Flame Nebula", middle: "Fire that burns without heat"),
    "THE ROSETTE NEBULA": Page(stamp: .light(5200), arrival: "Entering the Rosette", middle: "A rose one hundred light-years wide"),
    "THE HEART NEBULA": Page(stamp: .light(7500), arrival: "Entering the Heart Nebula", middle: "Someone should have been here to see it"),
    "THE NORTH AMERICA NEBULA": Page(stamp: .light(2590), arrival: "Passing the North America Nebula", middle: "A coast with no sea"),
    "THE VEIL NEBULA": Page(stamp: .light(2400), arrival: "Passing the Veil", middle: "All that a great star left"),
    "THE CRAB NEBULA": Page(stamp: .light(6500), arrival: "Reaching the Crab Nebula", middle: "In 1054 it shone by day"),
    "THE VELA PULSAR": Page(stamp: .light(960), arrival: "Reaching the Vela Pulsar", middle: "A city-sized star, turning eleven times a second"),
    "THE EAGLE NEBULA": Page(stamp: .light(7000), arrival: "Entering the Eagle Nebula", middle: "The Pillars of Creation"),
    "THE OMEGA NEBULA": Page(stamp: .light(5500), arrival: "Entering the Omega Nebula", middle: "Eight hundred suns, still hidden"),
    "THE LAGOON NEBULA": Page(stamp: .light(4100), arrival: "Entering the Lagoon", middle: "Tides of light"),
    "THE TRIFID NEBULA": Page(stamp: .light(5200), arrival: "Entering the Trifid", middle: "Red, blue and dark in one flower"),
    "THE CARINA NEBULA": Page(stamp: .light(8500), arrival: "Entering the Carina Nebula", middle: "Mountains of gas, seven light-years high"),
    "THE HELIX NEBULA": Page(stamp: .light(655), arrival: "Reaching the Helix", middle: "This is how our Sun will end"),
    "THE RING NEBULA": Page(stamp: .light(2300), arrival: "Reaching the Ring Nebula", middle: "One last breath, held for centuries"),
    "THE CAT'S EYE NEBULA": Page(stamp: .light(3300), arrival: "Reaching the Cat's Eye", middle: "Eleven shells, one for every farewell"),
    "TRAPPIST-1": Page(stamp: .light(40.7), arrival: "Reaching TRAPPIST-1", middle: "Seven Earths around one ember"),
    "KEPLER-16": Page(stamp: .light(245), arrival: "Reaching Kepler-16", middle: "Every evening has two sunsets"),
    "55 CANCRI E": Page(stamp: .light(41), arrival: "Reaching 55 Cancri e", middle: "A year of eighteen hours, over seas of lava"),
    "HD 189733 B": Page(stamp: .light(64.5), arrival: "Reaching HD 189733 b", middle: "Glass rain, falling sideways"),
    "HERCULES CLUSTER": Page(stamp: .light(22000), arrival: "Entering the Hercules Cluster", middle: "Humans once sent a message here"),
    "OMEGA CENTAURI": Page(stamp: .light(17000), arrival: "Entering Omega Centauri", middle: "Ten million suns, and no night"),
    "CYGNUS X-1": Page(stamp: .light(7000), arrival: "Reaching Cygnus X-1", middle: "It is eating its companion"),
    "THE HEART OF THE MILKY WAY": Page(stamp: .light(26000), arrival: "Entering the heart of the Milky Way", middle: "Everything we have known circles this"),
    "SAGITTARIUS A*": Page(stamp: .light(26700), arrival: "Reaching Sagittarius A*", middle: "One minute here is a lifetime at home"),
    "THE MILKY WAY": Page(stamp: .light(100000), arrival: "Leaving the Milky Way", middle: "Every human who ever lived is in this picture"),
    "THE TARANTULA NEBULA": Page(stamp: .light(160000), arrival: "Entering the Tarantula Nebula", middle: "If it were near, it would cast shadows on Earth"),
    "THE ANDROMEDA GALAXY": Page(stamp: .light(2.5e6), arrival: "Reaching Andromeda", middle: "This light left when the first tools were made"),
    "THE TRIANGULUM GALAXY": Page(stamp: .light(2.7e6), arrival: "Reaching Triangulum", middle: "Forty billion suns, and it is a small one"),
    "THE WHIRLPOOL GALAXY": Page(stamp: .light(31e6), arrival: "Reaching the Whirlpool", middle: "Two galaxies, holding hands"),
    "THE PINWHEEL GALAXY": Page(stamp: .light(21e6), arrival: "Reaching the Pinwheel", middle: "A trillion suns, turning once in an age"),
    "THE SOMBRERO GALAXY": Page(stamp: .light(31e6), arrival: "Reaching the Sombrero", middle: "A ring of dust around a billion-sun hole"),
    "CENTAURUS A": Page(stamp: .light(12e6), arrival: "Reaching Centaurus A", middle: "One galaxy, swallowing another"),
    "THE ANTENNAE": Page(stamp: .light(65e6), arrival: "Reaching the Antennae", middle: "One day ours will look like this"),
    "M87*": Page(stamp: .light(54e6), arrival: "Reaching M87*", middle: "The first black hole humans ever photographed"),
    "A NEW WORLD": Page(stamp: .words("DAY 0"), arrival: "A world with no name", middle: "Air. Water. Morning"),
    "HOMEWARD": Page(stamp: .words("DAY 1"), arrival: "Homo sapiens, home again", middle: "Remember the first one"),
]

struct Entry {
    var from: Double
    var to: Double
    var text: String
}

func spoken(_ name: String) -> String {
    let small: Set<String> = ["of", "the", "a"], kept: Set<String> = ["TRAPPIST-1", "HD", "M87*", "X-1", "A*"]
    let words = name.split(separator: " ").enumerated().map { k, word -> String in
        let text = String(word)
        if kept.contains(text) && !(text == "A*" && k == 0) { return text }
        let low = text.lowercased()
        if small.contains(low) { return low }
        return low.count == 1 ? low : low.split(separator: "-").map { $0.prefix(1).uppercased() + $0.dropFirst() }.joined(separator: "-")
    }
    return words.joined(separator: " ")
}

let journal: [Entry] = places.indices.flatMap { k -> [Entry] in
    guard let page = pages[places[k].name] else { preconditionFailure("no page for \(places[k].name)") }
    let long = voyage.bar * voyage.sectionBars * 2, begins = Double(k) * long, next = k + 1 < places.count ? pages[places[k + 1].name] : nil
    func line(_ u: Double, _ words: String) -> String { "\((next.map { page.stamp.toward($0.stamp, u) } ?? page.stamp).text)   \(words)" }
    let burns = Voyage.turns.map { begins + Double($0) * long }, coast = Voyage.coast
    var out = [
        Entry(from: begins + (k == 0 ? 5 : 1.3), to: burns[0] - coast - 0.9, text: line(0, page.arrival)),
        Entry(from: burns[0] - coast, to: burns[0] - 0.25, text: line(0.2, "Engines off. Switching trajectory")),
        Entry(from: burns[0], to: burns[0] + 4.6, text: line(0.2, "Ion thrusters ignited")),
        Entry(from: burns[0] + 7, to: burns[1] - coast + 1.4, text: line(0.4, page.middle)),
    ]
    if k + 1 < places.count {
        out += [
            Entry(from: burns[2] - coast, to: burns[2] - 0.25, text: line(0.74, "Engines off. New heading: \(spoken(places[k + 1].name))")),
            Entry(from: burns[2], to: burns[2] + 4.6, text: line(0.74, "Ion thrusters ignited")),
        ]
    }
    return out
}
