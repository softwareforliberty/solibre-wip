// Each worker message to the events of the node or the window it names
// (toolkit-demo R35, R42, R47, R57). It knows no widget: the events are the
// interfaces `core/` calls. Messages of the session itself are left to the
// loop.
#ifndef SOLIBRE_TOOLKIT_CORE_DISPATCH_H_
#define SOLIBRE_TOOLKIT_CORE_DISPATCH_H_

#include <cstdint>
#include <map>
#include <set>

#include "active_stack.h"
#include "node_state.h"
#include "ports.h"
#include "protocol/app.h"
#include "text_events.h"
#include "window_model.h"

namespace solibre::toolkit::detail {

/// The windows by id.
using WindowMap = std::map<std::uint32_t, WindowModel *>;

class Dispatch {
 public:
  /// A dispatch over `windows` that puts into `closing` each window whose
  /// close the app allows, maps the memory of text areas' edits through
  /// `memory`, and tells the undo stacks of `stacks` what the worker says of
  /// their fields. All four outlive it.
  Dispatch(const WindowMap &windows, std::set<std::uint32_t> &closing,
           TextMemory &memory, ActiveStack &stacks)
      : windows_(&windows),
        closing_(&closing),
        memory_(&memory),
        stacks_(&stacks) {}

  /// Gives `message` to the events it names; a message that names nothing the
  /// toolkit holds, or that is not one of these, changes nothing. False when
  /// the toolkit could not hold a text area's edit, which it left out of its
  /// copy.
  bool Handle(const display::protocol::app::FromWorker &message);

  /// From now on the keys, presses, focus and shown sizes of fields and
  /// areas go to `text`, which outlives this, the answers to an area's text
  /// carry their serial to it, and each message R51 lists ends the typing
  /// runs of its window's stack first. Null (the start) leaves all that to
  /// the worker.
  void SetTextEvents(TextEvents *text) { text_ = text; }

 private:
  /// Ends the typing runs of the window `message` names, if R51 says it does.
  void BreakRuns(const display::protocol::app::FromWorker &message);
  /// Gives `key` to the text input: whether it took it. A key it did not take
  /// ends the typing runs unless it is a modifier key alone.
  bool TextTakes(const display::protocol::app::Key &key);
  /// Gives `key` to the input of the focused grid, or of the grid whose open
  /// edit's field is focused: whether it took it. A release of a key it took
  /// is taken too (file-tracking R39).
  bool GridTakes(const display::protocol::app::Key &key);
  /// Ends the typing runs of `window`'s stack.
  void BreakRuns(std::uint32_t window) const;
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
  void On(const display::protocol::app::Flipped &flipped);
  void On(const display::protocol::app::Chosen &chosen);
  void On(const display::protocol::app::Divided &divided);
  void On(const display::protocol::app::BoxSized &sized);
  void On(const display::protocol::app::FieldFocus &focus);
  void On(const display::protocol::app::Key &key);
  void On(const display::protocol::app::Focus &focus);
  void On(const display::protocol::app::AreaEdited &edited);
  void On(const display::protocol::app::AreaSet &set);
  void On(const display::protocol::app::AreaCaret &caret);
  void On(const display::protocol::app::AreaRefused &refused);
  void On(const display::protocol::app::GridEvent &event);
  void On(const display::protocol::app::GridPointer &pointer);
  void On(const display::protocol::app::CellsSet &set);
  void On(const display::protocol::app::CellsRefused &refused);
  void On(const display::protocol::app::TextStep &step);
  void On(const display::protocol::app::TextPointer &pointer);
  void On(const display::protocol::app::TextFocus &focus);
  void On(const display::protocol::app::TextViewport &viewport);
  template <typename Other>
  void On(const Other & /*message*/) {}

  const WindowMap *windows_;
  std::set<std::uint32_t> *closing_;
  TextMemory *memory_;
  ActiveStack *stacks_;
  TextEvents *text_ = nullptr;
  // The keys a field or area took and has not seen released: their repeats
  // and releases end no run.
  std::set<std::uint32_t> taken_;
  // The same for the keys a grid's input took.
  std::set<std::uint32_t> grid_taken_;
  // Whether the message just handled was held: false for an edit that could
  // not be.
  bool held_ = true;
};

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_CORE_DISPATCH_H_
