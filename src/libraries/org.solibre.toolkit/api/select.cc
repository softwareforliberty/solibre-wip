// jscpd:ignore-start (each file names the headers it uses, as the include check
// asks)
#include <solibre/toolkit/select.h>

#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/image.h>
#include <solibre/toolkit/label.h>
#include <solibre/toolkit/pop_up_menu.h>
#include <solibre/toolkit/stock_icon.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/widget.h>
// jscpd:ignore-end

#include "core/edits.h"
#include "core/looks.h"
#include "core/node_state.h"
#include "core/ports.h"
#include "core/widget_node.h"
#include "parts.h"

namespace solibre::toolkit {

namespace {

constexpr int kChevronSide = 16;
constexpr std::size_t kMostEntries = 32;
// The keysyms of xkb for the arrow keys.
constexpr std::uint32_t kUpKeysym = 0xff52;
constexpr std::uint32_t kDownKeysym = 0xff54;

}  // namespace

// What the select holds: its title and chevron, its entries and its menu.
// Plain values: their members are their interface.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct SelectCore::State {
  explicit State(Application &application) : menu(application) {}

  std::unique_ptr<Label> title;
  std::unique_ptr<Image> chevron;
  PopUpMenu<std::size_t> menu;
  // Each entry's title; empty for a separator.
  std::vector<std::string> titles;
  std::vector<bool> enabled;
  std::optional<std::size_t> selected;
  bool usable = true;
  // Whether the menu is open, the answer not yet heard.
  bool open = false;
  std::function<void(std::size_t)> on_picked;

  // The nearest selectable entry after the selected one, or before it, if
  // there is one.
  [[nodiscard]] std::optional<std::size_t> Neighbour(bool after) const {
    std::size_t at = selected.value_or(0);
    while (after ? at + 1 < titles.size() : at > 0) {
      at = after ? at + 1 : at - 1;
      if (Selectable(at)) {
        return at;
      }
    }
    return std::nullopt;
  }

  // Whether the entry at `index` can be selected.
  [[nodiscard]] bool Selectable(std::size_t index) const {
    return index < titles.size() && !titles.at(index).empty() &&
           enabled.at(index);
  }
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

SelectCore::SelectCore(Application &application)
    : Widget(std::make_unique<detail::WidgetNode>(detail::Kind::kButton,
                                                  detail::SelectLook(""))),
      state_(std::make_unique<State>(application)) {
  NameClass("Select");
  state_->title = std::make_unique<Label>("");
  [[maybe_unused]] const auto styled = detail::edit::Restyle(
      detail::Parts::Node(*state_->title).State(), detail::ButtonTextLook(""));
  [[maybe_unused]] const auto grown = state_->title->SetGrow(1);
  state_->chevron = std::make_unique<Image>(application);
  [[maybe_unused]] const auto icon =
      state_->chevron->SetStockIcon(StockIcon::kChevronDown, kChevronSide);
  [[maybe_unused]] const auto kept = state_->chevron->SetShrink(0);
  [[maybe_unused]] const auto first =
      Node().State().Adopt(detail::Parts::Node(*state_->title).State());
  [[maybe_unused]] const auto second =
      Node().State().Adopt(detail::Parts::Node(*state_->chevron).State());
  Node().OnClicked([this] {
    State &state = *state_;
    if (state.titles.empty() || !state.usable || state.open) {
      return;
    }
    state.open = state.menu.Show(*this).has_value();
  });
  state_->menu.OnAnswer([this](std::optional<std::size_t> picked) {
    state_->open = false;
    if (picked) {
      PickEntry(*picked);
    }
  });
  Node().SetFocusKeyTaker([this](const Key &key, detail::TimePoint /*now*/) {
    return StepByKey(key);
  });
}

SelectCore::~SelectCore() { LeaveParent(); }

std::expected<void, Error> SelectCore::AddOptionTitle(std::string title) {
  State &state = *state_;
  if (state.titles.size() >= kMostEntries) {
    return std::unexpected(Error::kOutOfRange);
  }
  if (const auto added = state.menu.AddItem(title, "", state.titles.size());
      !added) {
    return added;
  }
  state.titles.push_back(std::move(title));
  state.enabled.push_back(true);
  if (!state.selected) {
    [[maybe_unused]] const auto first =
        SetSelectedEntry(state.titles.size() - 1);
  }
  return {};
}

std::expected<void, Error> SelectCore::AddSeparatorEntry() {
  State &state = *state_;
  if (const auto added = state.menu.AddSeparator(); !added) {
    return added;
  }
  state.titles.emplace_back();
  state.enabled.push_back(false);
  return {};
}

std::expected<void, Error> SelectCore::SetEntryEnabled(std::size_t index,
                                                       bool enabled) {
  State &state = *state_;
  if (const auto set = state.menu.SetEnabled(index, enabled); !set) {
    return set;
  }
  state.enabled.at(index) = enabled;
  return {};
}

std::expected<void, Error> SelectCore::SetSelectedEntry(std::size_t index) {
  State &state = *state_;
  if (!state.Selectable(index)) {
    return std::unexpected(Error::kOutOfRange);
  }
  const std::string &title = state.titles.at(index);
  if (const auto labelled = detail::edit::SetButtonLabel(Node().State(), title);
      !labelled) {
    return labelled;
  }
  if (const auto set = state.title->SetText(title); !set) {
    return set;
  }
  // The menu checks the selected entry alone.
  if (state.selected) {
    [[maybe_unused]] const auto cleared =
        state.menu.SetChecked(*state.selected, false);
  }
  [[maybe_unused]] const auto checked = state.menu.SetChecked(index, true);
  state.selected = index;
  return {};
}

std::optional<std::size_t> SelectCore::SelectedEntry() const {
  return state_->selected;
}

std::expected<void, Error> SelectCore::SetEnabled(bool enabled) {
  state_->usable = enabled;
  return detail::edit::SetEnabled(Node().State(), enabled);
}

void SelectCore::OnPickedEntry(std::function<void(std::size_t)> handler) {
  state_->on_picked = std::move(handler);
}

// Selects the entry a pick named, and tells the app.
void SelectCore::PickEntry(std::size_t index) {
  if (!SetSelectedEntry(index)) {
    return;
  }
  const auto handler = state_->on_picked;
  if (handler) {
    handler(index);
  }
}

// Up and Down on a focused, closed select pick the previous and next enabled
// option, stopping at the ends (R24); any other key is left.
bool SelectCore::StepByKey(const Key &key) {
  const State &state = *state_;
  if (!key.pressed || !state.usable || state.open || !state.selected ||
      (key.keysym != kUpKeysym && key.keysym != kDownKeysym)) {
    return false;
  }
  if (const auto next = state.Neighbour(key.keysym == kDownKeysym)) {
    PickEntry(*next);
  }
  return true;
}

}  // namespace solibre::toolkit
