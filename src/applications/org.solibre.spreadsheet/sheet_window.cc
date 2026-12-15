#include "sheet_window.h"

// jscpd:ignore-start (a source names the headers it uses, as its header does)
#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/column.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/grid.h>
#include <solibre/toolkit/label.h>
#include <solibre/toolkit/row.h>
#include <solibre/toolkit/text_field.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/window.h>
// jscpd:ignore-end

#include "core/address.h"
#include "core/sheet_session.h"
#include "core/shown.h"
#include "ignore.h"

// The sizes are the spec's Document window, in logical units.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace solibre::spreadsheet {

namespace {

constexpr toolkit::Size kWindowSize{800, 560};
constexpr toolkit::Size kWindowMinimum{400, 240};
constexpr int kAddressWidth = 64;
constexpr int kBarPadding = 8;

toolkit::CellKind CellKindOf(ShownKind kind) {
  switch (kind) {
    case ShownKind::kEnd:
      return toolkit::CellKind::kEnd;
    case ShownKind::kNumber:
      return toolkit::CellKind::kNumber;
    case ShownKind::kStart:
      break;
  }
  return toolkit::CellKind::kStart;
}

Address AddressOf(toolkit::Cell cell) {
  return {static_cast<int>(cell.row), static_cast<int>(cell.column)};
}

std::uint32_t RowOf(Address cell) {
  return static_cast<std::uint32_t>(cell.row);
}

std::uint32_t ColumnOf(Address cell) {
  return static_cast<std::uint32_t>(cell.column);
}

}  // namespace

// What the handlers the toolkit keeps reach: the toolkit outlives this window,
// which its owner may destroy before the toolkit has taken the grid down.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct SheetWindow::Link {
  SheetWindow *window = nullptr;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

SheetWindow::SheetWindow(toolkit::Application &application,
                         SheetSession &session, Handlers handlers)
    : application_(&application),
      session_(&session),
      handlers_(std::move(handlers)),
      link_(std::make_shared<Link>()) {
  link_->window = this;
}

SheetWindow::~SheetWindow() {
  link_->window = nullptr;
  session_->Detach();
}

std::expected<std::reference_wrapper<toolkit::Window>, toolkit::Error>
SheetWindow::Show(const std::string &title) {
  auto made =
      application_->CreateWindow(title, kWindowSize, kWindowMinimum, true);
  if (!made) {
    return std::unexpected(made.error());
  }
  toolkit::Window &window = made->get();
  if (!Build(window)) {
    window.Close();
    return std::unexpected(toolkit::Error::kNoMemory);
  }
  WatchGrid();
  session_->Attach(*this);
  // Every cell the sheet shows, in the window's first transaction (R26).
  session_->SetAllCells();
  return std::ref(window);
}

// The window's column: the address box and the formula bar, then the grid,
// which fills the rest, and the edit field, which the worker places over its
// cell and which takes no room of its own.
bool SheetWindow::Build(toolkit::Window &window) {
  const auto content = window.SetContent(std::make_unique<toolkit::Column>());
  if (!content) {
    return false;
  }
  toolkit::Column &column = content->get();
  Ignore(column.SetAlign(toolkit::Align::kStretch));
  auto top = column.Add(std::make_unique<toolkit::Row>());
  auto lower = column.Add(std::make_unique<toolkit::Column>());
  if (!top || !lower) {
    return false;
  }
  toolkit::Row &row = top->get();
  Ignore(row.SetPadding(toolkit::Metric::Units(kBarPadding)));
  Ignore(row.SetGap(toolkit::Metric::Units(kBarPadding)));
  Ignore(row.SetAlign(toolkit::Align::kCentre));
  auto address = row.Add(std::make_unique<toolkit::Label>("A1"));
  auto bar = row.Add(std::make_unique<toolkit::TextField>());
  toolkit::Column &below = lower->get();
  Ignore(below.SetGrow(1));
  Ignore(below.SetAlign(toolkit::Align::kStretch));
  auto grid = below.Add(std::make_unique<toolkit::Grid>(*application_));
  auto edit = below.Add(std::make_unique<toolkit::TextField>());
  if (!address || !bar || !grid || !edit) {
    return false;
  }
  address_ = &address->get();
  Ignore(address_->SetWidth(toolkit::Length::Units(kAddressWidth)));
  bar_ = &bar->get();
  Ignore(bar_->SetGrow(1));
  grid_ = &grid->get();
  Ignore(grid_->SetGrow(1));
  Ignore(grid_->SetSize(kRows, kColumns));
  Ignore(grid_->SetFormulaBar(*bar_));
  edit_ = &edit->get();
  Ignore(edit_->SetHeight(toolkit::Length::Units(0)));
  return true;
}

