/* The PNG codec of Image Editor: see editor_png.h. */
#include "png/editor_png.h"

#include <png.h>
#include <string.h>

#define SIGNATURE_BYTES 8
#define IHDR_END 24
#define BYTES_PER_PIXEL 4
#define ALPHA_OPAQUE 0xff
/* libpng's own largest side: only the caller's limit makes TOO_LARGE. */
#define LIBPNG_MAX_SIDE 0x7fffffffUL

struct codec {
  const struct editor_png_memory *memory;
  int out_of_memory;
  /* The row being read, which decoding frees whether it ends or fails. */
  uint8_t *row;
};

struct reader {
  const uint8_t *bytes;
  size_t size;
  size_t position;
};

struct writer {
  const struct editor_png_memory *memory;
  uint8_t *data;
  size_t size;
  size_t capacity;
  int out_of_memory;
};

static void *codec_allocate(png_structp png, png_alloc_size_t bytes)
{
  struct codec *codec = (struct codec *)png_get_mem_ptr(png);
  void *block = codec->memory->allocate(codec->memory->context, bytes);

  if (block == NULL)
    codec->out_of_memory = 1;
  return block;
}

static void codec_release(png_structp png, void *block)
{
  struct codec *codec = (struct codec *)png_get_mem_ptr(png);

  codec->memory->release(codec->memory->context, block);
}

static void codec_error(png_structp png, const char *message)
{
  (void)message;
  png_longjmp(png, 1);
}

static void codec_warning(png_structp png, const char *message)
{
  (void)png;
  (void)message;
}

static void read_bytes(png_structp png, png_bytep out, size_t count)
{
  struct reader *reader = (struct reader *)png_get_io_ptr(png);

  if (count > reader->size - reader->position)
    png_error(png, "unexpected end of file");
  memcpy(out, reader->bytes + reader->position, count);
  reader->position += count;
}

static uint32_t big_endian(const uint8_t *bytes)
{
  return ((uint32_t)bytes[0] << 24) | ((uint32_t)bytes[1] << 16) |
         ((uint32_t)bytes[2] << 8) | (uint32_t)bytes[3];
}

/* Whether the header, read by hand, gives a side over `max_side`. */
static int header_too_large(const uint8_t *bytes, size_t size,
                            uint32_t max_side)
{
  if (size < IHDR_END || memcmp(bytes + SIGNATURE_BYTES + 4, "IHDR", 4) != 0)
    return 0;
  return big_endian(bytes + SIGNATURE_BYTES + 8) > max_side ||
         big_endian(bytes + SIGNATURE_BYTES + 12) > max_side;
}

static void set_read_transforms(png_structp png, png_infop info)
{
  png_uint_32 width;
  png_uint_32 height;
  int depth;
  int color;

  png_get_IHDR(png, info, &width, &height, &depth, &color, NULL, NULL, NULL);
  png_set_expand(png);
  if (depth == 16)
    png_set_scale_16(png);
  if (color == PNG_COLOR_TYPE_GRAY || color == PNG_COLOR_TYPE_GRAY_ALPHA)
    png_set_gray_to_rgb(png);
  png_set_add_alpha(png, ALPHA_OPAQUE, PNG_FILLER_AFTER);
}

/* Reads every pass of every row, after the transforms are set. */
static void read_rows(png_structp png, const struct editor_png_sink *sink,
                      uint8_t *row, png_uint_32 height, int passes)
{
  int pass;
  png_uint_32 y;

  for (pass = 0; pass < passes; pass++) {
    for (y = 0; y < height; y++) {
      if (passes > 1)
        sink->row_get(sink->context, y, row);
      png_read_row(png, row, NULL);
      sink->row_put(sink->context, y, row);
    }
  }
}

static enum editor_png_status failure(const struct codec *codec)
{
  return codec->out_of_memory ? EDITOR_PNG_NO_MEMORY : EDITOR_PNG_DAMAGED;
}

/* Everything after the signature check, with libpng's structures made. */
static enum editor_png_status decode_image(png_structp png, png_infop info,
                                           struct codec *codec,
                                           const struct editor_png_sink *sink,
                                           uint32_t max_side)
{
  png_uint_32 width;
  png_uint_32 height;
  int passes;

  png_read_info(png, info);
  png_get_IHDR(png, info, &width, &height, NULL, NULL, NULL, NULL, NULL);
  if (width > max_side || height > max_side)
    return EDITOR_PNG_TOO_LARGE;
  set_read_transforms(png, info);
  passes = png_set_interlace_handling(png);
  png_read_update_info(png, info);
  if (png_get_rowbytes(png, info) != (size_t)width * BYTES_PER_PIXEL)
    return EDITOR_PNG_DAMAGED;
  if (sink->size(sink->context, width, height) != 0)
    return EDITOR_PNG_NO_MEMORY;
  codec->row = codec->memory->allocate(codec->memory->context,
                                       (size_t)width * BYTES_PER_PIXEL);
  if (codec->row == NULL)
    return EDITOR_PNG_NO_MEMORY;
  read_rows(png, sink, codec->row, height, passes);
  png_read_end(png, NULL);
  return EDITOR_PNG_OK;
}

