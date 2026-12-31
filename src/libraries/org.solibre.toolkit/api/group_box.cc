// jscpd:ignore-start (each file names the headers it uses, as the include check
// asks)
#include <solibre/toolkit/group_box.h>

#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include <solibre/toolkit/error.h>
#include <solibre/toolkit/label.h>
#include <solibre/toolkit/row.h>
#include <solibre/toolkit/widget.h>
// jscpd:ignore-end

#include "content_slot.h"
#include "core/edits.h"
#include "core/looks.h"
#include "core/node_state.h"
#include "core/widget_node.h"
#include "parts.h"
#include "sidebar_parts.h"

namespace solibre::toolkit {

namespace {

// Whether `title` is a title, or there is none.
bool TitleOk(const std::optional<std::string> &title) {
  return !title || detail::RowTitleOk(*title);
}

}  // namespace

GroupBox::GroupBox()
    : Widget(std::make_unique<detail::WidgetNode>(
          detail::Kind::kBox, detail::BoxLook(detail::Axis::kColumn))),
      title_row_(std::make_unique<Row>()),
      title_label_(std::make_unique<Label>("")),
      slot_(std::make_unique<detail::ContentSlot>()) {
  NameClass("GroupBox");
  Ignore(detail::Parts::Join(*this, *title_row_));
  Ignore(detail::Parts::Join(*title_row_, *title_label_));
  Ignore(detail::Parts::Join(*this, slot_->Box()));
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
    const std::optional<std::string> &title) {
  if (!TitleOk(title)) {
    return std::unexpected(Error::kOutOfRange);
  }
  title_ = title;
  Ignore(title_label_->SetText(title.value_or("")));
  // Gives way to a name `SetLabel` gave.
  Ignore(detail::edit::SetButtonLabel(Node().State(), title.value_or("")));
  // A row is a box, which can always be hidden.
  Ignore(detail::Parts::Hide(*title_row_, !title));
  return {};
}

const std::optional<std::string> &GroupBox::Title() const { return title_; }

std::expected<std::reference_wrapper<Widget>, Error> GroupBox::Place(
    std::unique_ptr<Widget> content) {
  return slot_->Set(std::move(content));
}

}  // namespace solibre::toolkit
