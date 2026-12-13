// The port the model holds a window's pixels through (R37): a lease on a
// worker's buffer, which keeps its mapping alive and gives the pixels to
// draw, and the mapper that makes one from the descriptor a worker sent.
// The edge implements both over `MapSealed`; the tests fake them. Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_PIXELS_H_
#define SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_PIXELS_H_

#include <expected>
#include <memory>
#include <string>

#include "drawing/draw_list.h"
#include "protocol/worker.h"

namespace solibre::display {

/// The size a worker said its buffer has: in device pixels, with the distance
/// between rows in bytes.
struct PixelSize {
  int width = 0;
  int height = 0;
  int stride = 0;
};

/// A mapping of a worker's buffer, kept for as long as the core may read it.
class PixelLease {
 public:
  PixelLease() = default;
  PixelLease(const PixelLease &) = delete;
  PixelLease &operator=(const PixelLease &) = delete;
  PixelLease(PixelLease &&) = delete;
  PixelLease &operator=(PixelLease &&) = delete;
  virtual ~PixelLease() = default;

  /// The pixels, valid until the lease goes.
  [[nodiscard]] virtual PixelView View() const = 0;
};

class PixelMapper {
 public:
  PixelMapper() = default;
  PixelMapper(const PixelMapper &) = delete;
  PixelMapper &operator=(const PixelMapper &) = delete;
  PixelMapper(PixelMapper &&) = delete;
  PixelMapper &operator=(PixelMapper &&) = delete;
  virtual ~PixelMapper() = default;

  /// Maps the buffer after R6's checks (a memfd sealed against shrinking and
  /// large enough for `size`); the problem to print if it can't.
  [[nodiscard]] virtual std::expected<std::unique_ptr<PixelLease>, std::string>
  Map(protocol::worker::Memfd &&buffer, const PixelSize &size) = 0;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_PIXELS_H_
