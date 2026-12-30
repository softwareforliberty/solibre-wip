#include "sheet_window.h"

// jscpd:ignore-start (a source names the headers it uses, as its header does)
#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include <solibre/app-framework/document.h>
#include <solibre/toolkit/application.h>
#include <solibre/toolkit/column.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/grid.h>
#include <solibre/toolkit/label.h>
#include <solibre/toolkit/status_bar.h>
#include <solibre/toolkit/text_field.h>
#include <solibre/toolkit/toolbar.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/window.h>
// jscpd:ignore-end

#include "core/address.h"
#include "core/sheet_session.h"
#include "core/shown.h"

// The sizes are the spec's Document window, in logical units.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace solibre::spreadsheet {

using toolkit::Ignore;

namespace {

constexpr toolkit::Size kWindowSize{.width = 800, .height = 560};
constexpr toolkit::Size kWindowMinimum{.width = 400, .height = 240};
constexpr int kAddressWidth = 64;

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
  return {.row = static_cast<int>(cell.row),
          .column = static_cast<int>(cell.column)};
}

// `text` cut at the cell's 1,024 bytes on a character boundary, as the grid
// cuts what an edit opens with.
std::string CutAtKilobyte(std::string text) {
  constexpr std::size_t kMost = 1024;
  constexpr unsigned char kContinuationMask = 0xC0;
  constexpr unsigned char kContinuation = 0x80;
  if (text.size() <= kMost) {
    return text;
  }
  std::size_t kept = kMost;
  while (kept > 0 && (static_cast<unsigned char>(text[kept]) &
                      kContinuationMask) == kContinuation) {
    --kept;
  }
  text.resize(kept);
  return text;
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
  auto shown = appframework::ShowDocumentWindow(
      *application_, title, kWindowSize, kWindowMinimum,
      [this](toolkit::Window &window) -> std::expected<void, toolkit::Error> {
        if (!Build(window)) {
          return std::unexpected(toolkit::Error::kNoMemory);
        }
        return {};
      });
  if (!shown) {
    return shown;
  }
  WatchGrid();
  session_->Attach(*this);
  // Every cell the sheet shows, in the window's first transaction (R26): its
  // answer, held or refused, is the first the grid gives.
  cells_set_ = 0;
  session_->SetAllCells();
  first_ = cells_set_ > 0;
  return shown;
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
  // The toolkit's toolbar, with no edge line (adoption R16).
  auto top = column.Add(std::make_unique<toolkit::Toolbar>());
  auto lower = column.Add(std::make_unique<toolkit::Column>());
  // The small full-width bar that ends the column, with the selected cell's
  // address at its leading edge (toolkit-polish R35).
  auto status = column.Add(std::make_unique<toolkit::StatusBar>(*application_));
  if (!top || !lower || !status) {
    return false;
  }
  auto status_address =
      status->get().Add(std::make_unique<toolkit::Label>("A1"));
  if (!status_address) {
    return false;
  }
  status_address_ = &status_address->get();
  toolkit::Toolbar &toolbar = top->get();
  auto address = toolbar.Add(std::make_unique<toolkit::Label>("A1"));
  auto bar = toolbar.Add(std::make_unique<toolkit::TextField>());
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
  // The sheet's own steps are on the window's stack (R54): what is typed in
  // the bar or the edit field joins none (R51).
  bar_->SetJoinsUndo(false);
  Ignore(bar_->SetGrow(1));
  grid_ = &grid->get();
  Ignore(grid_->SetGrow(1));
  Ignore(grid_->SetSize(kRows, kColumns));
  Ignore(grid_->SetLinkedField(*bar_));
  edit_ = &edit->get();
  edit_->SetJoinsUndo(false);
  Ignore(edit_->SetHeight(toolkit::Length::Units(0)));
  return true;
}

