// What the demo's tests read of the messages its window sent: the node a text
// or a field is, its parent and its children, and the card of the `Basics` tab.
#ifndef TESTS_ORG_SOLIBRE_DEMO_RENDER_DEMO_PROBES_H_
#define TESTS_ORG_SOLIBRE_DEMO_RENDER_DEMO_PROBES_H_

#include <cstdint>
#include <string>
#include <vector>

#include "../../../../libraries/org.solibre.toolkit/tests/api/harness.h"
#include "../../../../libraries/org.solibre.toolkit/tests/fake_platform.h"
#include "protocol/app.h"

namespace solibre::demo::testing {

namespace app = solibre::display::protocol::app;
using solibre::toolkit::testing::FakePlatform;
using solibre::toolkit::testing::SentOf;

// The node whose `set-text` holds `text`; 0, the root, when none does.
inline std::uint32_t TextNode(const FakePlatform &platform,
                              const std::string &text,
                              std::uint32_t window = 0) {
  for (const auto &set : SentOf<app::SetText>(platform)) {
    if (set.text == text && (window == 0 || set.window == window)) {
      return set.node;
    }
  }
  return 0;
}

// The node whose `set-field` holds the placeholder.
inline std::uint32_t FieldNode(const FakePlatform &platform,
                               const std::string &placeholder) {
  for (const auto &set : SentOf<app::SetField>(platform)) {
    if (set.placeholder == placeholder) {
      return set.node;
    }
  }
  return 0;
}

// The parent the worker was told a node has.
inline std::uint32_t ParentOf(const FakePlatform &platform, std::uint32_t node,
                              std::uint32_t window = 0) {
  for (const auto &add : SentOf<app::NodeAdd>(platform)) {
    if (add.node == node && (window == 0 || add.window == window)) {
      return add.parent;
    }
  }
  return 0;
}

// The nodes added under a parent, in the order they were.
inline std::vector<std::uint32_t> ChildrenOf(const FakePlatform &platform,
                                             std::uint32_t parent) {
  std::vector<std::uint32_t> children;
  for (const auto &add : SentOf<app::NodeAdd>(platform)) {
    if (add.parent == parent) {
      children.push_back(add.node);
    }
  }
  return children;
}

// The card of the `Basics` tab, the column that holds the heading.
inline std::uint32_t CardOf(const FakePlatform &platform) {
  return ParentOf(platform, TextNode(platform, "Toolkit demo"));
}

// The button that holds the text, and the text's own node.
inline std::uint32_t ButtonWith(const FakePlatform &platform,
                                const std::string &text,
                                std::uint32_t window = 0) {
  return ParentOf(platform, TextNode(platform, text, window), window);
}

}  // namespace solibre::demo::testing

#endif  // TESTS_ORG_SOLIBRE_DEMO_RENDER_DEMO_PROBES_H_
