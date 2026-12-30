# Flat KeyGlyph shapes at 64 px

**Desktop experiment.** This is a local rectangle format. The three-colour budget and square cell are assumptions for judging artwork. PS5 icon geometry, available layers and animation support are unknown. See [the reuse review](../../docs/PROMPT-REUSE.md).

## Run

From the repository root with Python 3.10 or later, standard library only.

```sh
python3 -B tools/glyph_shapes/test_shapes.py
nice python3 -B tools/glyph_shapes/convert.py
```

Open `build/glyph_shapes/index.html` at 100% zoom. **Source** shows the sampled original SVG. **Flat** is decoded from the rectangles. **8× diff** exaggerates colour changes. The first table puts wide keys, small mouse features and holds together. The complete table follows in descending order of mean error. Click an asset name for its data.

All output goes under `build/`. A run replaces generated files of the same name. The program reads [the manifest](../../assets/KeyGlyph/manifest.json), both SVG states and their hold paths. It leaves the original pack alone. The tests use invented artwork and an isolated directory under `build/`.

## Format 1

One JSON file per asset, named by manifest ID. A synthetic example of one state follows.

```json
{
  "version": 1,
  "grid": 256,
  "states": {
    "idle": [
      {"color": "#112233", "rects": [[24, 48, 208, 160]]}
    ]
  }
}
```

- A square `grid` covers 64 × 64 display pixels. The origin is at top left, x increases right and y down. Each rectangle is `[x, y, width, height]` in integer grid units, excluding the right and bottom edges. Uncovered space is transparent.
- Each state has one to three layers of solid sRGB `#rrggbb`. Rectangles cannot overlap, even between colours. A renderer can fill them in any order. Downsample the entire cell together to avoid seams. Edge smoothing can introduce blended display pixels.
- The converter emits `idle` and `pressed`, plus `half` and `complete`. The latter combine the pressed face with the manifest ring at 50% in pink or 100% in ivory, following [the browser preview](../../ui/web/preview.js). These are still images. A live indicator would also need timing and drawing logic.
- The full face or padded ring viewBox is centred and fitted without stretching. The ring shares the face's coordinates. The bounds include its padding, so the face becomes smaller in a held state.

## Measurement

`svg.py` implements just the local pack's SVG features. These include rounded rectangles, nested translation, scaling and rotation, straight edges and quadratic outlines, clockwise quarter circles, round strokes, nonzero fills and a vertical two-stop gradient. Curves are approximated with short segments. This is for the trusted pack. Unsupported features such as CSS, bitmap images, opacity and general arc commands require a different reader.

`convert.py` samples at 4 × 4 points per display pixel. It groups opaque sample colours into at most three clusters by squared RGB distance, with frequency-weighted means. It combines matching horizontal runs into rectangles and decodes them again. Both images use the same box filter. A difference in sampled alpha stops the conversion.

Each row in `report.json` records the asset, state, number of colours and rectangles, fitted viewBox size (`fit_px`), and the following values at 64 px.

- `mae` is the mean absolute RGB channel error on a 0–255 scale, weighted by pixel alpha. A transparent margin cannot lower this score.
- `peak` is the largest absolute channel error among pixels with coverage.
- `over8` counts covered pixels where at least one channel changed by more than eight levels.

This isolates flattening loss. Both images share the SVG sampler, so a low score cannot rule out a parsing error or establish legibility.

## Verified host results

Lana ran the converter on 2026-12-24 against the workbench's KeyGlyph 0.4 pack with its keypad extension. All 92 assets produced all four states (368 comparisons). The maximum mean error was 3.980 on idle Minus, the maximum channel error was 12, and all pressed previews matched their sampled sources. The largest state used 1,076 rectangles (wheel down, completed).

| Detail checked | Verified at 64 px | Remaining judgement |
|---|---|---|
| Space | 64 × 34.1 px idle. Held face about 55.7 × 29.7 px inside a 64 × 38 px padded box. | Check the bar and end strokes against the intended background. |
| Keypad 8 | Half hold fits in 64 × 46 px including the ring. | The small NUM label needs to stay distinguishable from the number row. |
| Mouse | Side numerals, wheel direction and middle-button separation remain visible in the selected previews. | The small numerals and gaps are sensitive to further scaling. |
| Hold | The halfway arc starts at the top and the complete outline turns ivory. | A static picture cannot establish the quality of animation or device transitions. |

As an independent cross-check Lana also rendered all 368 source states in headless Firefox in 64 × 64 SVG viewports and compared the decoded PNGs on `#191720`. The largest whole-cell mean RGB difference was 4.604/255 (idle O). This separate browser check includes antialiasing and uses a background, so its score has a different denominator from `report.json`. Firefox is optional and is never called by the converter.
