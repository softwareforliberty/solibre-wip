// The toolkit's copy of one text area's text (text-editor R12): each
// `area-edited` applied to it, the serial of the last, and the sets of its
// text that wait for the worker's answer. Pure: the memory it maps comes
// through the `TextMemory` port.
#ifndef SOLIBRE_TOOLKIT_CORE_AREA_COPY_H_
#define SOLIBRE_TOOLKIT_CORE_AREA_COPY_H_

#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>

#include "area_text_body.h"
#include "ports.h"
#include "protocol/app.h"
#include "scene/text_rope.h"

namespace solibre::toolkit::detail {

// Plain values: their members are their interface.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)

/// An edit as it was applied to the copy.
struct AppliedEdit {
  /// The bytes the edit replaced, in the text before it.
  std::size_t start = 0;
  std::size_t end = 0;
  /// The bytes it put there.
  std::shared_ptr<const AreaTextBody> inserted;
};

// NOLINTEND(misc-non-private-member-variables-in-classes)

class AreaCopy {
 public:
  /// An empty copy, whose ropes take their memory from `allocator`, which
  /// outlives it.
  explicit AreaCopy(display::scene::RopeAllocator &allocator =
                        display::scene::DefaultRopeAllocator());

  /// The text as it is now: never null.
  [[nodiscard]] const std::shared_ptr<const AreaTextBody> &Body() const {
    return body_;
  }
  /// The serial of the last `area-edited` applied, or 0.
  [[nodiscard]] std::uint32_t Serial() const { return serial_; }

  /// Applies `edited` to the text: its bytes inline, or mapped through
  /// `memory` from its `text-memfd` and shared, never copied. `NoMemory` when
  /// the change cannot be held or mapped, and then nothing has changed.
  [[nodiscard]] std::expected<AppliedEdit, display::scene::NoMemory> Apply(
      const display::protocol::app::AreaEdited &edited, TextMemory &memory);

 private:
  display::scene::RopeAllocator *allocator_;
  std::shared_ptr<const AreaTextBody> body_;
  std::uint32_t serial_ = 0;
};

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_CORE_AREA_COPY_H_
