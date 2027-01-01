// One replaceable content widget in a box of its own.
#include "content_slot.h"

// jscpd:ignore-start (each file names the headers it uses, as the include check
// asks)
#include <expected>
#include <functional>
#include <memory>
#include <utility>

#include <solibre/toolkit/error.h>
#include <solibre/toolkit/widget.h>
// jscpd:ignore-end

#include "core/edits.h"
#include "core/node_state.h"
#include "parts.h"

namespace solibre::toolkit::detail {

std::expected<std::reference_wrapper<Widget>, Error> ContentSlot::Set(
    std::unique_ptr<Widget> content) {
  NodeState *old =
      content_ == nullptr ? nullptr : &Parts::Node(*content_).State();
  if (const auto replaced = edit::ReplaceChild(Parts::Node(box_).State(), old,
                                               Parts::Node(*content).State());
      !replaced) {
    return std::unexpected(replaced.error());
  }
  content_ = std::move(content);
  return std::ref(*content_);
}

void ContentSlot::Hide(bool hidden) {
  // A box of the slot's own can always be hidden.
  Ignore(Parts::Hide(box_, hidden));
}

}  // namespace solibre::toolkit::detail
