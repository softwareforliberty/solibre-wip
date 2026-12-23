// jscpd:ignore-start (each file names the headers it uses, as the include check
// asks)
#include <solibre/toolkit/status_bar.h>

#include <chrono>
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

// What the bar shows, shared with the timers that end its messages, which
// may outlive the bar.
// Plain values: their members are their interface.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct StatusBar::State {
  Application *application = nullptr;
  Label *text = nullptr;
  detail::StatusMessage message;

  // Puts what the message says to show in the label.
  void Show() const {
    [[maybe_unused]] const auto shown = text->SetText(message.Shown());
  }
  // Ends the message when its time has come.
  void Tick() {
    if (message.Expire(detail::CoreAccess::Now(*application))) {
      Show();
    }
  }
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

StatusBar::StatusBar(Application &application)
    : Widget(std::make_unique<detail::WidgetNode>(detail::Kind::kBox,
                                                  detail::StatusBarLook())),
      state_(std::make_shared<State>()),
      row_(std::make_unique<Row>()),
      text_(std::make_unique<Label>("")),
      edge_(std::make_unique<detail::EdgeLine>()) {
  NameClass("StatusBar");
  state_->application = &application;
  state_->text = text_.get();
  [[maybe_unused]] const auto row_styled =
      detail::Parts::Style(*row_, detail::StatusBarRowLook());
  [[maybe_unused]] const auto text_styled =
      detail::Parts::Style(*text_, detail::StatusTextLook());
  [[maybe_unused]] const auto text_joined = detail::Parts::Join(*row_, *text_);
  [[maybe_unused]] const auto row_joined = detail::Parts::Join(*this, *row_);
}

StatusBar::~StatusBar() { LeaveParent(); }

std::expected<void, Error> StatusBar::SetText(std::string text) {
  state_->message.SetText(std::move(text));
  return text_->SetText(state_->message.Shown());
}

std::expected<void, Error> StatusBar::ShowMessage(
    std::string text, std::optional<std::chrono::milliseconds> duration) {
  const detail::TimePoint now = detail::CoreAccess::Now(*state_->application);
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
  return edge_->Set(*this, on, row_.get());
}

}  // namespace solibre::toolkit