enum editor_png_status editor_png_decode(const uint8_t *bytes, size_t size,
                                         uint32_t max_side,
                                         const struct editor_png_memory *memory,
                                         const struct editor_png_sink *sink)
{
  struct codec codec = {memory, 0, NULL};
  struct reader reader = {bytes, size, 0};
  png_structp png;
  png_infop info = NULL;
  volatile enum editor_png_status status;

  if (size < SIGNATURE_BYTES || png_sig_cmp(bytes, 0, SIGNATURE_BYTES) != 0)
    return EDITOR_PNG_NOT_PNG;
  if (header_too_large(bytes, size, max_side))
    return EDITOR_PNG_TOO_LARGE;
  png = png_create_read_struct_2(PNG_LIBPNG_VER_STRING, &codec, codec_error,
                                 codec_warning, &codec, codec_allocate,
                                 codec_release);
  if (png == NULL)
    return EDITOR_PNG_NO_MEMORY;
  info = png_create_info_struct(png);
  if (info == NULL) {
    png_destroy_read_struct(&png, NULL, NULL);
    return EDITOR_PNG_NO_MEMORY;
  }
  if (setjmp(png_jmpbuf(png))) {
    status = failure(&codec);
  } else {
    png_set_user_limits(png, LIBPNG_MAX_SIDE, LIBPNG_MAX_SIDE);
    png_set_read_fn(png, &reader, read_bytes);
    status = decode_image(png, info, &codec, sink, max_side);
  }
  if (codec.row != NULL)
    memory->release(memory->context, codec.row);
  png_destroy_read_struct(&png, &info, NULL);
  return status;
}

static void write_bytes(png_structp png, png_bytep data, size_t count)
{
  struct writer *writer = (struct writer *)png_get_io_ptr(png);
  size_t capacity;
  uint8_t *grown;

  if (count > writer->capacity - writer->size) {
    capacity = writer->capacity == 0 ? 4096 : writer->capacity;
    while (count > capacity - writer->size)
      capacity *= 2;
    grown = writer->memory->allocate(writer->memory->context, capacity);
    if (grown == NULL) {
      writer->out_of_memory = 1;
      png_error(png, "out of memory");
    }
    if (writer->size > 0)
      memcpy(grown, writer->data, writer->size);
    if (writer->data != NULL)
      writer->memory->release(writer->memory->context, writer->data);
    writer->data = grown;
    writer->capacity = capacity;
  }
  memcpy(writer->data + writer->size, data, count);
  writer->size += count;
}

static void flush_nothing(png_structp png)
{
  (void)png;
}

/* The rows and the end, after the setjmp. */
static void encode_image(png_structp png, png_infop info, uint32_t width,
                         uint32_t height, void *context,
                         void (*row_get)(void *, uint32_t, uint8_t *),
                         uint8_t *row)
{
  uint32_t y;

  png_set_IHDR(png, info, width, height, 8, PNG_COLOR_TYPE_RGB_ALPHA,
               PNG_INTERLACE_NONE, PNG_COMPRESSION_TYPE_DEFAULT,
               PNG_FILTER_TYPE_DEFAULT);
  png_write_info(png, info);
  for (y = 0; y < height; y++) {
    row_get(context, y, row);
    png_write_row(png, row);
  }
  png_write_end(png, NULL);
}

enum editor_png_status editor_png_encode(
    uint32_t width, uint32_t height, void *context,
    void (*row_get)(void *context, uint32_t y, uint8_t *row),
    const struct editor_png_memory *memory, uint8_t **out, size_t *out_size)
{
  struct codec codec = {memory, 0, NULL};
  struct writer writer = {memory, NULL, 0, 0, 0};
  png_structp png;
  png_infop info = NULL;
  uint8_t *row;
  volatile enum editor_png_status status = EDITOR_PNG_OK;

  png = png_create_write_struct_2(PNG_LIBPNG_VER_STRING, &codec, codec_error,
                                  codec_warning, &codec, codec_allocate,
                                  codec_release);
  if (png == NULL)
    return EDITOR_PNG_NO_MEMORY;
  info = png_create_info_struct(png);
  if (info == NULL) {
    png_destroy_write_struct(&png, NULL);
    return EDITOR_PNG_NO_MEMORY;
  }
  row = memory->allocate(memory->context, (size_t)width * BYTES_PER_PIXEL);
  if (row == NULL) {
    png_destroy_write_struct(&png, &info);
    return EDITOR_PNG_NO_MEMORY;
  }
  if (setjmp(png_jmpbuf(png))) {
    status = (codec.out_of_memory || writer.out_of_memory)
                 ? EDITOR_PNG_NO_MEMORY
                 : EDITOR_PNG_DAMAGED;
  } else {
    png_set_write_fn(png, &writer, write_bytes, flush_nothing);
    encode_image(png, info, width, height, context, row_get, row);
  }
  memory->release(memory->context, row);
  png_destroy_write_struct(&png, &info);
  if (status != EDITOR_PNG_OK) {
    if (writer.data != NULL)
      memory->release(memory->context, writer.data);
    return status;
  }
  *out = writer.data;
  *out_size = writer.size;
  return EDITOR_PNG_OK;
}
