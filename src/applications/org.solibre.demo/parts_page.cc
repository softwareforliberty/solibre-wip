#include "parts_page.h"

#include <expected>
#include <functional>
#include <initializer_list>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include <solibre/toolkit/app_icon.h>
#include <solibre/toolkit/application.h>
#include <solibre/toolkit/breadcrumb_bar.h>
#include <solibre/toolkit/button.h>
#include <solibre/toolkit/column.h>
#include <solibre/toolkit/dialog.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/label.h>
#include <solibre/toolkit/link.h>
#include <solibre/toolkit/row.h>
#include <solibre/toolkit/search_field.h>
#include <solibre/toolkit/separator.h>
#include <solibre/toolkit/status_bar.h>
#include <solibre/toolkit/tab_view.h>
#include <solibre/toolkit/toolbar.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/widget.h>
#include <solibre/toolkit/window.h>

#include "build_steps.h"
#include "core/demo_state.h"

// The numbers and texts are the demo window's own, as the spec gives them, in
// logical units.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace solibre::demo {
namespace {

using toolkit::AppIcon;
using toolkit::Button;
using toolkit::Column;
using toolkit::Error;
using toolkit::Label;
using toolkit::Metric;
using toolkit::Row;
using toolkit::Size;
using toolkit::Window;

using build::AddTo;
using build::All;
using build::FirstError;
using build::Result;
using build::Succeeded;

constexpr const char *kIcon = "demo";
constexpr int kBreadcrumbMost = 3;
constexpr Size kInspectorSize{240, 200};
constexpr Size kOptionsSize{320, 160};

// A row added to `parent`, its gap the card's.
Result<Row *> AddRow(Column &parent) {
  const auto row = AddTo(parent, std::make_unique<Row>());
  if (!row) {
    return std::unexpected(row.error());
  }
  if (const auto set = (*row)->SetGap(Metric::Role("card.gap")); !set) {
    return std::unexpected(set.error());
  }
  return *row;
}

// A button in `row` that does `act` when it is clicked, and does not shrink.
Result<Button *> AddButton(Row &row, const std::string &title,
                           std::function<void()> act) {
  const auto button = AddTo(row, std::make_unique<Button>(title));
  if (!button) {
    return std::unexpected(button.error());
  }
  (*button)->OnClicked(std::move(act));
  if (const auto set = (*button)->SetShrink(0); !set) {
    return std::unexpected(set.error());
  }
  return *button;
}

// A window's content: a column padded as a card, holding one body label.
Result<Label *> FillWithLabel(Window &window, const std::string &text) {
  const auto column = window.SetContent(std::make_unique<Column>());
  if (!column) {
    return std::unexpected(column.error());
  }
  if (const auto set = column->get().SetPadding(Metric::Role("card.padding"));
      !set) {
    return std::unexpected(set.error());
  }
  return AddTo(column->get(), std::make_unique<Label>(text));
}

}  // namespace

PartsPage::PartsPage(toolkit::Application &application, Window &window,
                     DemoState &state)
    : application_(&application),
      window_(&window),
      state_(&state),
      menu_(application) {}

std::expected<std::unique_ptr<PartsPage>, Error> PartsPage::Add(
    toolkit::Application &application, Window &window, toolkit::TabView &tabs,
    DemoState &state) {
  // The constructor is private, so make_unique cannot call it.
  std::unique_ptr<PartsPage> page(new PartsPage(application, window, state));
  if (const auto built = page->Build(tabs); !built) {
    return std::unexpected(built.error());
  }
  return page;
}

Result<void> PartsPage::Build(toolkit::TabView &tabs) {
  const auto page = tabs.AddTab("Parts", std::make_unique<Column>());
  if (!page) {
    return std::unexpected(page.error());
  }
  Column &column = page->get();
  const auto toolbar = AddTo(column, std::make_unique<toolkit::Toolbar>());
  const auto body = AddTo(column, std::make_unique<Column>());
  const auto status =
      AddTo(column, std::make_unique<toolkit::StatusBar>(*application_));
  if (!toolbar || !body || !status) {
    return std::unexpected(FirstError(toolbar, body, status));
  }
  status_ = *status;
  window_->OnClose([this] {
    open_ = false;
    return true;
  });
  return All(
      {column.SetGap(Metric::Units(0)), column.SetGrow(1),
       column.SetAlign(toolkit::Align::kStretch), (*toolbar)->SetEdgeLine(true),
       AddToolbarParts(**toolbar), (*body)->SetGrow(1), AddBodyParts(**body),
       (*status)->SetEdgeLine(true), (*status)->SetText(state_->Status())});
}

// The `Pop-up` button, which opens the menu, and the search field, which takes
// the rest of the toolbar.
Result<void> PartsPage::AddToolbarParts(toolkit::Toolbar &toolbar) {
  const auto pop_up = AddTo(toolbar, std::make_unique<Button>("Pop-up"));
  const auto search = AddTo(toolbar, std::make_unique<toolkit::SearchField>());
  if (!pop_up || !search) {
    return std::unexpected(FirstError(pop_up, search));
  }
  Button *const anchor = *pop_up;
  (*pop_up)->OnClicked([this, anchor] {
    [[maybe_unused]] const auto shown = menu_.Show(*anchor);
  });
  menu_.OnAnswer([this](std::optional<std::string> picked) {
    Answered(picked ? std::optional<std::string_view>(*picked) : std::nullopt);
  });
  (*search)->OnEdited(
      [this](const std::string &text) -> std::optional<std::string> {
        state_->Search(text);
        ShowStatus();
        return std::nullopt;
      });
  return All({menu_.AddItem("First", "", "First"),
              menu_.AddItem("Second", "", "Second"), menu_.AddSeparator(),
              menu_.AddItem("Third", "", "Third"), menu_.SetEnabled(3, false),
              (*pop_up)->SetShrink(0), (*search)->SetGrow(1)});
}

