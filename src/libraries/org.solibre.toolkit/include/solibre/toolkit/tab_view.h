// A tab view: tabs over their content (toolkit-parts R70).
#ifndef SOLIBRE_TOOLKIT_TAB_VIEW_H_
#define SOLIBRE_TOOLKIT_TAB_VIEW_H_

// jscpd:ignore-start (each header names the toolkit headers it uses, as the
// include check asks)
#include <concepts>
#include <cstddef>
#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <solibre/toolkit/error.h>
#include <solibre/toolkit/export.h>
#include <solibre/toolkit/widget.h>
// jscpd:ignore-end

namespace solibre::toolkit {

class Column;
class Row;
class Separator;

/// A strip of tab buttons, 32 units high, over a separator and the content of
/// the selected tab, which takes the room left. The first tab added is the one
/// selected. The selected tab's title is in `text.title` over an accent line 2
/// units high; the others' are in `text.secondary`. The content of a tab that
/// is not selected is hidden, not removed: it draws nothing and takes no press
/// or focus, and a field in it keeps its text, caret and history. A control
/// that had keyboard focus in it loses it. A tab button is a button: a click,
/// Space or Enter on it selects it.
class SOLIBRE_TOOLKIT_EXPORT TabView final : public Widget {
 public:
  /// A tab view with no tab.
  TabView();
  TabView(const TabView &) = delete;
  TabView &operator=(const TabView &) = delete;
  TabView(TabView &&) = delete;
  TabView &operator=(TabView &&) = delete;
  /// Takes the view out of its window, with its tabs.
  ~TabView() override;

  /// Adds a tab after the others, whose button shows `title`, 1 to 32 bytes of
  /// display text, over `content`, which the view owns, and gives a reference
  /// to the content. `Error::kOutOfRange` for a title outside that range or a
  /// seventeenth tab, and the error of a rule `content` breaks; the content is
  /// destroyed and nothing is added then.
  // jscpd:ignore-start (a constrained template, so it is declared in each class
  // that takes content)
  template <std::derived_from<Widget> W>
  [[nodiscard]] std::expected<std::reference_wrapper<W>, Error> AddTab(
      const std::string &title, std::unique_ptr<W> content) {
    return detail::AsPlaced<W>(
        Place(title, std::unique_ptr<Widget>(std::move(content))));
  }
  // jscpd:ignore-end

  /// Selects the tab at `index`, from 0, without calling `OnSelected`.
  /// `Error::kOutOfRange` for an index that is no tab.
  [[nodiscard]] std::expected<void, Error> SetSelected(std::size_t index);
  /// The index of the selected tab, or none while the view has no tab.
  [[nodiscard]] std::optional<std::size_t> Selected() const;
  /// Sets what runs, on the thread of the event loop, with the index of a tab
  /// the user selects, when that is not the one selected already.
  void OnSelected(std::function<void(std::size_t)> handler);

 private:
  struct Tab;

  [[nodiscard]] std::expected<std::reference_wrapper<Widget>, Error> Place(
      const std::string &title, std::unique_ptr<Widget> content);
  // Shows the selected tab's content and its accent line, and hides the rest.
  void Show();
  // What a click on the tab does.
  void Click(std::size_t index);

  std::function<void(std::size_t)> on_selected_;
  std::vector<std::unique_ptr<Tab>> tabs_;
  std::size_t selected_ = 0;
  std::unique_ptr<Row> strip_;
  std::unique_ptr<Separator> rule_;
  std::unique_ptr<Column> area_;
};

}  // namespace solibre::toolkit

#endif  // SOLIBRE_TOOLKIT_TAB_VIEW_H_
