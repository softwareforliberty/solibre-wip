// Seals a text area's text in memory the worker may map, and maps the memory
// the worker seals for it (text-editor R12): memfds over the shared sealed
// memory. It holds no rule of the loop.
#ifndef SOLIBRE_TOOLKIT_SYS_MEMFD_TEXT_H_
#define SOLIBRE_TOOLKIT_SYS_MEMFD_TEXT_H_

#include <expected>
#include <string_view>

#include <solibre/toolkit/error.h>

#include "core/ports.h"
#include "protocol/app.h"

namespace solibre::toolkit::detail {

class MemfdText final : public TextMemory {
 public:
  /// Copies the text into a memfd sealed against writing, shrinking, growing
  /// and further sealing, and maps it. An empty text makes no memfd.
  [[nodiscard]] std::expected<SealedText, Error> Seal(
      std::string_view text) override;
  /// Maps `memfd` read-only once it is sealed against writing, shrinking and
  /// growing and holds its byte count.
  [[nodiscard]] std::expected<MappedText, Error> Map(
      const display::protocol::app::Memfd &memfd) override;
};

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_SYS_MEMFD_TEXT_H_
