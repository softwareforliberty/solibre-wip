// Text Editor's View menu (toolkit-polish R43): one checkable item, `Status
// Bar`, which shows or hides the status bar of every open document window.
#ifndef SOLIBRE_TEXT_EDITOR_VIEW_MENU_H_
#define SOLIBRE_TEXT_EDITOR_VIEW_MENU_H_

// jscpd:ignore-start (a header names the headers it uses, as its source does)
#include <cstdint>
#include <utility>
#include <vector>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/menu.h>
#include <solibre/toolkit/status_bar.h>
// jscpd:ignore-end

namespace solibre::texteditor {

/// The View menu and the bars it governs. It outlives every document.
class ViewMenu final {
 public:
  /// What a bar holds while it follows the menu: the bar stops following
  /// when this is destroyed, so no call pairs with `Follow` by hand.
  class Follower final {
   public:
    Follower(const Follower &) = delete;
    Follower &operator=(const Follower &) = delete;
    Follower(Follower &&other) noexcept
        : menu_(std::exchange(other.menu_, nullptr)), id_(other.id_) {}
    Follower &operator=(Follower &&other) noexcept;
    ~Follower() { Leave(); }

   private:
    friend class ViewMenu;
    Follower(ViewMenu &menu, std::uint64_t id) : menu_(&menu), id_(id) {}
    void Leave();

    ViewMenu *menu_;
    std::uint64_t id_;
  };

  /// A View menu not yet added, whose bars are shown. `application` outlives
  /// it.
  explicit ViewMenu(toolkit::Application &application)
      : application_(&application) {}
  ViewMenu(const ViewMenu &) = delete;
  ViewMenu &operator=(const ViewMenu &) = delete;
  ViewMenu(ViewMenu &&) = delete;
  ViewMenu &operator=(ViewMenu &&) = delete;
  /// Clears the item's handler, which the application outlives.
  ~ViewMenu();

  /// Adds the `View` menu after the application's others, its `Status Bar`
  /// item checked. Called once.
  void AddMenu();
  /// Whether the bars are shown now.
  [[nodiscard]] bool BarsShown() const { return shown_; }
  /// Sets `bar` to the setting now and at each change, until the follower
  /// that comes back is destroyed, which must be before `bar` is.
  [[nodiscard]] Follower Follow(toolkit::StatusBar &bar);

 private:
  struct Followed {
    std::uint64_t id;
    toolkit::StatusBar *bar;
  };

  void Flip();
  void Forget(std::uint64_t id);

  toolkit::Application *application_;
  toolkit::MenuItem *item_ = nullptr;
  bool shown_ = true;
  std::uint64_t next_id_ = 1;
  std::vector<Followed> followed_;
};

}  // namespace solibre::texteditor

#endif  // SOLIBRE_TEXT_EDITOR_VIEW_MENU_H_
