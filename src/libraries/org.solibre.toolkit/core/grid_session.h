// What a grid node keeps of its input (spreadsheet R34, file-tracking R39): the
// `GridInput` that holds the selection and edits, what the toolkit has heard
// of it, what the worker was last told to draw of it, and the events it made
// that wait to be heard. It leaves to the node what needs the node's window:
// queueing the calls it gives, finding the fields, and the app's handlers.
// Pure.
#ifndef SOLIBRE_TOOLKIT_CORE_GRID_SESSION_H_
#define SOLIBRE_TOOLKIT_CORE_GRID_SESSION_H_

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include <solibre/toolkit/types.h>

#include "grid_editor.h"
#include "grid_input.h"
#include "ports.h"
#include "scene/grid_geometry.h"

namespace solibre::toolkit::detail {

/// What the toolkit has heard of a grid's worker (spreadsheet R34).
struct GridHeard {
  /// The serial of the latest grid event, which `select-cell` and
  /// `open-edit` carry as `seen`, one outside the grid's size included.
  std::uint32_t serial = 0;
  /// The selected cell as the latest move said, or the app's own `Select`.
  Cell selected;
};

class GridSession {
 public:
  /// A grid of `rows` by `columns`, A1 selected.
  GridSession(std::uint32_t rows, std::uint32_t columns)
      : input_(rows, columns) {}

  [[nodiscard]] GridInput &Input() { return input_; }
  [[nodiscard]] const GridInput &Input() const { return input_; }
  [[nodiscard]] GridHeard &Heard() { return heard_; }
  [[nodiscard]] const GridHeard &Heard() const { return heard_; }

  /// The edit field the app last opened an edit in, by id; none before any.
  [[nodiscard]] std::optional<std::uint32_t> EditField() const {
    return edit_field_;
  }
  void SetEditField(std::uint32_t id) { edit_field_ = id; }
  /// The app now opens edits in the grid's own cell editor.
  void ClearEditField() { edit_field_.reset(); }

  /// Notes that the worker is told an edit is open.
  void EditOpened() { drawn_open_ = true; }

  /// The calls that tell the worker what `effects` did, in order: the cells
  /// committed, the pending text if it changed, the end of an edit it
  /// thought open, and the selection if it moved or `effects` reveals it.
  /// Their window and node ids are filled in when they are sent.
  [[nodiscard]] std::vector<Message> Told(const display::GridEffects &effects);

  /// Gives `hear` each event of `effects`, in order, each with `heard` set
  /// to its serial and cell first; an event for a cell outside `rows` by
  /// `columns` is not given, but its serial is had. Events a handler makes
  /// while it is being given are heard after, in order, once it returns.
  void Hear(const display::GridEffects &effects, std::uint32_t rows,
            std::uint32_t columns,
            const std::function<void(const display::GridEvent &)> &hear);

 private:
  // What the worker has been told to draw of the input's pending text.
  struct DrawnPending {
    std::string text;
    bool by_typing = false;
    bool in_linked_field = false;
    friend bool operator==(const DrawnPending &,
                           const DrawnPending &) = default;
  };

  // Appends the call that tells the worker the pending text, when it changed
  // from what the worker draws.
  void TellPending(std::vector<Message> &calls);

  GridInput input_;
  GridHeard heard_;
  std::optional<std::uint32_t> edit_field_;
  bool drawn_open_ = false;
  display::scene::CellPos drawn_selected_;
  std::optional<DrawnPending> drawn_pending_;
  // Events the input made, waiting to be heard once the handler that is
  // hearing others returns.
  std::vector<display::GridEvent> unheard_;
  bool hearing_ = false;
};

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_CORE_GRID_SESSION_H_
