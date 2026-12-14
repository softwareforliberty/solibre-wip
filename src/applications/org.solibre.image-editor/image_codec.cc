#include "image_codec.h"

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <expected>
#include <optional>
#include <span>
#include <vector>

#include "core/canvas.h"
#include "core/pixels.h"
#include "png/editor_png.h"

namespace solibre::imageeditor {

namespace {

// What the codec's callbacks reach while decoding or encoding.
struct Job {
  PixelAllocator *allocator = nullptr;
  std::optional<Canvas> canvas;
  const Canvas *source = nullptr;
};

void *Allocate(void * /*context*/, std::size_t bytes) {
  return std::malloc(bytes);  // NOLINT(cppcoreguidelines-no-malloc)
}

void Release(void * /*context*/, void *block) {
  std::free(block);  // NOLINT(cppcoreguidelines-no-malloc)
}

constexpr editor_png_memory kMemory{nullptr, Allocate, Release};

int MakeCanvas(void *context, std::uint32_t width, std::uint32_t height) {
  auto *job = static_cast<Job *>(context);
  auto made = Canvas::Make(static_cast<int>(width), static_cast<int>(height),
                           Rgba{}, *job->allocator);
  if (!made) {
    return 1;
  }
  job->canvas.emplace(std::move(*made));
  return 0;
}

void GetRow(void *context, std::uint32_t y, std::uint8_t *row) {
  auto *job = static_cast<Job *>(context);
  const Canvas &canvas = job->canvas ? *job->canvas : *job->source;
  for (int x = 0; x < canvas.Width(); ++x) {
    const Rgba p = canvas.At(x, static_cast<int>(y));
    const auto at = static_cast<std::size_t>(x) * 4;
    row[at] = p.r;
    row[at + 1] = p.g;
    row[at + 2] = p.b;
    row[at + 3] = p.a;
  }
}

void PutRow(void *context, std::uint32_t y, const std::uint8_t *row) {
  auto *job = static_cast<Job *>(context);
  for (int x = 0; x < job->canvas->Width(); ++x) {
    const auto at = static_cast<std::size_t>(x) * 4;
    job->canvas->Set(x, static_cast<int>(y),
                     Rgba{row[at], row[at + 1], row[at + 2], row[at + 3]});
  }
}

CodecFailure FailureOf(editor_png_status status) {
  switch (status) {
    case EDITOR_PNG_NOT_PNG:
      return CodecFailure::kNotPng;
    case EDITOR_PNG_TOO_LARGE:
      return CodecFailure::kTooLarge;
    case EDITOR_PNG_NO_MEMORY:
      return CodecFailure::kNoMemory;
    case EDITOR_PNG_OK:
    case EDITOR_PNG_DAMAGED:
      break;
  }
  return CodecFailure::kDamaged;
}

}  // namespace

std::expected<Canvas, CodecFailure> DecodePng(std::span<const char> bytes,
                                              PixelAllocator &allocator) {
  Job job;
  job.allocator = &allocator;
  const editor_png_sink sink{&job, MakeCanvas, GetRow, PutRow};
  const editor_png_status status = editor_png_decode(
      reinterpret_cast<const std::uint8_t *>(bytes.data()), bytes.size(),
      static_cast<std::uint32_t>(kMaxSide), &kMemory, &sink);
  if (status != EDITOR_PNG_OK || !job.canvas) {
    return std::unexpected(FailureOf(status));
  }
  return std::move(*job.canvas);
}

std::expected<std::vector<std::uint8_t>, CodecFailure> EncodePng(
    const Canvas &canvas) {
  Job job;
  job.source = &canvas;
  std::uint8_t *out = nullptr;
  std::size_t size = 0;
  const editor_png_status status = editor_png_encode(
      static_cast<std::uint32_t>(canvas.Width()),
      static_cast<std::uint32_t>(canvas.Height()), &job, GetRow, &kMemory, &out,
      &size);
  if (status != EDITOR_PNG_OK) {
    return std::unexpected(FailureOf(status));
  }
  std::vector<std::uint8_t> file(out, out + size);
  Release(nullptr, out);
  return file;
}

}  // namespace solibre::imageeditor
