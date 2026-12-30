#include "pages/behavior_page.h"

#include <chrono>
#include <expected>
#include <memory>
#include <string>
#include <utility>

// jscpd:ignore-start (the pages share the toolkit headers they all use)
#include <solibre/toolkit/button.h>
#include <solibre/toolkit/checkbox.h>
#include <solibre/toolkit/column.h>
#include <solibre/toolkit/container.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/label.h>
#include <solibre/toolkit/radio_group.h>
#include <solibre/toolkit/switch.h>
#include <solibre/toolkit/text_field.h>
#include <solibre/toolkit/types.h>
#include <solibre/undo/undo_stack.h>
// jscpd:ignore-end

#include "core/demo_state.h"
#include "core/pages.h"
#include "demo_result.h"
#include "pages/page_host.h"
#include "pages/section.h"

// The texts are the Behavior page's own, as the spec gives them.
namespace solibre::demo {
namespace {

using toolkit::AddTo;
using toolkit::All;
using toolkit::Button;
using toolkit::Checkbox;
using toolkit::Column;
using toolkit::FirstError;
using toolkit::Label;
using toolkit::RadioGroup;
using toolkit::Switch;
using toolkit::TextField;

constexpr std::chrono::seconds kFreeze{10};
// The padding of the bordered column of the Disabled container section.
constexpr int kGroupPadding = 12;

// Sets the count to `to`, as a step of the window's undo stack that sets it
// back, and shows it in `clicks` and in whatever watches the count.
void ChangeCount(const std::shared_ptr<PageHost> &host, Label *clicks, int to) {
  const int before = host->State().Count();
  const auto kept =
      host->Win().UndoStack().Register("Count", [host, clicks, before] {
        ChangeCount(host, clicks, before);
        return undo::UndoResult::kChanged;
      });
  if (!kept) {
    return;
  }
  host->State().SetCount(to);
  toolkit::Ignore(
      clicks->SetText(DemoState::Caption("Clicks", std::to_string(to))));
  host->CountChanged(to);
}

// The Freeze section: a button that blocks the app, and what stays alive.
Result<void> AddFreeze(const std::shared_ptr<PageHost> &host, Column &section) {
  const auto freeze = AddButton(section, "Freeze for 10 seconds",
                                [host] { host->Freeze()(kFreeze); });
  const auto caption = AddCaption(section,
                                  "Hover, scrolling and typing on this page go "
                                  "on while the app is frozen.");
  if (const auto failed = FirstError(freeze, caption)) {
    return std::unexpected(*failed);
  }
  return {};
}

// The Count section: a button, the clicks it counted and how to undo them.
Result<void> AddCount(const std::shared_ptr<PageHost> &host, Column &section) {
  const auto line = AddLine(section);
  if (!line) {
    return std::unexpected(line.error());
  }
  const auto count = AddTo(line->get(), std::make_unique<Button>("Count"));
  const auto clicks =
      AddTo(line->get(), std::make_unique<Label>(DemoState::Caption(
                             "Clicks", std::to_string(host->State().Count()))));
  const auto caption =
      AddCaption(section, "Super+Z undoes it and Super+Shift+Z redoes it.");
  if (const auto failed = FirstError(count, clicks, caption)) {
    return std::unexpected(*failed);
  }
  Label *const shown = &clicks->get();
  count->get().OnClicked(
      [host, shown] { ChangeCount(host, shown, host->State().Count() + 1); });
  return count->get().SetShrink(0);
}

// The Reflow section: a paragraph that wraps as the window resizes.
Result<void> AddReflow(Column &section) {
  const auto text = AddParagraph(
      section,
      "This window is laid out, drawn and animated by its scene worker, so it "
      "keeps working when the app is busy. Resize it to see this text reflow.");
  if (!text) {
    return std::unexpected(text.error());
  }
  return {};
}

// The Linked label section: a label linked to a field, and a switch on the
// line below that turns the field off (toolkit-polish R39).
Result<void> AddLinkedLabel(Column &section) {
  const auto line = AddLine(section);
  if (!line) {
    return std::unexpected(line.error());
  }
  const auto name = AddTo(line->get(), std::make_unique<Label>("Name"));
  const auto field = AddTo(line->get(), std::make_unique<TextField>());
  const auto enabled =
      AddTo(section, std::make_unique<Switch>("Field enabled"));
  if (const auto failed = FirstError(name, field, enabled)) {
    return std::unexpected(*failed);
  }
  TextField *const input = &field->get();
  input->SetFirstFocus(false);
  enabled->get().OnFlipped(
      [input](bool on) { toolkit::Ignore(input->SetEnabled(on)); });
  return All({name->get().SetShrink(0), name->get().SetFor(*input),
              input->SetPlaceholder("Your name"), enabled->get().SetOn(true),
              enabled->get().SetAlignSelf(toolkit::AlignSelf::kStart)});
}

// The Disabled container section: a switch that disables a whole column
// (toolkit-polish R39).
Result<void> AddDisabledContainer(Column &section) {
  const auto enabled =
      AddTo(section, std::make_unique<Switch>("Group enabled"));
  const auto group = AddTo(section, std::make_unique<Column>());
  auto speeds = RadioGroup::Make({"Standard", "Express"});
  if (!speeds) {
    return std::unexpected(speeds.error());
  }
  if (const auto failed = FirstError(enabled, group)) {
    return std::unexpected(*failed);
  }
  Column &column = group->get();
  const auto shipping = AddTo(column, std::make_unique<Label>("Shipping"));
  const auto gift = AddTo(column, std::make_unique<Checkbox>("Gift wrap"));
  // The radio group comes before the field, as the spec's column lists them.
  const auto radios = AddTo(column, std::move(*speeds));
  const auto postcode = AddTo(column, std::make_unique<TextField>());
  const auto apply = AddTo(column, std::make_unique<Button>("Apply"));
  if (const auto failed = FirstError(shipping, gift, radios, postcode, apply)) {
    return std::unexpected(*failed);
  }
  postcode->get().SetFirstFocus(false);
  Column *const disabled = &column;
  enabled->get().OnFlipped(
      [disabled](bool on) { toolkit::Ignore(disabled->SetEnabled(on)); });
  return All({column.SetBorder("field.border", 1),
              column.SetPadding(toolkit::Metric::Units(kGroupPadding)),
              postcode->get().SetPlaceholder("Postcode"),
              enabled->get().SetAlignSelf(toolkit::AlignSelf::kStart),
              enabled->get().SetOn(false), column.SetEnabled(false),
              column.SetAlignSelf(toolkit::AlignSelf::kStart)});
}

}  // namespace

Result<BuiltPage> BuildBehaviorPage(const PageSpec &spec,
                                    const std::shared_ptr<PageHost> &host) {
  return BuildSections(spec, [&](PageBuilder &page) {
    return All({InSection(page,
                          [&host](Column &section) {
                            return AddFreeze(host, section);
                          }),
                InSection(page,
                          [&host](Column &section) {
                            return AddCount(host, section);
                          }),
                InSection(page, AddReflow), InSection(page, AddLinkedLabel),
                InSection(page, AddDisabledContainer)});
  });
}

}  // namespace solibre::demo
