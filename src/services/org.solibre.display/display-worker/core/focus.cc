#include "focus.h"

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <optional>
#include <vector>

#include "frame.h"
#include "protocol/app.h"
#include "scene_tree.h"

namespace solibre::display {
namespace {

using protocol::app::NodeKind;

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
  return {Focusables(frame), current ? IndexOf(frame, *current) : std::nullopt};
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
    const auto next = std::upper_bound(places.begin(), places.end(), *at);
    if (next != places.end()) {
      return frame.nodes.at(*next).id;
    }
  } else if (at) {
    const auto before = std::lower_bound(places.begin(), places.end(), *at);
    if (before != places.begin()) {
      return frame.nodes.at(*std::prev(before)).id;
    }
  }
  return frame.nodes.at(forward ? places.front() : places.back()).id;
}

}  // namespace

bool Focusable(const ResolvedNode &node) {
  return (node.kind == NodeKind::kButton || node.kind == NodeKind::kField ||
          node.kind == NodeKind::kTextArea || node.kind == NodeKind::kSwitch ||
          node.kind == NodeKind::kSlider) &&
         node.enabled;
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
  for (const ResolvedNode &node : frame.nodes) {
    if ((node.kind == NodeKind::kField || node.kind == NodeKind::kTextArea) &&
        node.enabled) {
      return node.id;
    }
  }
  return std::nullopt;
}

bool StillFocusable(const ResolvedFrame &frame, NodeId node) {
  const std::optional<std::size_t> at = IndexOf(frame, node);
  return at && Focusable(frame.nodes.at(*at));
}

}  // namespace solibre::display
