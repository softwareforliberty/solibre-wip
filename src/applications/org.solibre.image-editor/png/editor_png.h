/* The PNG codec of Image Editor (image-editor R36 to R38): the only code that
 * names libpng (ADR 0018). libpng reports errors by longjmp, which mustn't
 * cross C++ frames, so the setjmp and every libpng call are here, in C; the
 * callbacks into the caller (rows, memory) return normally and are never on
 * the stack when libpng jumps. */
#ifndef SOLIBRE_IMAGE_EDITOR_PNG_EDITOR_PNG_H_
#define SOLIBRE_IMAGE_EDITOR_PNG_EDITOR_PNG_H_

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* How a call ended. */
enum editor_png_status {
  EDITOR_PNG_OK = 0,
  EDITOR_PNG_NOT_PNG,
  EDITOR_PNG_TOO_LARGE,
  EDITOR_PNG_DAMAGED,
  EDITOR_PNG_NO_MEMORY,
};

/* Where the codec's memory comes from, libpng's too, so tests fail it:
 * `allocate` returns null when none is left. */
struct editor_png_memory {
  void *context;
  void *(*allocate)(void *context, size_t bytes);
  void (*release)(void *context, void *block);
};

/* What decoding gives its pixels to, as 8-bit RGBA rows of `width` pixels. */
struct editor_png_sink {
  void *context;
  /* The image's size, once its header is within the limit and before any
   * pixel; non-zero when the caller has no memory for it. */
  int (*size)(void *context, uint32_t width, uint32_t height);
  /* Fills `row` with the pixels of row `y` as they stand. */
  void (*row_get)(void *context, uint32_t y, uint8_t *row);
  /* Takes the pixels of row `y`. Interlaced files call both for each row of
   * each pass. */
  void (*row_put)(void *context, uint32_t y, const uint8_t *row);
};

/* Decodes the PNG file in `bytes`. A header with a side over `max_side`
 * gives TOO_LARGE with no pixel decoded or allocated. */
enum editor_png_status editor_png_decode(const uint8_t *bytes, size_t size,
                                         uint32_t max_side,
                                         const struct editor_png_memory *memory,
                                         const struct editor_png_sink *sink);

/* Encodes an image of 8-bit RGBA rows, `row_get` filling row `y`, as a PNG
 * holding IHDR, IDAT and IEND alone. On OK, `*out` is the file, `*out_size`
 * its size, and the caller gives `*out` back to `memory->release`. */
enum editor_png_status editor_png_encode(
    uint32_t width, uint32_t height, void *context,
    void (*row_get)(void *context, uint32_t y, uint8_t *row),
    const struct editor_png_memory *memory, uint8_t **out, size_t *out_size);

#ifdef __cplusplus
}
#endif

#endif /* SOLIBRE_IMAGE_EDITOR_PNG_EDITOR_PNG_H_ */
