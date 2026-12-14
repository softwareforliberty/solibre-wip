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
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include <solibre/toolkit/error.h>
#include <solibre/toolkit/types.h>

#include "area_copy.h"
#include "events.h"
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
  /// Whether a button, a field or a switch takes input.
  bool enabled = true;
  /// Whether a switch is on.
  bool on = false;
  /// Whether a field may take its window's first focus (files-app R42).
  bool first_focus = true;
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
  /// The serial of the latest edit of a field, or flip of a switch, the
  /// toolkit has heard of, which each `set-field` or `set-switch` carries
  /// (R35).
  std::uint32_t seen = 0;
  /// A list's number of rows.
  std::uint32_t rows = 0;
  /// A list's row height.
  std::int32_t row_height = kDefaultRowHeight;
  /// Whether the app has set the node's label itself, so that a change of the
  /// node's text no longer sets it.
  bool custom_label = false;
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

// NOLINTEND(misc-non-private-member-variables-in-classes)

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
  /// What hears the worker's messages for the node, or null.
  [[nodiscard]] NodeEvents *Events() const { return events_; }
  /// The node's id in its window, 0 when it is in none (and for the root).
  [[nodiscard]] std::uint32_t Id() const { return id_; }
  /// The window's model, or null when the node is in no window.
  [[nodiscard]] WindowModel *Window() const { return window_; }
  /// The node's parent, or null.
  [[nodiscard]] NodeState *Parent() const { return parent_; }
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

  /// Records a transition, an animation or the end of one, which the worker is
  /// sent once. The error for the rule broken, and nothing changes.
  [[nodiscard]] std::expected<void, Error> AddMotion(MotionMessage message);

  /// Keeps the text of an edit the worker made, with its serial, without
  /// sending it back (R35). Of a field.
  void Accept(const std::string &text, std::uint32_t serial);

  /// Keeps the state of a flip the worker made, with its serial, without
  /// sending it back (system-settings R14). Of a switch.
  void Flip(bool on, std::uint32_t serial);

  /// A text area's copy of its text; null for any other kind of node.
  [[nodiscard]] AreaCopy *Area() const { return area_.get(); }
  /// Tells the window that a set of the text area's text waits to be sent.
  void AreaSetQueued();
  /// The worker answered the outstanding set of the text area's text, as
  /// `AreaCopy::Answered` says, and a set that waited is queued to go next.
  /// False when no set was outstanding.
  bool AnswerArea(std::optional<AreaRefusal> refusal);

  /// Asks that the field take its window's keyboard focus at the end of the
  /// turn, the last request of the turn winning (files-app R37). Nothing for
  /// a node that is no field or is in no window.
  void RequestFocus();

  /// Asks that the list scroll to `row` at the end of the turn, the last
  /// request of the turn winning (files-app R38). `kOutOfRange` for a row at
  /// or past the row count, which asks nothing; nothing is asked of a list in
  /// no window.
  [[nodiscard]] std::expected<void, Error> ScrollTo(std::uint32_t row);

  /// Whether the worker last said the field has its window's focused control
  /// (files-app R44), false before any.
  [[nodiscard]] bool Focused() const { return focused_; }
  /// Keeps what the worker said of the field's focus; whether it differs.
  bool SetFocused(bool focused);

  /// Sets a field to `text`, an amendment of the latest edit, which is sent
  /// with that edit's serial. False, and nothing changes, when the text breaks
  /// a rule.
  [[nodiscard]] bool Amend(const std::string &text);

 private:
  friend class WindowModel;

  [[nodiscard]] std::expected<void, Error> Replace(Properties next);
  [[nodiscard]] std::expected<void, Error> CheckPlacement(
      const NodeState &child, const Placement &placement,
      std::size_t leaving = 0) const;

  display::scene::Kind kind_;
  Properties props_;
  NodeEvents *events_;
  std::uint32_t id_ = 0;
  WindowModel *window_ = nullptr;
  NodeState *parent_ = nullptr;
  std::vector<NodeState *> children_;
  std::uint32_t row_ = 0;
  // A text area's copy of its text; null for any other kind.
  std::unique_ptr<AreaCopy> area_;
  // Whether the worker last said the field has the focused control.
  bool focused_ = false;
  // Whether the worker knows of the node, and whether its record changed
  // since it was told.
  bool announced_ = false;
  bool props_dirty_ = false;
  // The transitions and animations as they stand, and what the worker has not
  // yet been sent of what the app asked.
  std::vector<MotionMessage> motions_;
  std::vector<MotionMessage> motions_out_;
  // What the node adds to its window's counts.
  std::size_t counted_text_ = 0;
};

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_CORE_NODE_STATE_H_
