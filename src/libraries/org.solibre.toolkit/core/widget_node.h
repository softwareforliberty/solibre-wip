// A widget's node and the handlers its widget has set for what the worker
// tells the node (toolkit-demo R35, R42, R51). A widget owns one; the window
// holds its node state while the widget is in the window.
#ifndef SOLIBRE_TOOLKIT_CORE_WIDGET_NODE_H_
#define SOLIBRE_TOOLKIT_CORE_WIDGET_NODE_H_

#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <solibre/toolkit/error.h>
#include <solibre/toolkit/types.h>

#include "area_copy.h"
#include "events.h"
#include "node_state.h"
#include "protocol/app.h"
#include "rows.h"

namespace solibre::toolkit::detail {

/// What a grid's app set for each of the grid's events, each given the cell
/// it happened on (spreadsheet R34).
// Plain values: their members are their interface.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct GridHandlers {
  std::function<void(Cell)> selected;
  std::function<void(Cell, EditPlace)> start_edit;
  std::function<void(Cell, const std::string &)> pending;
  std::function<void(Cell)> dropped;
  std::function<void(Cell, EditPlace)> opened;
  std::function<void(Cell, const GridCommit &)> commit;
  std::function<void(Cell)> cancel;
  std::function<void(Cell)> clear;
  std::function<void(Error)> refused;
  std::function<void()> held;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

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

  /// The node that takes the widget's input and focus: the widget's own node
  /// unless the widget set another, such as a switch's track.
  [[nodiscard]] NodeState &InputNode() { return *input_node_; }
  /// Makes `node`, a node under the widget's, its input node. It outlives the
  /// widget's use of it, as the widget owns it.
  void SetInputNode(NodeState &node);

  /// The node the app's label names: the widget's own node unless the widget
  /// set another, such as a number field's text field.
  [[nodiscard]] NodeState &NameNode() { return *name_node_; }
  /// Makes `node`, a node under the widget's, the one the app's label names.
  /// It outlives the widget's use of it, as the widget owns it.
  void SetNameNode(NodeState &node);

  /// The input node and the inner nodes added with `AddFocusNode`: the nodes
  /// the widget's focus ring setting covers (toolkit-polish R55).
  [[nodiscard]] std::vector<NodeState *> FocusNodes();
  /// Adds `node`, one of the widget's own inner parts that takes the focus, to
  /// its focus nodes, which gives it the widget's current ring setting.
  void AddFocusNode(NodeState &node);
  /// Forgets the inner focus nodes, which the widget is about to destroy.
  void ClearFocusNodes();
  /// Turns the focus ring on or off for every focus node, present and added
  /// later.
  [[nodiscard]] std::expected<void, Error> SetFocusRing(bool on);
  /// Whether the focus ring setting is on.
  [[nodiscard]] bool HasFocusRing() const { return focus_ring_; }

  /// Sets what runs when the node is clicked, in place of any other click
  /// handler.
  void OnClicked(std::function<void()> handler);
  /// Sets what runs when the node is clicked, given the click's count
  /// (desktop R73) and modifiers (toolkit-parts R4), in place of any other
  /// click handler.
  void OnClicked(std::function<void(Click)> handler);
  /// Sets what runs after an edit, which gives the amended text or nothing.
  void OnEdited(
      std::function<std::optional<std::string>(const std::string &)> handler);
  /// Sets what runs when Enter is pressed in the node.
  void OnSubmitted(std::function<void()> handler);
  /// Sets what runs when the worker wants rows built and dropped.
  void OnRowsWanted(std::function<void(const RowsChange &)> handler);

