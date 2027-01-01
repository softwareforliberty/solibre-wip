// A window's pointer: what is under it, the hover, the press and its grab,
// read against the frame as it is shown (R21, Scene nodes' hit tests). It
// gives `Effects` for its owner to apply, and never reads the scene trees.
// Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_INTERACTION_H_
#define SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_INTERACTION_H_

#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "box_press.h"
#include "drawing/geometry.h"
#include "frame.h"
#include "protocol/app.h"
#include "protocol/worker.h"
#include "scene/grid_keys.h"
#include "scene_tree.h"
#include "tokens.h"

namespace solibre::display {

/// A press, drag or release on a text area, which the window's owner turns
/// into the `text-pointer` the app's text input places the caret by
/// (file-tracking R39). Pointer places are device pixels in the window, and
/// `time` is the pointer event's, in microseconds (desktop R73).
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value that the owner reads.
struct AreaEdit {
  enum class Kind : std::uint8_t { kPress, kDrag, kRelease };
  Kind kind = Kind::kPress;
  NodeId node = 0;
  /// A press's or a drag's place.
  double x = 0;
  double y = 0;
  /// The pointer event's time.
  std::uint64_t time = 0;
  /// The modifier keys held, as `text-pointer` has them.
  std::uint8_t modifiers = 0;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// The cursor over a node (text-editor R4): the I-beam over a field or an
/// enabled text area, the pointing hand over an enabled link (toolkit-parts
/// R74), else the arrow. `node` is null over nothing.
[[nodiscard]] protocol::worker::CursorShape CursorOver(
    const ResolvedNode *node);

/// What the owner does to a node's scroller for the scroll bar (R72, R74,
/// R75): the pointer is over the node's band or has left it, a drag of the
/// thumb or a press in the track begins, follows the pointer, or ends. `y` is
/// the pointer's, in device pixels from the window's top.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value that the owner reads.
struct BarCall {
  enum class Kind : std::uint8_t {
    kOver,
    kLeave,
    kDragBegin,
    kDragTo,
    kDragEnd,
    kPageBegin,
    kPageTo,
    kPageEnd
  };
  Kind kind = Kind::kOver;
  NodeId node = 0;
  double y = 0;
  /// The pointer's across, and whether the call is for a grid's horizontal
  /// bar (R13).
  double x = 0;
  bool horizontal = false;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// What a press asks of the app's grid editor, which the owner tells it as a
/// `grid-pointer` (R20, R34): a press on the grid (its place in device pixels
/// in the window and its click count), on the linked field with no edit open,
/// or on an open edit's field.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value that the owner reads.
struct GridInput {
  enum class Kind : std::uint8_t { kPress, kLinkedFieldPress, kFieldPress };
  Kind kind = Kind::kPress;
  /// The grid for a press on it, else the field.
  NodeId node = 0;
  double x = 0;
  double y = 0;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// Shift's bit in the modifiers an event and the app's messages carry.
inline constexpr std::uint8_t kShiftProtocolBit = 2;

/// A field whose focused-control state changed (files-app R44).
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value that the owner reads.
struct FieldFocus {
  NodeId node = 0;
  bool focused = false;
  /// The node is a text area, whose focus only the toolkit's text input
  /// hears (file-tracking R40).
  bool area = false;
  friend bool operator==(const FieldFocus &, const FieldFocus &) = default;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// A drag of a divider that sets its pane's width, in units, within the
/// divider's range (toolkit-showcase R9).
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value that the owner reads.
struct DividerMove {
  NodeId node = 0;
  int width = 0;
  friend bool operator==(const DividerMove &, const DividerMove &) = default;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// What one event asks of the window's owner.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value that the owner reads.
struct Effects {
  /// Region events for the app, in order.
  std::vector<protocol::app::Region> events;
  /// The presses and drags on fields, as `text-pointer` for the app, in
  /// order (file-tracking R39).
  std::vector<protocol::app::TextPointer> text_pointers;
  /// The presses, drags, releases and cancels of boxes that report them, as
  /// `box-pointer` for the app, in order.
  std::vector<protocol::app::BoxPointer> box_pointers;
  /// Edits of text areas, in order.
  std::vector<AreaEdit> area_edits;
  /// The switches and choices clicked, by the pointer or a key, in order
  /// (controls-state-in-app-part-1 R6).
  std::vector<NodeId> flips;
  /// The dividers a drag moved, in order (toolkit-showcase R9).
  std::vector<DividerMove> dividers;
  /// Whether what is shown changed, so a frame is wanted.
  bool redraw = false;
  /// Whether a key was taken, so it does not go to the app (R26).
  bool taken = false;
  /// The node the focus moved to, which the scrolls around it show (R41).
  std::optional<NodeId> reveal;
  /// What the scroll bars' scrollers are asked, in order.
  std::vector<BarCall> bars;
  /// Each field whose focused-control state changed, in order, the window's
  /// keyboard focus aside (files-app R44).
  std::vector<FieldFocus> field_focus;
  /// What the grid's editor is asked, in order.
  std::vector<GridInput> grid_inputs;
};

/// A key press or release, as the core sends it. The worker's `key` has no
/// keycode, so a key is told from another by its keysym.
struct KeyInput {
  std::uint32_t keysym = 0;
  std::string_view text;
  bool pressed = false;
};

/// What the tree says of a node, which `Retain` asks.
enum class NodeState : std::uint8_t { kGone, kDisabled, kEnabled };
// NOLINTEND(misc-non-private-member-variables-in-classes)

class Interaction {
 public:
  explicit Interaction(WindowId window) : window_(window) {}

