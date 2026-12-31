// What each setter of the toolkit's widgets does to a node: its typed value
// checked against its range and written as the interface takes it, then the
// record changed through `NodeState::Edit`, which tests the scene's rules
// first (toolkit-demo R51, R56). A refused call changes nothing. Pure.
#ifndef SOLIBRE_TOOLKIT_CORE_EDITS_H_
#define SOLIBRE_TOOLKIT_CORE_EDITS_H_

#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <string>
#include <string_view>

#include <solibre/toolkit/error.h>
#include <solibre/toolkit/types.h>

#include "area_text_body.h"
#include "node_state.h"
#include "ports.h"

namespace solibre::toolkit::detail::edit {

/// What every setter gives.
using Result = std::expected<void, Error>;

/// Restyles a node: its record becomes `look`, whatever it was.
[[nodiscard]] Result Restyle(NodeState &node, const Properties &look);

// The item properties of every node.
[[nodiscard]] Result SetPosition(NodeState &node, int x, int y);
[[nodiscard]] Result SetWidth(NodeState &node, const Length &width);
[[nodiscard]] Result SetHeight(NodeState &node, const Length &height);
[[nodiscard]] Result SetMinSize(NodeState &node, Size size);
[[nodiscard]] Result SetMaxSize(NodeState &node, const Length &width,
                                const Length &height);
[[nodiscard]] Result SetGrow(NodeState &node, int grow);
/// Sets the grow factor a widget divides its own room by, up to the wire's
/// 65,535; the app's `SetGrow` keeps to 1,000 (canvas-slider R15).
[[nodiscard]] Result SetGrowShare(NodeState &node, std::uint16_t grow);
[[nodiscard]] Result SetShrink(NodeState &node, int shrink);
[[nodiscard]] Result SetAlignSelf(NodeState &node, AlignSelf align);
[[nodiscard]] Result SetOpacity(NodeState &node, int opacity);
[[nodiscard]] Result SetOffset(NodeState &node, Offset x, Offset y);
/// Sets the label the app chose, which a later text no longer replaces.
[[nodiscard]] Result SetLabel(NodeState &node, std::string label);

// The transitions and animations of every node.
[[nodiscard]] Result SetTransition(NodeState &node, Property property,
                                   const Duration &duration, Easing easing);
[[nodiscard]] Result Animate(NodeState &node, Property property,
                             const Animation &animation);
[[nodiscard]] Result StopAnimation(NodeState &node, Property property);

// The look and layout of a box.
[[nodiscard]] Result SetGap(NodeState &node, const Metric &gap);
[[nodiscard]] Result SetPadding(NodeState &node, const Metric &top,
                                const Metric &right, const Metric &bottom,
                                const Metric &left);
[[nodiscard]] Result SetJustify(NodeState &node, Justify justify);
[[nodiscard]] Result SetAlign(NodeState &node, Align align);
[[nodiscard]] Result SetFill(NodeState &node, std::string_view colour);
[[nodiscard]] Result SetBorder(NodeState &node, std::string_view colour,
                               int width);
[[nodiscard]] Result SetRadius(NodeState &node, const Metric &radius);
/// Sets which corners take the radius (toolkit-polish R53).
[[nodiscard]] Result SetCorners(NodeState &node, const Corners &corners);
/// Sets which edges carry the border (toolkit-polish R53).
[[nodiscard]] Result SetBorderEdges(NodeState &node, const Edges &edges);
[[nodiscard]] Result SetClip(NodeState &node, bool clip);
/// Hides a box and all in it, or shows it again (toolkit-parts R70).
[[nodiscard]] Result SetHidden(NodeState &node, bool hidden);
/// Sets whether the worker reports a box's size as `box-sized`
/// (toolkit-showcase R21).
[[nodiscard]] Result SetReportSize(NodeState &node, bool report);
/// Sets the buttons whose presses on a box the worker reports, a bit each for
/// left (1), right (2) and middle (4), 0 taking none, and which of its drags it
/// keeps while the app can't take messages (canvas-slider R5, R10).
[[nodiscard]] Result SetPointer(NodeState &node, std::uint8_t buttons,
                                display::protocol::app::KeepDrags keep);
/// Sets whether a box is a control, one that takes focus (canvas-slider R17).
[[nodiscard]] Result SetFocusable(NodeState &node, bool focusable);
/// Sets whether a box draws the focus ring of the control it is in.
[[nodiscard]] Result SetTakesRing(NodeState &node, bool takes);
/// Sets which ways a scroll view scrolls, and whether a change of its
/// content's size keeps the point at its center there (canvas-slider R20,
/// R23).
[[nodiscard]] Result SetAxes(NodeState &node,
                             display::protocol::app::ScrollAxes axes);
[[nodiscard]] Result SetKeepsCenter(NodeState &node, bool keeps);
/// Sets the control inside a box that is the box's one Tab stop, or none
/// (toolkit-showcase R4). `kOutOfRange` for a node that is not under the box.
[[nodiscard]] Result SetFocusStop(NodeState &node, const NodeState *stop);
/// What a divider shows: its `pane`, a sibling box of the divider, its width,
/// its limits and whether it can be dragged (toolkit-showcase R9).
struct DividerShape {
  const NodeState *pane = nullptr;
  int width = 0;
  int least = 0;
  int most = 0;
  bool enabled = true;
};
/// Sets a divider's pane, width, limits and enabled state. `kOutOfRange` for a
/// pane that is not a box beside the divider, or limits the wrong way round.
[[nodiscard]] Result SetDivider(NodeState &node, const DividerShape &shape);

// The text of a label, and its look.
/// Sets the text, and the label too unless the app set it.
[[nodiscard]] Result SetText(NodeState &node, std::string text);
[[nodiscard]] Result SetFont(NodeState &node, std::string_view font);
[[nodiscard]] Result SetColour(NodeState &node, std::string_view colour);
[[nodiscard]] Result SetTextAlign(NodeState &node, TextAlign align);
[[nodiscard]] Result SetWrap(NodeState &node, Wrap wrap);
[[nodiscard]] Result SetMaxLines(NodeState &node, int lines);
[[nodiscard]] Result SetOverflow(NodeState &node, Overflow overflow);

// A button's and a field's own properties.
/// Sets whether the worker sends `hovered` for a button.
[[nodiscard]] Result SetHoverEvents(NodeState &node, bool wanted);
[[nodiscard]] Result SetEnabled(NodeState &node, bool enabled);
/// Sets whether the worker draws a focus ring when the node has focus
/// (toolkit-polish R55); it is the node's own setting, not passed down.
[[nodiscard]] Result SetFocusRing(NodeState &node, bool on);
/// Sets whether a switch is on, which is sent with the latest flip heard of.
[[nodiscard]] Result SetOn(NodeState &node, bool on);
/// How a choice is marked: unmarked, marked, or in between.
enum class ChoiceMark : unsigned char { kOff, kOn, kMixed };
/// Sets a choice's mark, which is sent with the latest choice heard of
/// (toolkit-showcase R22, R23).
[[nodiscard]] Result SetChoiceMark(NodeState &node, ChoiceMark mark);
/// The mark of a choice node.
[[nodiscard]] ChoiceMark ChoiceMarkOf(const NodeState &node);
/// Sets a node's tooltip to `text`, or removes it with an empty text, which the
/// worker is told once one has been set (toolkit-showcase R47). With `beside`,
/// a node of the window, the tooltip sits after that node's trailing edge
/// (R17).
[[nodiscard]] Result SetTooltip(NodeState &node, std::string text,
                                const NodeState *beside = nullptr);
/// Sets a button's label unless the app set it.
[[nodiscard]] Result SetButtonLabel(NodeState &node, std::string_view text);
/// Sets a button's or switch's label to `text` and then the text of its own
/// label widget by `set_text`; when that is refused, the label goes back to
/// `previous`. The label goes first: it cannot be refused for the text's
/// length, so when the text is, only the label has to go back.
[[nodiscard]] Result SetButtonLabelAndText(
    NodeState &node, std::string text, std::string_view previous,
    const std::function<Result(std::string)> &set_text);
[[nodiscard]] Result SetFieldText(NodeState &node, std::string text);
/// Sets the placeholder, and the label too unless the app set it.
[[nodiscard]] Result SetPlaceholder(NodeState &node, std::string text);
[[nodiscard]] Result SetMaxLength(NodeState &node, int length);

/// Checks `text` once, seals it through `memory` and queues it as the text
/// area's next set, as `AreaCopy::Set` says, and gives the text the area
/// becomes when the worker answers. `kTooManyChanges` when the window has no
/// room for the message.
[[nodiscard]] std::expected<std::shared_ptr<const AreaTextBody>, Error>
SetAreaText(NodeState &node, std::string_view text, TextMemory &memory);
// A list's and an image's own properties.
[[nodiscard]] Result SetRowCount(NodeState &node, int rows);
[[nodiscard]] Result SetRowHeight(NodeState &node, int height);
/// Whether the node's window has room in its transaction for `more` messages.
[[nodiscard]] Result CheckRoom(const NodeState &node, std::size_t more);
[[nodiscard]] Result SetPixels(NodeState &node,
                               std::shared_ptr<const SealedPixels> pixels,
                               int width, int height, bool alpha);

/// Puts `next` where `old_child`, a child of `parent` or null, was, which
/// goes first. When `next` cannot join, `old_child` is put back.
[[nodiscard]] Result ReplaceChild(NodeState &parent, NodeState *old_child,
                                  NodeState &next);

/// Makes `content` fill the window or the box it is to go in: it takes the
/// free space along the main axis of its parent.
[[nodiscard]] Result FillParent(NodeState &content);

}  // namespace solibre::toolkit::detail::edit

#endif  // SOLIBRE_TOOLKIT_CORE_EDITS_H_
