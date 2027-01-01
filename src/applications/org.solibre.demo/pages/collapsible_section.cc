// The Collapsible section section: content that a header shows and hides.
#include "pages/collapsible_section.h"

// jscpd:ignore-start (each file names the headers it uses)
#include <expected>
#include <functional>
#include <memory>
#include <string>
#include <utility>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/checkbox.h>
#include <solibre/toolkit/collapsible_section.h>
#include <solibre/toolkit/column.h>
#include <solibre/toolkit/container.h>
#include <solibre/toolkit/label.h>
#include <solibre/toolkit/text_field.h>

#include "core/demo_state.h"
#include "demo_result.h"
#include "pages/section.h"
// jscpd:ignore-end

namespace solibre::demo {
namespace {

using toolkit::AddTo;
using toolkit::Checkbox;
using toolkit::CollapsibleSection;
using toolkit::Column;
using toolkit::Label;
using toolkit::TextField;

// Adds to `section` an expanded section titled `title` with no content.
Result<std::reference_wrapper<CollapsibleSection>> AddCollapsible(
    toolkit::Application &application, Column &section,
    const std::string &title) {
  auto made = CollapsibleSection::Make(application, title);
  if (!made) {
    return std::unexpected(made.error());
  }
  return AddTo(section, std::move(*made));
}

// Adds `Details`, which holds a text field that takes no first focus.
Result<std::reference_wrapper<CollapsibleSection>> AddDetails(
    toolkit::Application &application, Column &section) {
  const auto details = AddCollapsible(application, section, "Details");
  if (!details) {
    return details;
  }
  const auto field = details->get().SetContent(std::make_unique<TextField>());
  if (!field) {
    return std::unexpected(field.error());
  }
  field->get().SetFirstFocus(false);
  return details;
}

// What the caption says of `Details`.
std::string Said(bool expanded) {
  return DemoState::Caption("Details", expanded ? "expanded" : "collapsed");
}

// Adds the caption that says whether `details` is expanded.
Result<void> AddDetailsCaption(Column &section, CollapsibleSection &details) {
  const auto caption = AddCaption(section, Said(details.IsExpanded()));
  if (!caption) {
    return std::unexpected(caption.error());
  }
  Label *const said = &caption->get();
  details.OnToggled([said](bool expanded) {
    [[maybe_unused]] const auto set = said->SetText(Said(expanded));
  });
  return {};
}

// Adds `More options`, collapsed, which holds a checkbox.
Result<void> AddMore(toolkit::Application &application, Column &section) {
  const auto more = AddCollapsible(application, section, "More options");
  if (!more) {
    return std::unexpected(more.error());
  }
  const auto choice = more->get().SetContent(
      std::make_unique<Checkbox>("Show advanced options"));
  if (!choice) {
    return std::unexpected(choice.error());
  }
  more->get().SetExpanded(false);
  return {};
}

}  // namespace

Result<void> AddCollapsibleSections(toolkit::Application &application,
                                    Column &section) {
  const auto details = AddDetails(application, section);
  if (!details) {
    return std::unexpected(details.error());
  }
  if (const auto more = AddMore(application, section); !more) {
    return more;
  }
  return AddDetailsCaption(section, details->get());
}

}  // namespace solibre::demo