  /// A pointer event of the window over `frame`. A left press on the region
  /// or enabled button that holds the point (the last in tree order, each box
  /// as drawn with its clips) gives `pressed`; the left release after it gives
  /// `released` to the same node and then `clicked`, with its count (desktop
  /// R73), when the pointer is over it, and nothing when the node is gone or
  /// disabled by then. A press on an enabled field focuses it (R22); one on a
  /// button or on nothing leaves the focus. A disabled control takes no press
  /// and no focus. Motion, enter and leave move the hover.
  [[nodiscard]] Effects OnPointer(const protocol::worker::Pointer &event,
                                  const ResolvedFrame &frame);

  /// A key of the window over `frame` (R23, R25, R26): Shift and Control are
  /// tracked, Tab and Shift+Tab move the focus, Space and Enter press a
  /// focused button until that key's release. `taken` says whether the key,
  /// and so its repeats and its release, is the worker's alone.
  [[nodiscard]] Effects OnKey(const KeyInput &key, const ResolvedFrame &frame);

  /// Moves the focus to the node, as a grid's editor asks (R34), ending what a
  /// key's press of the old one held.
  [[nodiscard]] Effects FocusNode(NodeId node, const ResolvedFrame &frame);

  /// The window gained or lost keyboard focus. Losing it clears the
  /// modifiers and ends a key's press of a button with `released` and no
  /// `clicked`; the first time it is gained, the first field takes the focus
  /// (R23).
  [[nodiscard]] Effects OnFocus(bool focused, const ResolvedFrame &frame);

  /// The releases of the buttons held are lost, as with a new core channel: a
  /// box press ends in `cancel`, a press on a scroll bar, divider, button or
  /// text ends and clicks nothing, and no button or key counts as held.
  [[nodiscard]] Effects ForgetPresses(const ResolvedFrame &frame);

  /// A frame was shown: a first focus that waited for one is given now.
  [[nodiscard]] Effects OnFrame(const ResolvedFrame &frame);

  /// The app asked that field `node` take the focus (files-app R37): at once
  /// while the window has keyboard focus, else kept, the last request
  /// winning, until it gains it, in place of the first field. A field that
  /// is disabled, gone or no field takes none, and nothing else changes.
  [[nodiscard]] Effects RequestFocus(NodeId node, const ResolvedFrame &frame);

