// One node's record, its place among its parent's children and the changes
// the worker has not yet been told (toolkit-demo R51, R54, R56). A widget owns
// its node state; the window's model holds it by pointer while the widget is in
// the window. Every change goes through a call that tests the scene's rules
// first, so a refused call changes nothing.
#ifndef SOLIBRE_TOOLKIT_CORE_NODE_STATE_H_
#define SOLIBRE_TOOLKIT_CORE_NODE_STATE_H_

#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include <solibre/memory/memory.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/types.h>

#include "area_copy.h"
#include "area_out.h"
#include "events.h"
#include "field_model.h"
#include "grid_copy.h"
#include "grid_input.h"
#include "grid_session.h"
#include "ports.h"
#include "protocol/app.h"
#include "scene/rules.h"

namespace solibre::toolkit::detail {

class NodeState;
class WindowModel;

/// The height a list's rows have until the app says another.
inline constexpr std::int32_t kDefaultRowHeight = 28;
/// The most code points a field holds until the app says fewer.
inline constexpr std::uint16_t kDefaultMaxLength = 1024;

// Plain values: their members are their interface.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)

/// A node's properties, those of its kind meaningful: the item and container
/// properties of the `app` interface's version 2 as they are sent, and the
/// kind's own.
struct Properties {
  /// The common item properties: role, label, opacity, offset and layout.
  display::protocol::app::Item item;
  /// A container's properties.
  display::protocol::app::Container container;
  /// A box's or button's direction.
  display::protocol::app::Direction direction =
      display::protocol::app::Direction::kNone;
  /// A box's or button's justification.
  display::protocol::app::Justify justify =
      display::protocol::app::Justify::kStart;
  /// A box's or button's alignment of its items.
  display::protocol::app::Align align_items =
      display::protocol::app::Align::kStart;
  /// A box's or button's gap: a spacing role, token or number, or empty.
  std::string gap;
  /// Whether a switch is on.
  bool on = false;
  /// A choice's shape (a checkbox or a radio option) and state
  /// (toolkit-showcase R22, R23).
  display::protocol::app::ChoiceShape choice_shape =
      display::protocol::app::ChoiceShape::kBox;
  display::protocol::app::ChoiceState choice_state =
      display::protocol::app::ChoiceState::kOff;
  /// The node's tooltip text, the node whose trailing edge it sits after or
  /// none for below the node (R17), and whether one was ever set, so that
  /// removing it is told to the worker (toolkit-showcase R47).
  std::string tooltip;
  const NodeState *tooltip_beside = nullptr;
  bool tooltip_ever = false;
  /// Whether a box and all in it is hidden: drawn nowhere and taking no press
  /// or focus (R70).
  bool hidden = false;
  /// Whether the worker reports a box's size as `box-sized`
  /// (toolkit-showcase R21).
  bool report_size = false;
  /// The control inside a box that is the box's one Tab stop, or none
  /// (toolkit-showcase R4).
  const NodeState *focus_stop = nullptr;
  /// A divider's pane, a sibling box, its width and limits (toolkit-showcase
  /// R9); whether the user can drag it is its `item.enabled`.
  const NodeState *divider_pane = nullptr;
  std::int32_t divider_width = 0;
  std::int32_t divider_min = 0;
  std::int32_t divider_max = 0;
  /// Whether a field may take its window's first focus (files-app R42).
  bool first_focus = true;
  /// Whether a field or text area is to join its window's undo stack (R51);
  /// it does only while the window has one.
  bool joins_undo = true;
  /// Whether the worker is to tell the app when the pointer comes onto a
  /// button or leaves it (`hover-events`).
  bool hover_events = false;
  /// A text's or a field's text.
  std::string text;
  /// A field's placeholder.
  std::string placeholder;
  /// A text's or a field's font role.
  std::string font;
  /// A text's or a field's colour role or value.
  std::string colour;
  /// A text's alignment.
  display::protocol::app::TextAlign align =
      display::protocol::app::TextAlign::kStart;
  /// A text's wrapping.
  display::protocol::app::TextWrap wrap =
      display::protocol::app::TextWrap::kNone;
  /// A text's most lines; 0 for any number.
  std::uint16_t max_lines = 0;
  /// What a text does at its last line.
  display::protocol::app::Overflow overflow =
      display::protocol::app::Overflow::kClip;
  /// A field's most code points.
  std::uint16_t max_length = kDefaultMaxLength;
  /// A list's number of rows, or a grid's.
  std::uint32_t rows = 0;
  /// A grid's number of columns.
  std::uint32_t columns = 0;
  /// A list's row height.
  std::int32_t row_height = kDefaultRowHeight;
  /// Whether the app has set the node's label itself, so that a change of the
  /// node's text no longer sets it.
  bool custom_label = false;
  /// The buttons whose presses on a box the worker reports, a bit each, and
  /// which of its drags it keeps while the app can't take messages
  /// (canvas-slider R5, R10).
  std::uint8_t pointer_buttons = 0;
  display::protocol::app::KeepDrags keep_drags =
      display::protocol::app::KeepDrags::kNewest;
  /// Whether a box is a control, one that takes focus, and whether it draws
  /// the focus ring of the control it is in (canvas-slider R17).
  bool focusable = false;
  bool takes_ring = false;
  /// Which ways a scroll view scrolls, and whether it keeps the point at its
  /// center when its content's size changes (canvas-slider R20, R23).
  display::protocol::app::ScrollAxes axes =
      display::protocol::app::ScrollAxes::kVertical;
  bool keep_center = false;
  /// A surface's sealed pixels, kept for a replay (R54).
  std::shared_ptr<const SealedPixels> pixels;
  /// A surface's width in pixels.
  std::uint32_t pixel_width = 0;
  /// A surface's height in pixels.
  std::uint32_t pixel_height = 0;
  /// Whether a surface's pixels are premultiplied ARGB, drawn over what lies
  /// below, and not opaque (R41).
  bool alpha = false;
};

/// The kinds of node, as the scene names them.
// An alias, which include-cleaner takes as this header's own name.
// NOLINTNEXTLINE(readability-redundant-qualified-alias)
using Kind = display::scene::Kind;

/// The rules of one node's record on its own: its size bounds, role, label
/// and text, or the error for the rule broken.
[[nodiscard]] std::expected<void, Error> CheckRecord(Kind kind,
                                                     const Properties &record);

/// The bytes of text a node of the kind holds with `properties`, which its
/// window's limit counts.
[[nodiscard]] std::size_t TextBytesOf(display::scene::Kind kind,
                                      const Properties &properties);

/// A transition, an animation or the end of one that the app asked for.
using MotionMessage = std::variant<display::protocol::app::SetTransition,
                                   display::protocol::app::Animate,
                                   display::protocol::app::StopAnimation>;

/// Where a child goes among its parent's children.
struct Placement {
  /// The child of the same parent that the new child goes before; null to go
  /// last. Never set under a list.
  const NodeState *before = nullptr;
  /// Under a list, the row the child is.
  std::uint32_t row = 0;
};

/// What one node, focus move, scroll or focus request added to the count of
/// a transaction's changes, and which transaction that was.
struct CountedChanges {
  std::uint64_t transaction = 0;
  std::size_t messages = 0;
};

// NOLINTEND(misc-non-private-member-variables-in-classes)

/// Finds a node of a window by its id, or none: how a node finds itself again
/// after an app's handler, which may have removed it or its window.
using NodeFinder = std::function<NodeState *(std::uint32_t id)>;

class NodeState {
 public:
  /// A node of the kind, in no window and with no parent, with `properties`
  /// as its record. `events` hears the worker's messages for it, and may be
  /// null.
  NodeState(display::scene::Kind kind, Properties properties,
            NodeEvents *events);
  /// Leaves its window and its parent, and frees its children.
  ~NodeState();

