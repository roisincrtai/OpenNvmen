import NumenHost

let picture = Picture(
    clear: Colour(18, 23, 41),
    triangles: [
        Triangle([-0.6, -0.5], [0.6, -0.5], [0.0, 0.6], colour: Colour(99, 102, 241)),
        Triangle([-0.6, -0.5], [-0.45, -0.5], [-0.525, -0.35], colour: Colour(34, 211, 238)),
    ])

Host(title: "Hello - Open Numen", picture: picture).run()
