// A widget's node and the handlers its widget has set for what the worker
// tells the node (toolkit-demo R35, R42, R51). A widget owns one; the window
// holds its node state while the widget is in the window.
#ifndef SOLIBRE_TOOLKIT_CORE_WIDGET_NODE_H_
#define SOLIBRE_TOOLKIT_CORE_WIDGET_NODE_H_

#include <cstdint>
#include <functional>
#include <optional>
#include <string>

#include <solibre/toolkit/types.h>

#include "area_copy.h"
#include "events.h"
#include "node_state.h"
#include "protocol/app.h"
#include "rows.h"

namespace solibre::toolkit::detail {

class WidgetNode final : public NodeEvents {
 public:
  /// A node of the kind in no window, with `properties` as its record.
  WidgetNode(Kind kind, Properties properties);
  ~WidgetNode() override = default;

  WidgetNode(const WidgetNode &) = delete;
  WidgetNode &operator=(const WidgetNode &) = delete;
  WidgetNode(WidgetNode &&) = delete;
  WidgetNode &operator=(WidgetNode &&) = delete;

  /// The node's state.
  [[nodiscard]] NodeState &State() { return state_; }
  /// The node's state.
  [[nodiscard]] const NodeState &State() const { return state_; }

  /// Sets what runs when the node is clicked, in place of any other click
  /// handler.
  void OnClicked(std::function<void()> handler);
  /// Sets what runs when the node is clicked, given the click's count
  /// (desktop R73), in place of any other click handler.
  void OnClicked(std::function<void(std::uint32_t)> handler);
  /// Sets what runs after an edit, which gives the amended text or nothing.
  void OnEdited(
      std::function<std::optional<std::string>(const std::string &)> handler);
  /// Sets what runs when Enter is pressed in the node.
  void OnSubmitted(std::function<void()> handler);
  /// Sets what runs when the worker wants rows built and dropped.
  void OnRowsWanted(std::function<void(const RowsChange &)> handler);

  /// Runs the click handler for a click and none for a press or a release.
  void Region(display::protocol::app::RegionKind event,
              std::uint32_t count) override;
  /// Runs the edit handler.
  std::optional<std::string> Edited(const std::string &text) override;
  /// Runs the submit handler.
  void Submitted() override;
  /// Runs the rows handler.
  void RowsWanted(const RowsChange &change) override;
  /// Sets what runs when the pointer comes onto the node or leaves it.
  void OnHovered(std::function<void(bool)> handler);
  /// Runs the hover handler.
  void Hovered(bool inside) override;
  /// Sets what runs when the worker flips the switch, given its new state.
  void OnFlipped(std::function<void(bool)> handler);
  /// Runs the flip handler.
  void Flipped(bool on) override;
  /// Sets what runs for each event of a drag in the node.
  void OnPointer(std::function<void(const PointerEvent &)> handler);
  /// Runs the pointer handler.
  void Pointer(const PointerEvent &event) override;
  /// Sets what runs when the worker moves the slider, given its new value.
  void OnSlid(std::function<void(int)> handler);
  /// Runs the slide handler.
  void Slid(int value) override;
  /// Sets what runs after each edit the worker made to a text area, which the
  /// area's copy already holds.
  void OnAreaEdited(std::function<void(const AppliedEdit &)> handler);
  /// Sets what runs when the worker refuses a text area's set.
  void OnAreaRefused(std::function<void(AreaRefusal)> handler);
  /// Runs the area edit handler.
  void AreaEdited(const AppliedEdit &edit) override;
  /// Runs the area refusal handler.
  void AreaRefused(AreaRefusal reason) override;

 private:
  NodeState state_;
  std::function<void(std::uint32_t)> on_clicked_;
  std::function<std::optional<std::string>(const std::string &)> on_edited_;
  std::function<void()> on_submitted_;
  std::function<void(const RowsChange &)> on_rows_wanted_;
  std::function<void(bool)> on_hovered_;
  std::function<void(bool)> on_flipped_;
  std::function<void(const PointerEvent &)> on_pointer_;
  std::function<void(int)> on_slid_;
  std::function<void(const AppliedEdit &)> on_area_edited_;
  std::function<void(AreaRefusal)> on_area_refused_;
};

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_CORE_WIDGET_NODE_H_
