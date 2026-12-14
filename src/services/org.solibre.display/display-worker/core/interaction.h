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

#include "drawing/geometry.h"
#include "field_editor.h"
#include "frame.h"
#include "pointer_drag.h"
#include "protocol/app.h"
#include "protocol/worker.h"
#include "scene_tree.h"
#include "text_keys.h"
#include "tokens.h"

namespace solibre::display {

/// An edit of a field that the window's owner makes through the field's
/// `FieldEditor` (R29 to R32). Pointer places are device pixels in the
/// window.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value that the owner reads.
struct FieldEdit {
  enum class Kind : std::uint8_t { kKey, kInsert, kPress, kDrag };
  Kind kind = Kind::kKey;
  NodeId node = 0;
  /// A key's, and whether Shift was held (a key or a press).
  TextCommand key = TextCommand::kLeft;
  bool shift = false;
  /// Typed text.
  std::string text;
  /// A press's or a drag's place.
  double x = 0;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// An edit of a text area that the window's owner makes through the area's
/// `AreaEditor` (text-editor R5, R6). Pointer places are device pixels in the
/// window, and `time` is the pointer event's, in microseconds (desktop R73).
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value that the owner reads.
struct AreaEdit {
  enum class Kind : std::uint8_t { kKey, kInsert, kPress, kDrag, kRelease };
  Kind kind = Kind::kKey;
  NodeId node = 0;
  /// A key's, and whether Shift was held (a key or a press).
  TextCommand key = TextCommand::kLeft;
  bool shift = false;
  /// Typed text, Enter's U+000A or Tab's U+0009.
  std::string text;
  /// A press's or a drag's place.
  double x = 0;
  double y = 0;
  /// A press's time.
  std::uint64_t time = 0;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// The cursor over a node (text-editor R4): the I-beam over a field or an
/// enabled text area, else the arrow. `node` is null over nothing.
[[nodiscard]] protocol::worker::CursorShape CursorOver(
    const ResolvedNode *node);

/// What the owner does to a node's scroller for the scroll bar (R72, R74,
/// R75): the pointer is over the node's band or has left it, a drag of the
/// thumb or a press in the track begins, follows the pointer, or ends. `y` is
/// the pointer's, in device pixels from the window's top.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value that the owner reads.
/// A scroll bar: the node's, down its right edge or across its bottom.
struct BarKey {
  NodeId node = 0;
  bool across = false;
  friend bool operator==(const BarKey &, const BarKey &) = default;
};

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
  /// The pointer's place along the bar, in device pixels: `y` from the
  /// window's top for the bar down, `x` from its left for the bar across.
  double y = 0;
  bool across = false;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// A slider's value the pointer or a key set (image-editor R4), which the
/// window's owner writes into the trees.
struct SliderChange {
  NodeId node = 0;
  int value = 0;
};

/// What one event asks of the window's owner.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value that the owner reads.
struct Effects {
  /// Region events for the app, in order.
  std::vector<protocol::app::Region> events;
  /// Edits of fields, in order.
  std::vector<FieldEdit> edits;
  /// Edits of text areas, in order.
  std::vector<AreaEdit> area_edits;
  /// `submitted` for the app, in order (R25).
  std::vector<protocol::app::Submitted> submitted;
  /// The switches a click or Space flipped, in order (system-settings R12).
  std::vector<NodeId> flips;
  /// The values of sliders that a press, a drag or a key set, in order.
  std::vector<SliderChange> slides;
  /// The `pointer`s of a tracked region's drag, in order (image-editor R2).
  std::vector<protocol::app::Pointer> pointers;
  /// Whether what is shown changed, so a frame is wanted.
  bool redraw = false;
  /// Whether a key was taken, so it does not go to the app (R26).
  bool taken = false;
  /// The node the focus moved to, which the scrolls around it show (R41).
  std::optional<NodeId> reveal;
  /// What the scroll bars' scrollers are asked, in order.
  std::vector<BarCall> bars;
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
  explicit Interaction(WindowId window) : window_(window), drag_(window) {}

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

  /// A left or right press on a tracked region starts a drag, whose motions
  /// and release follow wherever the pointer is (image-editor R2); a left
  /// press on an enabled slider sets its value, and a drag of it moves the
  /// value (image-editor R4).

