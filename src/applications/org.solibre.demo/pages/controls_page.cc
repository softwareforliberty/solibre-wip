#include "pages/controls_page.h"

// jscpd:ignore-start (the pages share the headers they all use)
#include <array>
#include <cmath>
#include <cstddef>
#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include <solibre/toolkit/button.h>
#include <solibre/toolkit/checkbox.h>
#include <solibre/toolkit/column.h>
#include <solibre/toolkit/container.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/label.h>
#include <solibre/toolkit/progress_bar.h>
#include <solibre/toolkit/radio_group.h>
#include <solibre/toolkit/select.h>
#include <solibre/toolkit/separator.h>
#include <solibre/toolkit/slider.h>
#include <solibre/toolkit/switch.h>
#include <solibre/toolkit/types.h>
// jscpd:ignore-end

#include "core/demo_state.h"
#include "core/pages.h"
#include "demo_result.h"
#include "pages/page_host.h"
#include "pages/section.h"

// The numbers and texts are the Controls page's own, as the spec gives them.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace solibre::demo {
namespace {

using toolkit::AddTo;
using toolkit::AlignSelf;
using toolkit::All;
using toolkit::Button;
using toolkit::Checkbox;
using toolkit::CheckState;
using toolkit::Column;
using toolkit::FirstError;
using toolkit::Label;
using toolkit::Length;
using toolkit::Metric;
using toolkit::RadioGroup;
using toolkit::Select;
using toolkit::Slider;
using toolkit::Switch;

constexpr int kProgressHeight = 6;
constexpr int kFruitIndent = 24;
constexpr int kRadioGroupGap = 32;
constexpr std::array<const char *, 3> kSizes{"Small", "Medium", "Large"};
constexpr std::size_t kMedium = 1;
constexpr std::size_t kPurple = 4;
constexpr int kVerticalHeight = 120;

// The Button section: a button and a disabled one, and a destructive one.
Result<void> AddButtons(Column &section) {
  const auto line = AddLine(section);
  if (!line) {
    return std::unexpected(line.error());
  }
  const auto normal = AddTo(line->get(), std::make_unique<Button>("Normal"));
  const auto disabled =
      AddTo(line->get(), std::make_unique<Button>("Disabled"));
  // The second line: a destructive button and a disabled one (R37).
  const auto second = AddLine(section);
  if (!second) {
    return std::unexpected(second.error());
  }
  const auto destructive =
      AddTo(second->get(), std::make_unique<Button>("Delete"));
  const auto dead = AddTo(second->get(), std::make_unique<Button>("Delete"));
  if (const auto failed = FirstError(normal, disabled, destructive, dead)) {
    return std::unexpected(*failed);
  }
  return All({normal->get().SetShrink(0), disabled->get().SetShrink(0),
              disabled->get().SetEnabled(false),
              destructive->get().SetFill("button.destructive.fill"),
              destructive->get().SetShrink(0), dead->get().SetShrink(0),
              dead->get().SetFill("button.destructive.fill"),
              dead->get().SetEnabled(false)});
}

// The Switch section: a switch and a disabled one, and what the first says.
Result<void> AddSwitches(Column &section) {
  const auto line = AddLine(section);
  if (!line) {
    return std::unexpected(line.error());
  }
  const auto on = AddTo(line->get(), std::make_unique<Switch>("Switch"));
  const auto disabled =
      AddTo(line->get(), std::make_unique<Switch>("Disabled"));
  const auto caption = AddCaption(section, DemoState::Caption("Switch", "off"));
  if (const auto failed = FirstError(on, disabled, caption)) {
    return std::unexpected(*failed);
  }
  Label *const said = &caption->get();
  on->get().OnFlipped([said](bool value) {
    [[maybe_unused]] const auto set =
        said->SetText(DemoState::Caption("Switch", value ? "on" : "off"));
  });
  return All({on->get().SetShrink(0), disabled->get().SetShrink(0),
              disabled->get().SetEnabled(false)});
}

// The checkboxes of the Checkbox section, which the callbacks share.
struct Fruit {
  Checkbox *all = nullptr;
  std::array<Checkbox *, DemoState::kFruitCount> each{};
  Label *caption = nullptr;
};

CheckState StateOf(Tick tick) {
  switch (tick) {
    case Tick::kOn:
      return CheckState::kOn;
    case Tick::kMixed:
      return CheckState::kMixed;
    case Tick::kOff:
      break;
  }
  return CheckState::kOff;
}

// Shows the fruit the state holds: each checkbox, `All fruit` and the caption.
void ShowFruit(const Fruit &fruit, const DemoState &state) {
  for (std::size_t at = 0; at < fruit.each.size(); ++at) {
    [[maybe_unused]] const auto set = fruit.each.at(at)->SetState(
        state.Fruit(at) ? CheckState::kOn : CheckState::kOff);
  }
  [[maybe_unused]] const auto all =
      fruit.all->SetState(StateOf(state.AllFruit()));
  [[maybe_unused]] const auto caption =
      fruit.caption->SetText(state.FruitCaption());
}

// Makes the checkboxes of `fruit` tell the demo's state, and show it again.
void WireFruit(const std::shared_ptr<PageHost> &host,
               const std::shared_ptr<Fruit> &fruit) {
  for (std::size_t at = 0; at < fruit->each.size(); ++at) {
    fruit->each.at(at)->OnToggled([host, fruit, at](CheckState state) {
      host->State().SetFruit(at, state == CheckState::kOn);
      ShowFruit(*fruit, host->State());
    });
  }
  // A click on `All fruit` ticks all three, or clears them.
  fruit->all->OnToggled([host, fruit](CheckState state) {
    for (std::size_t at = 0; at < DemoState::kFruitCount; ++at) {
      host->State().SetFruit(at, state == CheckState::kOn);
    }
    ShowFruit(*fruit, host->State());
  });
}

// The Checkbox section: a checkbox and a disabled one, `All fruit` over the
// three fruit indented 24, and what is ticked.
Result<void> AddCheckboxes(const std::shared_ptr<PageHost> &host,
                           Column &section) {
  const auto line = AddLine(section);
  if (!line) {
    return std::unexpected(line.error());
  }
  const auto plain = AddTo(line->get(), std::make_unique<Checkbox>("Checkbox"));
  const auto disabled =
      AddTo(line->get(), std::make_unique<Checkbox>("Disabled"));
  const auto disabled_on =
      AddTo(line->get(), std::make_unique<Checkbox>("Disabled on"));
  const auto all = AddTo(section, std::make_unique<Checkbox>("All fruit"));
  const auto group = AddTo(section, std::make_unique<Column>());
  const auto caption = AddCaption(section, host->State().FruitCaption());
  if (const auto failed =
          FirstError(plain, disabled, disabled_on, all, group, caption)) {
    return std::unexpected(*failed);
  }
  const auto fruit = std::make_shared<Fruit>();
  fruit->all = &all->get();
  fruit->caption = &caption->get();
  constexpr std::array<const char *, DemoState::kFruitCount> kNames{
      "Apples", "Pears", "Plums"};
  for (std::size_t at = 0; at < kNames.size(); ++at) {
    const auto box =
        AddTo(group->get(), std::make_unique<Checkbox>(kNames.at(at)));
    if (!box) {
      return std::unexpected(box.error());
    }
    fruit->each.at(at) = &box->get();
  }
  WireFruit(host, fruit);
  return All(
      {disabled->get().SetEnabled(false),
       disabled_on->get().SetState(CheckState::kOn),
       disabled_on->get().SetEnabled(false),
       group->get().SetPadding(Metric::Units(0), Metric::Units(0),
                               Metric::Units(0), Metric::Units(kFruitIndent))});
}

// The Radio group section: three sizes with the second selected, 32 units from
// a disabled group, both aligned to the top, and the size chosen.
Result<void> AddRadioGroups(Column &section) {
  const auto line = AddLine(section);
  auto sizes = RadioGroup::Make({kSizes.begin(), kSizes.end()});
  auto fixed = RadioGroup::Make({"On", "Off"});
  const auto caption =
      AddCaption(section, DemoState::Caption("Size", kSizes.at(kMedium)));
  if (const auto failed = FirstError(line, sizes, fixed, caption)) {
    return std::unexpected(*failed);
  }
  const auto first = AddTo(line->get(), std::move(*sizes));
  const auto second = AddTo(line->get(), std::move(*fixed));
  if (const auto failed = FirstError(first, second)) {
    return std::unexpected(*failed);
  }
  Label *const said = &caption->get();
  first->get().OnSelected([said](std::size_t chosen) {
    if (chosen < kSizes.size()) {
      [[maybe_unused]] const auto set =
          said->SetText(DemoState::Caption("Size", kSizes.at(chosen)));
    }
  });
  return All({first->get().SetSelected(kMedium),
              first->get().SetAlignSelf(AlignSelf::kStart),
              second->get().SetEnabled(false),
              second->get().SetAlignSelf(AlignSelf::kStart),
              line->get().SetGap(Metric::Units(kRadioGroupGap))});
}

// The color select: red, green, blue, a separator, a disabled purple.
Result<std::unique_ptr<Select<std::string>>> MakeColors(
    toolkit::Application &application) {
  auto colors = std::make_unique<Select<std::string>>(application);
  if (const auto set = All(
          {colors->AddOption("Red", "Red"), colors->AddOption("Green", "Green"),
           colors->AddOption("Blue", "Blue"), colors->AddSeparator(),
           colors->AddOption("Purple", "Purple"),
           colors->SetEnabled(kPurple, false), colors->SetSelected("Blue")});
      !set) {
    return std::unexpected(set.error());
  }
  return colors;
}

// The Select section: the colors and a disabled select beside them, and the
// color chosen.
Result<void> AddSelects(const std::shared_ptr<PageHost> &host,
                        Column &section) {
  const auto line = AddLine(section);
  auto colors = MakeColors(host->App());
  auto fixed = std::make_unique<Select<std::string>>(host->App());
  const auto caption = AddCaption(section, DemoState::Caption("Color", "Blue"));
  if (const auto failed = FirstError(line, colors, caption)) {
    return std::unexpected(*failed);
  }
  if (const auto set =
          All({fixed->AddOption("Red", "Red"), fixed->SetEnabled(false)});
      !set) {
    return std::unexpected(set.error());
  }
  const auto shown = AddTo(line->get(), std::move(*colors));
  const auto disabled = AddTo(line->get(), std::move(fixed));
  if (const auto failed = FirstError(shown, disabled)) {
    return std::unexpected(*failed);
  }
  Label *const said = &caption->get();
  shown->get().OnChanged([said](const std::string &color) {
    [[maybe_unused]] const auto set =
        said->SetText(DemoState::Caption("Color", color));
  });
  return {};
}

// Adds to a line of its own a label `name` and `made`, which the label names.
Result<std::reference_wrapper<Slider>> AddSlider(
    Column &section, const std::string &name,
    Result<std::unique_ptr<Slider>> made) {
  const auto line = AddLine(section);
  if (const auto failed = FirstError(line, made)) {
    return std::unexpected(*failed);
  }
  const auto label = AddTo(line->get(), std::make_unique<Label>(name));
  const auto slider = AddTo(line->get(), std::move(*made));
  if (const auto failed = FirstError(label, slider)) {
    return std::unexpected(*failed);
  }
  if (const auto set =
          All({label->get().SetShrink(0), label->get().SetFor(slider->get()),
               slider->get().SetShrink(0)});
      !set) {
    return std::unexpected(set.error());
  }
  return slider;
}

// The Slider section: one whose value a caption says, one with a step of 25, a
// disabled one and a vertical one.
Result<void> AddSliders(Column &section) {
  const auto volume = AddSlider(section, "Volume", Slider::Make(0, 100, 40));
  const auto caption = AddCaption(section, DemoState::Caption("Volume", "40"));
  const auto stepped = AddSlider(section, "Step", Slider::Make(0, 100, 50));
  const auto disabled =
      AddSlider(section, "Disabled", Slider::Make(0, 100, 40));
  const auto vertical =
      AddSlider(section, "Vertical",
                Slider::Make(0, 100, 40, toolkit::Orientation::kVertical));
  if (const auto failed =
          FirstError(volume, caption, stepped, disabled, vertical)) {
    return std::unexpected(*failed);
  }
  Label *const said = &caption->get();
  volume->get().OnChanged([said](double value) {
    [[maybe_unused]] const auto set = said->SetText(
        DemoState::Caption("Volume", std::to_string(std::lround(value))));
  });
  return All({stepped->get().SetStep(25), disabled->get().SetEnabled(false),
              vertical->get().SetHeight(Length::Units(kVerticalHeight))});
}

// The Pop-up menu section: a button that opens the menu, and the answer.
Result<void> AddPopUp(const std::shared_ptr<PageHost> &host, Column &section) {
  auto &menu = host->Menu();
  if (const auto items =
          All({menu.AddItem("First", "", "First"),
               menu.AddItem("Second", "", "Second"), menu.AddSeparator(),
               menu.AddItem("Third", "", "Third"), menu.SetEnabled(3, false)});
      !items) {
    return std::unexpected(items.error());
  }
  const auto caption = AddCaption(section, DemoState::Answered("Answer", {}));
  if (!caption) {
    return std::unexpected(caption.error());
  }
  Label *const said = &caption->get();
  // The menu belongs to the host: its answer holds the host without owning it,
  // and speaks only while the window is open, since the menu answers none as
  // the window closes.
  const PageHost *const page = host.get();
  menu.OnAnswer([page, said](std::optional<std::string> picked) {
    if (page->IsOpen()) {
      [[maybe_unused]] const auto set = said->SetText(DemoState::Answered(
          "Answer",
          picked ? std::optional<std::string_view>(*picked) : std::nullopt));
    }
  });
  const auto pop_up = AddButton(section, "Pop-up", {});
  if (!pop_up) {
    return std::unexpected(pop_up.error());
  }
  Button *const anchor = &pop_up->get();
  anchor->OnClicked([host, anchor] {
    [[maybe_unused]] const auto shown = host->Menu().Show(*anchor);
  });
  return {};
}

// The Progress bar section: a bar 6 high.
Result<void> AddProgress(Column &section) {
  const auto bar = AddTo(section, std::make_unique<toolkit::ProgressBar>());
  if (!bar) {
    return std::unexpected(bar.error());
  }
  return bar->get().SetHeight(Length::Units(kProgressHeight));
}

// The Tooltip section: what a tooltip is, and a button that has one.
Result<void> AddTooltip(Column &section) {
  const auto caption = AddCaption(
      section,
      "Any widget can have a tooltip. None shows unless the app sets one.");
  const auto hover = AddTo(section, std::make_unique<Button>("Hover me"));
  if (const auto failed = FirstError(caption, hover)) {
    return std::unexpected(*failed);
  }
  return All({hover->get().SetAlignSelf(AlignSelf::kStart),
              hover->get().SetTooltip("Tooltips show after a short pause.")});
}

}  // namespace

Result<BuiltPage> BuildControlsPage(const PageSpec &spec,
                                    const std::shared_ptr<PageHost> &host) {
  return BuildSections(spec, [&host](PageBuilder &page) {
    return All({InSection(page, AddButtons), InSection(page, AddSwitches),
                InSection(page,
                          [&host](Column &section) {
                            return AddCheckboxes(host, section);
                          }),
                InSection(page, AddRadioGroups),
                InSection(page,
                          [&host](Column &section) {
                            return AddSelects(host, section);
                          }),
                InSection(page, AddSliders),
                InSection(page,
                          [&host](Column &section) {
                            return AddPopUp(host, section);
                          }),
                InSection(page, AddProgress), InSection(page, AddTooltip)});
  });
}

}  // namespace solibre::demo
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