  NodeState(const NodeState &) = delete;
  NodeState &operator=(const NodeState &) = delete;
  NodeState(NodeState &&) = delete;
  NodeState &operator=(NodeState &&) = delete;

  /// The node's kind.
  [[nodiscard]] display::scene::Kind NodeKind() const { return kind_; }
  /// The node's record.
  [[nodiscard]] const Properties &Props() const { return props_; }
  /// The node's own enabled setting: the toolkit's one reader of its one copy,
  /// `item.enabled` (ADR 0037).
  [[nodiscard]] bool OwnEnabled() const { return props_.item.enabled; }
  /// The name of the widget class that made the node, which is never sent: the
  /// tests read it to tell what a window holds (toolkit-showcase R34).
  [[nodiscard]] const std::string &ClassName() const { return class_name_; }
  /// Names the widget class that made the node.
  void SetClassName(std::string name) { class_name_ = std::move(name); }
  /// What hears the worker's messages for the node, or null.
  [[nodiscard]] NodeEvents *Events() const { return events_; }
  /// The node's id in its window, 0 when it is in none (and for the root).
  [[nodiscard]] std::uint32_t Id() const { return id_; }
  /// The window's model, or null when the node is in no window.
  [[nodiscard]] WindowModel *Window() const { return window_; }
  /// The node's parent, or null.
  [[nodiscard]] NodeState *Parent() const { return parent_; }
  /// Whether the node and every node above it are enabled, by their own
  /// settings: the toolkit's one reader of enabled in the window, for input
  /// routing and focus requests (toolkit-polish R2, ADR 0037).
  [[nodiscard]] bool EnabledInWindow() const {
    for (const NodeState *node = this; node != nullptr; node = node->Parent()) {
      if (!node->OwnEnabled()) {
        return false;
      }
    }
    return true;
  }
  /// Whether a press or a click on the node is heard: it is enabled in its
  /// window and neither it nor a box it is in is hidden (canvas-slider R9,
  /// controls-state-in-app-part-1 R7).
  [[nodiscard]] bool HearsInput() const {
    return EnabledInWindow() && !InHiddenBox();
  }
  /// Whether the node is a button, or is in one at any depth.
  [[nodiscard]] bool InButton() const {
    for (const NodeState *node = this; node != nullptr; node = node->Parent()) {
      if (node->kind_ == display::scene::Kind::kButton) {
        return true;
      }
    }
    return false;
  }
  /// Whether the node, or a box it is in, is hidden (R70).
  [[nodiscard]] bool InHiddenBox() const {
    for (const NodeState *node = this; node != nullptr; node = node->Parent()) {
      if (node->Props().hidden) {
        return true;
      }
    }
    return false;
  }
  /// Whether a click on the node changes its state: a switch or a choice.
  [[nodiscard]] bool IsFlipControl() const {
    return kind_ == display::scene::Kind::kSwitch ||
           kind_ == display::scene::Kind::kChoice;
  }
  /// The box of the radio group this node is an option of, or null for any
  /// other node.
  [[nodiscard]] NodeState *RadioParent() const {
    return kind_ == display::scene::Kind::kChoice &&
                   props_.choice_shape ==
                       display::protocol::app::ChoiceShape::kRadio
               ? parent_
               : nullptr;
  }
  /// The control a text names, or null (toolkit-polish R15).
  [[nodiscard]] NodeState *LabelFor() const { return label_for_; }
  /// The texts that name this node, in the order they were linked (R18).
  [[nodiscard]] const std::vector<NodeState *> &Labels() const {
    return labels_;
  }
  /// Links this text to `control`, in place of any link it has, or ends its
  /// link when `control` is null. `kOutOfRange` for a control that is a text,
  /// or the text itself, changing nothing. Either end's destruction ends the
  /// link (R19).
  [[nodiscard]] std::expected<void, Error> SetLabelFor(NodeState *control);
  /// The node's children, in order.
  [[nodiscard]] const std::vector<NodeState *> &Children() const {
    return children_;
  }
  /// The row a list's child is.
  [[nodiscard]] std::uint32_t Row() const { return row_; }
  /// This node and its descendants, each before its children.
  [[nodiscard]] std::vector<NodeState *> Subtree();
  /// This node and its descendants, each before its children.
  [[nodiscard]] std::vector<const NodeState *> Subtree() const;

