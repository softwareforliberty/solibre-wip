// jscpd:ignore-start (each file names the headers it uses, as the include check
// asks)
#include <solibre/toolkit/search_field.h>

#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include <solibre/toolkit/box.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/label.h>
#include <solibre/toolkit/text_field.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/widget.h>
// jscpd:ignore-end

#include "core/looks.h"
#include "core/node_state.h"
#include "core/ports.h"
#include "core/widget_node.h"
#include "parts.h"

namespace solibre::toolkit {

namespace {

// The keysym of Escape.
constexpr std::uint32_t kEscapeKeysym = 0xff1b;

}  // namespace

namespace detail {

// The clear button's region, which takes clicks and no focus.
class ClearRegion final : public Widget {
 public:
  ClearRegion()
      : Widget(std::make_unique<WidgetNode>(Kind::kRegion, ClearRegionLook())) {
  }
  ClearRegion(const ClearRegion &) = delete;
  ClearRegion &operator=(const ClearRegion &) = delete;
  ClearRegion(ClearRegion &&) = delete;
  ClearRegion &operator=(ClearRegion &&) = delete;
  ~ClearRegion() override = default;

  using Widget::Node;
};

}  // namespace detail

SearchField::SearchField()
    : Widget(std::make_unique<detail::WidgetNode>(detail::Kind::kBox,
                                                  detail::SearchFieldLook())),
      field_(std::make_unique<TextField>()) {
  NameClass("SearchField");
  Node().SetInputNode(detail::Parts::Node(*field_).State());
  [[maybe_unused]] const auto placed = field_->SetPlaceholder("Search");
  [[maybe_unused]] const auto grown = field_->SetGrow(1);
  [[maybe_unused]] const auto joined = detail::Parts::Join(*this, *field_);
  // The field's edits are the field's own to hear: the clear button follows
  // them, and then the app's handler hears them.
  detail::Parts::Node(*field_).OnEdited(
      [this](const std::string &text) -> std::optional<std::string> {
        const auto handler = on_edited_;
        std::optional<std::string> amended =
            handler ? handler(text) : std::nullopt;
        ShowClearButton(!(amended ? *amended : text).empty());
        return amended;
      });
  Node().SetKeyTaker([this](const Key &key, detail::TimePoint /*now*/) {
    if (!key.pressed || key.keysym != kEscapeKeysym || !field_->HasFocus()) {
      return false;
    }
    ClearText();
    const auto handler = on_escape_;
    if (handler) {
      handler();
    }
    return true;
  });
}

SearchField::~SearchField() { LeaveParent(); }

const std::string &SearchField::Text() const { return field_->Text(); }

std::expected<void, Error> SearchField::SetText(std::string text) {
  const bool wanted = !text.empty();
  if (const auto set = field_->SetText(std::move(text)); !set) {
    return set;
  }
  ShowClearButton(wanted);
  return {};
}

std::expected<void, Error> SearchField::SetPlaceholder(std::string text) {
  return field_->SetPlaceholder(std::move(text));
}

std::expected<void, Error> SearchField::SetMaxLength(int length) {
  return field_->SetMaxLength(length);
}

std::expected<void, Error> SearchField::SetEnabled(bool enabled) {
  return field_->SetEnabled(enabled);
}

void SearchField::OnEdited(
    std::function<std::optional<std::string>(const std::string &)> handler) {
  on_edited_ = std::move(handler);
}

void SearchField::OnSubmitted(std::function<void()> handler) {
  field_->OnSubmitted(std::move(handler));
}

void SearchField::Focus() { field_->Focus(); }

void SearchField::SetFirstFocus(bool first) { field_->SetFirstFocus(first); }

void SearchField::SetJoinsUndo(bool joins) { field_->SetJoinsUndo(joins); }

void SearchField::OnFocusChanged(std::function<void(bool)> handler) {
  field_->OnFocusChanged(std::move(handler));
}

bool SearchField::HasFocus() const { return field_->HasFocus(); }

void SearchField::OnEscape(std::function<void()> handler) {
  on_escape_ = std::move(handler);
}

void SearchField::ClearText() {
  if (field_->Text().empty()) {
    return;
  }
  if (!field_->SetText("")) {
    return;
  }
  ShowClearButton(false);
  const auto handler = on_edited_;
  if (!handler) {
    return;
  }
  // What the app amends the empty text to stands, as it does for an edit.
  if (const auto amended = handler(""); amended && !amended->empty()) {
    [[maybe_unused]] const auto set = field_->SetText(*amended);
    ShowClearButton(true);
  }
}

void SearchField::ShowClearButton(bool wanted) {
  if (wanted == (clear_ != nullptr)) {
    return;
  }
  if (!wanted) {
    detail::Parts::Leave(*this, *clear_);
    region_ = nullptr;
    clear_.reset();
    return;
  }
  auto box = std::make_unique<Box>();
  [[maybe_unused]] const auto styled =
      detail::Parts::Style(*box, detail::ClearBoxLook());
  auto cross = std::make_unique<Label>("");
  [[maybe_unused]] const auto cross_styled =
      detail::Parts::Style(*cross, detail::ClearTextLook());
  auto region = std::make_unique<detail::ClearRegion>();
  detail::ClearRegion *const place = region.get();
  detail::Parts::Node(*region).OnClicked([this] { ClearText(); });
  if (!box->Add(std::move(cross)) || !box->Add(std::move(region)) ||
      !detail::Parts::Join(*this, *box)) {
    return;
  }
  region_ = place;
  clear_ = std::move(box);
}

}  // namespace solibre::toolkit