  /// Runs the click handler for a click and none for a press or a release.
  void Region(display::protocol::app::RegionKind event, Click click) override;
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
  /// Sets what runs when the user's input changes a flip control.
  void OnFlipped(std::function<void()> handler);
  /// Makes the node a flip control's, whose state `read` gives as one number:
  /// on or off, or the selected option's index. The app knows the one it
  /// gives now (controls-state-in-app-part-1 R9).
  void ReadState(std::function<std::size_t()> read);
  /// Takes `state` as the one the app knows, as when it has set it (R10).
  void NoteKnown(std::size_t state) { known_state_ = state; }
  /// Runs the flip handler if the state is not the one the app knows, and
  /// takes it as known.
  void Settle() override;
  /// Sets what runs when the worker reports the box's size, given its width
  /// and height.
  void OnBoxSized(std::function<void(std::int32_t, std::int32_t)> handler);
  /// Runs the size handler.
  void BoxSized(std::int32_t width, std::int32_t height) override;
  /// Sets what hears the box's presses, drags, releases and cancels.
  void OnPointer(std::function<void(const PointerInput &)> handler);
  /// Gives the handler `pointer` in logical units.
  void Pointer(const display::protocol::app::BoxPointer &pointer) override;
  [[nodiscard]] std::weak_ptr<NodeEvents> Weak() override;
  /// Sets what takes the keys given while the box has the focus.
  void OnBoxKey(std::function<bool(const toolkit::Key &)> handler);
  /// Runs that handler.
  bool BoxKey(const toolkit::Key &key) override;
  /// Sets what runs when the field gains or loses its window's focused
  /// control, given which.
  void OnFocusChanged(std::function<void(bool)> handler);
  /// Runs the focus handler.
  void FocusChanged(bool focused) override;
  /// Sets what runs after each edit the worker made to a text area, which the
  /// area's copy already holds.
  void OnAreaEdited(std::function<void(const AppliedEdit &)> handler);
  /// Sets what runs when the worker refuses a text area's set.
  void OnAreaRefused(std::function<void(AreaRefusal)> handler);
  /// Sets what runs when the worker holds a text area's set.
  void OnAreaHeld(std::function<void()> handler);
  /// Runs the held handler.
  void AreaHeld() override;
  /// Sets what runs for each caret report of a text area.
  void OnAreaCaret(std::function<void(const TextAreaCaret &)> handler);
  /// The last caret report, if the worker made one.
  [[nodiscard]] const std::optional<TextAreaCaret> &LastCaret() const {
    return last_caret_;
  }
  /// Keeps the report and runs the handler, unless the report is the last.
  void AreaCaret(const TextAreaCaret &caret) override;
  /// Runs the area edit handler.
  void AreaEdited(const AppliedEdit &edit) override;
  /// Runs the area refusal handler.
  void AreaRefused(AreaRefusal reason) override;
  /// Sets what runs for each of a grid's events and for a refusal of its
  /// cells.
  void SetGridHandlers(std::shared_ptr<GridHandlers> handlers);
  /// Runs the grid event handler.
  void GridEvent(const display::GridEvent &event) override;
  /// Runs the grid answer handler.
  void GridAnswer(bool refused) override;
  /// Sets what takes the window's keys for the node, which takes them while
  /// it is set: a list's keys (toolkit-parts R7). It gives whether it took
  /// the key. An empty function stops it.
  void SetKeyTaker(std::function<bool(const toolkit::Key &, TimePoint)> taker);
  /// Sets what takes the keys of the window while the worker's focus is the
  /// node or a node under it, which the widget that has the focus-stop or the
  /// control sets (toolkit-showcase R4, R24). It gives whether it took the key.
  /// An empty function stops it.
  void SetFocusKeyTaker(
      std::function<bool(const toolkit::Key &, TimePoint)> taker);
  /// Runs the focus key taker, if one is set.
  bool FocusKeyPressed(const toolkit::Key &key, TimePoint now) override;
  /// Whether a key taker is set.
  [[nodiscard]] bool TakesKeys() const override;
  /// Marks the key taker as a list's, or not.
  void SetListKeys(bool list_keys);
  /// Whether the key taker is a list's.
  [[nodiscard]] bool TakesListKeys() const override;
  /// Runs the key taker.
  bool KeyPressed(const toolkit::Key &key, TimePoint now) override;

 private:
  NodeState state_;
  // After state_, so that it is empty by the time the node leaves its window.
  std::shared_ptr<int> life_ = std::make_shared<int>();
  std::function<void(const PointerInput &)> on_pointer_;
  std::function<bool(const toolkit::Key &)> on_box_key_;
  NodeState *input_node_ = &state_;
  NodeState *name_node_ = &state_;
  std::vector<NodeState *> inner_focus_nodes_;
  bool focus_ring_ = true;
  std::function<void(Click)> on_clicked_;
  std::function<std::optional<std::string>(const std::string &)> on_edited_;
  std::function<void()> on_submitted_;
  std::function<void(const RowsChange &)> on_rows_wanted_;
  std::function<void(bool)> on_hovered_;
  std::function<void()> on_flipped_;
  // A flip control's reader, empty for any other node, and the state the app
  // knows.
  std::function<std::size_t()> read_state_;
  std::size_t known_state_ = 0;
  std::function<void(std::int32_t, std::int32_t)> on_box_sized_;
  std::function<void(bool)> on_focus_changed_;
  std::function<void(const AppliedEdit &)> on_area_edited_;
  std::function<void(AreaRefusal)> on_area_refused_;
  std::function<void()> on_area_held_;
  std::function<void(const TextAreaCaret &)> on_area_caret_;
  std::optional<TextAreaCaret> last_caret_;
  std::shared_ptr<GridHandlers> grid_handlers_;
  std::function<bool(const toolkit::Key &, TimePoint)> key_taker_;
  std::function<bool(const toolkit::Key &, TimePoint)> focus_key_taker_;
  bool list_keys_ = false;
};

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_CORE_WIDGET_NODE_H_
