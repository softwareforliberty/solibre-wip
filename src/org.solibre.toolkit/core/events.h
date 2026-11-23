// The interfaces `core/` calls and `api/` implements, so that `core/` never
// names a widget (toolkit-demo R51).
#ifndef SOLIBRE_TOOLKIT_CORE_EVENTS_H_
#define SOLIBRE_TOOLKIT_CORE_EVENTS_H_

#include <cstdint>
#include <optional>
#include <string>

#include <solibre/toolkit/types.h>

#include "protocol/app.h"
#include "rows.h"

namespace solibre::toolkit::detail {

/// What the worker tells a node.
class NodeEvents {
 public:
  NodeEvents() = default;
  NodeEvents(const NodeEvents &) = delete;
  NodeEvents &operator=(const NodeEvents &) = delete;
  NodeEvents(NodeEvents &&) = delete;
  NodeEvents &operator=(NodeEvents &&) = delete;
  virtual ~NodeEvents() = default;

  /// A press, a release or a click on the node, a region or a button.
  virtual void Region(display::protocol::app::RegionKind event) = 0;

  /// A field was edited: its whole text now. The amended text, when the app
  /// changes the edit, which the field is then set to.
  virtual std::optional<std::string> Edited(const std::string &text) = 0;

  /// Enter was pressed in a field.
  virtual void Submitted() = 0;

  /// A list wants rows built and dropped.
  virtual void RowsWanted(const RowsChange &change) = 0;
};

/// What the worker tells a window.
class WindowEvents {
 public:
  WindowEvents() = default;
  WindowEvents(const WindowEvents &) = delete;
  WindowEvents &operator=(const WindowEvents &) = delete;
  WindowEvents(WindowEvents &&) = delete;
  WindowEvents &operator=(WindowEvents &&) = delete;
  virtual ~WindowEvents() = default;

  /// The window's size changed.
  virtual void Resized(Size size) = 0;

  /// The close button was pressed. True when the window is to go.
  [[nodiscard]] virtual bool Close() = 0;
};

/// What the core asks of the application.
class AppEvents {
 public:
  AppEvents() = default;
  AppEvents(const AppEvents &) = delete;
  AppEvents &operator=(const AppEvents &) = delete;
  AppEvents(AppEvents &&) = delete;
  AppEvents &operator=(AppEvents &&) = delete;
  virtual ~AppEvents() = default;

  /// The window's destruction was sent: destroy its object.
  virtual void DestroyWindow(std::uint32_t window) = 0;
};

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_CORE_EVENTS_H_
