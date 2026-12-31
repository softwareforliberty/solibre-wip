#include "focus.h"

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <optional>
#include <utility>
#include <vector>

#include "frame.h"
#include "protocol/app.h"
#include "scene_tree.h"

namespace solibre::display {
namespace {

using protocol::app::NodeKind;

// Whether the node is of a kind that takes the focus, or a focusable box, and
// enabled; a hidden cell editor is, though traversal skips it, since the frame
// that shows it open comes after the call that opens it.
bool TakesFocus(const ResolvedNode &node) {
  return (node.focusable || node.kind == NodeKind::kButton ||
          node.kind == NodeKind::kField || node.kind == NodeKind::kTextArea ||
          node.kind == NodeKind::kSwitch || node.kind == NodeKind::kChoice ||
          node.kind == NodeKind::kGrid) &&
         node.enabled;
}

// The place of the node among the nodes, if it is there.
std::optional<std::size_t> IndexOf(const ResolvedFrame &frame, NodeId id) {
  for (std::size_t i = 0; i < frame.nodes.size(); ++i) {
    if (frame.nodes.at(i).id == id) {
      return i;
    }
  }
  return std::nullopt;
}

// The focusable nodes' places, in tree order.
std::vector<std::size_t> Focusables(const ResolvedFrame &frame) {
  std::vector<std::size_t> places;
  for (std::size_t i = 0; i < frame.nodes.size(); ++i) {
    if (Focusable(frame.nodes.at(i))) {
      places.push_back(i);
    }
  }
  return places;
}

// The places of the focusable nodes, in order, and the place of `current`.
struct Ring {
  std::vector<std::size_t> places;
  std::optional<std::size_t> at;
};

Ring RingOf(const ResolvedFrame &frame, std::optional<NodeId> current) {
  return {.places = Focusables(frame),
          .at = current ? IndexOf(frame, *current) : std::nullopt};
}

// The focusable node after `current`, or before it when not `forward`,
// wrapping round at either end; the first or last with no current.
std::optional<NodeId> StepFocus(const ResolvedFrame &frame,
                                std::optional<NodeId> current, bool forward) {
  const auto &[places, at] = RingOf(frame, current);
  if (places.empty()) {
    return std::nullopt;
  }
  if (at && forward) {
    const auto next = std::ranges::upper_bound(places, *at);
    if (next != places.end()) {
      return frame.nodes.at(*next).id;
    }
  } else if (at) {
    const auto before = std::ranges::lower_bound(places, *at);
    if (before != places.begin()) {
      return frame.nodes.at(*std::prev(before)).id;
    }
  }
  return frame.nodes.at(forward ? places.front() : places.back()).id;
}

}  // namespace

bool Focusable(const ResolvedNode &node) {
  // A control inside a box with a focus stop is Tab's only as that stop.
  const bool other_stop =
      node.tab_stop >= 0 && std::cmp_not_equal(node.tab_stop, node.id);
  return TakesFocus(node) && !node.hidden && !other_stop;
}

std::optional<NodeId> NextFocusable(const ResolvedFrame &frame,
                                    std::optional<NodeId> current) {
  return StepFocus(frame, current, true);
}

std::optional<NodeId> PreviousFocusable(const ResolvedFrame &frame,
                                        std::optional<NodeId> current) {
  return StepFocus(frame, current, false);
}

std::optional<NodeId> FirstField(const ResolvedFrame &frame) {
  // An enabled grid takes the first focus before any field (spreadsheet R34).
  for (const ResolvedNode &node : frame.nodes) {
    if (node.kind == NodeKind::kGrid && node.enabled) {
      return node.id;
    }
  }
  for (const ResolvedNode &node : frame.nodes) {
    if ((node.kind == NodeKind::kField || node.kind == NodeKind::kTextArea) &&
        node.enabled && !node.hidden && node.first_focus) {
      return node.id;
    }
  }
  return std::nullopt;
}

bool StillFocusable(const ResolvedFrame &frame, NodeId node) {
  const std::optional<std::size_t> at = IndexOf(frame, node);
  return at && TakesFocus(frame.nodes.at(*at));
}

}  // namespace solibre::display
