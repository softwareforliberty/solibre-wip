// The scene messages the worker's tests send, built with the place every one
// of them carries, so a case names only what it is about.
#ifndef TESTS_ORG_SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_PLACED_H_
#define TESTS_ORG_SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_PLACED_H_

#include <cstdint>

#include "protocol/app.h"

namespace solibre::display::testing {

/// A `Message` of window 1 for `node`, placed at (`x`, `y`) and `width` by
/// `height` units, with the message's other fields at their defaults. A width
/// or a height of -1 is `auto`.
template <typename Message>
[[nodiscard]] Message Placed(std::uint32_t node, int x, int y, int width,
                             int height) {
  Message message;
  message.window = 1;
  message.node = node;
  message.item.x = x;
  message.item.y = y;
  message.item.width = width;
  message.item.height = height;
  return message;
}

/// The message that adds `node` of `kind` to window 1, under `parent` at `row`
/// (a row is for the children of a list).
[[nodiscard]] inline protocol::app::NodeAdd Added(std::uint32_t node,
                                                  protocol::app::NodeKind kind,
                                                  std::uint32_t parent = 0,
                                                  std::uint32_t row = 0) {
  return protocol::app::NodeAdd{.window = 1,
                                .node = node,
                                .parent = parent,
                                .kind = kind,
                                .row = row,
                                .before = 0};
}

/// The least minimum width and height a window may have, in units.
inline constexpr int kLeastWindowMinimum = 64;

/// The message that opens window 1, titled `t`, `width` by `height` units and
/// not resizable, with the least minimum size.
[[nodiscard]] inline protocol::app::CreateWindow FixedWindow(int width,
                                                             int height) {
  return protocol::app::CreateWindow{.window = 1,
                                     .title = "t",
                                     .width = width,
                                     .height = height,
                                     .min_width = kLeastWindowMinimum,
                                     .min_height = kLeastWindowMinimum,
                                     .resizable = false};
}

}  // namespace solibre::display::testing

#endif  // TESTS_ORG_SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_PLACED_H_
