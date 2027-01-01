# Text

The module `src/text` draws text from vector fonts. It depends on nothing but the C++ standard library, so a program can also use it without the rest of the engine.

## Fonts

`Font::read` takes the bytes of a font file and gives a `Font`, or says what is wrong with the file. It reads:

- TrueType outlines (`glyf`), with composed glyphs;
- OpenType outlines (`CFF `), plain or with one dictionary per group of glyphs, including all curve, flex and hint operators and both kinds of routines;
- font collections, by the number of the face; `Font::faces` counts them;
- Unicode maps of formats 4 and 12, advances, line sizes and the family name.

A damaged file never reads outside its bytes: what is missing counts as zero, and depth, points and steps have limits.

## Outlines

`Font::outline` gives an `Outline`: moves, lines, quadratic and cubic curves in font units. `cover` fills an outline into a `Coverage`, a small picture of how much of every pixel lies inside. Coverage is the exact area of the shape, not a count of samples, so thin strokes keep their weight. The `Frame` sets the size across and down separately and can place the outline between pixels.

## Lettering

A `Lettering` is a font at one size. It measures letters, places them in a line and hands out `Letter` objects. A letter keeps its outline; `Letter::at(across, down)` draws it for the magnification of the picture that it goes into, and keeps the last few sizes. A program therefore lays out text once, in its own units, and the letters are drawn again from their curves whenever the window changes size.

```cpp
std::string error;
auto font = nvmen::text::Font::read(bytes, error);
nvmen::text::Lettering lettering(std::make_shared<const nvmen::text::Font>(std::move(*font)), 24);
for (const auto &placed : lettering.line(U"Sea of stars").letters) {
    const auto picture = placed.letter->at(2, 2);
}
```

`Lettering::draw` puts a whole line into one picture. Right-to-left scripts, joined letters and kerning are not handled yet.
