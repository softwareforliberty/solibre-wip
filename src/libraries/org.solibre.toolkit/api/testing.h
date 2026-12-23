// What the toolkit's tests use to make an application over a platform of their
// own (toolkit-demo R51). Not installed: it is in `detail`, so the library does
// not export it.
#ifndef SOLIBRE_TOOLKIT_API_TESTING_H_
#define SOLIBRE_TOOLKIT_API_TESTING_H_

#include <algorithm>
#include <expected>
#include <memory>
#include <set>
#include <string>
#include <utility>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/widget.h>

#include "core/node_state.h"
#include "core/ports.h"
#include "core_access.h"

namespace solibre::toolkit::detail {

/// The names of the widget classes in `widget`'s node and every node under it,
/// which each widget's constructor wrote there (toolkit-showcase R34).
[[nodiscard]] inline std::set<std::string> ClassesIn(const Widget &widget) {
  std::set<std::string> names;
  for (const NodeState *node : CoreAccess::StateOf(widget).Subtree()) {
    if (!node->ClassName().empty()) {
      names.insert(node->ClassName());
    }
  }
  return names;
}

/// Whether `widget`'s node or a node under it has a tooltip (toolkit-showcase
/// R34, R47).
[[nodiscard]] inline bool AnyTooltip(const Widget &widget) {
  const auto nodes = CoreAccess::StateOf(widget).Subtree();
  return std::ranges::any_of(nodes, [](const NodeState *node) {
    return !node->Props().tooltip.empty();
  });
}

/// The one way to connect an application to a platform that is not the
/// display's.
class Connector {
 public:
  /// Connects `application` over `platform`, as `Application::Connect` does
  /// over the display's.
  [[nodiscard]] static std::expected<void, Error> Connect(
      Application &application, std::unique_ptr<Platform> platform) {
    return application.Attach(std::move(platform));
  }

  /// Connects `application` over `platform` and waits for the first
  /// `environment`, as `Application::Connect` does.
  [[nodiscard]] static std::expected<void, Error> ConnectAwaiting(
      Application &application, std::unique_ptr<Platform> platform) {
    return application.AttachAndAwait(std::move(platform));
  }
};

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_API_TESTING_H_
