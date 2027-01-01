// The Group box section: controls that belong together, under a title.
#include "pages/group_box_section.h"

// jscpd:ignore-start (each file names the headers it uses)
#include <expected>
#include <functional>
#include <memory>
#include <string>
#include <utility>

#include <solibre/toolkit/checkbox.h>
#include <solibre/toolkit/column.h>
#include <solibre/toolkit/container.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/group_box.h>
#include <solibre/toolkit/text_field.h>
#include <solibre/toolkit/types.h>

#include "demo_result.h"
// jscpd:ignore-end

namespace solibre::demo {
namespace {

using toolkit::AddTo;
using toolkit::AlignSelf;
using toolkit::Checkbox;
using toolkit::Column;
using toolkit::FirstError;
using toolkit::GroupBox;
using toolkit::TextField;

// Adds to `section` a group box titled `title` that holds a checkbox
// `Gift wrap` and a text field, which takes no first focus.
Result<std::reference_wrapper<GroupBox>> AddGroup(Column &section,
                                                  const std::string &title) {
  auto made = GroupBox::Make(title);
  if (!made) {
    return std::unexpected(made.error());
  }
  const auto group = AddTo(section, std::move(*made));
  if (!group) {
    return group;
  }
  const auto content = group->get().SetContent(std::make_unique<Column>());
  if (!content) {
    return std::unexpected(content.error());
  }
  const auto gift =
      AddTo(content->get(), std::make_unique<Checkbox>("Gift wrap"));
  const auto field = AddTo(content->get(), std::make_unique<TextField>());
  if (const auto failed = FirstError(gift, field)) {
    return std::unexpected(*failed);
  }
  field->get().SetFirstFocus(false);
  // A column leaves a field no width of its own unless it stretches.
  if (const auto aligned = field->get().SetAlignSelf(AlignSelf::kStretch);
      !aligned) {
    return std::unexpected(aligned.error());
  }
  return group;
}

}  // namespace

Result<void> AddGroupBoxes(Column &section) {
  const auto shipping = AddGroup(section, "Shipping");
  const auto billing = AddGroup(section, "Billing");
  if (const auto failed = FirstError(shipping, billing)) {
    return std::unexpected(*failed);
  }
  return billing->get().SetEnabled(false);
}

}  // namespace solibre::demo