  /// Changes the record with `change`, which is given a copy, if the copy
  /// breaks no rule; otherwise nothing changes.
  template <typename Change>
  [[nodiscard]] std::expected<void, Error> Edit(Change &&change) {
    Properties next = props_;
    std::forward<Change>(change)(next);
    return Replace(std::move(next));
  }

  /// Puts `child`, which is free (in no window, with no parent), under this
  /// node as `placement` says, with its subtree. `child` joins this node's
  /// window if there is one. The error for the rule broken, and nothing
  /// changes.
  [[nodiscard]] std::expected<void, Error> Adopt(NodeState &child,
                                                 Placement placement = {});

  /// Takes `child` out from under this node, with its subtree, and out of the
  /// window. Nothing when it is not a child of this node.
  void Release(NodeState &child);
  /// Whether `next` could take the place of `old_child`, or be added when it is
  /// null, once the old child has gone: tested with the old child's nodes, text
  /// and motions counted out and its removal counted in, so a refusal leaves
  /// the old child where it is.
  [[nodiscard]] std::expected<void, Error> CheckReplacement(
      const NodeState *old_child, const NodeState &next) const;
  /// Whether the window the node is in has room in its transaction for `more`
  /// messages; always, for a node in no window.
  [[nodiscard]] std::expected<void, Error> CheckRoom(std::size_t more) const;
  /// The messages a change to the node's record adds to that transaction: one,
  /// or none while the window has not announced the node or its record already
  /// waits to be sent.
  [[nodiscard]] std::size_t RecordRoom() const {
    return announced_ && !props_dirty_ ? 1 : 0;
  }

