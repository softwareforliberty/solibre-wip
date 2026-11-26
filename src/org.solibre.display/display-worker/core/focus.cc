#include "focus.h"

#include <cstddef>
#include <optional>
#include <ranges>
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

}  // namespace

bool Focusable(const ResolvedNode &node) {
  return (node.kind == NodeKind::kButton || node.kind == NodeKind::kField) &&
         node.enabled;
}

std::optional<NodeId> NextFocusable(const ResolvedFrame &frame,
                                    std::optional<NodeId> current) {
  const std::vector<std::size_t> places = Focusables(frame);
  if (places.empty()) {
    return std::nullopt;
  }
  const std::optional<std::size_t> at =
      current ? IndexOf(frame, *current) : std::nullopt;
  if (at) {
    for (const std::size_t place : places) {
      if (place > *at) {
        return frame.nodes.at(place).id;
      }
    }
  }
  return frame.nodes.at(places.front()).id;
}

std::optional<NodeId> PreviousFocusable(const ResolvedFrame &frame,
                                        std::optional<NodeId> current) {
  const std::vector<std::size_t> places = Focusables(frame);
  if (places.empty()) {
    return std::nullopt;
  }
  const std::optional<std::size_t> at =
      current ? IndexOf(frame, *current) : std::nullopt;
  if (at) {
    for (const std::size_t place : std::views::reverse(places)) {
      if (place < *at) {
        return frame.nodes.at(place).id;
      }
    }
  }
  return frame.nodes.at(places.back()).id;
}

std::optional<NodeId> FirstField(const ResolvedFrame &frame) {
  for (const ResolvedNode &node : frame.nodes) {
    if (node.kind == NodeKind::kField && node.enabled) {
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
