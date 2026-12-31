# 46. A large image is pieces in a two-way view

An app such as Image Editor must show a picture of up to 4,096 × 4,096
pixels, zoomed up to 800%, and send only what a brush stroke changed. An
`Image` holds at most 2,048 pixels a side, and setting its pixels sends all
of them. So the app cuts the picture into **image pieces**, one `Image`
each, places them edge to edge in a `Box`, and puts that in a `ScrollView`
that scrolls both ways (canvas-slider R20 to R26). It zooms by resizing the
pieces: the scene worker's renderer scales each from its own pixels, nearest
pixel, with no smoothing.

The scroll offset stays the worker's, as every scroll place is (ADR 0039),
and the app is never told it. An app that zooms asks the view to keep its
center (`SetKeepsCenter`), and the worker works out the new offset in the
frame that first shows the new size. The toolkit gains no canvas widget: a
pointer area, image pieces and the view are the parts an app builds one from.

## Considered options

- **One large surface:** every stroke would send up to 64 MiB, and the
  limit of 2,048 pixels a side would have to go.
- **The app draws the shown part at the view's size, with its own scroll
  bars:** scrolling would wait for the app, and stop while it hangs, which
  the worker's scrolling exists to prevent.
- **The app scales the pixels and sends them at each zoom:** 800% of a
  4,096-pixel picture is 4 GiB.
- **The app is told the offset and sets the new one:** the app's answer
  comes a frame or more late, so the picture would jump at each zoom, and a
  glide would race the app.
- **A canvas widget in the toolkit:** only one app needs one, and its tools,
  layers and undo are that app's. ADR 0032 also asks for composition first.

## Consequences

- A length in the scene goes up to 32,768 units, where it was 8,192: 4,096
  pixels at 800%. A window's own size is limited as before.
- A `set-surface` without pixels keeps those the worker holds, so a zoom
  sends sizes and no pixels.
- A picture's pieces count toward its window's 4,096 nodes: 256 for
  4,096 × 4,096 in pieces of 256.
- The renderer's nearest-pixel scaling, until now an implementation detail,
  is a promise that a test holds. Smooth scaling would need a setting of its
  own.
- An app that wants a position in the picture uses a pointer area's place,
  which is measured from the content and so already counts the scrolling.
