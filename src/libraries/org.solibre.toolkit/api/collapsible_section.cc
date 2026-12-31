// jscpd:ignore-start (each file names the headers it uses, as the include check
// asks)
#include <solibre/toolkit/collapsible_section.h>

#include <cstddef>
#include <expected>
#include <memory>
#include <string>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/button.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/sidebar_list.h>
#include <solibre/toolkit/stock_icon.h>
#include <solibre/toolkit/widget.h>
// jscpd:ignore-end

#include "core/display_text.h"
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

bool TitleOk(const std::string &title) {
  return !title.empty() && title.size() <= kMostTitle &&
         detail::IsDisplayText(title);
}

}  // namespace

CollapsibleSection::CollapsibleSection(Application &application)
    : Widget(std::make_unique<detail::WidgetNode>(
          detail::Kind::kBox, detail::BoxLook(detail::Axis::kColumn))),
      application_(&application),
      header_(detail::MakeRowButton(kRowPadding)) {
  NameClass("CollapsibleSection");
  Ignore(detail::Parts::Join(*this, *header_));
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

void CollapsibleSection::Show() {
  const StockIcon chevron =
      expanded_ ? StockIcon::kChevronDown : StockIcon::kChevronRight;
  Ignore(header_->SetContent(
      detail::MakeRowContent(*application_, title_, RowIcon::Stock(chevron))));
  Ignore(header_->Widget::SetLabel((expanded_ ? "Collapse " : "Expand ") +
                                   title_));
}

}  // namespace solibre::toolkit