// Each event goes to the session with its own cell, in the order it came.
void SheetWindow::WatchGrid() {
  const std::shared_ptr<Link> link = link_;
  // Runs `call` on the session while this window lives.
  const auto on_event = [link](auto call) {
    return [link, call](auto &&...arguments) {
      if (const SheetWindow *const self = link->window) {
        call(*self->session_, arguments...);
      }
    };
  };
  grid_->OnSelected(on_event([](SheetSession &session, toolkit::Cell cell) {
    session.OnSelected(AddressOf(cell));
  }));
  grid_->OnStartEdit(on_event(
      [](SheetSession &session, toolkit::Cell cell, toolkit::EditPlace place) {
        session.OnStartEdit(AddressOf(cell),
                            place == toolkit::EditPlace::kLinkedField);
      }));
  // The pending text is kept for the field an edit then opens in, which holds
  // it after the text the app gave (R21).
  grid_->OnPending([link](toolkit::Cell cell, const std::string &text) {
    if (SheetWindow *const self = link->window) {
      self->pending_ = text;
      self->session_->OnPending(AddressOf(cell), text);
    }
  });
  grid_->OnDropped(on_event([](SheetSession &session, toolkit::Cell cell) {
    session.OnDropped(AddressOf(cell));
  }));
  grid_->OnOpened([link](toolkit::Cell cell, toolkit::EditPlace place) {
    if (SheetWindow *const self = link->window) {
      const bool in_bar = place == toolkit::EditPlace::kLinkedField;
      self->session_->OnOpened(AddressOf(cell), in_bar);
      self->Mirror(in_bar, CutAtKilobyte(self->opened_ + self->pending_));
      self->pending_.clear();
    }
  });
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
  WatchAnswers();
}

// What the grid answers of the cells, and what is edited in the two fields.
void SheetWindow::WatchAnswers() {
  const std::shared_ptr<Link> link = link_;
  // A refusal of the window's first cell sets is No memory (R26); after them,
  // the toolkit sends the cells again with the next sets (R49).
  grid_->OnRefused([link](toolkit::Error /*error*/) {
    SheetWindow *const self = link->window;
    if (self != nullptr && self->first_) {
      self->first_ = false;
      if (self->handlers_.on_refused) {
        self->handlers_.on_refused();
      }
    }
  });
  grid_->OnHeld([link] {
    SheetWindow *const self = link->window;
    if (self != nullptr && self->first_) {
      self->first_ = false;
      if (self->handlers_.on_held) {
        self->handlers_.on_held();
      }
    }
  });
  // Each edit in the edit field shows in the formula bar and the other way
  // round, while an edit is open (R21).
  edit_->OnEdited([link](const std::string &text) {
    if (SheetWindow *const self = link->window) {
      self->Follow(false, text);
    }
    return std::optional<std::string>();
  });
  bar_->OnEdited([link](const std::string &text) {
    if (SheetWindow *const self = link->window) {
      self->Follow(true, text);
    }
    return std::optional<std::string>();
  });
}

// Sets the field that is not the one the edit is in to `text`; a text the field
// can't hold leaves it as it was.
void SheetWindow::Mirror(bool in_bar, const std::string &text) {
  Ignore((in_bar ? edit_ : bar_)->SetText(text));
}

// The user edited the bar (`from_bar`) or the edit field.
void SheetWindow::Follow(bool from_bar, const std::string &text) {
  if (session_->EditOpen()) {
    Mirror(from_bar, text);
  }
}

bool SheetWindow::SetCell(Address cell) {
  const Shown shown = session_->sheet().ShownAt(cell);
  const auto set = grid_->SetCell(RowOf(cell), ColumnOf(cell), shown.text(),
                                  CellKindOf(shown.kind));
  cells_set_ += set.has_value() ? 1 : 0;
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
  opened_ = std::string(text);
  Ignore(grid_->OpenEdit(cell.row, cell.column, in_bar ? *bar_ : *edit_, text));
}

void SheetWindow::EndEdit() { grid_->EndEdit(); }

void SheetWindow::ShowAddress(Address cell) {
  Ignore(address_->SetText(AddressText(cell)));
  Ignore(status_address_->SetText(AddressText(cell)));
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
    if (const SheetWindow *const self = link->window) {
      self->session_->OnPost();
    }
  });
}

}  // namespace solibre::spreadsheet
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
