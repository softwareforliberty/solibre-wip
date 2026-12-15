#include "small_window.h"

#include <cstdint>
#include <memory>
#include <string>
#include <utility>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/column.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/window.h>

#include "browse/folder_view.h"

namespace solibre::files {

namespace {

constexpr std::uint32_t kEscape = 0xff1b;

}  // namespace

SmallWindow::SmallWindow(toolkit::Application &application, Notify on_closed,
                         Notify on_focused)
    : application_(&application),
      on_closed_(std::move(on_closed)),
      on_focused_(std::move(on_focused)) {}

SmallWindow::~SmallWindow() { *alive_ = false; }

bool SmallWindow::Open(const std::string &title, toolkit::Size size,
                       const Build &build) {
  auto made = application_->CreateWindow(title, size, size, false);
  if (!made) {
    return false;
  }
  window_ = &made->get();
  window_->OnClose([this] {
    // The window goes at the end of this turn.
    if (window_ != nullptr) {
      window_ = nullptr;
      PostClosed();
    }
    return true;
  });
  window_->OnKey([this](const toolkit::Key &key) {
    if (key.pressed && key.keysym == kEscape) {
      Close();
    }
  });
  window_->OnFocused([this](bool focused) {
    if (focused && on_focused_) {
      on_focused_();
    }
  });
  // jscpd:ignore-start (the card of Text Editor's window_parts.h: the apps
  // share no source)
  const auto content = window_->SetContent(std::make_unique<toolkit::Column>());
  if (!content) {
    return false;
  }
  toolkit::Column &column = content->get();
  Ignore(column.SetPadding(toolkit::Metric::Role("card.padding")));
  Ignore(column.SetGap(toolkit::Metric::Role("card.gap")));
  Ignore(column.SetAlign(toolkit::Align::kStretch));
  // jscpd:ignore-end
  build(column);
  return true;
}

void SmallWindow::Close() {
  if (window_ == nullptr) {
    return;
  }
  toolkit::Window *const closing = window_;
  window_ = nullptr;
  closing->Close();
  PostClosed();
}

// The owner is told after the turn, with a copy of the call, since it may
// destroy this window.
void SmallWindow::PostClosed() {
  application_->Post([alive = alive_, on_closed = on_closed_] {
    if (*alive && on_closed) {
      on_closed();
    }
  });
}

void SmallWindow::Raise() {
  if (window_ != nullptr) {
    Ignore(window_->Raise());
  }
}

}  // namespace solibre::files
