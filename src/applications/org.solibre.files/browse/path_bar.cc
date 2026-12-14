#include "path_bar.h"

#include <memory>
#include <string>
#include <utility>

// jscpd:ignore-start (each file names the toolkit headers it uses; toolkit.h
// lists all)
#include <solibre/toolkit/application.h>
#include <solibre/toolkit/button.h>
#include <solibre/toolkit/container.h>
#include <solibre/toolkit/label.h>
#include <solibre/toolkit/row.h>
#include <solibre/toolkit/types.h>
// jscpd:ignore-end

#include "core/browser.h"
#include "folder_view.h"

// The sizes and names are the spec's path bar, in logical units.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace solibre::files {

namespace {

constexpr int kBarHeight = 32;
constexpr int kBarPadding = 8;
constexpr int kGap = 4;
constexpr const char *kSeparator = "\xE2\x80\xBA";
constexpr const char *kSecondary = "text.secondary";

// jscpd:ignore-start (the same few lines as the folder view's label)
// A label of `text` in the body font and a colour of the theme.
std::unique_ptr<toolkit::Label> MakeText(const std::string &text,
                                         const char *colour) {
  auto label = std::make_unique<toolkit::Label>(text);
  Ignore(label->SetFont("font.body"));
  Ignore(label->SetColour(colour));
  return label;
}
// jscpd:ignore-end

}  // namespace

PathBar::PathBar(toolkit::Application &application, Browser &browser,
                 Navigated on_navigated)
    : application_(&application),
      browser_(&browser),
      on_navigated_(std::move(on_navigated)) {}

bool PathBar::Build(toolkit::Container &container) {
  auto added = container.Add(std::make_unique<toolkit::Row>());
  if (!added) {
    return false;
  }
  bar_ = &added->get();
  Ignore(bar_->SetHeight(toolkit::Length::Units(kBarHeight)));
  Ignore(bar_->SetPadding(Units(0), Units(kBarPadding), Units(0),
                          Units(kBarPadding)));
  Ignore(bar_->SetGap(Units(kGap)));
  Ignore(bar_->SetAlign(toolkit::Align::kCentre));
  Refresh();
  return true;
}

// A button for each crumb that has a folder, `…` as a label for the others,
// and `›` between them.
void PathBar::Refresh() {
  if (bar_ == nullptr) {
    return;
  }
  bar_->Clear();
  bool first = true;
  for (const Crumb &crumb : browser_->Crumbs()) {
    if (!first) {
      Ignore(bar_->Add(MakeText(kSeparator, kSecondary)));
    }
    first = false;
    if (crumb.folder.empty()) {
      Ignore(bar_->Add(MakeText(crumb.label, kSecondary)));
      continue;
    }
    auto button = std::make_unique<toolkit::Button>(crumb.label);
    button->OnClicked([this, folder = crumb.folder] {
      static_cast<void>(browser_->ShowFolder(folder));
      // After this handler: the owner may refresh the bar, which destroys it.
      application_->Post([this] {
        if (on_navigated_) {
          on_navigated_();
        }
      });
    });
    Ignore(bar_->Add(std::move(button)));
  }
}

}  // namespace solibre::files
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
