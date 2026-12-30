#include "sidebar_strip.h"

// jscpd:ignore-start (each file names the headers it uses, as the include check
// asks)
#include <algorithm>
#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/button.h>
#include <solibre/toolkit/column.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/separator.h>
#include <solibre/toolkit/sidebar_list.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/widget.h>
// jscpd:ignore-end

#include "parts.h"
#include "sidebar_parts.h"

// The numbers are the stock look of R17.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace solibre::toolkit::detail {

namespace {

constexpr int kButtonWidth = 40;

}  // namespace

SidebarStrip::SidebarStrip(Application &application, Column &column,
                           const Widget &beside)
    : application_(&application), column_(&column), beside_(&beside) {
  Ignore(column_->SetAlign(Align::kCentre));
  Ignore(column_->SetPadding(Metric::Units(4), Metric::Units(0),
                             Metric::Units(4), Metric::Units(0)));
  Ignore(column_->SetGap(Metric::Units(2)));
}

void SidebarStrip::Set(
    const std::vector<StripRow> &rows,
    std::function<void(const StripRow &, const Widget &)> clicked) {
  clicked_ = std::move(clicked);
  column_->Clear();
  entries_.clear();
  for (const StripRow &row : rows) {
    if (row.kind == StripKind::kSeparator || !row.icon) {
      auto line = std::make_unique<Separator>();
      Ignore(line->SetWidth(Length::Units(kStripWidth)));
      Ignore(column_->Add(std::move(line)));
      continue;
    }
    auto button = MakeIconButton(*application_, *row.icon, kButtonWidth);
    Ignore(Parts::Tooltip(*button, row.title, beside_));
    const std::size_t at = entries_.size();
    button->OnClicked([this, at] { Click(at); });
    const auto added = column_->Add(std::move(button));
    if (added) {
      entries_.push_back({.row = row, .button = &added->get()});
    }
  }
}

void SidebarStrip::Fill(const std::function<bool(const StripRow &)> &filled) {
  for (const Entry &entry : entries_) {
    Ignore(
        entry.button->SetFill(filled(entry.row) ? kRowFillSelected : kRowFill));
  }
}

const Widget *SidebarStrip::SearchButton() const {
  const auto found = std::ranges::find_if(entries_, [](const Entry &entry) {
    return entry.row.kind == StripKind::kSearch;
  });
  return found == entries_.end() ? nullptr : found->button;
}

void SidebarStrip::Click(std::size_t at) const {
  // Copies, as the handler may set the strip's rows again.
  const StripRow row = entries_.at(at).row;
  const Widget &button = *entries_.at(at).button;
  if (const auto handler = clicked_) {
    handler(row, button);
  }
}

}  // namespace solibre::toolkit::detail
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
