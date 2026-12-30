// jscpd:ignore-start (each file names the headers it uses, as the include check
// asks)
#include <solibre/toolkit/status_bar.h>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/label.h>
#include <solibre/toolkit/row.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/widget.h>
// jscpd:ignore-end

#include "core/looks.h"
#include "core/node_state.h"
#include "core/ports.h"
#include "core/status_message.h"
#include "core/timers.h"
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
  Widget *lane = nullptr;
  Widget *row = nullptr;
  Widget *message_row = nullptr;
  Label *text = nullptr;
  bool full_width = false;
  bool shown = true;
  // Whether the message's row is in the bar yet: it joins when the first
  // message shows, so a bar that never shows one sends nothing for it.
  bool message_row_joined = false;
  // When the bar's one pending timer fires, if one is pending.
  std::optional<detail::TimePoint> timer_at;
  // The pending timer, to cancel it, when the application has a timer queue.
  std::optional<detail::TimerHandle> timer;
  // Counts the timers the bar has set, so a timer that runs can tell whether
  // it is the pending one or an older one already taken out to run.
  std::uint64_t generation = 0;
  detail::StatusMessage message;

  // Puts what the bar says to show on screen: a full-width bar's message in
  // place of its widgets, a short bar's text or message, and whether the bar
  // is there at all (R28, R31, R32, R42).
  void Show() {
    const bool has_message = message.HasMessage();
    if (full_width) {
      if (has_message && !message_row_joined) {
        [[maybe_unused]] const auto joined =
            detail::Parts::Join(*lane, *message_row);
        message_row_joined = true;
      }
      [[maybe_unused]] const auto row_hidden =
          detail::Parts::Hide(*row, has_message);
      if (message_row_joined) {
        [[maybe_unused]] const auto message_hidden =
            detail::Parts::Hide(*message_row, !has_message);
      }
      [[maybe_unused]] const auto message_text =
          text->SetText(has_message ? message.Shown() : std::string());
    } else {
      [[maybe_unused]] const auto short_text = text->SetText(message.Shown());
    }
    const bool nothing = !full_width && !has_message && message.Shown().empty();
    [[maybe_unused]] const auto hidden =
        detail::Parts::Hide(*bar, !shown || nothing);
  }

  // Stops the pending timer, if there is one (R6, R7). Does nothing for one
  // that has run, and when the application has no timer queue (R8).
  void CancelTimer() {
    if (timer) {
      detail::CoreAccess::CancelTimer(*application, *timer);
    }
    ForgetTimer();
  }

  // Drops what the bar knows of its pending timer, without cancelling it.
  void ForgetTimer() {
    timer.reset();
    timer_at.reset();
  }

  // Makes sure one timer is pending that fires no later than the message's
  // deadline, and none when the message has no deadline: a pending timer that
  // fires at or before the deadline stays, and sets itself again for the
  // deadline current when it fires; one that would fire after it is
  // cancelled, so the bar never has two (R5, R6).
  static void Arm(const std::shared_ptr<State> &state) {
    const auto deadline = state->message.Deadline();
    if (!deadline) {
      state->CancelTimer();
      return;
    }
    const auto pending = state->timer_at;
    if (pending && *pending <= *deadline) {
      return;
    }
    state->CancelTimer();
    state->timer_at = *deadline;
    const std::uint64_t generation = ++state->generation;
    const auto left = *deadline - detail::CoreAccess::Now(*state->application);
    // Whole milliseconds, rounded up so the timer never fires early.
    auto wait = std::chrono::duration_cast<std::chrono::milliseconds>(left);
    if (wait < left) {
      wait += std::chrono::milliseconds{1};
    }
    state->timer = detail::CoreAccess::SetTimer(
        *state->application, std::max(wait, std::chrono::milliseconds{0}),
        [life = std::weak_ptr<State>(state), generation] {
          if (const auto alive = life.lock()) {
            Tick(alive, generation);
          }
        });
  }

  // Ends the message when its time has come, and waits again for the
  // deadline of one that is still running. `generation` names the timer that
  // ran.
  static void Tick(const std::shared_ptr<State> &state,
                   std::uint64_t generation) {
    const detail::TimePoint now = detail::CoreAccess::Now(*state->application);
    if (generation == state->generation) {
      // The pending timer has run: it is no longer waiting, so there is none
      // to cancel. An older timer that runs leaves the newer one alone.
      state->ForgetTimer();
    }
    if (state->message.Expire(now)) {
      state->Show();
    }
    Arm(state);
  }
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

StatusBar::StatusBar(Application &application, StatusBarStyle style)
    : Widget(std::make_unique<detail::WidgetNode>(
          detail::Kind::kBox, style.IsFullWidth()
                                  ? detail::StatusBarLook(style.Size())
                                  : detail::ShortStatusBarLook())),
      style_(style),
      state_(std::make_shared<State>()),
      lane_(std::make_unique<Row>()),
      row_(std::make_unique<Row>()),
      message_row_(std::make_unique<Row>()),
      text_(std::make_unique<Label>("")),
      edge_(std::make_unique<detail::EdgeLine>()) {
  NameClass("StatusBar");
  state_->application = &application;
  state_->bar = this;
  state_->lane = lane_.get();
  state_->row = row_.get();
  state_->message_row = message_row_.get();
  state_->text = text_.get();
  state_->full_width = style.IsFullWidth();
  [[maybe_unused]] const auto text_styled =
      detail::Parts::Style(*text_, detail::StatusTextLook());
  if (style.IsFullWidth()) {
    [[maybe_unused]] const auto lane_styled =
        detail::Parts::Style(*lane_, detail::StatusBarLaneLook());
    [[maybe_unused]] const auto row_styled =
        detail::Parts::Style(*row_, detail::ToolbarRowLook());
    [[maybe_unused]] const auto message_styled =
        detail::Parts::Style(*message_row_, detail::ToolbarRowLook());
    // The bar asks its parent for no width of its own, with a message or
    // without: its rows have no width to ask for, and take the lane's, and
    // the message's text none either, so showing, replacing or ending a
    // message changes the size of nothing outside the bar (toolkit-polish-2
    // R5).
    [[maybe_unused]] const auto row_width = row_->SetWidth(Length::Units(0));
    [[maybe_unused]] const auto message_width =
        message_row_->SetWidth(Length::Units(0));
    [[maybe_unused]] const auto text_width = text_->SetWidth(Length::Units(0));
    [[maybe_unused]] const auto text_in_row =
        detail::Parts::Join(*message_row_, *text_);
    [[maybe_unused]] const auto row_joined = detail::Parts::Join(*lane_, *row_);
    [[maybe_unused]] const auto lane_joined =
        detail::Parts::Join(*this, *lane_);
    [[maybe_unused]] const auto line = edge_->Set(*this, true, lane_.get());
  } else {
    [[maybe_unused]] const auto text_joined =
        detail::Parts::Join(*this, *text_);
    state_->Show();
  }
}

StatusBar::~StatusBar() {
  state_->CancelTimer();
  LeaveParent();
}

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
  State::Arm(state_);
  return {};
}

void StatusBar::ClearMessage() {
  state_->message.Clear();
  state_->Show();
  State::Arm(state_);
}

std::expected<void, Error> StatusBar::SetEdgeLine(bool on) {
  if (!style_.IsFullWidth()) {
    return std::unexpected(Error::kOutOfRange);
  }
  return edge_->Set(*this, on, lane_.get());
}

void StatusBar::SetShown(bool shown) {
  state_->shown = shown;
  state_->Show();
}

bool StatusBar::IsShown() const { return state_->shown; }

}  // namespace solibre::toolkit
