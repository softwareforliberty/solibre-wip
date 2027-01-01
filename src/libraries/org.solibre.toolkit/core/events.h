// The interfaces `core/` calls and `api/` implements, so that `core/` never
// names a widget (toolkit-demo R51).
#ifndef SOLIBRE_TOOLKIT_CORE_EVENTS_H_
#define SOLIBRE_TOOLKIT_CORE_EVENTS_H_

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <solibre/toolkit/modifiers.h>
#include <solibre/toolkit/types.h>

#include "area_copy.h"
#include "grid_editor.h"
#include "ports.h"
#include "protocol/app.h"
#include "rows.h"
#include "typing_steps.h"

namespace solibre::toolkit::detail {

/// The kind of a box's pointer event and the button of its press, under names
/// that `api/`, which includes no protocol header, can use.
// Aliases, which include-cleaner takes as this header's own names.
// NOLINTBEGIN(readability-redundant-qualified-alias)
using BoxPointerKind = display::protocol::app::BoxPointerKind;
using BoxButton = display::protocol::app::BoxButton;
// NOLINTEND(readability-redundant-qualified-alias)

/// A press, drag, release or cancel as a box's handler hears it
/// (canvas-slider R5): its place from the box's top left, and the box's size,
/// in logical units.
struct PointerInput {
  BoxPointerKind kind{};
  BoxButton button{};
  double x = 0;
  double y = 0;
  double width = 0;
  double height = 0;
  Modifiers modifiers = Modifiers::None();
  std::uint64_t time = 0;
};

/// What the worker tells a node.
class NodeEvents {
 public:
  NodeEvents() = default;
  NodeEvents(const NodeEvents &) = delete;
  NodeEvents &operator=(const NodeEvents &) = delete;
  NodeEvents(NodeEvents &&) = delete;
  NodeEvents &operator=(NodeEvents &&) = delete;
  virtual ~NodeEvents() = default;

  /// A press, drag, release or cancel on a box that takes the button, with
  /// its place and the box's size in 1/256 units (canvas-slider R5, R9).
  /// Other nodes ignore it.
  virtual void Pointer(const display::protocol::app::BoxPointer &pointer) {
    static_cast<void>(pointer);
  }
  /// A reference that is empty once the events are destroyed, or empty from
  /// the start for events that give none, which then hear of no press.
  [[nodiscard]] virtual std::weak_ptr<NodeEvents> Weak() { return {}; }

  /// A press, a release or a click on the node, a region or a button. A
  /// click's count is the number of clicks in a row (desktop R73); a press
  /// and a release give 0. Its modifiers are those held as it was made
  /// (toolkit-parts R4).
  virtual void Region(display::protocol::app::RegionKind event,
                      Click click) = 0;

  /// A field was edited: its whole text now. The amended text, when the app
  /// changes the edit, which the field is then set to.
  virtual std::optional<std::string> Edited(const std::string &text) = 0;

  /// Enter was pressed in a field.
  virtual void Submitted() = 0;

  /// A list wants rows built and dropped.
  virtual void RowsWanted(const RowsChange &change) = 0;

  /// The pointer came onto a button that asked for it (`inside` true) or left
  /// it (desktop R26).
  virtual void Hovered(bool inside) = 0;

  /// A switch was flipped to `on`, which differs from what it showed: its
  /// record already holds the new state (system-settings R14).
  virtual void Flipped(bool on) = 0;

  /// The last click or arrow key waiting for the node's flip control has been
  /// handled: the control runs its handler if its state is not the one the
  /// app knows (controls-state-in-app-part-1 R9). Other nodes ignore it.
  virtual void Settle() {}

  /// The field took its window's focused control (`focused` true) or lost it,
  /// by any cause but the window's keyboard focus (files-app R44). The record
  /// already holds the new state.
  virtual void FocusChanged(bool focused) = 0;

  /// An `area-edited` was applied to a text area's copy, which already holds
  /// the edit (text-editor R12).
  virtual void AreaEdited(const AppliedEdit &edit) = 0;

  /// The worker reported where a text area's caret is (toolkit-polish R43).
  virtual void AreaCaret(const toolkit::TextAreaCaret &caret) {
    static_cast<void>(caret);
  }

