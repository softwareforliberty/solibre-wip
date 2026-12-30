#include "item_batches.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <variant>
#include <vector>

#include "ports.h"
#include "protocol/app.h"

namespace solibre::toolkit::detail {

namespace {

namespace app = display::protocol::app;

// The most entries one `menu-items` holds: about 3 KB, under the worker
// interface's message size of 8,192 bytes.
constexpr std::size_t kMostPerBatch = 32;

}  // namespace

void AppendItemBatches(ListOf kind, std::uint32_t target,
                       std::span<const app::MenuItem> items,
                       std::vector<Outbound> &out, std::uint32_t list) {
  const auto kind_value = static_cast<std::uint8_t>(kind);
  for (std::size_t from = 0; from < items.size(); from += kMostPerBatch) {
    const auto batch =
        items.subspan(from, std::min(kMostPerBatch, items.size() - from));
    out.push_back(
        {.message = Message{app::MenuItems{
             .kind = kind_value,
             .target = target,
             .list = list,
             .count = static_cast<std::uint32_t>(items.size()),
             .items = std::vector<app::MenuItem>(batch.begin(), batch.end())}},
         .pixels = nullptr});
  }
  out.push_back({.message = Message{app::MenuItemsEnd{
                     .kind = kind_value, .target = target, .list = list}},
                 .pixels = nullptr});
}

bool IsListPart(const Message &message) {
  return std::holds_alternative<app::MenuItems>(message) ||
         std::holds_alternative<app::MenuItemsEnd>(message);
}

std::optional<std::uint32_t> PopUpListOf(const Message &message) {
  const auto pop_up = static_cast<std::uint8_t>(ListOf::kPopUp);
  if (const auto *batch = std::get_if<app::MenuItems>(&message);
      batch != nullptr && batch->kind == pop_up) {
    return batch->target;
  }
  if (const auto *end = std::get_if<app::MenuItemsEnd>(&message);
      end != nullptr && end->kind == pop_up) {
    return end->target;
  }
  return std::nullopt;
}

}  // namespace solibre::toolkit::detail
