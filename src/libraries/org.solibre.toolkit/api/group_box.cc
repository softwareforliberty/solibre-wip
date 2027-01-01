// The group box: an outlined box with a title over its content (basic-widgets
// R11 to R14).

// jscpd:ignore-start (each file names the headers it uses, as the include check
// asks)
#include <solibre/toolkit/group_box.h>

#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include <solibre/toolkit/box.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/label.h>
#include <solibre/toolkit/row.h>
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

namespace solibre::toolkit {

namespace {

// The space below the title, and inside the box's border.
constexpr int kTitleGap = 8;
constexpr int kBoxPadding = 12;

// Whether `title` is a title, or there is none.
bool TitleOk(const std::optional<std::string> &title) {
  return !title || detail::IsTitle(*title);
}

}  // namespace

GroupBox::GroupBox()
    : Widget(std::make_unique<detail::WidgetNode>(
          detail::Kind::kBox, detail::BoxLook(detail::Axis::kColumn))),
      title_row_(std::make_unique<Row>()),
      title_label_(std::make_unique<Label>("")),
      slot_(std::make_unique<detail::ContentSlot>()) {
  NameClass("GroupBox");
  Ignore(detail::edit::SetGap(Node().State(), Metric::Units(kTitleGap)));
  Ignore(detail::edit::SetAlign(Node().State(), Align::kStretch));
  Ignore(detail::Parts::Join(*this, *title_row_));
  Ignore(detail::Parts::Join(*title_row_, *title_label_));
  Ignore(title_label_->SetMaxLines(1));
  Ignore(title_label_->SetOverflow(Overflow::kEllipsis));
  Box &frame = slot_->Box();
  // A column, so that the content takes the box's width.
  Ignore(detail::Parts::Style(frame, detail::BoxLook(detail::Axis::kColumn)));
  Ignore(frame.SetAlign(Align::kStretch));
  Ignore(frame.SetGrow(1));
  Ignore(frame.SetPadding(Metric::Units(kBoxPadding)));
  Ignore(frame.SetBorder("card.border", 1));
  Ignore(frame.SetRadius(Metric::Role("card.radius")));
  Ignore(detail::Parts::Join(*this, frame));
}

GroupBox::~GroupBox() { LeaveParent(); }

std::expected<std::unique_ptr<GroupBox>, Error> GroupBox::Make(
    const std::optional<std::string> &title) {
  std::unique_ptr<GroupBox> box(new GroupBox());
  if (const auto titled = box->SetTitle(title); !titled) {
    return std::unexpected(titled.error());
  }
  return box;
}

std::expected<void, Error> GroupBox::SetTitle(
    std::optional<std::string> title) {
  if (!TitleOk(title)) {
    return std::unexpected(Error::kOutOfRange);
  }
  title_ = std::move(title);
  Ignore(title_label_->SetText(title_.value_or("")));
  // Gives way to a name `SetLabel` gave.
  Ignore(detail::edit::SetButtonLabel(Node().State(), title_.value_or("")));
  // A row is a box, which can always be hidden.
  Ignore(detail::Parts::Hide(*title_row_, !title_));
  return {};
}

const std::optional<std::string> &GroupBox::Title() const { return title_; }

std::expected<std::reference_wrapper<Widget>, Error> GroupBox::Place(
    std::unique_ptr<Widget> content) {
  return slot_->Set(std::move(content));
}

}  // namespace solibre::toolkit
