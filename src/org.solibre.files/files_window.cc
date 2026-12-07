#include "files_window.h"

#include <expected>
#include <memory>
#include <string>
#include <utility>

// jscpd:ignore-start (each file names the toolkit headers it uses; toolkit.h
// lists all)
#include <solibre/toolkit/application.h>
#include <solibre/toolkit/button.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/label.h>
#include <solibre/toolkit/row.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/window.h>
// jscpd:ignore-end

#include "browse/core/browser.h"
#include "browse/core/files_ports.h"
#include "browse/folder_view.h"

// The sizes and names are the spec's Files window, in logical units.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace solibre::files {

namespace {

using toolkit::Align;
using toolkit::Length;
using toolkit::Metric;

constexpr toolkit::Size kWindowSize{720, 480};
constexpr toolkit::Size kWindowMinimum{480, 320};
constexpr int kToolbarHeight = 40;
constexpr int kToolbarPadding = 8;
constexpr int kGap = 8;

constexpr const char *kBackText = "\xE2\x80\xB9";
constexpr const char *kForwardText = "\xE2\x80\xBA";

// What a toolkit call that can fail gave, when the view goes on whatever it
// says: every value set here is the spec's own.
template <typename T>
void Ignore(const std::expected<T, toolkit::Error> & /*result*/) {}

Metric Units(int units) { return Metric::Units(units); }

// The toolbar's title, in the body font and the title colour.
std::unique_ptr<toolkit::Label> MakeTitle() {
  auto label = std::make_unique<toolkit::Label>("");
  Ignore(label->SetFont("font.body"));
  Ignore(label->SetColour("text.title"));
  return label;
}

}  // namespace

FilesWindow::FilesWindow(toolkit::Application &application,
                         FolderSource &source, std::string home,
                         Notify on_closed, Notify on_focused)
    : application_(&application),
      on_closed_(std::move(on_closed)),
      on_focused_(std::move(on_focused)),
      browser_(std::move(home), source),
      view_(application, browser_, application.BundleFolder()) {
  // A document is sent to the core, which finds the app that opens it.
  view_.OnActivated([this](const std::string &path) {
    Ignore(application_->OpenDocument(path));
  });
  view_.OnShown([this] { ShowBrowser(); });
}

bool FilesWindow::Open() {
  auto made = application_->CreateWindow(browser_.Title(), kWindowSize,
                                         kWindowMinimum, true);
  if (!made) {
    return false;
  }
  window_ = &made->get();
  window_->OnClose([this] {
    // The window goes at the end of this turn; its owner is told after it,
    // once, however the close came.
    if (window_ == nullptr) {
      return true;
    }
    window_ = nullptr;
    view_.Close();
    application_->Post([this] { on_closed_(*this); });
    return true;
  });
  window_->OnKey([this](const toolkit::Key &key) { view_.OnKey(key); });
  window_->OnFocused([this](bool focused) {
    if (focused) {
      on_focused_(*this);
    }
  });
  const auto root = window_->SetContent(std::make_unique<toolkit::Row>());
  if (!root) {
    return false;
  }
  Ignore(root->get().SetAlign(Align::kStretch));
  if (!view_.Build(root->get())) {
    return false;
  }
  BuildToolbar();
  view_.Refresh();
  return true;
}

void FilesWindow::Close() {
  if (window_ != nullptr) {
    window_->Close();
    window_ = nullptr;
    view_.Close();
    application_->Post([this] { on_closed_(*this); });
  }
}

// Back, Forward and the title, 40 high, above the content.
void FilesWindow::BuildToolbar() {
  auto added = view_.Main().Add(std::make_unique<toolkit::Row>());
  if (!added) {
    return;
  }
  toolkit::Row &bar = added->get();
  Ignore(bar.SetHeight(Length::Units(kToolbarHeight)));
  Ignore(bar.SetPadding(Units(0), Units(kToolbarPadding), Units(0),
                        Units(kToolbarPadding)));
  Ignore(bar.SetGap(Units(kGap)));
  Ignore(bar.SetAlign(Align::kCentre));
  auto back = std::make_unique<toolkit::Button>(kBackText);
  back->OnClicked([this] {
    browser_.Back();
    view_.RefreshAfter();
  });
  auto forward = std::make_unique<toolkit::Button>(kForwardText);
  forward->OnClicked([this] {
    browser_.Forward();
    view_.RefreshAfter();
  });
  if (const auto button = bar.Add(std::move(back))) {
    back_ = &button->get();
  }
  if (const auto button = bar.Add(std::move(forward))) {
    forward_ = &button->get();
  }
  if (const auto title = bar.Add(MakeTitle())) {
    title_ = &title->get();
  }
}

// The title, the window's title and the buttons follow the browser (R54).
void FilesWindow::ShowBrowser() {
  if (window_ == nullptr || title_ == nullptr || back_ == nullptr ||
      forward_ == nullptr) {
    return;
  }
  const std::string title = browser_.Title();
  Ignore(title_->SetText(title));
  Ignore(window_->SetTitle(title));
  Ignore(back_->SetEnabled(browser_.CanGoBack()));
  Ignore(forward_->SetEnabled(browser_.CanGoForward()));
}

}  // namespace solibre::files
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
