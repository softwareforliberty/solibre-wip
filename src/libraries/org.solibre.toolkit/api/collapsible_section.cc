// The collapsible section: a header button over content it shows or hides
// (basic-widgets R15 to R19).

// jscpd:ignore-start (each file names the headers it uses, as the include check
// asks)
#include <solibre/toolkit/collapsible_section.h>

#include <cstddef>
#include <expected>
#include <functional>
#include <memory>
#include <string>
#include <utility>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/box.h>
#include <solibre/toolkit/button.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/sidebar_list.h>
#include <solibre/toolkit/stock_icon.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/widget.h>
// jscpd:ignore-end

#include "content_slot.h"
#include "core/display_text.h"
#include "core/edits.h"
#include "core/looks.h"
#include "core/node_state.h"
#include "core/widget_node.h"
#include "parts.h"
#include "sidebar_parts.h"

namespace solibre::toolkit {

namespace {

// The most bytes of a title, so that the header's name is never cut.
constexpr std::size_t kMostTitle = 128;
// The header is padded as a sidebar list's row is.
constexpr int kRowPadding = 8;
// The space between the header and the content.
constexpr int kContentGap = 8;

bool TitleOk(const std::string &title) {
  return !title.empty() && title.size() <= kMostTitle &&
         detail::IsDisplayText(title);
}

}  // namespace

CollapsibleSection::CollapsibleSection(Application &application)
    : Widget(std::make_unique<detail::WidgetNode>(
          detail::Kind::kBox, detail::BoxLook(detail::Axis::kColumn))),
      application_(&application),
      header_(detail::MakeRowButton(kRowPadding)),
      slot_(std::make_unique<detail::ContentSlot>()) {
  NameClass("CollapsibleSection");
  Ignore(detail::edit::SetGap(Node().State(), Metric::Units(kContentGap)));
  Ignore(detail::edit::SetAlign(Node().State(), Align::kStretch));
  Ignore(detail::Parts::Join(*this, *header_));
  header_->OnClicked([this] { Click(); });
  Box &frame = slot_->Box();
  // A column, so that the content takes the section's width.
  Ignore(detail::Parts::Style(frame, detail::BoxLook(detail::Axis::kColumn)));
  Ignore(frame.SetAlign(Align::kStretch));
  Ignore(detail::Parts::Join(*this, frame));
  // The ring setting is the header's, not the content's.
  Node().AddFocusNode(detail::Parts::Node(*header_).State());
}

CollapsibleSection::~CollapsibleSection() { LeaveParent(); }

std::expected<std::unique_ptr<CollapsibleSection>, Error>
CollapsibleSection::Make(Application &application, const std::string &title) {
  std::unique_ptr<CollapsibleSection> section(
      new CollapsibleSection(application));
  if (const auto titled = section->SetTitle(title); !titled) {
    return std::unexpected(titled.error());
  }
  return section;
}

std::expected<void, Error> CollapsibleSection::SetTitle(
    const std::string &title) {
  if (!TitleOk(title)) {
    return std::unexpected(Error::kOutOfRange);
  }
  title_ = title;
  Show();
  return {};
}

const std::string &CollapsibleSection::Title() const { return title_; }

void CollapsibleSection::SetExpanded(bool expanded) {
  expanded_ = expanded;
  Show();
}

bool CollapsibleSection::IsExpanded() const { return expanded_; }

void CollapsibleSection::OnToggled(std::function<void(bool)> handler) {
  on_toggled_ = std::move(handler);
}

std::expected<std::reference_wrapper<Widget>, Error> CollapsibleSection::Place(
    std::unique_ptr<Widget> content) {
  auto placed = slot_->Set(std::move(content));
  if (placed) {
    has_content_ = true;
    Show();
  }
  return placed;
}

void CollapsibleSection::Click() {
  // The toolkit passes on every click the worker reports.
  if (!IsEnabledInWindow()) {
    return;
  }
  SetExpanded(!expanded_);
  // Called last, on a copy, since it may destroy the section.
  const auto handler = on_toggled_;
  if (handler) {
    handler(expanded_);
  }
}

void CollapsibleSection::Show() {
  const StockIcon chevron =
      expanded_ ? StockIcon::kChevronDown : StockIcon::kChevronRight;
  Ignore(header_->SetContent(
      detail::MakeRowContent(*application_, title_, RowIcon::Stock(chevron))));
  Ignore(header_->Widget::SetLabel((expanded_ ? "Collapse " : "Expand ") +
                                   title_));
  // An empty box that showed would still take the gap under the header.
  slot_->Hide(!expanded_ || !has_content_);
}

}  // namespace solibre::toolkit
