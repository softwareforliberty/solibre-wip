// A page stack (toolkit-showcase R11).
#ifndef SOLIBRE_TOOLKIT_PAGE_STACK_H_
#define SOLIBRE_TOOLKIT_PAGE_STACK_H_

// jscpd:ignore-start (each header names the toolkit headers it uses, as the
// include check asks)
#include <concepts>
#include <cstddef>
#include <expected>
#include <functional>
#include <memory>
#include <utility>
#include <vector>

#include <solibre/toolkit/error.h>
#include <solibre/toolkit/export.h>
#include <solibre/toolkit/widget.h>
// jscpd:ignore-end

namespace solibre::toolkit {

class Column;
class StackSidebar;

/// A stack of 1 to 64 pages, which shows one: the first unless set. The others
/// are hidden as a tab view's unselected tabs are: drawn nowhere, taking no
/// focus, a field in one keeping its text, and a focused control in one that
/// is hidden losing the focus.
class SOLIBRE_TOOLKIT_EXPORT PageStack final : public Widget {
 public:
  /// A stack with no page.
  PageStack();
  PageStack(const PageStack &) = delete;
  PageStack &operator=(const PageStack &) = delete;
  PageStack(PageStack &&) = delete;
  PageStack &operator=(PageStack &&) = delete;
  /// Takes the stack out of its window, with its pages.
  ~PageStack() override;

  /// Adds a page after the others, which the stack owns, and gives a
  /// reference to it. `Error::kOutOfRange` for a sixty-fifth page, and the
  /// error of a rule `content` breaks; the content is destroyed then.
  // jscpd:ignore-start (a constrained template, so it is declared in each class
  // that takes content)
  template <std::derived_from<Widget> W>
  [[nodiscard]] std::expected<std::reference_wrapper<W>, Error> AddPage(
      std::unique_ptr<W> content) {
    return detail::AsPlaced<W>(
        Place(std::unique_ptr<Widget>(std::move(content))));
  }
  // jscpd:ignore-end

  /// Shows the page at `index`, from 0, without calling `OnShown`.
  /// `Error::kOutOfRange` for an index that is no page.
  [[nodiscard]] std::expected<void, Error> SetShown(std::size_t index);
  /// The index of the shown page.
  [[nodiscard]] std::size_t Shown() const;
  /// How many pages.
  [[nodiscard]] std::size_t Size() const;
  /// Sets what runs, on the thread of the event loop, with the index of a page
  /// shown by the user through a sidebar.
  void OnShown(std::function<void(std::size_t)> handler);

 private:
  friend class StackSidebar;

  [[nodiscard]] std::expected<std::reference_wrapper<Widget>, Error> Place(
      std::unique_ptr<Widget> content);
  // What the stack sidebar hears of each page shown, `SetShown` included, in a
  // slot apart from the app's handler.
  void WatchShown(std::function<void(std::size_t)> watcher);
  // Hides every page but the shown one, and tells the watcher.
  void Show();
  // Shows the page at `index` as the user chose it through a sidebar: as
  // `SetShown` does, then tells the app's handler.
  [[nodiscard]] std::expected<void, Error> ShowByUser(std::size_t index);

  std::vector<std::unique_ptr<Column>> held_;
  std::vector<Column *> pages_;
  std::size_t shown_ = 0;
  std::function<void(std::size_t)> on_shown_;
  std::function<void(std::size_t)> watcher_;
};

}  // namespace solibre::toolkit

#endif  // SOLIBRE_TOOLKIT_PAGE_STACK_H_
