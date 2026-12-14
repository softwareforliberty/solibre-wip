#include "document_window.h"

// jscpd:ignore-start (a source names the headers it uses, as its header does)
#include <cstddef>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/area_text.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/text_area.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/window.h>
// jscpd:ignore-end

#include "ignore.h"
#include "window_parts.h"

// The sizes are the spec's Document window, in logical units.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace solibre::texteditor {

namespace {

constexpr toolkit::Size kWindowSize{640, 480};
constexpr toolkit::Size kWindowMinimum{320, 200};

// Has the window tell `shared`'s owner when it is asked to close, which only
// a window with its area is, and when it is focused.
template <typename Shared>
void WatchWindow(toolkit::Window &window,
                 const std::shared_ptr<Shared> &shared) {
  window.OnClose([shared] {
    if (shared->live && shared->area != nullptr &&
        shared->handlers.on_close_asked) {
      shared->handlers.on_close_asked();
    }
    // The owner closes the window, if it is to close.
    return false;
  });
  window.OnFocused([shared](bool focused) {
    if (focused && shared->live && shared->handlers.on_focused) {
      shared->handlers.on_focused();
    }
  });
}

// Has the area tell `shared`'s model of each edit, and its owner of a refusal
// for want of memory.
template <typename Shared>
void WatchArea(toolkit::TextArea &area, const std::shared_ptr<Shared> &shared) {
  area.OnEdited([shared](std::size_t /*start*/, std::size_t /*end*/,
                         const toolkit::AreaText & /*inserted*/) {
    if (shared->live && shared->area != nullptr) {
      shared->model.OnEdited(shared->area->Text());
    }
  });
  area.OnRefused([shared](toolkit::AreaRefusal reason) {
    if (reason == toolkit::AreaRefusal::kNoMemory && shared->live &&
        shared->handlers.on_refused) {
      shared->handlers.on_refused();
    }
  });
}

}  // namespace

DocumentWindow::DocumentWindow(toolkit::Application &application,
                               Handlers handlers)
    : application_(&application),
      shared_(std::make_shared<Shared>(std::move(handlers))) {}

// The toolkit owns the window and destroys it when the loop ends; its handlers
// reach only `shared_`, which this stops them using.
DocumentWindow::~DocumentWindow() { shared_->live = false; }

DocumentWindow::Opened DocumentWindow::Open(const std::string &title,
                                            std::string_view text) {
  auto made =
      application_->CreateWindow(title, kWindowSize, kWindowMinimum, true);
  if (!made) {
    return Opened::kNoWindow;
  }
  window_ = &made->get();
  WatchWindow(*window_, shared_);
  const auto content =
      window_->SetContent(std::make_unique<toolkit::TextArea>(*application_));
  if (!content) {
    Close();
    return Opened::kNoWindow;
  }
  toolkit::TextArea &area = content->get();
  shared_->area = &area;
  WatchArea(area, shared_);
  const auto set = area.SetText(text);
  if (!set) {
    Close();
    return set.error() == toolkit::Error::kTextInvalid ? Opened::kNotText
                                                       : Opened::kNoMemory;
  }
  shared_->model.SetSaved(*set);
  return Opened::kOpened;
}

void DocumentWindow::SetTitle(const std::string &title) {
  if (window_ != nullptr) {
    Ignore(window_->SetTitle(title));
  }
}

void DocumentWindow::Raise() {
  if (window_ != nullptr) {
    Ignore(window_->Raise());
  }
}

void DocumentWindow::Close() {
  if (window_ == nullptr) {
    return;
  }
  window_->Close();
  window_ = nullptr;
  shared_->area = nullptr;
  PostClosed(*application_, shared_);
}

toolkit::AreaText DocumentWindow::Text() const {
  return shared_->area != nullptr ? shared_->area->Text() : toolkit::AreaText();
}

void DocumentWindow::SetEnding(Ending ending) {
  shared_->model.SetEnding(ending);
}

Ending DocumentWindow::LineEnding() const {
  return shared_->model.LineEnding();
}

void DocumentWindow::Saved(toolkit::AreaText text) {
  shared_->model.SetSaved(std::move(text));
}

}  // namespace solibre::texteditor
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
