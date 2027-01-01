// One window's nodes as the toolkit holds them: their ids, their records and
// children, and what the worker has not yet been told (toolkit-demo R51, R52,
// R54, R56). Pure: it turns changes into the messages that send them, and
// tests every rule of the scene before a record changes.
#ifndef SOLIBRE_TOOLKIT_CORE_WINDOW_MODEL_H_
#define SOLIBRE_TOOLKIT_CORE_WINDOW_MODEL_H_

#include <cstddef>
#include <cstdint>
#include <expected>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include <solibre/toolkit/error.h>
#include <solibre/toolkit/types.h>

#include "events.h"
#include "node_state.h"
#include "ports.h"
#include "protocol/app.h"
#include "scene/rules.h"

namespace solibre::toolkit::detail {

/// The toolkit's error for the scene's rule that was broken.
[[nodiscard]] Error ErrorFor(display::scene::Rule rule);

/// The toolkit's error for a check of the scene that failed, or success.
[[nodiscard]] std::expected<void, Error> Mapped(
    const display::scene::Check &check);

/// How many messages the next transaction holds so far, across every window,
/// which the scene limits (R56): each model adds what its changes will send
/// and the loop starts again from 0 once the transaction is sent.
class PendingChanges {
 public:
  /// Whether `more` messages fit in the transaction.
  [[nodiscard]] std::expected<void, Error> Room(std::size_t more) const;
  /// Counts `more` messages.
  void Add(std::size_t more) { count_ += more; }
  /// Counts `more` messages that may yet be dropped unsent, and notes them
  /// in `counted`, which whatever would send them keeps.
  void Add(std::size_t more, CountedChanges &counted) {
    if (counted.transaction != transaction_) {
      counted = {.transaction = transaction_, .messages = 0};
    }
    counted.messages += more;
    count_ += more;
  }
  /// Stops counting what `counted` notes, which will not be sent after all.
  /// What it added to a transaction that has gone is no longer counted.
  void Drop(CountedChanges &counted) {
    if (counted.transaction == transaction_) {
      count_ -= counted.messages;
    }
    counted = {};
  }
  /// Counts nothing: the transaction was sent.
  void Reset() {
    count_ = 0;
    ++transaction_;
  }
  /// The messages counted.
  [[nodiscard]] std::size_t Count() const { return count_; }

 private:
  std::size_t count_ = 0;
  std::uint64_t transaction_ = 0;
};

/// The kinds of window: only the desktop makes any but a normal one.
enum class WindowKind : std::uint8_t {
  /// An app's own window.
  kNormal,
  /// The menu bar.
  kBar,
  /// The dock.
  kDock,
  /// A menu, fitted to its content below an anchor in the bar.
  kMenu,
  /// An app's panel window: above every normal window while the app is the
  /// focused app (toolkit-parts R11).
  kPanel,
};

// Plain values: their members are their interface.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)

/// The list of items a submenu item of a menu window opens (file-tracking
/// R36): the item's id and the items.
struct SubmenuList {
  std::uint32_t item = 0;
  std::vector<display::protocol::app::MenuItem> items;
};

/// An item of a submenu, as the desktop gives it: an empty title is a
/// separator.
struct SubmenuEntry {
  std::string title;
  bool enabled = true;
  std::string shortcut;
};

/// The ids a submenu's items answer with: `first` for its first entry, then one
/// more for each, and its holder's place in the menu.
struct SubmenuPlace {
  std::size_t at = 0;
  std::uint32_t first = 0;
  std::size_t count = 0;
};

/// What a window is made with.
struct WindowSpec {
  /// The title, 1 to 128 bytes.
  std::string title;
  /// The size, in logical units.
  Size size;
  /// The smallest size the window may be resized to.
  Size minimum;
  /// Whether the user may resize the window.
  bool resizable = false;
  /// The kind of window: only the desktop makes any but a normal one.
  WindowKind kind = WindowKind::kNormal;
  /// Where a bar or a dock is, in units from the screen's corner.
  Point at{.x = 0, .y = 0};
  /// The node of the bar a menu is placed below, or -1 for none.
  int anchor = -1;
  /// The title-bar buttons: 1 close, 2 minimize, 4 zoom.
  std::uint8_t buttons = 1;
  /// The id of the window this one is kept above, which is a normal window
  /// of the app that has been sent, or none.
  std::optional<std::uint32_t> owner = std::nullopt;
  /// A menu window's items, 1 to 32 (toolkit-parts R27); none for any other.
  // NOLINTNEXTLINE(readability-redundant-member-init): the compiler asks for it
  std::vector<display::protocol::app::MenuItem> items = {};
  /// The window a menu's submenu opens in, which no window of the app is, and
  /// the lists of its submenu items, sent after the menu's own (R36).
  std::optional<std::uint32_t> submenu_window = std::nullopt;
  // NOLINTNEXTLINE(readability-redundant-member-init): the compiler asks for it
  std::vector<SubmenuList> submenus = {};
};

// NOLINTEND(misc-non-private-member-variables-in-classes)

/// Makes the item of `spec` at `at` a submenu item that opens `entries`,
/// whose items are numbered from `next`, which then follows them: the place
/// of its answers. `Error::kOutOfRange` for a place past the items, a
/// separator's or one that is a submenu item already, and for no entry.
[[nodiscard]] std::expected<SubmenuPlace, Error> AddSubmenu(
    WindowSpec &spec, std::size_t at, std::span<const SubmenuEntry> entries,
    std::uint32_t &next);

class WindowModel {
 public:
  /// A window of the id, with its root node, which is node 0 and a box. The
  /// caller has checked `spec` with `CheckWindow`. `events` may be null.
  WindowModel(std::uint32_t id, WindowSpec spec, WindowEvents *events,
              PendingChanges &pending);
  /// Frees every node of the window: they stay alive and are in no window.
  ~WindowModel();

