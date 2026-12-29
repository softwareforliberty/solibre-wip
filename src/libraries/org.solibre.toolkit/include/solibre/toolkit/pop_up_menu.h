// A pop-up menu (toolkit-parts R24 to R27).
#ifndef SOLIBRE_TOOLKIT_POP_UP_MENU_H_
#define SOLIBRE_TOOLKIT_POP_UP_MENU_H_

// jscpd:ignore-start (each header names the toolkit headers it uses, as the
// include check asks)
#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <solibre/toolkit/error.h>
#include <solibre/toolkit/export.h>
#include <solibre/toolkit/types.h>
// jscpd:ignore-end

namespace solibre::toolkit {

class Application;

namespace detail {
struct WindowSpec;
}  // namespace detail
class Desktop;
class Widget;
class Window;

/// The part of a pop-up menu that does not depend on the app's value type:
/// the items, their places, and showing them. Use `PopUpMenu<T>`, which holds
/// the values.
class SOLIBRE_TOOLKIT_EXPORT PopUpMenuCore final {
 public:
  /// A menu with no item, over `application`, which outlives it.
  explicit PopUpMenuCore(Application &application);
  PopUpMenuCore(const PopUpMenuCore &) = delete;
  PopUpMenuCore &operator=(const PopUpMenuCore &) = delete;
  PopUpMenuCore(PopUpMenuCore &&) = delete;
  PopUpMenuCore &operator=(PopUpMenuCore &&) = delete;
  /// Forgets the menu: an answer that comes later is heard by no one.
  ~PopUpMenuCore();

  /// Adds an item after the others: `title` 1 to 64 bytes and `shortcut` at
  /// most 16 bytes, each of display text, which binds no key.
  /// `Error::kOutOfRange` for either outside that; nothing is added then. No
  /// count of entries bounds the menu.
  [[nodiscard]] std::expected<void, Error> AddItem(std::string title,
                                                   std::string shortcut);
  /// Adds a separator after the others.
  [[nodiscard]] std::expected<void, Error> AddSeparator();
  /// Sets whether the entry at `index`, from 0 and counting separators, is
  /// enabled. `Error::kOutOfRange` for a separator or an index past the last.
  [[nodiscard]] std::expected<void, Error> SetEnabled(std::size_t index,
                                                      bool enabled);
  /// Sets whether the entry at `index`, from 0 and counting separators, is
  /// checked (toolkit-showcase R25). `Error::kOutOfRange` for a separator or
  /// an index past the last.
  [[nodiscard]] std::expected<void, Error> SetChecked(std::size_t index,
                                                      bool checked);
  /// How many entries, separators included.
  [[nodiscard]] std::size_t Size() const;

  /// Opens the menu below `anchor`, a widget of a shown normal window, its
  /// left at the widget's left. `Error::kOutOfRange` for a widget in no shown
  /// window, a menu with no item, and from the desktop's connection;
  /// `Error::kNotConnected` before `Connect`. Nothing is shown then.
  [[nodiscard]] std::expected<void, Error> Show(const Widget &anchor);
  /// Opens the menu with its left 4 units after the trailing edge of `beside`
  /// and its top at `anchor`'s (toolkit-showcase R17), for a sidebar's menu
  /// of children. Refused as `Show` of `anchor` is, and for a `beside` in no
  /// shown window.
  [[nodiscard]] std::expected<void, Error> ShowBeside(const Widget &anchor,
                                                      const Widget &beside);
  /// Opens the menu with its top left at `at` in the content of `window`, a
  /// shown normal window of the app's, moved left and up to stay on screen.
  /// Refused as `Show` of a widget is, and for a point outside the content.
  [[nodiscard]] std::expected<void, Error> Show(Window &window, Point at);

  /// Sets what runs, on the thread of the event loop, once for each time the
  /// menu was shown, with the place of the entry picked, from 0, or none when
  /// it closed without a pick.
  void OnPicked(std::function<void(std::optional<std::size_t>)> handler);

 private:
  friend class Desktop;
  struct State;

