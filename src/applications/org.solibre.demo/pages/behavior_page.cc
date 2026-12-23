#include "pages/behavior_page.h"

#include <chrono>
#include <memory>
#include <string>

// jscpd:ignore-start (the pages share the toolkit headers they all use)
#include <solibre/toolkit/button.h>
#include <solibre/toolkit/column.h>
#include <solibre/toolkit/container.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/label.h>
#include <solibre/toolkit/undo_stack.h>
// jscpd:ignore-end

#include "core/demo_state.h"
#include "demo_result.h"
#include "pages/page_host.h"
#include "pages/section.h"

// The texts are the Behavior page's own, as the spec gives them.
namespace solibre::demo {
namespace {

using toolkit::AddTo;
using toolkit::All;
using toolkit::Button;
using toolkit::Column;
using toolkit::FirstError;
using toolkit::Label;

constexpr std::chrono::seconds kFreeze{10};

// Sets the count to `to`, as a step of the window's undo stack that sets it
// back, and shows it in `clicks` and in whatever watches the count.
void ChangeCount(const std::shared_ptr<PageHost> &host, Label *clicks, int to) {
  const int before = host->State().Count();
  const auto kept =
      host->Win().UndoStack().Register("Count", [host, clicks, before] {
        ChangeCount(host, clicks, before);
        return toolkit::UndoResult::kChanged;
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

}  // namespace

Result<BuiltPage> BuildBehaviorPage(const std::shared_ptr<PageHost> &host) {
  auto page = PageBuilder::Make("Behavior");
  if (!page) {
    return std::unexpected(page.error());
  }
  if (const auto built = All({InSection(*page, "Freeze",
                                        [&host](Column &section) {
                                          return AddFreeze(host, section);
                                        }),
                              InSection(*page, "Count",
                                        [&host](Column &section) {
                                          return AddCount(host, section);
                                        }),
                              InSection(*page, "Reflow", AddReflow)});
      !built) {
    return std::unexpected(built.error());
  }
  return page->Finish();
}

}  // namespace solibre::demo
