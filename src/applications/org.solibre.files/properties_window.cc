#include "properties_window.h"

// jscpd:ignore-start (a source names the headers it uses, as its header does)
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/column.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/label.h>
#include <solibre/toolkit/row.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/window.h>

#include "core/texts.h"
// jscpd:ignore-end

// The sizes are the spec's Properties window, in logical units.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace solibre::files {

using toolkit::Ignore;

namespace {

constexpr toolkit::Size kWindowSize{400, 220};
constexpr int kLabelWidth = 96;
constexpr int kGap = 8;
constexpr std::uint32_t kEscape = 0xff1b;

// A row of the window: the name of the property, then its value.
void AddRow(toolkit::Column &column, const PropertyRow &property) {
  auto row = std::make_unique<toolkit::Row>();
  Ignore(row->SetGap(toolkit::Metric::Units(kGap)));
  auto name = toolkit::Label::Body(property.label, "text.secondary")
                  .value_or(std::make_unique<toolkit::Label>(property.label));
  Ignore(name->SetWidth(toolkit::Length::Units(kLabelWidth)));
  Ignore(name->SetShrink(0));
  auto value = toolkit::Label::Body(property.value, "text.body")
                   .value_or(std::make_unique<toolkit::Label>(property.value));
  Ignore(value->SetGrow(1));
  Ignore(value->SetWrap(toolkit::Wrap::kWords));
  Ignore(row->Add(std::move(name)));
  Ignore(row->Add(std::move(value)));
  Ignore(column.Add(std::move(row)));
}

}  // namespace

PropertiesWindow::PropertiesWindow(toolkit::Application &application,
                                   std::string path, std::string title,
                                   std::vector<PropertyRow> rows,
                                   Notify on_closed, Notify on_focused)
    : application_(&application),
      path_(std::move(path)),
      title_(std::move(title)),
      rows_(std::move(rows)),
      on_closed_(std::move(on_closed)),
      on_focused_(std::move(on_focused)) {}

PropertiesWindow::~PropertiesWindow() { *alive_ = false; }

// An ordinary window of the close button only, not resizable, holding a
// card's column of the rows.
bool PropertiesWindow::Open() {
  auto made = application_->CreateWindow(
      title_, kWindowSize, {.resizable = false, .minimum = kWindowSize});
  if (!made) {
    return false;
  }
  window_ = &made->get();
  WireWindow();
  // jscpd:ignore-start (the card of Text Editor's window_parts.h: the apps
  // share no source)
  const auto content = window_->SetContent(std::make_unique<toolkit::Column>());
  if (!content) {
    // The window that was made must not stay on screen without its owner.
    toolkit::Window *const failed = window_;
    window_ = nullptr;
    failed->Close();
    return false;
  }
  toolkit::Column &column = content->get();
  Ignore(column.SetPadding(toolkit::Metric::Role("card.padding")));
  Ignore(column.SetGap(toolkit::Metric::Role("card.gap")));
  Ignore(column.SetAlign(toolkit::Align::kStretch));
  // jscpd:ignore-end
  for (const PropertyRow &row : rows_) {
    AddRow(column, row);
  }
  return true;
}

// The window's handlers. They outlive this window only when it fails to
// open, and then they do nothing.
void PropertiesWindow::WireWindow() {
  window_->OnClose([this, alive = alive_] {
    // The window goes at the end of this turn.
    if (*alive && window_ != nullptr) {
      window_ = nullptr;
      PostClosed();
    }
    return true;
  });
  window_->OnKey([this, alive = alive_](const toolkit::Key &key) {
    if (*alive && key.pressed && key.keysym == kEscape) {
      Close();
    }
  });
  window_->OnFocused([this, alive = alive_](bool focused) {
    if (*alive && focused && on_focused_) {
      on_focused_();
    }
  });
}

void PropertiesWindow::Close() {
  if (window_ == nullptr) {
    return;
  }
  toolkit::Window *const closing = window_;
  window_ = nullptr;
  closing->Close();
  PostClosed();
}

// The owner is told after the turn, with a copy of the call, since it may
// destroy this window.
void PropertiesWindow::PostClosed() {
  application_->Post([alive = alive_, on_closed = on_closed_] {
    if (*alive && on_closed) {
      on_closed();
    }
  });
}

void PropertiesWindow::Raise() {
  if (window_ != nullptr) {
    Ignore(window_->Raise());
  }
}

}  // namespace solibre::files
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
