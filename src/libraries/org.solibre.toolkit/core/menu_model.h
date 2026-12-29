// An app's further menus as the toolkit holds them (desktop R49, R50): the
// menus and their items, each call tested by `CheckMenus` on the state it would
// make before anything changes, and what the worker is not yet told, as
// `set-menu`, `remove-menu` and `set-app` messages. Pure.
#ifndef SOLIBRE_TOOLKIT_CORE_MENU_MODEL_H_
#define SOLIBRE_TOOLKIT_CORE_MENU_MODEL_H_

#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include <solibre/memory/memory.h>
#include <solibre/toolkit/error.h>

#include "ports.h"
#include "protocol/app.h"
#include "scene/menus.h"

namespace solibre::toolkit::detail {

class MenuModel {
 public:
  /// A model whose lists take their memory from `memory`, which outlives it:
  /// a change it can't give room for gives `kNoMemory` and changes nothing
  /// (file-tracking R42).
  explicit MenuModel(memory::MemoryPort &memory = memory::HeapMemory())
      : memory_(&memory) {}

  /// Adds a menu after the others, and gives its key, which names it until it
  /// is removed.
  [[nodiscard]] std::expected<std::uint32_t, Error> AddMenu(std::string title);
  [[nodiscard]] std::expected<void, Error> SetMenuTitle(std::uint32_t key,
                                                        std::string title);
  /// Removes that menu alone: the later ones move up a place and keep their
  /// keys and their items' ids. A key that names no menu changes nothing.
  void RemoveMenu(std::uint32_t key);

  /// Adds an item with a new id to the end of the menu, or of the submenu of
  /// that item id when `submenu` is not 0, and gives the id.
  [[nodiscard]] std::expected<std::uint32_t, Error> AddItem(
      std::uint32_t key, std::string title, std::string shortcut,
      std::uint32_t submenu = 0);
  /// Adds a separator, which has no id, to the end of the menu or submenu.
  [[nodiscard]] std::expected<void, Error> AddSeparator(
      std::uint32_t key, std::uint32_t submenu = 0);
  /// Adds an item that opens a submenu, with a new id, to the end of the menu,
  /// and gives the id, which names its submenu.
  [[nodiscard]] std::expected<std::uint32_t, Error> AddSubmenu(
      std::uint32_t key, std::string title);
  /// Removes the entry at `index` of the menu, or of the submenu of the item
  /// `submenu` when that is not 0, a submenu item with its submenu.
  /// `kOutOfRange` for a place with no entry.
  [[nodiscard]] std::expected<void, Error> RemoveAt(std::uint32_t key,
                                                    std::size_t index,
                                                    std::uint32_t submenu = 0);
  [[nodiscard]] std::expected<void, Error> SetItemTitle(std::uint32_t id,
                                                        std::string title);
  [[nodiscard]] std::expected<void, Error> SetItemEnabled(std::uint32_t id,
                                                          bool enabled);
  [[nodiscard]] std::expected<void, Error> SetItemShortcut(
      std::uint32_t id, std::string shortcut);
  /// Sets the item's mark, which makes it checkable for good (R46).
  [[nodiscard]] std::expected<void, Error> SetItemChecked(std::uint32_t id,
                                                          bool checked);
  /// Whether the item is checked: false when never set, or no item.
  [[nodiscard]] bool IsItemChecked(std::uint32_t id) const;
  /// Sets what runs when the item is picked; none for a handler that is
  /// empty. An id that names no item changes nothing.
  void SetHandler(std::uint32_t id, std::function<void()> handler);

  /// Sets whether the app handles Settings; sent at the next flush when it
  /// changes.
  void SetSettings(bool handles);

  /// Runs the handler of the item the desktop picked, if it has one.
  void Picked(std::uint32_t id);

  /// What the worker is not yet told, then nothing: a `remove-menu` first,
  /// then each changed menu in order, then `set-app`.
  [[nodiscard]] std::vector<Outbound> Flush();
  /// Everything, for a worker that knows nothing (R50), then nothing is
  /// waiting.
  [[nodiscard]] std::vector<Outbound> Replay();

 private:
  // Room the memory port gave for an entry, given back when the entry goes.
  class Room {
   public:
    Room() = default;
    Room(memory::MemoryPort &port, void *block, std::size_t bytes)
        : held_(Held{&port, block, bytes}) {}
    Room(const Room &) = delete;
    Room &operator=(const Room &) = delete;
    Room(Room &&other) noexcept : held_(std::exchange(other.held_, {})) {}
    Room &operator=(Room &&other) noexcept {
      if (this != &other) {
        Release();
        held_ = std::exchange(other.held_, {});
      }
      return *this;
    }
    ~Room() { Release(); }