  /// Records a transition, an animation or the end of one, which the worker is
  /// sent once. The error for the rule broken, and nothing changes.
  [[nodiscard]] std::expected<void, Error> AddMotion(MotionMessage message);

  /// Turns a switch on or off for the user's input, which the worker is then
  /// sent. It is never refused (controls-state-in-app-part-1 R1).
  void Flip(bool on);

  /// Sets a choice's state for the user's input, which the worker is then
  /// sent. It is never refused (controls-state-in-app-part-1 R1).
  void Choose(display::protocol::app::ChoiceState state);

  /// Moves a divider for the user's drag: its width and its pane's, which the
  /// worker is then sent. It is never refused
  /// (controls-state-in-app-part-1 R1).
  void Divide(std::int32_t width);

  /// A text area's copy of its text; null for any other kind of node.
  [[nodiscard]] AreaCopy *Area() const { return area_.get(); }
  /// Tells the window that a set of the text area's text waits to be sent.
  void AreaSetQueued();
  /// The worker answered the outstanding set of the text area's text, as
  /// `AreaCopy::Answered` says, and a set that waited is queued to go next.
  /// False when no set was outstanding, or the answer is of another serial.
  bool AnswerArea(std::optional<AreaRefusal> refusal, std::uint32_t serial = 0);
  /// Keeps `message`, an edit of the text area's text the toolkit made, to
  /// send in order; a move of the caret right after another replaces it.
  void QueueAreaOut(AreaOut message);

  /// Asks that the field or button take its window's keyboard focus at the
  /// end of the turn, the last request of the turn winning (files-app R37,
  /// toolkit-showcase R4). Nothing for a node that is neither or is in no
  /// window.
  void RequestFocus();

  /// Drops the field's own Typing steps, so that no undo reaches text typed
  /// before (basic-widgets R28). Nothing for a node in no window.
  void ForgetTyping();

  /// Asks that the list scroll to `row` at the end of the turn, the last
  /// request of the turn winning (files-app R38). `kOutOfRange` for a row at
  /// or past the row count, which asks nothing; nothing is asked of a list in
  /// no window.
  [[nodiscard]] std::expected<void, Error> ScrollTo(std::uint32_t row);

  /// Asks that the scroll view scroll to `target`, a node inside it, at the end
  /// of the turn, the last request of the turn winning (toolkit-showcase R12).
  /// `kOutOfRange` for a node that is not inside it, which asks nothing;
  /// nothing is asked of a view in no window.
  [[nodiscard]] std::expected<void, Error> ScrollToNode(
      const NodeState &target);