// The column of the tab: the breadcrumb bar, a separator, the app icon and its
// tile, the buttons that open windows and the link.
Result<void> PartsPage::AddBodyParts(Column &body) {
  const auto crumbs = AddTo(body, std::make_unique<toolkit::BreadcrumbBar>());
  const auto rule = AddTo(body, std::make_unique<toolkit::Separator>());
  const auto icons = AddRow(body);
  const auto windows = AddRow(body);
  const auto options = AddRow(body);
  const auto link =
      AddTo(body, std::make_unique<toolkit::Link>("solibre.example",
                                                  "https://solibre.example/"));
  if (!crumbs || !rule || !icons || !windows || !options || !link) {
    return std::unexpected(
        FirstError(crumbs, rule, icons, windows, options, link));
  }
  (*link)->SetTracksVisited(true);
  return All(
      {body.SetPadding(Metric::Role("card.padding")),
       body.SetGap(Metric::Role("card.gap")),
       (*crumbs)->SetSegments(
           {"Home", "Documents", "Projects", "Solibre", "Notes"}),
       (*crumbs)->SetMostShown(kBreadcrumbMost), AddIcons(**icons),
       Succeeded(
           AddButton(**windows, "Show Inspector", [this] { ShowInspector(); })),
       Succeeded(AddButton(**windows, "Show Dialog", [this] { ShowDialog(); })),
       Succeeded(AddButton(**options, "Show Options Window",
                           [this] { ShowOptions(); }))});
}

// The app icon of the demo, and a tile of it that a click leaves as it is.
Result<void> PartsPage::AddIcons(Row &row) {
  const std::string bundle = application_->BundleFolder().value_or("");
  const auto icon =
      AddTo(row, std::make_unique<AppIcon>(*application_, bundle, kIcon));
  const auto tile =
      AddTo(row, std::make_unique<toolkit::IconTile>(*application_, bundle,
                                                     kIcon, "Toolkit Demo"));
  if (!icon || !tile) {
    return std::unexpected(FirstError(icon, tile));
  }
  return All({(*icon)->SetShrink(0), (*tile)->SetShrink(0),
              (*tile)->SetFill("dock.running")});
}

// `Show Dialog`: a prompt owned by the demo's window, raised when it is open.
void PartsPage::ShowDialog() {
  if (dialog_.Raise()) {
    return;
  }
  auto shown = toolkit::PromptDialog<bool>::Show(
      *application_, std::ref(*window_), "Delete Sample",
      "Delete the sample item?",
      {{.title = "Cancel",
        .role = toolkit::ButtonRole::kCancel,
        .value = std::nullopt},
       {.title = "Delete",
        .role = toolkit::ButtonRole::kDestructive,
        .value = true}});
  if (!shown) {
    return;
  }
  dialog_ = shown->get().Handle();
  shown->get().OnAnswer([this](const std::optional<bool> &answer) {
    Answered(answer ? std::optional<std::string_view>("Delete") : std::nullopt);
  });
}

// `Show Inspector`: a panel window of the count, raised when it is open.
void PartsPage::ShowInspector() {
  if (inspector_ != nullptr) {
    [[maybe_unused]] const auto raised = inspector_->Raise();
    return;
  }
  auto made = application_->CreatePanelWindow(std::ref(*window_), "Inspector",
                                              kInspectorSize);
  if (!made) {
    return;
  }
  const auto count =
      FillWithLabel(made->get(), "Count: " + std::to_string(state_->Count()));
  if (!count) {
    made->get().Close();
    return;
  }
  inspector_ = &made->get();
  inspector_count_ = *count;
  inspector_->OnClose([this] {
    inspector_ = nullptr;
    inspector_count_ = nullptr;
    return true;
  });
}

// `Show Options Window`: a window with the close button only and a fixed size,
// raised when it is open.
void PartsPage::ShowOptions() {
  if (options_ != nullptr) {
    [[maybe_unused]] const auto raised = options_->Raise();
    return;
  }
  toolkit::WindowOptions options;
  options.resizable = false;
  options.minimum = kOptionsSize;
  auto made = application_->CreateWindow("Options", kOptionsSize, options);
  if (!made) {
    return;
  }
  if (!FillWithLabel(made->get(), "Close button only, fixed size")) {
    made->get().Close();
    return;
  }
  options_ = &made->get();
  options_->OnClose([this] {
    options_ = nullptr;
    return true;
  });
}

void PartsPage::ShowStatus() {
  if (open_) {
    [[maybe_unused]] const auto set = status_->SetText(state_->Status());
  }
}

void PartsPage::Answered(std::optional<std::string_view> title) {
  state_->Answer(title);
  ShowStatus();
}

void PartsPage::CountChanged() {
  if (inspector_count_ != nullptr) {
    [[maybe_unused]] const auto set =
        inspector_count_->SetText("Count: " + std::to_string(state_->Count()));
  }
}

}  // namespace solibre::demo
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
