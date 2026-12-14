// What Files' render tests share to read the scene the toolkit committed: the
// texts, the buttons, the list and its rows.
#ifndef TESTS_ORG_SOLIBRE_FILES_RENDER_SCENE_PROBES_H_
#define TESTS_ORG_SOLIBRE_FILES_RENDER_SCENE_PROBES_H_

#include <cstdint>
#include <string>
#include <variant>
#include <vector>

#include "../../../../../tests/support/cxx/expect.h"
#include "core/scene_tree.h"

namespace solibre::files::testing {

/// The text properties of a node, or null for a node that is not a text.
[[nodiscard]] inline const display::TextProps *TextOf(
    const display::Node &node) {
  return std::get_if<display::TextProps>(&node.props);
}

/// The nodes of the committed scene that are texts of `text`, ascending.
[[nodiscard]] inline std::vector<display::NodeId> TextsOf(
    const display::Tree &scene, const std::string &text) {
  std::vector<display::NodeId> found;
  for (const display::NodeId id : scene.Ids()) {
    const display::TextProps *props = TextOf(*scene.Find(id));
    if (props != nullptr && props->text == text) {
      found.push_back(id);
    }
  }
  return found;
}

/// The list node of the scene, or 0.
[[nodiscard]] inline display::NodeId ListOf(const display::Tree &scene) {
  for (const display::NodeId id : scene.Ids()) {
    if (std::holds_alternative<display::ListProps>(scene.Find(id)->props)) {
      return id;
    }
  }
  return 0;
}

/// Whether the node is below the list, which only the rows are.
[[nodiscard]] inline bool InList(const display::Tree &scene,
                                 display::NodeId node) {
  for (display::NodeId at = node; at != 0; at = scene.Find(at)->parent) {
    if (std::holds_alternative<display::ListProps>(scene.Find(at)->props)) {
      return true;
    }
  }
  return false;
}

/// The button above a node, or 0.
[[nodiscard]] inline display::NodeId ButtonAbove(const display::Tree &scene,
                                                 display::NodeId node) {
  for (display::NodeId at = node; at != 0; at = scene.Find(at)->parent) {
    if (std::holds_alternative<display::ButtonProps>(scene.Find(at)->props)) {
      return at;
    }
  }
  return 0;
}

/// The sidebar's button, or the toolbar's, that holds the text, below no list.
[[nodiscard]] inline display::NodeId ButtonHolding(const display::Tree &scene,
                                                   const std::string &text) {
  for (const display::NodeId text_node : TextsOf(scene, text)) {
    if (!InList(scene, text_node) && ButtonAbove(scene, text_node) != 0) {
      return ButtonAbove(scene, text_node);
    }
  }
  return 0;
}

/// The properties of a button node; an empty set, and a failed check, for a
/// node that is not a button.
[[nodiscard]] inline const display::ButtonProps &ButtonOf(
    const display::Tree &scene, display::NodeId button) {
  static const display::ButtonProps kNone;
  const auto *props =
      std::get_if<display::ButtonProps>(&scene.Find(button)->props);
  solibre::testing::Expect(props != nullptr);
  return props != nullptr ? *props : kNone;
}

/// The button of the row `row` of the list, or 0 while it is not built. A row
/// is a `Row` holder whose first child is the button, in the row's box.
[[nodiscard]] inline display::NodeId RowButton(const display::Tree &scene,
                                               std::uint32_t row) {
  const display::NodeId list = ListOf(scene);
  for (const display::NodeId child : scene.Find(list)->children) {
    if (scene.Find(child)->row != row) {
      continue;
    }
    for (display::NodeId at = child; at != 0;) {
      if (std::holds_alternative<display::ButtonProps>(scene.Find(at)->props)) {
        return at;
      }
      const auto &below = scene.Find(at)->children;
      at = below.empty() ? 0 : below.front();
    }
  }
  return 0;
}

/// The texts of a built row, by its button, in order.
[[nodiscard]] inline std::vector<std::string> RowTexts(
    const display::Tree &scene, display::NodeId button) {
  std::vector<std::string> texts;
  for (const display::NodeId id : scene.Subtree(button)) {
    if (const display::TextProps *props = TextOf(*scene.Find(id))) {
      texts.push_back(props->text);
    }
  }
  return texts;
}

/// The colour of the name in the row whose button it is: its first text.
[[nodiscard]] inline std::string NameColour(const display::Tree &scene,
                                            display::NodeId button) {
  for (const display::NodeId id : scene.Subtree(button)) {
    if (const display::TextProps *props = TextOf(*scene.Find(id))) {
      return props->colour;
    }
  }
  return {};
}

}  // namespace solibre::files::testing

#endif  // TESTS_ORG_SOLIBRE_FILES_RENDER_SCENE_PROBES_H_