  /// Whether the worker last said the field has its window's focused control
  /// (files-app R44), false before any.
  [[nodiscard]] bool Focused() const { return focused_; }
  /// Keeps what the worker said of the field's focus; whether it differs.
  bool SetFocused(bool focused);
  /// A grid's copy of its cells; null for any other kind of node.
  [[nodiscard]] GridCopy *Grid() const { return grid_.get(); }
  /// Replaces an empty grid's copy by one that builds in `memory`, so a
  /// test can make a group fail to build. Does nothing for another kind.
  void UseGridMemory(memory::MemoryPort &memory);
  /// A grid's input, which keeps its selection and edits; null for any other
  /// kind of node.
  [[nodiscard]] GridInput *Input() const {
    return session_ == nullptr ? nullptr : &session_->Input();
  }
  /// Tells a grid's input the app set `cell`, so it draws no text of its own
  /// there, and that the grid's size is now `rows` by `columns`.
  void InputCellSet(Cell cell);
  void InputResize(std::uint32_t rows, std::uint32_t columns);
  /// Gives the node's events what a grid's input did, in order, each event
  /// with its serial and cell, which are then what the toolkit has heard.
  void HearGrid(const display::GridEffects &effects);
  /// What the toolkit has heard of a grid's worker; only for a grid.
  [[nodiscard]] GridHeard &Heard() { return session_->Heard(); }
  [[nodiscard]] const GridHeard &Heard() const { return session_->Heard(); }
  /// Tells the window that a grid's cells wait to be sent, once for all that
  /// are set before they go.
  void GridQueued();
  /// Whether the window has been told that a grid's cells or calls wait.
  [[nodiscard]] bool GridIsQueued() const { return grid_queued_; }
  /// Queues a call to a grid, sent after its cells in the next transaction,
  /// its window and node ids filled in then.
  void QueueGridCall(Message call);
  /// The calls to the grid not yet sent, which the sender then clears.
  [[nodiscard]] std::vector<Message> &GridCalls() { return grid_calls_; }
  /// The app's `Select` of `cell`, given to the grid's input, which draws it
  /// and tells the events (file-tracking R39).
  void SelectGridCell(Cell cell);
  /// The app's `OpenEdit` on `cell` in the cell editor or the linked field,
  /// which then hold `text` and the pending text, or the linked field when an
  /// edit began there; nothing when the input ignores it. The other field is
  /// set to the text as well, unless it can't hold it. The error is that of
  /// setting the opened field's text.
  [[nodiscard]] std::expected<void, Error> OpenGridEdit(Cell cell,
                                                        EditPlace place,
                                                        std::string_view text);
  /// The app's `EndEdit`: commits the open edit, if one is.
  void EndGridEdit();
  /// What a grid's input did: its events are heard in order, what the worker
  /// draws of it is queued, and the focus it asks for is requested.
  void TakeGridEffects(const display::GridEffects &effects);
  /// The text of the field a grid's edit is open in, or none when none is.
  [[nodiscard]] std::string OpenFieldText() const;
  /// The grid's field an edit is open in, null when none is.
  [[nodiscard]] NodeState *OpenField() const;
  /// Types `text` at the caret of the open edit's field, for a key that came
  /// before the worker had moved the focus to the field. The app hears the
  /// field edited. False when no edit is open.
  [[nodiscard]] bool TypeIntoOpenField(std::string_view text,
                                       const NodeFinder &find) const;
  /// The grid's own field, its cell editor, null for any other kind.
  [[nodiscard]] NodeState *CellEditor() const;
  /// The grid this field is the linked field or the cell editor of, else
  /// null.
  [[nodiscard]] NodeState *OwningGrid() const;
  /// Whether `field` is the linked field or the cell editor of this grid.
  [[nodiscard]] bool OwnsField(const NodeState &field) const;
  /// The field that is a grid's linked field, or null; the field it names
  /// being a grid's linked field until it or the grid goes.
  [[nodiscard]] const NodeState *LinkedField() const { return linked_; }
  /// Whether a linked field is set and still in the grid's window.
  [[nodiscard]] bool HasUsableLinkedField() const {
    return linked_ != nullptr && linked_->Window() == window_;
  }
  /// Makes `linked`, which may be null, the grid's linked field, in place of
  /// any other, and has the window send the grid's record again.
  void SetLinkedField(NodeState *linked);

  /// The toolkit's own text input changed a field's model: the record takes
  /// the model's text and the window sends the model whole, caret and anchor
  /// with it. Whether the text changed; none for another kind of node.
  bool FollowModel();