  /// The worker refused the text area's set, which left its text as it was.
  virtual void AreaRefused(AreaRefusal reason) = 0;

  /// The worker answered the text area's set with `area-set`: it holds the
  /// text, and every later `area-edited` is an edit of it (file-tracking R33).
  virtual void AreaHeld() {}

  /// A grid's event, in order (spreadsheet R34): its node's record already
  /// holds its serial. Never called for a cell outside the grid's size. Other
  /// nodes ignore it.
  virtual void GridEvent(const display::GridEvent &event) {
    static_cast<void>(event);
  }

  /// The worker dragged a divider to `width`, which its record already holds
  /// (toolkit-showcase R9). Other nodes ignore it.
  virtual void Divided(std::int32_t width) { static_cast<void>(width); }

  /// The worker reports the size of a box that asked for it
  /// (toolkit-showcase R21).
  virtual void BoxSized(std::int32_t width, std::int32_t height) {
    static_cast<void>(width);
    static_cast<void>(height);
  }

  /// Whether the node, a list with its keys on, takes the keys of its window
  /// (toolkit-parts R7).
  [[nodiscard]] virtual bool TakesKeys() const { return false; }

  /// Whether the node is a list that has its keys on, of which a window has
  /// at most one (toolkit-parts R7).
  [[nodiscard]] virtual bool TakesListKeys() const { return false; }

  /// A key the window gives while the node takes its keys, at `now`: whether
  /// the node took it, which then reaches nothing else.
  virtual bool KeyPressed(const toolkit::Key &key, TimePoint now) {
    static_cast<void>(key);
    static_cast<void>(now);
    return false;
  }

  /// A press or repeat of `key` while the worker's focus is the node, a box
  /// that takes the focus and is enabled (canvas-slider R16), or an option of
  /// the node, an enabled and shown radio group (controls-state-in-app-part-1
  /// R11): whether the node took it, which then reaches nothing else.
  virtual bool BoxKey(const toolkit::Key &key) {
    static_cast<void>(key);
    return false;
  }

  /// A key the window gives while the worker's focus is the node or a node
  /// under it, before any list's: whether the node took it, which then reaches
  /// nothing else (toolkit-showcase R4). A node takes it by the key taker its
  /// widget set, if any.
  virtual bool FocusKeyPressed(const toolkit::Key &key, TimePoint now) {
    static_cast<void>(key);
    static_cast<void>(now);
    return false;
  }

  /// The worker answered the grid's outstanding cells: took them, or, with
  /// `refused`, refused them (spreadsheet R33).
  virtual void GridAnswer(bool refused) { static_cast<void>(refused); }
};

/// What the worker tells a window.
class WindowEvents {
 public:
  WindowEvents() = default;
  WindowEvents(const WindowEvents &) = delete;
  WindowEvents &operator=(const WindowEvents &) = delete;
  WindowEvents(WindowEvents &&) = delete;
  WindowEvents &operator=(WindowEvents &&) = delete;
  virtual ~WindowEvents() = default;

  /// The window's size changed.
  virtual void Resized(Size size) = 0;

  /// The close button was pressed. True when the window is to go.
  [[nodiscard]] virtual bool Close() = 0;

  /// A key the desktop does not take, while the window has keyboard focus.
  /// `focus` is the node the worker's focus is on, or -1 (toolkit-showcase
  /// R4).
  virtual void Key(const toolkit::Key &key, std::int32_t focus) = 0;

  /// The window gained or lost keyboard focus.
  virtual void Focused(bool focused) = 0;

  /// The field or text area `node` left the window, which drops its Typing
  /// steps (R51). Nothing by default.
  virtual void FieldLeft(std::uint32_t node) { static_cast<void>(node); }

  /// The box `node`, which takes presses, left the window, so a press on it is
  /// lost (canvas-slider R9). It comes while the tree changes, so it may run no
  /// handler of the app's. Nothing by default.
  virtual void BoxLeft(std::uint32_t node) { static_cast<void>(node); }
};

/// What an undo stack hears of the worker (toolkit-parts R51, R52).
class StackEvents {
 public:
  StackEvents() = default;
  StackEvents(const StackEvents &) = delete;
  StackEvents &operator=(const StackEvents &) = delete;
  StackEvents(StackEvents &&) = delete;
  StackEvents &operator=(StackEvents &&) = delete;
  virtual ~StackEvents() = default;