   private:
    struct Held {
      memory::MemoryPort *port;
      void *block;
      std::size_t bytes;
    };
    void Release() {
      if (held_) {
        held_->port->Free(held_->block, held_->bytes);
        held_.reset();
      }
    }
    std::optional<Held> held_;
  };
  struct Item {  // NOLINT(misc-no-recursion): holds its submenu items
    std::uint32_t id = 0;
    std::string title;
    bool enabled = true;
    std::string shortcut;
    std::function<void()> handler;
    // None until first set: then the item is checkable for good.
    std::optional<bool> checked;
    // Whether the item opens a submenu, whose items are `items`.
    bool submenu = false;
    // The initializer keeps -Wmissing-field-initializers quiet.
    // NOLINTNEXTLINE(readability-redundant-member-init)
    std::vector<Item> items = {};
    // What the port gave for the entry's own bytes.
    // NOLINTNEXTLINE(readability-redundant-member-init)
    Room room = {};
  };
  struct Menu {
    std::uint32_t key = 0;
    std::string title;
    std::vector<Item> items;
    // NOLINTNEXTLINE(readability-redundant-member-init)
    Room room = {};
  };
  // The list an entry goes in: the items of a menu, or of a submenu item.
  struct List {
    Menu *menu;
    std::vector<Item> *items;
    bool in_submenu;
  };
  // What an item's own fields were before a change, for putting them back.
  struct Look {
    std::string title;
    bool enabled;
    std::string shortcut;
    std::optional<bool> checked;
  };
  // Where an item is: its menu's index and its own, and for an item of a
  // submenu, the place of the submenu item that holds it.
  struct Place {
    std::size_t menu = 0;
    std::size_t item = 0;
    std::optional<std::size_t> in_submenu = std::nullopt;
  };

  /// Adds `entry` with a new id to the menu or submenu, and gives the id.
  [[nodiscard]] std::expected<std::uint32_t, Error> AddEntry(
      std::uint32_t key, std::uint32_t submenu, Item entry);
  /// The items as `menu-items` carries them.
  [[nodiscard]] static std::vector<display::protocol::app::MenuItem> WireItems(
      const std::vector<Item> &items);
  [[nodiscard]] std::optional<std::size_t> IndexOf(std::uint32_t key) const;
  [[nodiscard]] std::optional<Place> Find(std::uint32_t id) const;
  /// The item at `place`, which `Find` gave.
  [[nodiscard]] const Item &At(const Place &place) const;
  [[nodiscard]] static Item &At(Menu &menu, const Place &place);
  /// The list the menu `key` holds, or the submenu of the item `submenu`
  /// when that is not 0; `kMenuItemInvalid` for none.
  [[nodiscard]] std::expected<List, Error> ListFor(std::uint32_t key,
                                                   std::uint32_t submenu);
  /// Tests `item` alone, as it would stand in a list: its own rules, and its
  /// shortcut against those the other items hold. Each change is tested on
  /// what it touches, not on the whole, so a menu is built in linear time.
  [[nodiscard]] std::expected<void, Error> CheckEntry(const Item &item,
                                                      bool in_submenu) const;
  /// Takes room for `bytes` from the port: `kNoMemory` when it has none.
  [[nodiscard]] std::expected<Room, Error> Take(std::size_t bytes) const;
  /// The bytes an item, and a menu, ask of the port.
  [[nodiscard]] static std::size_t BytesOf(const Item &item);
  /// Notes that the item `id` holds `shortcut`, if it is one; and that it no
  /// longer does.
  void HoldShortcut(std::uint32_t id, const std::string &shortcut);
  void LetGo(std::uint32_t id, const std::string &shortcut);
  /// Lets go of the shortcuts of `item` and of the items of its submenu.
  void LetGoOf(const Item &item);
  /// Changes the item `id` names in place with `change`, undoing it when the
  /// item no longer holds every rule or the port has no room for it.
  template <typename Change>
  [[nodiscard]] std::expected<void, Error> EditItem(std::uint32_t id,
                                                    const Change &change);
  /// Appends the menu at `index` as `set-menu`, its batches and their end.
  void AppendSetOf(std::size_t index, std::vector<Outbound> &out) const;

  memory::MemoryPort *memory_;
  std::vector<Menu> menus_;
  // The id of the item that holds each shortcut, across every menu.
  std::map<std::pair<char, bool>, std::uint32_t> shortcuts_;
  std::uint32_t next_key_ = 1;
  std::uint32_t next_item_ = 1;
  // The keys of the menus to send again.
  std::set<std::uint32_t> dirty_;
  // How many menus the worker holds, and the lowest place a menu has been
  // removed from since it was told.
  std::size_t told_ = 0;
  std::optional<std::size_t> removed_from_;
  bool settings_ = false;
  bool settings_dirty_ = false;
};

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_CORE_MENU_MODEL_H_