  WindowModel(const WindowModel &) = delete;
  WindowModel &operator=(const WindowModel &) = delete;
  WindowModel(WindowModel &&) = delete;
  WindowModel &operator=(WindowModel &&) = delete;

  /// Tests the rules of a new window: that `windows` windows exist already,
  /// of which `of_kind` are of its kind, its title and sides, and its minimum
  /// size; for a desktop kind, the floor of its kind and the desktop's limit
  /// on its windows in place of the minimum size. The device pixels of the
  /// existing windows, `pixels`, and of the new one at `scale`, are held to
  /// the connection's budget.
  [[nodiscard]] static std::expected<void, Error> CheckWindow(
      const WindowSpec &spec, std::size_t windows, std::size_t of_kind = 0,
      std::int64_t pixels = 0, double scale = 1);

  /// A size in device pixels at `scale`, as the worker counts it.
  [[nodiscard]] static std::int64_t DevicePixelsAt(Size size, double scale);
  /// This window's device pixels at `scale`.
  [[nodiscard]] std::int64_t DevicePixels(double scale) const {
    return DevicePixelsAt(size_, scale);
  }

  /// The window's id.
  [[nodiscard]] std::uint32_t Id() const { return id_; }
  /// The window's kind.
  [[nodiscard]] WindowKind Kind() const { return spec_.kind; }
  /// What hears the worker's messages for the window.
  [[nodiscard]] WindowEvents *Events() const { return events_; }
  /// The window's size, as the worker last said it.
  [[nodiscard]] Size CurrentSize() const { return size_; }
  /// Records the size the worker says the window has.
  void SetSize(Size size) { size_ = size; }
  /// Sets the window's title, 1 to 128 bytes, sent at the next flush as
  /// `set-title`, or in the creation when that has not been sent. Another
  /// length gives `kOutOfRange` and changes nothing.
  [[nodiscard]] std::expected<void, Error> SetTitle(std::string title);
  /// The window's root, node 0.
  [[nodiscard]] NodeState &Root() { return root_; }
  /// The node with the id, or null.
  [[nodiscard]] NodeState *Find(std::uint32_t node) const;
  /// The grid whose linked field or cell editor `field` is, or null.
  [[nodiscard]] NodeState *GridOwning(const NodeState &field) const;
  /// How many nodes the window holds, the root included.
  [[nodiscard]] std::size_t NodeCount() const { return counts_.nodes; }
  /// What the window holds that the scene limits.
  [[nodiscard]] const display::scene::WindowCounts &Counts() const {
    return counts_;
  }
  /// Whether the worker has been told of the window.
  [[nodiscard]] bool Created() const { return created_; }
  /// Whether `Flush` has anything to send.
  [[nodiscard]] bool Dirty() const;

  /// What the worker is not yet told, then nothing: the window's creation if
  /// it is new, the nodes removed, then each changed node, parents before
  /// children and children in their order. No `commit`.
  [[nodiscard]] std::vector<Outbound> Flush();

  /// The whole window as it is now, for a worker that knows nothing of it
  /// (R54): its creation at the latest size, then every node in order.
  /// Nothing is dirty after it.
  [[nodiscard]] std::vector<Outbound> Replay();