  /// A text field lost keyboard focus: its Typing steps go.
  virtual void Forget(const FieldKey &field) = 0;

  /// The window moved to another stack: its fields' Typing steps and keys go
  /// from this one, and the next typing in each starts a step of its own.
  virtual void ForgetWindow(std::uint32_t window) = 0;

  /// A message that ends the typing run of every joined field came (R51):
  /// the next typing in each starts a step of its own.
  virtual void BreakAll() = 0;

  /// A Super+Z or Super+Shift+Z in a joined field that the stack orders, as
  /// its Undo or, with `redo`, its Redo; an error is dropped, the step
  /// staying.
  virtual void UndoAsked(bool redo) = 0;

  /// The Typing steps the edits of the stack's joined fields go to
  /// (file-tracking R40).
  [[nodiscard]] virtual EditSteps &Steps() = 0;
};

/// The stacks of the fields and text areas kept out of every stack, one each
/// (file-tracking R40): the app holds them, as it holds the others.
class OwnStacks {
 public:
  OwnStacks() = default;
  OwnStacks(const OwnStacks &) = delete;
  OwnStacks &operator=(const OwnStacks &) = delete;
  OwnStacks(OwnStacks &&) = delete;
  OwnStacks &operator=(OwnStacks &&) = delete;
  virtual ~OwnStacks() = default;

  /// What tells the stack of `field`, made when none is yet.
  [[nodiscard]] virtual StackEvents &OwnStackOf(const FieldKey &field) = 0;

  /// `field` left its window or lost focus: its stack goes, with its steps.
  virtual void OwnStackGone(const FieldKey &field) = 0;
};

/// What the core asks of the application.
class AppEvents : public OwnStacks {
 public:
  AppEvents() = default;
  AppEvents(const AppEvents &) = delete;
  AppEvents &operator=(const AppEvents &) = delete;
  AppEvents(AppEvents &&) = delete;
  AppEvents &operator=(AppEvents &&) = delete;
  ~AppEvents() override = default;

  /// The window's destruction was sent: destroy its object.
  virtual void DestroyWindow(std::uint32_t window) = 0;

  /// The worker sent an `environment`, the first one included.
  virtual void OnEnvironment(const Environment &next) = 0;

  /// The worker sent a `variant`: the variant the screen is in
  /// (system-settings R15).
  virtual void OnVariant(Variant variant) = 0;

  /// The desktop asked the app to quit. True when it is to: every window
  /// then closes and the loop ends with 0.
  [[nodiscard]] virtual bool OnQuit() = 0;

  /// The desktop asked for a window again.
  virtual void OnReopen() = 0;

  /// The app's Settings item was picked.
  virtual void OnSettings() = 0;

  /// The app's About item was picked (toolkit-parts R32).
  virtual void OnAbout() = 0;

  /// What the app's menus have waiting for the worker (desktop R49), taken:
  /// the loop sends it in the turn's transaction, after the windows'.
  [[nodiscard]] virtual std::vector<Outbound> FlushMenus() = 0;

  /// Every menu, for a worker that knows none (desktop R50).
  [[nodiscard]] virtual std::vector<Outbound> ReplayMenus() = 0;

  /// The desktop picked the item, by the pointer or its shortcut.
  virtual void Picked(std::uint32_t item) = 0;

  /// The core asks the app to open the document at `path` (text-editor R14).
  /// False when the app has no handler yet, which keeps the request.
  [[nodiscard]] virtual bool OnOpen(const std::string &path) = 0;

  /// The app's own undo stack, or null before it made one (toolkit-parts
  /// R50).
  [[nodiscard]] virtual StackEvents *AppStack() { return nullptr; }

  /// The turn's messages, posts and timers are done: each undo stack ends its
  /// turn, and what that changes goes in the turn's transaction (R44, R47).
  virtual void EndTurn() {}
};

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_CORE_EVENTS_H_
