// The layout of a window's tree: every node's box in logical units (R11 to
// R13). A `row` or `column` places its children as CSS flexbox with
// `flex-wrap: nowrap` does, a `none` box at each child's `x` and `y`; `auto`
// takes the content size of R13, text through the text layouter. Lengths are
// `double`, and each box is from the top-left of its frame: the nearest
// scroll or list above it, or the content box. Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_LAYOUT_H_
#define SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_LAYOUT_H_

#include <cstddef>
#include <map>
#include <optional>
#include <vector>

#include "drawing/geometry.h"
#include "drawing/theme.h"
#include "scene/values.h"
#include "scene_tree.h"
#include "text_layout.h"

namespace solibre::display {

/// A size in logical units.
struct SizeD {
  double width = 0;
  double height = 0;
};

// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain record that the frame's resolving reads.
/// One node's place.
struct Placement {
  NodeId id = 0;
  /// Where the parent is among the entries, which come in tree order; the
  /// root is its own parent.
  std::size_t parent = 0;
  /// The box in units, from the top-left of the node's frame.
  RectF box;
  /// The parent's box less its padding: what a percentage offset is a share
  /// of (the content box for node 0).
  SizeD basis;
  /// How tall a scroll or list node's content is; nothing for any other node.
  std::optional<double> content;
  /// How wide a scroll node's content is; nothing for any other node.
  std::optional<double> content_width;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// Every node's box.
class Layout {
 public:
  /// The node's box in units from its frame's top-left, or nothing for a node
  /// the layout doesn't hold.
  [[nodiscard]] std::optional<RectF> Box(NodeId id) const;

  /// What a percentage offset of the node is a share of, or nothing for a node
  /// the layout doesn't hold.
  [[nodiscard]] std::optional<SizeD> Basis(NodeId id) const;

  /// How tall a scroll or list node's content is, in units: its child's box
  /// (a list's rows) and its padding, which the offset is held within (R38).
  /// Nothing for a node that does not scroll, or that the layout doesn't
  /// hold.
  [[nodiscard]] std::optional<double> ContentHeight(NodeId id) const;

  /// How wide a scroll node's content is, in units: its child's box and its
  /// padding, which the offset across is held within (image-editor R6).
  /// Nothing for a node that does not scroll across, or that the layout
  /// doesn't hold.
  [[nodiscard]] std::optional<double> ContentWidth(NodeId id) const;

  /// The ids of the nodes it holds, ascending.
  [[nodiscard]] std::vector<NodeId> Ids() const;

  /// Every node's place, in tree order: parents before their children,
  /// siblings in order.
  [[nodiscard]] const std::vector<Placement> &Entries() const {
    return entries_;
  }

  /// The ids, ascending, of the nodes whose box is not what it was in
  /// `before` (new nodes included).
  [[nodiscard]] std::vector<NodeId> ChangedFrom(const Layout &before) const;

 private:
  friend Layout LayOut(const Tree &tree, SizeD size, const Theme &theme,
                       TextLayouter &layouter);

  std::vector<Placement> entries_;
  std::map<NodeId, std::size_t> index_;
};

/// An offset in units against `basis`, the units a percentage is a share of:
/// the offset's number, or that share of `basis`.
[[nodiscard]] double ResolveOffset(const scene::Offset &offset, double basis);

/// What a text node lays out: its text, its font by the theme's tokens and
/// its wrapping.
[[nodiscard]] TextSpec TextSpecOf(const Theme &theme, const TextProps &props);

/// What a field lays out: its text, or its placeholder when `placeholder`,
/// in its font, on one line.
[[nodiscard]] TextSpec FieldSpecOf(const Theme &theme, const FieldProps &props,
                                   bool placeholder);

/// Lays `tree` out in a content box of `size`: node 0 is that box. `theme`
/// gives the spacings and fonts that tokens name, and `layouter` the sizes of
/// text, which it lays out at its own scale.
[[nodiscard]] Layout LayOut(const Tree &tree, SizeD size, const Theme &theme,
                            TextLayouter &layouter);

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_LAYOUT_H_
