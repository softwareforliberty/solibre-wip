// Each worker message to the events of the node or the window it names
// (toolkit-demo R35, R42, R47, R57). It knows no widget: the events are the
// interfaces `core/` calls. Messages of the session itself are left to the
// loop.
#ifndef SOLIBRE_TOOLKIT_CORE_DISPATCH_H_
#define SOLIBRE_TOOLKIT_CORE_DISPATCH_H_

#include <cstdint>
#include <map>
#include <set>

#include "node_state.h"
#include "protocol/app.h"
#include "window_model.h"

namespace solibre::toolkit::detail {

/// The windows by id.
using WindowMap = std::map<std::uint32_t, WindowModel *>;

class Dispatch {
 public:
  /// A dispatch over `windows` that puts into `closing` each window whose
  /// close the app allows. Both outlive it.
  Dispatch(const WindowMap &windows, std::set<std::uint32_t> &closing)
      : windows_(&windows), closing_(&closing) {}

  /// Gives `message` to the events it names; a message that names nothing the
  /// toolkit holds, or that is not one of these, changes nothing.
  void Handle(const display::protocol::app::FromWorker &message);

 private:
  [[nodiscard]] WindowModel *FindWindow(std::uint32_t window) const;
  // The node with events, or null.
  [[nodiscard]] NodeState *FindNode(std::uint32_t window,
                                    std::uint32_t node) const;

  void On(const display::protocol::app::Region &region);
  void On(const display::protocol::app::Edited &edited);
  void On(const display::protocol::app::Submitted &submitted);
  void On(const display::protocol::app::RowsWanted &wanted);
  void On(const display::protocol::app::Resized &resized);
  void On(const display::protocol::app::Close &close);
  void On(const display::protocol::app::Hovered &hovered);
  void On(const display::protocol::app::Key &key);
  void On(const display::protocol::app::Focus &focus);
  template <typename Other>
  void On(const Other & /*message*/) {}

  const WindowMap *windows_;
  std::set<std::uint32_t> *closing_;
};

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_CORE_DISPATCH_H_
