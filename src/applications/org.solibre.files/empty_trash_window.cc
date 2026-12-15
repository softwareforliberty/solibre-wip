#include "empty_trash_window.h"

// jscpd:ignore-start (a source names the headers it uses, as its header does)
#include <cstddef>
#include <functional>
#include <memory>
#include <utility>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/button.h>
#include <solibre/toolkit/column.h>
#include <solibre/toolkit/label.h>
#include <solibre/toolkit/row.h>
#include <solibre/toolkit/types.h>

#include "browse/folder_view.h"
#include "core/texts.h"
#include "small_window.h"
// jscpd:ignore-end

// The sizes are the spec's Empty Trash window, in logical units.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace solibre::files {

namespace {

constexpr toolkit::Size kWindowSize{420, 160};
constexpr const char *kTitle = "Files";

}  // namespace

EmptyTrashWindow::EmptyTrashWindow(toolkit::Application &application,
                                   std::size_t count,
                                   std::function<void()> on_confirmed,
                                   SmallWindow::Notify on_closed,
                                   SmallWindow::Notify on_focused)
    : count_(count),
      on_confirmed_(std::move(on_confirmed)),
      window_(application, std::move(on_closed), std::move(on_focused)) {}

bool EmptyTrashWindow::Open() {
  return window_.Open(kTitle, kWindowSize, [this](toolkit::Column &column) {
    auto text = std::make_unique<toolkit::Label>(EmptyTrashText(count_));
    Ignore(text->SetFont("font.body"));
    Ignore(text->SetWrap(toolkit::Wrap::kWords));
    Ignore(text->SetGrow(1));
    Ignore(column.Add(std::move(text)));
    auto buttons = std::make_unique<toolkit::Row>();
    Ignore(buttons->SetJustify(toolkit::Justify::kEnd));
    Ignore(buttons->SetGap(toolkit::Metric::Role("card.gap")));
    auto cancel = std::make_unique<toolkit::Button>("Cancel");
    cancel->OnClicked([this] { window_.Close(); });
    auto empty = std::make_unique<toolkit::Button>("Empty Trash");
    empty->OnClicked([this] {
      if (on_confirmed_) {
        on_confirmed_();
      }
      window_.Close();
    });
    Ignore(buttons->Add(std::move(cancel)));
    Ignore(buttons->Add(std::move(empty)));
    Ignore(column.Add(std::move(buttons)));
  });
}

}  // namespace solibre::files
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
