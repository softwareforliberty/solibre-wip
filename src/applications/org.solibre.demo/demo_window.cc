#include "demo_window.h"

#include <chrono>
#include <cstdint>
#include <expected>
#include <functional>
#include <initializer_list>
#include <memory>
#include <optional>
#include <string>
#include <utility>

// jscpd:ignore-start (the demo names the toolkit headers it uses; toolkit.h
// lists all)
#include <solibre/toolkit/application.h>
#include <solibre/toolkit/button.h>
#include <solibre/toolkit/column.h>
#include <solibre/toolkit/container.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/label.h>
#include <solibre/toolkit/list.h>
#include <solibre/toolkit/progress_bar.h>
#include <solibre/toolkit/row.h>
#include <solibre/toolkit/tab_view.h>
#include <solibre/toolkit/text_field.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/undo_stack.h>
#include <solibre/toolkit/widget.h>
// jscpd:ignore-end

#include "core/demo_state.h"
#include "parts_page.h"

// The numbers and texts are the demo window's own, as the spec gives them, in
// logical units.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace solibre::demo {
namespace {

using toolkit::Align;
using toolkit::Button;
using toolkit::Column;
using toolkit::Container;
using toolkit::Error;
using toolkit::Label;
using toolkit::Length;
using toolkit::List;
using toolkit::Metric;
using toolkit::Overflow;
using toolkit::ProgressBar;
using toolkit::Row;
using toolkit::Size;
using toolkit::TextField;
using toolkit::Widget;
using toolkit::Wrap;

using toolkit::AddTo;
using toolkit::All;
using toolkit::FirstError;

template <typename T>
using Result = std::expected<T, Error>;

constexpr Size kWindowSize{560, 640};
constexpr Size kWindowMinimum{360, 480};
constexpr int kFieldWidth = 160;
constexpr int kProgressHeight = 6;
constexpr int kRowHeight = 28;
constexpr int kRowCount = 1000;
constexpr std::chrono::seconds kFreeze{10};
constexpr const char *kFreezeLabel = "Freeze for 10 seconds";

// The text of the paragraph, whose Hebrew and Arabic words read right to left.
constexpr const char *kParagraph =
    "This window is laid out, drawn and animated by its scene worker, so it "
    "keeps working when the app is busy. Resize it to see this text reflow. "
    "Hebrew \xD7\xA9\xD7\x9C\xD7\x95\xD7\x9D and Arabic "
    "\xD9\x85\xD8\xB1\xD8\xAD\xD8\xA8\xD8\xA7 read right to left.";

std::string ClicksText(int count) { return "Clicks: " + std::to_string(count); }

// The heading and the paragraph under it.
Result<void> AddHeadings(Container &root) {
  const auto heading = AddTo(root, std::make_unique<Label>("Toolkit demo"));
  const auto paragraph = AddTo(root, std::make_unique<Label>(kParagraph));
  if (const auto failed = FirstError(heading, paragraph)) {
    return std::unexpected(*failed);
  }
  return All({heading->get().SetFont("font.title"),
              heading->get().SetColour("text.title"),
              paragraph->get().SetColour("text.secondary"),
              paragraph->get().SetWrap(Wrap::kWords)});
}

// The field and its echo, then the digits field.
Result<void> AddInputs(Container &root) {
  const auto field = AddTo(root, std::make_unique<TextField>());
  const auto echo = AddTo(root, std::make_unique<Label>(DemoState::Echo("")));
  const auto digits = AddTo(root, std::make_unique<TextField>());
  if (const auto failed = FirstError(field, echo, digits)) {
    return std::unexpected(*failed);
  }
  Label *const echo_label = &echo->get();
  field->get().OnEdited(
      [echo_label](const std::string &text) -> std::optional<std::string> {
        [[maybe_unused]] const auto set =
            echo_label->SetText(DemoState::Echo(text));
        return std::nullopt;
      });
  // The edit becomes the digits it holds: the field is set to them, which the
  // toolkit sends with the edit's serial.
  digits->get().OnEdited(
      [](const std::string &text) -> std::optional<std::string> {
        return DemoState::Digits(text);
      });
  return All({field->get().SetPlaceholder("Type something"),
              echo_label->SetColour("text.secondary"),
              echo_label->SetMaxLines(1),
              echo_label->SetOverflow(Overflow::kEllipsis),
              digits->get().SetPlaceholder("Digits only"),
              digits->get().SetWidth(Length::Units(kFieldWidth))});
}

// The row of the count button, its count and a button that is disabled; the
// button's handler is `on_count`, and the label of the count is `clicks`.
Result<void> AddButtons(Container &root, const DemoState &state,
                        std::function<void()> on_count, Label *&clicks) {
  const auto row = AddTo(root, std::make_unique<Row>());
  if (!row) {
    return std::unexpected(row.error());
  }
  Row &buttons = row->get();
  const auto count = AddTo(buttons, std::make_unique<Button>("Count"));
  const auto shown =
      AddTo(buttons, std::make_unique<Label>(ClicksText(state.Count())));
  const auto disabled = AddTo(buttons, std::make_unique<Button>("Disabled"));
  if (const auto failed = FirstError(count, shown, disabled)) {
    return std::unexpected(*failed);
  }
  clicks = &shown->get();
  count->get().OnClicked(std::move(on_count));
  return All({buttons.SetGap(Metric::Role("card.gap")),
              buttons.SetAlign(Align::kCentre), count->get().SetShrink(0),
              shown->get().SetShrink(0), disabled->get().SetShrink(0),
              disabled->get().SetEnabled(false)});
}

// The row of the button that blocks the event loop.
Result<void> AddFreeze(Container &root, const DemoWindow::Sleep &sleep) {
  const auto row = AddTo(root, std::make_unique<Row>());
  if (!row) {
    return std::unexpected(row.error());
  }
  const auto freeze = AddTo(row->get(), std::make_unique<Button>(kFreezeLabel));
  if (!freeze) {
    return std::unexpected(freeze.error());
  }
  freeze->get().OnClicked([sleep] { sleep(kFreeze); });
  return freeze->get().SetShrink(0);
}

// The progress bar, and the list of a thousand rows that takes the rest.
Result<void> AddProgressAndList(Container &root) {
  const auto progress = AddTo(root, std::make_unique<ProgressBar>());
  const auto list = AddTo(root, std::make_unique<List>());
  if (const auto failed = FirstError(progress, list)) {
    return std::unexpected(*failed);
  }
  list->get().SetRowBuilder([](std::uint32_t row) -> std::unique_ptr<Widget> {
    return std::make_unique<Label>("Row " + std::to_string(row + 1));
  });
  return All({progress->get().SetHeight(Length::Units(kProgressHeight)),
              list->get().SetRowCount(kRowCount),
              list->get().SetRowHeight(kRowHeight), list->get().SetGrow(1)});
}

}  // namespace