  /// Gives the window the memory that seals a text area's copy again when the
  /// worker needs it (text-editor R12): for a new session, and for a text area
  /// that joins the window again. Without it a copy is not sent again.
  void SetTextMemory(TextMemory &memory) { memory_ = &memory; }
  /// Whether a copy could not be sealed again since the last call, which
  /// loses its text on the worker: the loop ends with `out of memory`.
  [[nodiscard]] bool TakeTextLost() { return std::exchange(text_lost_, false); }
  /// Asks that the window have no focused control at the end of the turn, in
  /// place of any request of the turn before it (files-app R43).
  void RequestClearFocus();
  /// Asks that the focus, when it is on a node in `group`, move to `option` at
  /// the end of the turn, scrolling it into view when `reveal`
  /// (controls-state-in-app-part-1 R12).
  void MoveFocusWithin(const NodeState &group, const NodeState &option,
                       bool reveal);

  /// The grids, by node id, whose cells the toolkit could not build into a
  /// group since the last call (spreadsheet R49): the app hears
  /// `OnRefused(kNoMemory)` for each, outside the flush.
  [[nodiscard]] std::vector<std::uint32_t> TakeRefusedGrids() {
    return std::exchange(refused_grids_, {});
  }
  /// The message that destroys the window.
  [[nodiscard]] Message Destroy() const;

  /// Makes the window one the worker has never heard of, as when a window
  /// that is about to go is left out of a replay: its destruction is not
  /// sent.
  void Forget() { created_ = false; }

 private:
  friend class NodeState;

  // A group's focus move: the option moved to, whether that scrolls, and what
  // it added to the turn's changes.
  struct FocusMove {
    std::uint32_t option = 0;
    bool reveal = false;
    CountedChanges counted{};
  };

  // The turn's focus request: the field's id, or none for a clear, and what
  // it added to the turn's changes.
  struct FocusRequest {
    std::optional<std::uint32_t> field;
    CountedChanges counted{};
  };

  // A view's scroll: the row or node it scrolls to, and what it added to the
  // turn's changes.
  struct Scroll {
    std::uint32_t to = 0;
    CountedChanges counted{};
  };

  /// What `CheckWindow` checks of a window of a desktop kind.
  [[nodiscard]] static std::expected<void, Error> CheckDesktopWindow(
      const WindowSpec &spec, std::size_t of_kind);

  // The window's counts less the nodes, text and motions of the subtree
  // `leaving`, if there is one.
  [[nodiscard]] display::scene::WindowCounts CountsWithout(
      const NodeState *leaving) const;

  // What `NodeState` asks of the window it is in.
  [[nodiscard]] std::expected<void, Error> CheckJoin(
      const NodeState &parent, const NodeState &subtree,
      const NodeState *leaving = nullptr) const;
  [[nodiscard]] std::expected<void, Error> CheckRoom(std::size_t more) const {
    return pending_->Room(more);
  }
  void Join(NodeState &subtree);
  void Leave(NodeState &subtree);
  // Forgets the focus moves, scrolls and focus request of the node `id`, which
  // leaves: none is sent, so none counts any longer.
  void ForgetRequests(std::uint32_t id);
  // Makes `field`, or a clear for none, the turn's focus request.
  void RequestFocusOf(std::optional<std::uint32_t> field);
  // Makes `to` the turn's scroll of the view `view` among `scrolls`.
  [[nodiscard]] std::expected<void, Error> RequestScrollOf(
      std::map<std::uint32_t, Scroll> &scrolls, std::uint32_t view,
      std::uint32_t to);
  // Tells the window's events of a field, area or pressable box that leaves.
  void TellLeft(const NodeState &node) const;
  // The nodes the subtree's nodes are linked to by a label's link: the
  // control a text names, or the texts that name a control (toolkit-polish
  // R15). Those of them in this window send their records again.
  [[nodiscard]] static std::vector<NodeState *> PartnersOf(NodeState &subtree);
  void RecordAll(const std::vector<NodeState *> &nodes);
  [[nodiscard]] std::expected<void, Error> CheckChange(
      const NodeState &node, std::size_t text_bytes) const;
  void Recount(NodeState &node, std::size_t text_bytes);
  void RecordChanged(NodeState &node);
  // Asks that `field` take the window's focus, or that `list` scroll to
  // `row`, at the end of the turn (files-app R37, R38).
  void RequestFocus(const NodeState &field);
  [[nodiscard]] std::expected<void, Error> RequestScroll(const NodeState &list,
                                                         std::uint32_t row);
  // Asks that the scroll view `scroll` scroll to `target` at the end of the
  // turn (toolkit-showcase R12).
  [[nodiscard]] std::expected<void, Error> RequestScrollTo(
      const NodeState &scroll, const NodeState &target);
  // The requests that can still be made, as messages, after the nodes'.
  void EmitRequests(std::vector<Outbound> &out);
  // The groups' focus moves among them, and the scrolls.
  void EmitFocusMoves(std::vector<Outbound> &out);
  void EmitScrolls(std::vector<Outbound> &out);
  // A set of the text area's text, or a grid's cells or a call of it, waits
  // to be sent.
  void AreaQueued(NodeState &node);
  // The app set a field's text: its whole text waits to be sent.
  void FieldTextQueued(NodeState &node);
  // The toolkit edited a sent text area's text: a message waits to be sent.
  void AreaOutQueued(NodeState &node);
  // The messages of an area's edits, in order; text over the inline limit is
  // sealed, and one that cannot be is lost.
  void EmitAreaOut(NodeState &node, std::vector<Outbound> &out);
  // A grid's cells that changed, and its calls, as messages; and a grid told
  // again to a worker that knows none of it.
  void EmitGrid(NodeState &node, std::vector<Outbound> &out);
  void EmitGridCopy(NodeState &node, std::vector<Outbound> &out) const;
  [[nodiscard]] std::expected<void, Error> CheckMotion(
      const NodeState &node, std::size_t motions_after) const;
  void MotionChanged(NodeState &node, std::size_t before, bool queued);

