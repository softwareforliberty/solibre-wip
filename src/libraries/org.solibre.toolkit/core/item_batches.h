// A menu's list as the toolkit sends it after its begin (file-tracking R42):
// `menu-items` batches of at most 32 entries, then `menu-items-end`. Pure.
#ifndef SOLIBRE_TOOLKIT_CORE_ITEM_BATCHES_H_
#define SOLIBRE_TOOLKIT_CORE_ITEM_BATCHES_H_

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "ports.h"
#include "protocol/app.h"

namespace solibre::toolkit::detail {

/// What a list is of, as `menu-items` names it.
enum class ListOf : std::uint8_t {
  kMenu = 0,    ///< A menu-bar menu, `target` its index.
  kWindow = 1,  ///< A menu window, `target` its id.
  kPopUp = 2,   ///< A pop-up, `target` its id.
};

/// Appends to `out` the batches of `items`, the whole list of `target`, each
/// naming the list's count, and the end that closes it. An empty list gives
/// the end alone. `list` is 0 for the target's own list, or the id of the
/// submenu item whose list this is.
void AppendItemBatches(ListOf kind, std::uint32_t target,
                       std::span<const display::protocol::app::MenuItem> items,
                       std::vector<Outbound> &out, std::uint32_t list = 0);

/// Whether the message is a `menu-items` or a `menu-items-end`, of any list.
[[nodiscard]] bool IsListPart(const Message &message);

/// The pop-up a `menu-items` or `menu-items-end` of a pop-up's list is for;
/// none for any other message.
[[nodiscard]] std::optional<std::uint32_t> PopUpListOf(const Message &message);

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_CORE_ITEM_BATCHES_H_
