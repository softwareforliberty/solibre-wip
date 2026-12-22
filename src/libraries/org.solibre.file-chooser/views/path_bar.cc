#include <solibre/file-chooser/path_bar.h>

#include <cstddef>
#include <memory>
#include <string>
#include <utility>
#include <vector>

// jscpd:ignore-start (each file names the toolkit headers it uses; toolkit.h
// lists all)
#include <solibre/toolkit/application.h>
#include <solibre/toolkit/breadcrumb_bar.h>
#include <solibre/toolkit/container.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/row.h>
#include <solibre/toolkit/types.h>
// jscpd:ignore-end

#include <solibre/file-chooser/browser.h>

// The sizes are the spec's path bar, in logical units.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace solibre::filechooser {

using toolkit::Ignore;

namespace {

constexpr int kBarHeight = 32;
constexpr int kBarPadding = 8;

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
  toolkit::Row &row = added->get();
  Ignore(row.SetHeight(toolkit::Length::Units(kBarHeight)));
  Ignore(row.SetPadding(
      toolkit::Metric::Units(0), toolkit::Metric::Units(kBarPadding),
      toolkit::Metric::Units(0), toolkit::Metric::Units(kBarPadding)));
  Ignore(row.SetAlign(toolkit::Align::kCentre));
  auto bar = row.Add(std::make_unique<toolkit::BreadcrumbBar>());
  if (!bar) {
    return false;
  }
  bar_ = &bar->get();
  bar_->OnSegment([this](std::size_t index) { Clicked(index); });
  Refresh();
  return true;
}

// A segment for each folder; the bar elides the middle of a long path and
// does nothing for a click on the last, the shown folder (R14).
void PathBar::Refresh() {
  if (bar_ == nullptr) {
    return;
  }
  crumbs_ = browser_->Crumbs();
  std::vector<std::string> texts;
  texts.reserve(crumbs_.size());
  for (const Crumb &crumb : crumbs_) {
    texts.push_back(crumb.label);
  }
  Ignore(bar_->SetSegments(std::move(texts)));
}

void PathBar::Clicked(std::size_t index) {
  if (index >= crumbs_.size()) {
    return;
  }
  static_cast<void>(browser_->ShowFolder(crumbs_[index].folder));
  // After this handler: the owner may refresh the bar.
  application_->Post([this] {
    if (on_navigated_) {
      on_navigated_();
    }
  });
}

}  // namespace solibre::filechooser
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
