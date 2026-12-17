#include "about_view.h"

#include <functional>
#include <memory>
#include <string>
#include <utility>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/column.h>
#include <solibre/toolkit/desktop.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/label.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/window.h>

#include "core/about_content.h"

namespace solibre::desktop {

using toolkit::Ignore;

namespace {

// The window's size, in units: About windows can't be resized.
constexpr int kAboutWidth = 320;
constexpr int kAboutHeight = 220;

// Adds a label of `text` to `root`, in the font role `font` and the colour
// role `colour`.
void AddText(toolkit::Column &root, const std::string &text, const char *font,
             const char *colour) {
  if (auto label = toolkit::Label::Styled(text, font, colour)) {
    Ignore(root.Add(*std::move(label)));
  }
}

}  // namespace

AboutView::AboutView(toolkit::Application &application,
                     toolkit::Desktop &desktop, std::function<void()> closed)
    : application_(&application),
      desktop_(&desktop),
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
  AddText(root->get(), content.heading, "font.title", "text.title");
  for (const std::string &line : content.lines) {
    AddText(root->get(), line, "font.body", "text.secondary");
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
