// A toolbar: a row of buttons and controls along a window's top
// (toolkit-parts R21).
#ifndef SOLIBRE_TOOLKIT_TOOLBAR_H_
#define SOLIBRE_TOOLKIT_TOOLBAR_H_

// jscpd:ignore-start (each file names the headers it uses, as the include check
// asks)
#include <concepts>
#include <expected>
#include <functional>
#include <memory>
#include <utility>

#include <solibre/toolkit/error.h>
#include <solibre/toolkit/export.h>
#include <solibre/toolkit/row.h>
#include <solibre/toolkit/widget.h>
// jscpd:ignore-end

namespace solibre::toolkit {

namespace detail {
class EdgeLine;
}  // namespace detail

/// A row 40 high, with padding 0 8, a gap of 8 and its children centered
/// across, which the app adds in order and one of which can grow to the rest
/// with `SetGrow`. Its edge line, a separator along its bottom, is off until
/// asked for.
class SOLIBRE_TOOLKIT_EXPORT Toolbar final : public Widget {
 public:
  /// An empty toolbar with no edge line.
  Toolbar();
  Toolbar(const Toolbar &) = delete;
  Toolbar &operator=(const Toolbar &) = delete;
  Toolbar(Toolbar &&) = delete;
  Toolbar &operator=(Toolbar &&) = delete;
  /// Takes the toolbar out of its window, with its children.
  ~Toolbar() override;

  /// Adds `child` after the others, and gives a reference to it, or the rule
  /// that was broken, as `Row::Add` does.
  template <std::derived_from<Widget> W>
  [[nodiscard]] std::expected<std::reference_wrapper<W>, Error> Add(
      std::unique_ptr<W> child) {
    return row_->Add(std::move(child));
  }
  /// Adds `child` before `before`, one of the toolbar's children, as
  /// `Row::Insert` does.
  template <std::derived_from<Widget> W>
  [[nodiscard]] std::expected<std::reference_wrapper<W>, Error> Insert(
      const Widget &before, std::unique_ptr<W> child) {
    return row_->Insert(before, std::move(child));
  }
  /// Takes `child` out of the toolbar and gives it back, or
  /// `Error::kOutOfRange` when it is not one of its children.
  template <std::derived_from<Widget> W>
  [[nodiscard]] std::expected<std::unique_ptr<W>, Error> Remove(W &child) {
    return row_->Remove(child);
  }
  /// Removes every child and destroys them.
  void Clear();

  /// Sets whether the toolbar has its edge line.
  [[nodiscard]] std::expected<void, Error> SetEdgeLine(bool on);

 private:
  std::unique_ptr<Row> row_;
  std::unique_ptr<detail::EdgeLine> edge_;
};

}  // namespace solibre::toolkit

#endif  // SOLIBRE_TOOLKIT_TOOLBAR_H_