  /// The app asked that the window have no focused control (files-app R43),
  /// which also drops a request kept and spends the first focus.
  [[nodiscard]] Effects ClearFocus(const ResolvedFrame &frame);

  /// A move inside a group gives `node` the focus, with or without keyboard
  /// focus, and leaves a request kept as it is. The owner says whether the
  /// move is due, as `frame` may not have the node yet
  /// (controls-state-in-app-part-1 R12).
  [[nodiscard]] Effects MoveTo(NodeId node, const ResolvedFrame &frame);

  /// A commit changed the tree: the hover, press, focus and key presses of a
  /// node that is gone, and the press, focus and key presses of one that is
  /// disabled, are dropped; a field disabled that had the focus is told
  /// (files-app R44). A box press whose box is gone or disabled, or takes its
  /// button no more by `buttons`, ends in `cancel`.
  /// Nothing else is sent (R21, R23, R25).
  Effects Retain(const std::function<NodeState(NodeId)> &state,
                 const std::function<std::uint8_t(NodeId)> &buttons = {});

  /// The scroll and list nodes under the pointer as last shown, innermost
  /// first, which a scroll event or a press in them is for (R38, R39). None
  /// before the first pointer event or after the pointer left.
  [[nodiscard]] std::vector<NodeId> ScrollTargets(
      const ResolvedFrame &frame) const;

  /// Whether the pointer is over the thumb of the node's scroll bar and no
  /// press holds, so the thumb has its hover colour (R72).
  [[nodiscard]] bool ThumbHovered(NodeId node, ScrollAxis axis) const {
    return thumb_hover_ == node && thumb_axis_ == axis && !bar_press_;
  }

  /// Where the pointer is in device pixels, while it is over the window.
  [[nodiscard]] std::optional<PointF> PointerPlace() const { return pointer_; }

  /// The region or button under the pointer, if any.
  [[nodiscard]] std::optional<NodeId> Hovered() const { return hovered_; }

  /// The focused control, which holds the focus whether or not the window
  /// has keyboard focus.
  [[nodiscard]] std::optional<NodeId> Focused() const { return focus_; }

  /// Whether the window has keyboard focus.
  [[nodiscard]] bool KeyboardFocus() const { return keyboard_; }

  /// The modifiers held now, which the window's worker has seen pressed and
  /// not released since the window last gained keyboard focus, as the app's
  /// `key` and `region` carry them (R3, R4): 1 Super, 2 Shift, 4 Alt and 8
  /// Ctrl, either key of a pair counting and AltGr not.
  [[nodiscard]] std::uint8_t HeldModifiers() const;

  /// A control's pressed, hover and focus states (R20); `disabled` is the
  /// tree's, which the frame adds.
  [[nodiscard]] ControlStates States(NodeId node) const;