// Each event goes to the session with its own cell, in the order it came.
void SheetWindow::WatchGrid() {
  const std::shared_ptr<Link> link = link_;
  // Runs `call` on the session while this window lives; the first event from
  // the grid ends the window's first transaction.
  const auto on_event = [link](auto call) {
    return [link, call](auto &&...arguments) {
      if (SheetWindow *const self = link->window) {
        self->first_ = false;
        call(*self->session_, arguments...);
      }
    };
  };
  grid_->OnSelected(on_event([](SheetSession &session, toolkit::Cell cell) {
    session.OnSelected(AddressOf(cell));
  }));
  grid_->OnStartEdit(
      on_event([](SheetSession &session, toolkit::Cell cell, bool in_bar) {
        session.OnStartEdit(AddressOf(cell), in_bar);
      }));
  grid_->OnPending(on_event(
      [](SheetSession &session, toolkit::Cell cell, const std::string &text) {
        session.OnPending(AddressOf(cell), text);
      }));
  grid_->OnDropped(on_event([](SheetSession &session, toolkit::Cell cell) {
    session.OnDropped(AddressOf(cell));
  }));
  grid_->OnOpened(
      on_event([](SheetSession &session, toolkit::Cell cell, bool in_bar) {
        session.OnOpened(AddressOf(cell), in_bar);
      }));
  grid_->OnCommit(on_event([](SheetSession &session, toolkit::Cell cell,
                              const toolkit::GridCommit &commit) {
    session.OnCommit(AddressOf(cell), commit.after_input, commit.text);
  }));
  grid_->OnCancel(on_event([](SheetSession &session, toolkit::Cell cell) {
    session.OnCancel(AddressOf(cell));
  }));
  grid_->OnClear(on_event([](SheetSession &session, toolkit::Cell cell) {
    session.OnClear(AddressOf(cell));
  }));
  // A refusal of the window's first cell sets is No memory (R26); after them,
  // the toolkit sends the cells again with the next sets (R49).
  grid_->OnRefused([link](toolkit::Error /*error*/) {
    SheetWindow *const self = link->window;
    if (self != nullptr && self->first_ && self->handlers_.on_refused) {
      self->handlers_.on_refused();
    }
  });
}

bool SheetWindow::SetCell(Address cell) {
  const Shown shown = session_->sheet().ShownAt(cell);
  const auto set = grid_->SetCell(RowOf(cell), ColumnOf(cell), shown.text(),
                                  CellKindOf(shown.kind));
  // Only memory is worth giving again: another refusal would come again.
  return set.has_value() || set.error() != toolkit::Error::kNoMemory;
}

void SheetWindow::Select(Address cell) {
  Ignore(grid_->Select(RowOf(cell), ColumnOf(cell)));
}

// Opens the edit on the selected cell, in the formula bar or in the edit
// field over the cell (R21), which the grid then fills with the pending text.
void SheetWindow::OpenEdit(bool in_bar, std::string_view text) {
  const toolkit::Cell cell = grid_->Selected();
  Ignore(grid_->OpenEdit(cell.row, cell.column, in_bar ? *bar_ : *edit_, text));
}

void SheetWindow::EndEdit() { grid_->EndEdit(); }

void SheetWindow::ShowAddress(Address cell) {
  Ignore(address_->SetText(AddressText(cell)));
}

void SheetWindow::ShowBar(std::string_view text) {
  Ignore(bar_->SetText(std::string(text)));
}

void SheetWindow::Settled(bool ok) {
  if (handlers_.on_settled) {
    handlers_.on_settled(ok);
  }
}

void SheetWindow::RequestPost() {
  const std::shared_ptr<Link> link = link_;
  application_->Post([link] {
    if (SheetWindow *const self = link->window) {
      self->session_->OnPost();
    }
  });
}

void SheetWindow::Changed() {
  if (handlers_.on_changed) {
    handlers_.on_changed();
  }
}

}  // namespace solibre::spreadsheet
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
