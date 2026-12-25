// jscpd:ignore-start (each file names the headers it uses, as the include check
// asks)
#include <solibre/toolkit/status_bar.h>

#include <chrono>
#include <cstddef>
#include <expected>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/label.h>
#include <solibre/toolkit/row.h>
#include <solibre/toolkit/widget.h>
// jscpd:ignore-end

#include "core/looks.h"
#include "core/node_state.h"
#include "core/ports.h"
#include "core/status_message.h"
#include "core/widget_node.h"
#include "core_access.h"
#include "edge_line.h"
#include "parts.h"

namespace solibre::toolkit {

namespace {
// The most bytes a text or a message may hold (R33).
constexpr std::size_t kMostText = 4096;
}  // namespace

// What the bar shows, shared with the timers that end its messages, which
// may outlive the bar.
// Plain values: their members are their interface.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct StatusBar::State {
  Application *application = nullptr;
  Widget *bar = nullptr;
  Label *text = nullptr;
  bool full_width = false;
  detail::StatusMessage message;

  // Puts what the message says to show in the label, and a short bar away
  // while it has nothing to show (R28).
  void Show() const {
    [[maybe_unused]] const auto shown = text->SetText(message.Shown());
    [[maybe_unused]] const auto hidden =
        detail::Parts::Hide(*bar, !full_width && message.Shown().empty());
  }
  // Ends the message when its time has come.
  void Tick() {
    if (message.Expire(detail::CoreAccess::Now(*application))) {
      Show();
    }
  }
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

StatusBar::StatusBar(Application &application, StatusBarStyle style)
    : Widget(std::make_unique<detail::WidgetNode>(
          detail::Kind::kBox,
          style.IsFullWidth()
              ? detail::StatusBarLook(style.Size() == StatusBarSize::kLarge)
              : detail::ShortStatusBarLook())),
      style_(style),
      state_(std::make_shared<State>()),
      row_(std::make_unique<Row>()),
      text_(std::make_unique<Label>("")),
      edge_(std::make_unique<detail::EdgeLine>()) {
  NameClass("StatusBar");
  state_->application = &application;
  state_->bar = this;
  state_->text = text_.get();
  state_->full_width = style.IsFullWidth();
  [[maybe_unused]] const auto text_styled =
      detail::Parts::Style(*text_, detail::StatusTextLook());
  if (style.IsFullWidth()) {
    [[maybe_unused]] const auto row_styled =
        detail::Parts::Style(*row_, detail::ToolbarRowLook());
    [[maybe_unused]] const auto row_joined = detail::Parts::Join(*this, *row_);
    [[maybe_unused]] const auto line = edge_->Set(*this, true, row_.get());
  } else {
    [[maybe_unused]] const auto text_joined =
        detail::Parts::Join(*this, *text_);
    state_->Show();
  }
}

StatusBar::~StatusBar() { LeaveParent(); }

void StatusBar::Clear() { row_->Clear(); }

std::expected<void, Error> StatusBar::SetText(std::string text) {
  if (style_.IsFullWidth() || text.size() > kMostText) {
    return std::unexpected(Error::kOutOfRange);
  }
  state_->message.SetText(std::move(text));
  state_->Show();
  return {};
}

std::expected<void, Error> StatusBar::ShowMessage(
    std::string text, std::optional<std::chrono::milliseconds> duration) {
  const detail::TimePoint now = detail::CoreAccess::Now(*state_->application);
  if (text.size() > kMostText) {
    return std::unexpected(Error::kOutOfRange);
  }
  if (const auto shown = state_->message.Show(std::move(text), duration, now);
      !shown) {
    return shown;
  }
  state_->Show();
  if (duration) {
    state_->application->After(*duration,
                               [life = std::weak_ptr<State>(state_)] {
                                 if (const auto state = life.lock()) {
                                   state->Tick();
                                 }
                               });
  }
  return {};
}

void StatusBar::ClearMessage() {
  state_->message.Clear();
  state_->Show();
}

std::expected<void, Error> StatusBar::SetEdgeLine(bool on) {
  if (!style_.IsFullWidth()) {
    return std::unexpected(Error::kOutOfRange);
  }
  return edge_->Set(*this, on, row_.get());
}

}  // namespace solibre::toolkit
