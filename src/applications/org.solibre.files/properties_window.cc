#include "properties_window.h"

// jscpd:ignore-start (a source names the headers it uses, as its header does)
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/column.h>
#include <solibre/toolkit/label.h>
#include <solibre/toolkit/row.h>
#include <solibre/toolkit/types.h>

#include "browse/folder_view.h"
#include "core/texts.h"
#include "small_window.h"
// jscpd:ignore-end

// The sizes are the spec's Properties window, in logical units.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace solibre::files {

namespace {

constexpr toolkit::Size kWindowSize{400, 220};
constexpr int kLabelWidth = 96;
constexpr int kGap = 8;

// A row of the window: the name of the property, then its value.
void AddRow(toolkit::Column &column, const PropertyRow &property) {
  auto row = std::make_unique<toolkit::Row>();
  Ignore(row->SetGap(Units(kGap)));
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
                                   SmallWindow::Notify on_closed,
                                   SmallWindow::Notify on_focused)
    : path_(std::move(path)),
      title_(std::move(title)),
      rows_(std::move(rows)),
      window_(application, std::move(on_closed), std::move(on_focused)) {}

bool PropertiesWindow::Open() {
  return window_.Open(title_, kWindowSize, [this](toolkit::Column &column) {
    for (const PropertyRow &row : rows_) {
      AddRow(column, row);
    }
  });
}

}  // namespace solibre::files
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