 private:
  /// The node that takes a point in device pixels, if any.
  [[nodiscard]] static std::optional<NodeId> Hit(const ResolvedFrame &frame,
                                                 double x, double y);
  [[nodiscard]] bool PressGridPart(const ResolvedNode &node, double x, double y,
                                   Effects &effects);
  Effects Press(const ResolvedFrame &frame, double x, double y,
                std::uint64_t time);
  Effects Motion(const ResolvedFrame &frame, double x, double y);
  void DragDivider(const ResolvedNode &node, double x, double scale,
                   Effects &effects);
  Effects Leave(const ResolvedFrame &frame, double y);
  Effects PressAny(const protocol::worker::Pointer &event,
                   const ResolvedFrame &frame, double x, double y);
  Effects ReleaseAny(const protocol::worker::Pointer &event,
                     const ResolvedFrame &frame, double x, double y);
  /// The box that reports presses at a point in device pixels, if one takes
  /// it.
  [[nodiscard]] static const ResolvedNode *PressBoxAt(
      const ResolvedFrame &frame, double x, double y);
  /// What a press on that box brings about.
  Effects PressBox(const ResolvedNode &box,
                   const protocol::worker::Pointer &event);
  /// Ends the box press when its box is no longer enabled, or `buttons` says
  /// it takes the held button no more.
  void EndLostBoxPress(const std::function<NodeState(NodeId)> &state,
                       const std::function<std::uint8_t(NodeId)> &buttons,
                       Effects &effects);
  /// The box whose press holds, as `frame` shows it.
  [[nodiscard]] const ResolvedNode *PressedBox(
      const ResolvedFrame &frame) const;
  /// Reports a move, or the release, of the box press that holds.
  void DragBox(const protocol::worker::Pointer &event,
               const ResolvedFrame &frame, Effects &effects);
  void ReleaseBox(const protocol::worker::Pointer &event,
                  const ResolvedFrame &frame, Effects &effects);
  /// The node whose band holds a point in device pixels, if any: the last in
  /// tree order.
  [[nodiscard]] static std::optional<NodeId> BandAt(const ResolvedFrame &frame,
                                                    double x, double y);
  /// Moves the pointer's place over the bands, giving the calls for the
  /// scrollers.
  Effects BarOver(std::optional<NodeId> band, const ResolvedFrame &frame,
                  double x, double y);
  /// Leaves the bar the pointer was over and enters `axis`'s bar of `band`.
  void MoveBarOver(std::optional<NodeId> band, ScrollAxis axis, double x,
                   double y, Effects &effects);
  Effects Refresh(const ResolvedFrame &frame, double x, double y);
  Effects PressBar(NodeId band, const ResolvedFrame &frame, double x, double y);
  Effects ReleaseBar(NodeId node, double x, double y);
  Effects Release(const ResolvedFrame &frame, double x, double y);
  Effects Hover(std::optional<NodeId> now);
  /// How many clicks the click on `node` makes (desktop R73): one more than
  /// the last click when it was on the same node and its press came at most
  /// 500 ms of input time before this one's, else one. Remembers the click.
  std::uint8_t CountClick(NodeId node);
  Effects PressKey(const KeyInput &key, const ResolvedFrame &frame);
  void PressFocused(const KeyInput &key, const ResolvedFrame &frame,
                    Effects &effects);
  /// Selects the previous or next option of the focused radio option's group
  /// when `key` is an arrow, wrapping, and whether it did (toolkit-showcase
  /// R23). The selected option takes the focus and is flipped.
  [[nodiscard]] bool SelectsRadioOption(const KeyInput &key,
                                        const ResolvedNode &focused,
                                        const ResolvedFrame &frame,
                                        Effects &effects);
  /// Starts the press that `key` makes of the focused button or switch, and
  /// whether it did.
  [[nodiscard]] bool PressControl(const KeyInput &key, const ResolvedNode &node,
                                  Effects &effects);
  /// The drag of the pressed field or text area `node` to `x`, `y`.
  void DragText(const ResolvedNode &node, double x, double y,
                Effects &effects) const;
  /// The `text-pointer` of the pointer at device `x` in the plain field
  /// `node`, with the keys held, for the last pointer event's time.
  [[nodiscard]] protocol::app::TextPointer TextPointerOf(
      const ResolvedNode &node, protocol::app::TextPointerKind kind,
      double x) const;
  /// Moves the focus when `key` is Tab and the focused control lets it, and
  /// whether it did.
  /// Whether `key` is one the focused grid or open edit field's editor acts
  /// on: it goes to the app as a `key`, and is never a traversal (R20, R34).
  [[nodiscard]] bool GridKeys(const KeyInput &key,
                              const ResolvedFrame &frame) const;
  [[nodiscard]] std::optional<GridKey> GridKeyOf(const KeyInput &key) const;
  [[nodiscard]] std::optional<GridKey> EditKeyOf(const KeyInput &key) const;
  [[nodiscard]] bool TabMovesFocus(const KeyInput &key,
                                   const ResolvedFrame &frame,
                                   Effects &effects);
  /// What the pointer's move to (`x`, `y`) does to the node a press holds: a
  /// field or text area's drag.
  void Drag(const ResolvedFrame &frame, NodeId pressed, double x, double y,
            Effects &effects);
  Effects ReleaseKey(const KeyInput &key, const ResolvedFrame &frame);
  /// What a click on the linked text `label` does to its control (R17), when
  /// the release is over the label.
  void ClickLabel(const ResolvedNode &label, const ResolvedFrame &frame,
                  bool released_over, Effects &effects);
  /// Moves the focus, ending what a key's press of the old one held.
  void MoveFocus(std::optional<NodeId> to, const ResolvedFrame &frame,
                 Effects &effects);
  /// Ends every key's press of a button with `released`.
  void EndKeyPresses(const ResolvedFrame &frame, Effects &effects);
  /// What a window gains with keyboard focus once it has a frame: the
  /// request kept, else, the first time, the first field (R23).
  void TakeFocusOnGaining(const ResolvedFrame &frame, Effects &effects);
  /// Makes `to` the focused control, telling of the fields it changes.
  void SetFocus(std::optional<NodeId> to, const ResolvedFrame &frame,
                Effects &effects);
  void TrackModifier(const KeyInput &key);
  [[nodiscard]] bool Shift() const;
  [[nodiscard]] bool Control() const;
  [[nodiscard]] bool Super() const;
  [[nodiscard]] bool Alt() const;