  // Shows the menu below `anchor`, and beside `beside` unless it is null.
  [[nodiscard]] std::expected<void, Error> ShowFrom(const Widget &anchor,
                                                    const Widget *beside);
  // Opens the menu in the window `owner`, below the node `anchor` or, with
  // none, at `at`.
  [[nodiscard]] std::expected<void, Error> Open(std::uint32_t owner, int anchor,
                                                Point at, int beside);
  // Puts the items in the spec of the menu window; `Error::kOutOfRange` for
  // none.
  [[nodiscard]] std::expected<void, Error> Fill(detail::WindowSpec &spec) const;
  // Has the answer of the pop-up or menu window `id` run `OnPicked`, unless
  // `before` takes the item first, by returning true.
  void Listen(std::uint32_t id, std::function<bool(std::uint32_t)> before = {});

  Application *application_;
  std::shared_ptr<State> state_;
};

/// A menu of items that give back the app's values, shown over a window: a
/// click on an enabled item closes the menu and answers that item's value; a
/// click on a disabled item or a separator does nothing; Escape, a press
/// outside it, keyboard focus moving and the window closing close it,
/// answering none. A menu shown while its window has no keyboard focus closes
/// at once, answering none. It is 480 units wide at most, a title and then a
/// shortcut text cut to fit and ending in an ellipsis.
template <typename T>
class PopUpMenu final {
 public:
  /// A menu with no item, over `application`, which outlives it.
  explicit PopUpMenu(Application &application) : core_(application) {
    core_.OnPicked([this](std::optional<std::size_t> place) {
      const auto handler = on_answer_;
      if (handler) {
        handler(place ? std::optional<T>(values_.at(*place)) : std::nullopt);
      }
    });
  }
  PopUpMenu(const PopUpMenu &) = delete;
  PopUpMenu &operator=(const PopUpMenu &) = delete;
  PopUpMenu(PopUpMenu &&) = delete;
  PopUpMenu &operator=(PopUpMenu &&) = delete;
  ~PopUpMenu() = default;

  /// Adds an item that answers `value`, checked as `PopUpMenuCore::AddItem`
  /// does.
  [[nodiscard]] std::expected<void, Error> AddItem(std::string title,
                                                   std::string shortcut,
                                                   T value) {
    const auto added = core_.AddItem(std::move(title), std::move(shortcut));
    if (added) {
      values_.emplace_back(std::move(value));
    }
    return added;
  }
  /// Adds a separator.
  [[nodiscard]] std::expected<void, Error> AddSeparator() {
    const auto added = core_.AddSeparator();
    if (added) {
      values_.emplace_back(std::nullopt);
    }
    return added;
  }
  /// Sets whether the entry at `index`, from 0 and counting separators, is
  /// enabled; `Error::kOutOfRange` for a separator or an index past the last.
  [[nodiscard]] std::expected<void, Error> SetEnabled(std::size_t index,
                                                      bool enabled) {
    return core_.SetEnabled(index, enabled);
  }

  /// Sets whether the entry at `index` is checked, as `PopUpMenuCore` says.
  [[nodiscard]] std::expected<void, Error> SetChecked(std::size_t index,
                                                      bool checked) {
    return core_.SetChecked(index, checked);
  }

  /// Opens the menu below `anchor`, as `PopUpMenuCore::Show` says.
  [[nodiscard]] std::expected<void, Error> Show(const Widget &anchor) {
    return core_.Show(anchor);
  }
  /// Opens the menu at `at` in `window`, as `PopUpMenuCore::Show` says.
  [[nodiscard]] std::expected<void, Error> Show(Window &window, Point at) {
    return core_.Show(window, at);
  }

  /// Sets what runs, on the thread of the event loop, once for each time the
  /// menu was shown: with the value of the item picked, or none when the menu
  /// closed without a pick. The answer waits for the app while it hangs.
  void OnAnswer(std::function<void(std::optional<T>)> handler) {
    on_answer_ = std::move(handler);
  }

  /// The part that does not depend on `T`, which `Desktop::CreateMenuWindow`
  /// takes.
  [[nodiscard]] PopUpMenuCore &Core() { return core_; }

 private:
  PopUpMenuCore core_;
  std::vector<std::optional<T>> values_;
  std::function<void(std::optional<T>)> on_answer_;
};

}  // namespace solibre::toolkit

#endif  // SOLIBRE_TOOLKIT_POP_UP_MENU_H_
