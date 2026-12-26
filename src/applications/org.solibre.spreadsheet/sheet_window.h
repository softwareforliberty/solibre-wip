// One sheet's window (spreadsheet R13, R18, R21, R26, R49, Document window):
// the address box, the formula bar, and the grid with the edit field over its
// cell. It is a thin adapter: the grid's events go to the document's
// `SheetSession`, and the session's operations become calls on the grid.
#ifndef SOLIBRE_SPREADSHEET_SHEET_WINDOW_H_
#define SOLIBRE_SPREADSHEET_SHEET_WINDOW_H_

#include <expected>
#include <functional>
#include <memory>
#include <string>
#include <string_view>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/grid.h>
#include <solibre/toolkit/label.h>
#include <solibre/toolkit/text_field.h>
#include <solibre/toolkit/window.h>

#include "core/address.h"
#include "core/sheet_session.h"

namespace solibre::spreadsheet {

class SheetWindow final : private SessionOps {
 public:
  /// What the window tells its owner, each on the thread of the event loop
  /// and none after the owner has destroyed the window.
  struct Handlers {
    /// A settle's answer, once: true to go on.
    std::function<void(bool ok)> on_settled;
    /// The window's first cell sets were refused (R26): No memory.
    std::function<void()> on_refused;
    /// The grid held the window's first cell sets (file-tracking R33): once,
    /// never for the cells the app sets after them.
    std::function<void()> on_held;
  };

  /// A window of `application`, which is connected, for `session`, which
  /// outlives it.
  SheetWindow(toolkit::Application &application, SheetSession &session,
              Handlers handlers);
  SheetWindow(const SheetWindow &) = delete;
  SheetWindow &operator=(const SheetWindow &) = delete;
  SheetWindow(SheetWindow &&) = delete;
  SheetWindow &operator=(SheetWindow &&) = delete;
  /// Stops the handlers the toolkit keeps from running, and the session from
  /// asking the grid.
  ~SheetWindow() override;

  /// Makes the window titled `title`, 800 by 560, and sets every cell of the
  /// sheet in its first transaction; the window, or the error that stopped
  /// it, no window being left.
  [[nodiscard]] std::expected<std::reference_wrapper<toolkit::Window>,
                              toolkit::Error>
  Show(const std::string &title);

 private:
  struct Link;

  // SessionOps: what the session asks of the grid.
  bool SetCell(Address cell) override;
  void Select(Address cell) override;
  void OpenEdit(bool in_bar, std::string_view text) override;
  void EndEdit() override;
  void ShowAddress(Address cell) override;
  void ShowBar(std::string_view text) override;
  void Settled(bool ok) override;
  void RequestPost() override;

  [[nodiscard]] bool Build(toolkit::Window &window);
  void WatchGrid();
  void WatchAnswers();
  void Mirror(bool in_bar, const std::string &text);
  void Follow(bool from_bar, const std::string &text);

  toolkit::Application *application_;
  SheetSession *session_;
  Handlers handlers_;
  std::shared_ptr<Link> link_;
  toolkit::Grid *grid_ = nullptr;
  toolkit::Label *address_ = nullptr;
  toolkit::Label *status_address_ = nullptr;
  toolkit::TextField *bar_ = nullptr;
  toolkit::TextField *edit_ = nullptr;
  // Until the grid answers the window's first cell sets, a refusal is theirs
  // (R26); after, the toolkit sends the cells again (R49).
  bool first_ = false;
  int cells_set_ = 0;
  // The text the app last opened an edit with, and the pending text it will
  // hold after it.
  std::string opened_;
  std::string pending_;
};

}  // namespace solibre::spreadsheet

#endif  // SOLIBRE_SPREADSHEET_SHEET_WINDOW_H_
