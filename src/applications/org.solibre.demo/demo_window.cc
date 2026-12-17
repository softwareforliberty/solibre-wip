#include "demo_window.h"

#include <chrono>
#include <concepts>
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
#include <solibre/toolkit/text_field.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/widget.h>
// jscpd:ignore-end

#include "core/demo_state.h"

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

// The first step that failed, or success.
Result<void> All(std::initializer_list<Result<void>> steps) {
  for (const Result<void> &step : steps) {
    if (!step) {
      return step;
    }
  }
  return {};
}

// The error of the first of the results that failed.
template <typename... Results>
Error FirstError(const Results &...results) {
  Error first = Error::kOutOfRange;
  [[maybe_unused]] const bool failed =
      ((results ? false : (first = results.error(), true)) || ...);
  return first;
}

// Adds `child` to `parent`, and gives a pointer to it, which the parent owns.
template <std::derived_from<Widget> W>
Result<W *> AddTo(Container &parent, std::unique_ptr<W> child) {
  auto added = parent.Add(std::move(child));
  if (!added) {
    return std::unexpected(added.error());
  }
  return &added->get();
}

std::string ClicksText(int count) { return "Clicks: " + std::to_string(count); }

// The heading and the paragraph under it.
Result<void> AddHeadings(Container &root) {
  const auto heading = AddTo(root, std::make_unique<Label>("Toolkit demo"));
  const auto paragraph = AddTo(root, std::make_unique<Label>(kParagraph));
  if (!heading || !paragraph) {
    return std::unexpected(FirstError(heading, paragraph));
  }
  return All({(*heading)->SetFont("font.title"),
              (*heading)->SetColour("text.title"),
              (*paragraph)->SetColour("text.secondary"),
              (*paragraph)->SetWrap(Wrap::kWords)});
}

// The field and its echo, then the digits field.
Result<void> AddInputs(Container &root) {
  const auto field = AddTo(root, std::make_unique<TextField>());
  const auto echo = AddTo(root, std::make_unique<Label>(DemoState::Echo("")));
  const auto digits = AddTo(root, std::make_unique<TextField>());
  if (!field || !echo || !digits) {
    return std::unexpected(FirstError(field, echo, digits));
  }
  Label *const echo_label = *echo;
  (*field)->OnEdited(
      [echo_label](const std::string &text) -> std::optional<std::string> {
        [[maybe_unused]] const auto set =
            echo_label->SetText(DemoState::Echo(text));
        return std::nullopt;
      });
  // The edit becomes the digits it holds: the field is set to them, which the
  // toolkit sends with the edit's serial.
  (*digits)->OnEdited(
      [](const std::string &text) -> std::optional<std::string> {
        return DemoState::Digits(text);
      });
  return All({(*field)->SetPlaceholder("Type something"),
              (*echo)->SetColour("text.secondary"), (*echo)->SetMaxLines(1),
              (*echo)->SetOverflow(Overflow::kEllipsis),
              (*digits)->SetPlaceholder("Digits only"),
              (*digits)->SetWidth(Length::Units(kFieldWidth))});
}

// The row of the count button, its count and a button that is disabled.
Result<void> AddButtons(Container &root, DemoState &state) {
  const auto row = AddTo(root, std::make_unique<Row>());
  if (!row) {
    return std::unexpected(row.error());
  }
  const auto count = AddTo(**row, std::make_unique<Button>("Count"));
  const auto clicks =
      AddTo(**row, std::make_unique<Label>(ClicksText(state.Count())));
  const auto disabled = AddTo(**row, std::make_unique<Button>("Disabled"));
  if (!count || !clicks || !disabled) {
    return std::unexpected(FirstError(count, clicks, disabled));
  }
  Label *const clicks_label = *clicks;
  (*count)->OnClicked([&state, clicks_label] {
    state.Click();
    [[maybe_unused]] const auto set =
        clicks_label->SetText(ClicksText(state.Count()));
  });
  return All({(**row).SetGap(Metric::Role("card.gap")),
              (**row).SetAlign(Align::kCentre), (*count)->SetShrink(0),
              (*clicks)->SetShrink(0), (*disabled)->SetShrink(0),
              (*disabled)->SetEnabled(false)});
}

// The row of the button that blocks the event loop.
Result<void> AddFreeze(Container &root, const DemoWindow::Sleep &sleep) {
  const auto row = AddTo(root, std::make_unique<Row>());
  if (!row) {
    return std::unexpected(row.error());
  }
  const auto freeze = AddTo(**row, std::make_unique<Button>(kFreezeLabel));
  if (!freeze) {
    return std::unexpected(freeze.error());
  }
  (*freeze)->OnClicked([sleep] { sleep(kFreeze); });
  return (*freeze)->SetShrink(0);
}

// The progress bar, and the list of a thousand rows that takes the rest.
Result<void> AddProgressAndList(Container &root) {
  const auto progress = AddTo(root, std::make_unique<ProgressBar>());
  const auto list = AddTo(root, std::make_unique<List>());
  if (!progress || !list) {
    return std::unexpected(FirstError(progress, list));
  }
  (*list)->SetRowBuilder([](std::uint32_t row) -> std::unique_ptr<Widget> {
    return std::make_unique<Label>("Row " + std::to_string(row + 1));
  });
  return All({(*progress)->SetHeight(Length::Units(kProgressHeight)),
              (*list)->SetRowCount(kRowCount),
              (*list)->SetRowHeight(kRowHeight), (*list)->SetGrow(1)});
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
  const auto window = application.CreateWindow("Toolkit Demo", kWindowSize,
                                               {.minimum = kWindowMinimum});
  if (!window) {
    return std::unexpected(window.error());
  }
  const auto content = window->get().SetContent(std::make_unique<Column>());
  if (!content) {
    return std::unexpected(content.error());
  }
  Column &root = content->get();
  if (const auto styled = All({root.SetFill("card.fill"),
                               root.SetPadding(Metric::Role("card.padding")),
                               root.SetGap(Metric::Role("card.gap")),
                               root.SetAlign(Align::kStretch)});
      !styled) {
    return styled;
  }
  return All({AddHeadings(root), AddInputs(root), AddButtons(root, state_),
              AddFreeze(root, sleep_), AddProgressAndList(root)});
}

}  // namespace solibre::demo
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