  [[nodiscard]] std::uint32_t TakeId();
  [[nodiscard]] std::vector<NodeState *> Walk() { return root_.Subtree(); }
  void Emit(NodeState &node, std::vector<Outbound> &out);
  void EmitAll(NodeState &node, std::vector<Outbound> &out);
  // The set of a text area's text that waits and may go, if any.
  void EmitAreaSet(NodeState &node, std::vector<Outbound> &out) const;
  // The copy of a text area's text, sealed again for a worker that knows
  // none of it.
  void EmitAreaCopy(NodeState &node, std::vector<Outbound> &out);
  [[nodiscard]] static std::uint32_t BeforeOf(const NodeState &node);
  // The size of the pixels the worker holds for a surface, when they are
  // still the ones in its record; and notes those its record was sent with.
  [[nodiscard]] static std::optional<display::scene::PixelSize> HeldPixelsOf(
      const NodeState &node);
  static void NotePixelsSent(NodeState &node);
  void Describe(const NodeState &node, std::vector<Outbound> &out) const;
  void DescribeKind(const NodeState &node, std::vector<Outbound> &out) const;
  // Whether `node` is a box whose Tab stop the worker is not told of yet: it
  // refuses a box that names a node it does not hold, so the box is described
  // without the stop first, and again once the turn has announced every node.
  [[nodiscard]] static bool StopIsLate(const NodeState &node);
  void EmitLateStops(std::vector<Outbound> &out);
  // The message that makes the window, at the latest size.
  [[nodiscard]] display::protocol::app::CreateWindow Creation() const;
  // The creation, and a menu window's list after it.
  void AppendCreation(std::vector<Outbound> &out) const;

  std::uint32_t id_;
  WindowSpec spec_;
  Size size_;
  WindowEvents *events_;
  PendingChanges *pending_;
  NodeState root_;
  display::scene::WindowCounts counts_;
  // The nodes by id; the ids no node has, ready to be taken lowest first; and
  // the next id never used.
  std::map<std::uint32_t, NodeState *> nodes_;
  std::set<std::uint32_t> free_;
  std::uint32_t next_id_ = 1;
  // The nodes with something to send.
  std::set<std::uint32_t> dirty_;
  // The boxes described this turn without a Tab stop the worker did not hold
  // yet, which `EmitLateStops` describes again.
  std::vector<const NodeState *> late_stops_;
  // The nodes the worker is to remove, and the ids that go free once it has
  // been told: those of every node of the removed subtrees it knew of.
  std::vector<std::uint32_t> removed_;
  std::vector<std::uint32_t> release_after_flush_;
  bool created_ = false;
  TextMemory *memory_ = nullptr;
  bool text_lost_ = false;
  std::vector<std::uint32_t> refused_grids_;
  // Whether the title changed since the worker was told of it.
  bool title_dirty_ = false;
  // The turn's last focus request, and each list's last scroll, by the list's
  // id (files-app R37, R38).
  std::optional<FocusRequest> focus_;
  // Each group's last focus move, by the group's id
  // (controls-state-in-app-part-1 R12).
  std::map<std::uint32_t, FocusMove> focus_moves_;
  std::map<std::uint32_t, Scroll> scrolls_;
  // Each scroll view's last scroll to a node, by the view's id.
  std::map<std::uint32_t, Scroll> scroll_tos_;
};

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_CORE_WINDOW_MODEL_H_