  /// A key of the window over `frame` (R23, R25, R26): Shift and Control are
  /// tracked, Tab and Shift+Tab move the focus, Space and Enter press a
  /// focused button until that key's release, Enter on a focused field gives
  /// `submitted`. `taken` says whether the key, and so its repeats and its
  /// release, is the worker's alone.
  [[nodiscard]] Effects OnKey(const KeyInput &key, const ResolvedFrame &frame);

  /// The window gained or lost keyboard focus. Losing it clears the
  /// modifiers and ends a key's press of a button with `released` and no
  /// `clicked`; the first time it is gained, the first field takes the focus
  /// (R23).
  [[nodiscard]] Effects OnFocus(bool focused, const ResolvedFrame &frame);

  /// A frame was shown: a first focus that waited for one is given now.
  [[nodiscard]] Effects OnFrame(const ResolvedFrame &frame);

  /// A commit changed the tree: the hover, press, focus and key presses of a
  /// node that is gone, and the press, focus and key presses of one that is
  /// disabled, are dropped, with nothing sent (R21, R23, R25).
  void Retain(const std::function<NodeState(NodeId)> &state);

  /// The scroll and list nodes under the pointer as last shown, innermost
  /// first, which a scroll event or a press in them is for (R38, R39). None
  /// before the first pointer event or after the pointer left.
  [[nodiscard]] std::vector<NodeId> ScrollTargets(
      const ResolvedFrame &frame) const;

  /// Whether the pointer is over the thumb of the node's scroll bar and no
  /// press holds, so the thumb has its hover colour (R72).
  [[nodiscard]] bool ThumbHovered(NodeId node, bool across) const {
    return thumb_hover_ == BarKey{node, across} && !bar_press_;
  }

  /// The region or button under the pointer, if any.
  [[nodiscard]] std::optional<NodeId> Hovered() const { return hovered_; }

  /// Whether a Shift key is held (a wheel with it scrolls across).
  [[nodiscard]] bool ShiftHeld() const { return Shift(); }

  /// The focused control, which holds the focus whether or not the window
  /// has keyboard focus.
  [[nodiscard]] std::optional<NodeId> Focused() const { return focus_; }

  /// Whether the window has keyboard focus.
  [[nodiscard]] bool KeyboardFocus() const { return keyboard_; }

  /// A control's pressed, hover and focus states (R20); `disabled` is the
  /// tree's, which the frame adds.
  [[nodiscard]] ControlStates States(NodeId node) const;