std::expected<std::unique_ptr<DemoWindow>, Error> DemoWindow::Make(
    toolkit::Application &application, Sleep sleep) {
  // The constructor is private, so make_unique cannot call it.
  std::unique_ptr<DemoWindow> demo(new DemoWindow(std::move(sleep)));
  if (const auto built = demo->Build(application); !built) {
    return std::unexpected(built.error());
  }
  return demo;
}

Result<void> DemoWindow::Build(toolkit::Application &application) {
  const auto made = application.CreateWindow("Toolkit Demo", kWindowSize,
                                             {.minimum = kWindowMinimum});
  if (!made) {
    return std::unexpected(made.error());
  }
  window_ = &made->get();
  // The window's own stack, which its fields join before they are made.
  static_cast<void>(window_->UndoStack());
  const auto content =
      window_->SetContent(std::make_unique<toolkit::TabView>());
  if (!content) {
    return std::unexpected(content.error());
  }
  toolkit::TabView &tabs = content->get();
  const auto basics = tabs.AddTab("Basics", std::make_unique<Column>());
  if (!basics) {
    return std::unexpected(basics.error());
  }
  if (const auto built = BuildBasics(basics->get()); !built) {
    return built;
  }
  auto parts = PartsPage::Add(application, *window_, tabs, state_);
  if (!parts) {
    return std::unexpected(parts.error());
  }
  parts_ = std::move(*parts);
  return {};
}

// The `Basics` tab: the card the demo's window was before it had tabs.
Result<void> DemoWindow::BuildBasics(Column &root) {
  if (const auto styled = All({root.SetFill("card.fill"), root.SetGrow(1),
                               root.SetPadding(Metric::Role("card.padding")),
                               root.SetGap(Metric::Role("card.gap")),
                               root.SetAlign(Align::kStretch)});
      !styled) {
    return styled;
  }
  return All(
      {AddHeadings(root), AddInputs(root),
       AddButtons(
           root, state_, [this] { ChangeCount(state_.Count() + 1); }, clicks_),
       AddFreeze(root, sleep_), AddProgressAndList(root)});
}

void DemoWindow::ChangeCount(int to) {
  const int before = state_.Count();
  const auto kept = window_->UndoStack().Register("Count", [this, before] {
    ChangeCount(before);
    return toolkit::UndoResult::kChanged;
  });
  if (!kept) {
    return;
  }
  state_.SetCount(to);
  [[maybe_unused]] const auto set = clicks_->SetText(ClicksText(to));
  if (parts_) {
    parts_->CountChanged();
  }
}

}  // namespace solibre::demo
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
