#include "path_bar.h"

#include <cstddef>
#include <memory>
#include <string>
#include <utility>
#include <vector>

// jscpd:ignore-start (each file names the toolkit headers it uses; toolkit.h
// lists all)
#include <solibre/toolkit/application.h>
#include <solibre/toolkit/button.h>
#include <solibre/toolkit/container.h>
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
// and `›` between them; the last crumb is the shown folder, whose button
// does nothing (R14).
void PathBar::Refresh() {
  if (bar_ == nullptr) {
    return;
  }
  bar_->Clear();
  const std::vector<Crumb> crumbs = browser_->Crumbs();
  for (std::size_t index = 0; index < crumbs.size(); ++index) {
    const Crumb &crumb = crumbs[index];
    if (index != 0) {
      Ignore(bar_->Add(BodyLabel(kSeparator, kSecondary)));
    }
    if (crumb.folder.empty()) {
      Ignore(bar_->Add(BodyLabel(crumb.label, kSecondary)));
      continue;
    }
    auto button = std::make_unique<toolkit::Button>(crumb.label);
    if (index + 1 != crumbs.size()) {
      button->OnClicked([this, folder = crumb.folder] {
        static_cast<void>(browser_->ShowFolder(folder));
        // After this handler: the owner may refresh the bar, which destroys it.
        application_->Post([this] {
          if (on_navigated_) {
            on_navigated_();
          }
        });
      });
    }
    Ignore(bar_->Add(std::move(button)));
  }
}

}  // namespace solibre::files
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
