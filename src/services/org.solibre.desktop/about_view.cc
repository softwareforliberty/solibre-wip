#include "about_view.h"

#include <functional>
#include <memory>
#include <string>
#include <utility>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/column.h>
#include <solibre/toolkit/desktop.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/window.h>

#include "core/about_content.h"
#include "view_support.h"

namespace solibre::desktop {

namespace {

// The window's size, in units: About windows can't be resized.
constexpr int kAboutWidth = 320;
constexpr int kAboutHeight = 220;

}  // namespace

AboutView::AboutView(toolkit::Application &application,
                     toolkit::Desktop &desktop, std::string own_bundle,
                     std::function<void()> closed)
    : application_(&application),
      desktop_(&desktop),
      own_bundle_(std::move(own_bundle)),
      closed_(std::move(closed)) {}

bool AboutView::Show(const AboutContent &content) {
  Close();
  const toolkit::Size size{kAboutWidth, kAboutHeight};
  auto made = application_->CreateWindow(content.title, size,
                                         {.resizable = false, .minimum = size});
  if (!made) {
    return false;
  }
  window_ = &made->get();
  window_->OnClose([this] {
    window_ = nullptr;
    closed_();
    return true;
  });
  const auto root = window_->SetContent(std::make_unique<toolkit::Column>());
  if (!root) {
    return false;
  }
  Ignore(root->get().SetFill("card.fill"));
  Ignore(root->get().SetGap(toolkit::Metric::Role("card.gap")));
  Ignore(root->get().SetJustify(toolkit::Justify::kCentre));
  Ignore(root->get().SetAlign(toolkit::Align::kCentre));
  if (content.app) {
    Ignore(root->get().Add(
        MakeIcon(*application_, content.bundle, content.icon, own_bundle_)));
  }
  Ignore(
      root->get().Add(MakeLabel(content.heading, "font.title", "text.title")));
  for (const std::string &line : content.lines) {
    Ignore(root->get().Add(MakeLabel(line, "font.body", "text.secondary")));
  }
  return true;
}

void AboutView::Raise() {
  if (window_ != nullptr) {
    Ignore(desktop_->RaiseWindow(*window_));
  }
}

void AboutView::Close() {
  if (window_ != nullptr) {
    window_->Close();
    window_ = nullptr;
  }
}

}  // namespace solibre::desktop