 private:
  /// The node that takes a point in device pixels, if any.
  [[nodiscard]] static std::optional<NodeId> Hit(const ResolvedFrame &frame,
                                                 double x, double y);
  Effects Press(const ResolvedFrame &frame, double x, double y,
                std::uint64_t time);
  Effects Motion(const ResolvedFrame &frame, double x, double y);
  Effects Leave(const ResolvedFrame &frame, double y);
  Effects PressAny(const protocol::worker::Pointer &event,
                   const ResolvedFrame &frame, double x, double y);
  Effects ReleaseAny(protocol::worker::Button button,
                     const ResolvedFrame &frame, double x, double y);
  /// The node whose band holds a point in device pixels, if any: the last in
  /// tree order.
  [[nodiscard]] static std::optional<BarKey> BandAt(const ResolvedFrame &frame,
                                                    double x, double y);
  /// Moves the pointer's place over the bands, giving the calls for the
  /// scrollers.
  Effects BarOver(std::optional<BarKey> band, const ResolvedFrame &frame,
                  double x, double y);
  Effects Refresh(const ResolvedFrame &frame, double x, double y);
  Effects PressBar(BarKey band, const ResolvedFrame &frame, double x, double y);
  Effects ReleaseBar(BarKey bar, double x, double y);
  Effects Release(const ResolvedFrame &frame, double x, double y);
  Effects Hover(std::optional<NodeId> now);
  /// How many clicks the click on `node` makes (desktop R73): one more than
  /// the last click when it was on the same node and its press came at most
  /// 500 ms of input time before this one's, else one. Remembers the click.
  std::uint8_t CountClick(NodeId node);
  Effects PressKey(const KeyInput &key, const ResolvedFrame &frame);
  void PressFocused(const KeyInput &key, const ResolvedFrame &frame,
                    Effects &effects);
  /// Starts the press that `key` makes of the focused button or switch, and
  /// whether it did.
  [[nodiscard]] bool PressControl(const KeyInput &key, const ResolvedNode &node,
                                  Effects &effects);
  /// Makes the edit a key press makes of the focused field or text area, and
  /// whether it made one.
  [[nodiscard]] bool EditFocused(const KeyInput &key, const ResolvedNode &node,
                                 Effects &effects) const;
  /// Moves the focus when `key` is Tab and the focused control lets it, and
  /// whether it did.
  [[nodiscard]] bool TabMovesFocus(const KeyInput &key,
                                   const ResolvedFrame &frame,
                                   Effects &effects);
  /// What the pointer's move to (`x`, `y`) does to the node a press holds: a
  /// field or text area's drag.
  void Drag(const ResolvedFrame &frame, NodeId pressed, double x, double y,
            Effects &effects);
  Effects ReleaseKey(const KeyInput &key, const ResolvedFrame &frame);
  /// Moves the focus, ending what a key's press of the old one held.
  void MoveFocus(std::optional<NodeId> to, const ResolvedFrame &frame,
                 Effects &effects);
  /// Ends every key's press of a button with `released`.
  void EndKeyPresses(const ResolvedFrame &frame, Effects &effects);
  void TakeFirstField(const ResolvedFrame &frame, Effects &effects);
  void TrackModifier(const KeyInput &key);
  [[nodiscard]] bool Shift() const;
  [[nodiscard]] bool Control() const;
  [[nodiscard]] bool Super() const;
  [[nodiscard]] bool Alt() const;
  /// The edit a key press makes of the focused text area: a key of the Text
  /// keys and Area keys, Enter or Tab as text, or typed text; none for a key
  /// that goes to the app, which is any with Control held.
  [[nodiscard]] std::optional<AreaEdit> AreaEditOf(const KeyInput &key,
                                                   NodeId area) const;
  /// The edit a key press makes of the focused field, if it is one.
  [[nodiscard]] std::optional<FieldEdit> EditOf(const KeyInput &key,
                                                NodeId field) const;

  /// The place of a point in device pixels, in units from the node's top left.
  [[nodiscard]] static PointF UnitsIn(const ResolvedNode &node,
                                      const ResolvedFrame &frame, double x,
                                      double y);
  /// The value of a slider that the point `x` is over.
  [[nodiscard]] static SliderChange SlideTo(const ResolvedNode &slider,
                                            const ResolvedFrame &frame,
                                            double x);
  /// Starts the drag of a tracked region that a press holds.
  Effects PressTracked(const protocol::worker::Pointer &event,
                       const ResolvedNode &node, const ResolvedFrame &frame,
                       double x, double y);
  /// The `pointer` a motion or a release of the drag gives.
  void DragPointer(const ResolvedFrame &frame, double x, double y,
                   std::optional<protocol::worker::Button> released,
                   Effects &effects);
  /// The value a key sets of the focused slider, if it sets one.
  [[nodiscard]] static bool SlideFocused(const KeyInput &key,
                                         const ResolvedNode &node,
                                         Effects &effects);

  WindowId window_;
  PointerDrag drag_;
  /// Where the pointer is in device pixels, while it is over the window.
  std::optional<PointF> pointer_;
  std::optional<NodeId> hovered_;
  std::optional<NodeId> pressed_;
  /// The input time, in microseconds, of the press that began `pressed_`.
  std::uint64_t press_time_ = 0;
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
  std::optional<BarKey> bar_over_;
  std::optional<BarKey> thumb_hover_;
  /// The node whose scroll bar a left press holds, and whether it drags the
  /// thumb or pages (R74, R75).
  std::optional<BarKey> bar_press_;
  bool bar_drag_ = false;
  /// How many buttons are held, and whether the press that began holding them
  /// was outside every band, so no band takes the pointer until the release
  /// (R73).
  int held_ = 0;
  bool outside_ = false;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_INTERACTION_H_
