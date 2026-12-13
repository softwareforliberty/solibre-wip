// What an `AreaText` shares: a text area's rope behind a handle (text-editor
// R12). The public header names none of the scene's types, so the rope is
// held here, in `core/`.
#ifndef SOLIBRE_TOOLKIT_CORE_AREA_TEXT_BODY_H_
#define SOLIBRE_TOOLKIT_CORE_AREA_TEXT_BODY_H_

#include <cstddef>
#include <expected>
#include <functional>
#include <string>
#include <string_view>
#include <utility>

#include <solibre/toolkit/error.h>

#include "scene/text_rope.h"

namespace solibre::toolkit::detail {

class AreaTextBody {
 public:
  /// A body of `rope`, which it shares.
  explicit AreaTextBody(display::scene::TextRope rope)
      : rope_(std::move(rope)) {}

  /// The text's rope.
  [[nodiscard]] const display::scene::TextRope &Rope() const { return rope_; }
  /// The text's size in bytes.
  [[nodiscard]] std::size_t Size() const { return rope_.Size(); }
  /// Calls `visit` with each chunk's bytes in order, none of them empty. The
  /// views live as long as this body does.
  void ForEachChunk(const std::function<void(std::string_view)> &visit) const;
  /// The bytes `[begin, end)`: `kOutOfRange` for a range past `Size()` or a
  /// `begin` after `end`, and `kNoMemory` for one over `limit` bytes.
  [[nodiscard]] std::expected<std::string, Error> Copy(
      std::size_t begin, std::size_t end,
      std::size_t limit = std::string().max_size()) const;
  /// Whether both hold the same bytes.
  [[nodiscard]] bool Equals(const AreaTextBody &other) const {
    return rope_ == other.rope_;
  }

 private:
  display::scene::TextRope rope_;
};

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_CORE_AREA_TEXT_BODY_H_
