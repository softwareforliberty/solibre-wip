// The tooltip's rules (toolkit-showcase R47): which node under the pointer
// has one, the rest of 500 ms before it shows, each way it goes, and where
// its box goes in the window. Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_TOOLTIP_H_
#define SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_TOOLTIP_H_

#include <cstdint>
#include <optional>

#include "drawing/geometry.h"
#include "drawing/theme.h"
#include "frame.h"
#include "layout.h"
#include "scene/text_layout.h"
#include "scene_tree.h"

namespace solibre::display {

/// The innermost node under the point, in device pixels, that has a tooltip,
/// whether it is enabled or not; a hidden node never, and nothing when the
/// frame says none has one.
[[nodiscard]] std::optional<NodeId> TooltipUnder(const ResolvedFrame &frame,
                                                 double x, double y);

/// Where a tooltip box of `box` units goes in a window of `window` units
/// (R47): below the node, 4 units under it, its leading edge at the node's,
/// moved left to stay inside the window and above the node when there is no
/// room below; or, with `beside` (the box of the node it follows), 4 units
/// after its trailing edge and centered on the node's height. Kept inside the
/// window, at the top and left when it can't be.
[[nodiscard]] RectF PlaceTooltip(SizeD window, const RectF &node,
                                 const std::optional<RectF> &beside, SizeD box);

/// The tooltip of `node` as the frame shows it (R47): its text in `font.menu`
/// on `menu.fill` with a 1-unit `menu.border`, rounded 4 units, padded 4 units
/// above and below and 8 each side, one line cut with an ellipsis at the
/// window's width, placed by `PlaceTooltip` from the node's box and, with
/// `beside`, that node's. Nothing when the node has no tooltip or isn't shown.
[[nodiscard]] std::optional<ResolvedTooltip> ResolveTooltip(
    const ResolvedFrame &frame, const Tree &tree, NodeId node,
    const Theme &theme, Variant variant, TextLayouter &text);

/// When the tooltip shows and goes, from the node the pointer rests on.
class Tooltip {
 public:
  /// How long the pointer rests on a node before its tooltip shows, in
  /// milliseconds.
  static constexpr std::int64_t kRestMs = 500;

  /// The pointer is over `node`, the innermost node with a tooltip under it,
  /// or none, at `now` milliseconds. A tooltip showing shows the new node's at
  /// once; otherwise the rest begins. A tooltip hidden by a press or a key
  /// stays hidden until the pointer has been over another node or none.
  void Over(std::optional<NodeId> node, std::int64_t now);

  /// A press or a key: the tooltip goes, and none shows for the node the
  /// pointer is on.
  void Dismiss();

  /// When the tooltip is due, if one waits, in milliseconds.
  [[nodiscard]] std::optional<std::int64_t> Deadline() const;

  /// Shows the tooltip if it is due at `now`, and says whether it did.
  [[nodiscard]] bool Tick(std::int64_t now);

  /// The node whose tooltip shows, if any.
  [[nodiscard]] std::optional<NodeId> Shown() const { return shown_; }

 private:
  std::optional<NodeId> over_;
  std::optional<NodeId> shown_;
  std::optional<std::int64_t> due_;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_TOOLTIP_H_
