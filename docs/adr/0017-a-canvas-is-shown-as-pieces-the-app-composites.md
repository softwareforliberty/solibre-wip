# 17. A canvas is shown as pieces the app composites, and nodes reach 32,768 units

A canvas is up to 4,096 pixels a side and shown at up to 800%, which is
32,768 units, while a `surface` holds at most 2,048 pixels a side and every
node's place and size were at most 8,192 units (image-editor Constraints).
So Image Editor shows a canvas as a grid of pieces, `surface` nodes of at
most 256 × 256 pixels, each sized at the zoom and scaled nearest-neighbor
by the renderer, inside one box as large as the zoomed canvas, and the
`app` interface's version 6 lets a node's `x`, `y`, `width`, `height` and
their minimums and maximums reach 32,768 units. The app composites each
piece over the checkerboard itself and sends it opaque: every pixel lies
inside one 8-unit square at each zoom, since 8 is a whole number of pixels
at 100% to 800%, so the result is exact. A stroke resends only the pieces
it touched.

## Considered options

- **One surface for the canvas:** past 2,048 pixels it can't be sent, and
  each stroke would reseal the whole canvas, 64 MiB at 4,096², far past
  image-editor Q3's 8 ms.
- **The app draws only the shown part, with its own scroll bars:** the
  scroll view of image-editor R20 and R6 would be the app's, not the
  worker's, so scrolling would stop while the app hangs, against gui.md.
- **Capping the zoom so the canvas stays within 8,192 units:** drops 400%
  and 800% for large canvases, which the spec doesn't allow.
- **A checkerboard node under straight-alpha pieces:** a surface scales, it
  doesn't repeat, so the checkerboard would need a node per square.

## Consequences

- A zoom change recomposites and resends every piece.
- Any app may now lay out nodes up to 32,768 units; windows keep their own
  8,192 device-pixel limit.