  /// A user's edit of a field's text, whose model already holds it (R9): the
  /// record takes the text, and for a caret move alone nothing more happens.
  /// Otherwise the app's handler, if any, answers, its amendment is set, and
  /// the grid that owns the field, if any, mirrors the edit. The handler may
  /// remove the field or its window, so `find` finds the field again by its
  /// id and this node is not used after the handler runs.
  void UserEdited(const NodeFinder &find);
  /// A grid's: the user edited `field`, its cell editor or linked field. While
  /// an edit is open, the grid's other field is set to its text; a text that
  /// field refuses leaves it as it was (R8).
  void MirrorGridEdit(const NodeState &field);

  /// Sets a field to `text`, an amendment of the latest edit. False, and
  /// nothing changes, when the text breaks a rule.
  [[nodiscard]] bool Amend(const std::string &text);

  /// A field's model: its text, caret and anchor as the toolkit holds them
  /// (file-tracking R39); null for any other kind of node. An app's set of
  /// the text puts the caret at its end; the worker's edit keeps the text.
  [[nodiscard]] FieldModel *Model() {
    return kind_ == display::scene::Kind::kField ? &model_ : nullptr;
  }
  [[nodiscard]] const FieldModel *Model() const {
    return kind_ == display::scene::Kind::kField ? &model_ : nullptr;
  }

 private:
  friend class WindowModel;

  [[nodiscard]] std::expected<void, Error> Replace(Properties next);
  // Takes `next` as the record; a field's new text goes to its model, the
  // caret at its end, and the window sends it whole.
  void Assign(Properties next);
  [[nodiscard]] std::expected<void, Error> CheckPlacement(
      const NodeState &child, const Placement &placement,
      std::size_t leaving = 0) const;

  // The members are ordered to waste no padding.
  NodeEvents *events_;
  WindowModel *window_ = nullptr;
  NodeState *parent_ = nullptr;
  // A text area's copy of its text; null for any other kind.
  std::unique_ptr<AreaCopy> area_;
  // A surface's pixels and their size as the worker was last sent them, which
  // stand while the node is announced; none for any other kind.
  std::shared_ptr<const SealedPixels> sent_pixels_;
  display::scene::PixelSize sent_size_;
  // Whether the worker last said the field has the focused control.
  bool focused_ = false;
  // Whether the worker knows of the node, and whether its record changed
  // since it was told.
  bool announced_ = false;
  bool props_dirty_ = false;
  // A grid's copy of its cells and what it has heard; null for any other kind.
  std::unique_ptr<GridCopy> grid_;
  // A grid's input and what it has told and been heard, built with its
  // record's size; null for any other kind.
  std::unique_ptr<GridSession> session_;
  [[nodiscard]] NodeState *FocusOfGrid(display::GridFocus focus);
  // Tells the worker an edit of `cell` opened in `target`, and the input's
  // effects of it are taken.
  void AnnounceGridEdit(Cell cell, const NodeState &target,
                        const display::GridEffects &effects);
  // Sets the text of `other`, the other field of an open grid edit, if there
  // is one. A field that can't hold the text stays as it was (R8).
  static void SetMirrored(NodeState *other, std::string_view text);
  // The control a text names, and the texts that name a control, in link
  // order.
  NodeState *label_for_ = nullptr;
  std::vector<NodeState *> labels_;
  // A grid's linked field and, of a field, the grid that names it.
  NodeState *linked_ = nullptr;
  NodeState *linked_of_ = nullptr;
  // The widget class that made the node.
  std::string class_name_;
  // What the node adds to its window's counts.
  std::size_t counted_text_ = 0;
  // What the node added to the turn's changes and has not been sent: its
  // joining, record, field's text, area's set and edits, motions, and grid's
  // cells and calls.
  CountedChanges counted_changes_;
  std::vector<NodeState *> children_;
  std::vector<Message> grid_calls_;
  // The transitions and animations as they stand, and what the worker has not
  // yet been sent of what the app asked.
  std::vector<MotionMessage> motions_;
  std::vector<MotionMessage> motions_out_;
  Properties props_;
  // A field's model.
  FieldModel model_;
  std::uint32_t id_ = 0;
  std::uint32_t row_ = 0;
  display::scene::Kind kind_;
  bool grid_queued_ = false;
  // The app set a field's text, which the worker is yet to be sent whole.
  bool field_text_out_ = false;
  // What a text area's edits tell the worker, in order.
  std::vector<AreaOut> area_out_;
};

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_CORE_NODE_STATE_H_