  WindowId window_;
  /// The press on a box that reports it, which keeps that box drawn pressed.
  BoxPress box_{window_};
  /// Where the pointer is in device pixels, while it is over the window.
  std::optional<PointF> pointer_;
  std::optional<NodeId> hovered_;
  std::optional<NodeId> pressed_;
  /// A grabbed divider: the pointer's x at the grab in device pixels, the
  /// pane's width then, and the width last sent, in units (R9).
  struct DividerGrab {
    double x = 0;
    int width = 0;
    int last = 0;
  };
  std::optional<DividerGrab> grab_;
  /// The input time, in microseconds, of the press that began `pressed_`.
  std::uint64_t press_time_ = 0;
  /// The input time, in microseconds, of the latest pointer event.
  std::uint64_t event_time_ = 0;
  /// The last click: its node, the input time of its press, and its count.
  struct LastClick {
    NodeId node = 0;
    std::uint64_t time = 0;
    std::uint8_t count = 0;
  };
  std::optional<LastClick> last_click_;
  /// Whether the pointer is over the pressed node.
  bool pressed_over_ = false;
  std::optional<NodeId> focus_;
  /// Whether the focused control is a field or a text area, and whether it
  /// is a text area.
  bool focus_is_field_ = false;
  bool focus_is_area_ = false;
  /// The field the app asked for, kept until the window gains keyboard
  /// focus and a frame (files-app R37).
  std::optional<NodeId> requested_;
  bool keyboard_ = false;
  /// Whether the window has had keyboard focus, so its first field has had
  /// its turn.
  bool gained_ = false;
  std::uint8_t modifiers_ = 0;
  /// The buttons that Space or Enter holds pressed, by the key.
  std::map<std::uint32_t, NodeId> key_presses_;
  /// The keys taken at their press, whose repeats and release are taken.
  std::set<std::uint32_t> taken_;
  /// The node whose scroll bar band the pointer is over, and whose thumb it is
  /// over (R72).
  std::optional<NodeId> bar_over_;
  ScrollAxis bar_over_axis_ = ScrollAxis::kY;
  std::optional<NodeId> thumb_hover_;
  /// Which of that node's thumbs, while there is one.
  ScrollAxis thumb_axis_ = ScrollAxis::kY;
  /// The node whose scroll bar a left press holds, and whether it drags the
  /// thumb or pages (R74, R75).
  std::optional<NodeId> bar_press_;
  bool bar_drag_ = false;
  /// Whether the held bar is a grid's horizontal one.
  bool bar_horizontal_ = false;
  /// How many buttons are held, and whether the press that began holding them
  /// was outside every band, so no band takes the pointer until the release
  /// (R73).
  int held_ = 0;
  bool outside_ = false;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_INTERACTION_H_
