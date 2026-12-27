// Where a field's or area's typed input becomes an edit of its model
// (file-tracking R39, R40): the editor of each area, run over the model the
// toolkit holds, gives the change; the change goes on the model's text, into
// the kept ropes, to the Typing steps, and out to the worker as one message.
// Pure. Not wired yet: typing still goes through the worker.
#ifndef SOLIBRE_TOOLKIT_CORE_TEXT_INPUT_H_
#define SOLIBRE_TOOLKIT_CORE_TEXT_INPUT_H_

#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "area_copy.h"
#include "area_pending.h"
#include "field_model.h"
#include "scene/area_editor.h"
#include "scene/area_lines.h"
#include "scene/field_editor.h"
#include "scene/text_keys.h"
#include "scene/text_layout.h"
#include "scene/text_rope.h"
#include "typing_steps.h"

namespace solibre::toolkit::detail {

/// One area change as the worker is told of it: `[start, end)` of the text
/// it holds at `after` replaced by `text`, giving the text of `serial`.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value that one call reads.
struct AreaChangeOut {
  std::uint32_t serial = 0;
  std::uint32_t after = 0;
  std::size_t start = 0;
  std::size_t end = 0;
  std::string_view text;
  std::size_t caret = 0;
  std::size_t anchor = 0;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// What the input sends to the worker.
class TextOut {
 public:
  TextOut() = default;
  TextOut(const TextOut &) = delete;
  TextOut &operator=(const TextOut &) = delete;
  TextOut(TextOut &&) = delete;
  TextOut &operator=(TextOut &&) = delete;
  virtual ~TextOut() = default;
  /// `change-area-text` for `area`.
  virtual void ChangeArea(const FieldKey &area,
                          const AreaChangeOut &change) = 0;
  /// `set-field-text` for `field`: its whole text, the caret and the anchor.
  virtual void SetField(const FieldKey &field, std::string_view text,
                        std::size_t caret, std::size_t anchor) = 0;
  /// The user submitted `field` (Enter).
  virtual void Submitted(const FieldKey &field) = 0;
  /// `set-caret` for `area`: where its caret and anchor are now.
  virtual void SetCaret(const FieldKey &area, std::size_t caret,
                        std::size_t anchor) = 0;
};

/// What lays an area's text out as the worker draws it, for its editor: the
/// lines of `text`, null while no layout is made (the fonts have not come),
/// the scale it is drawn at and the shown height and the top of the shown
/// content in the layout's units.
class AreaGeometry {
 public:
  AreaGeometry() = default;
  AreaGeometry(const AreaGeometry &) = delete;
  AreaGeometry &operator=(const AreaGeometry &) = delete;
  AreaGeometry(AreaGeometry &&) = delete;
  AreaGeometry &operator=(AreaGeometry &&) = delete;
  virtual ~AreaGeometry() = default;
  /// The lines of `text`; they live no longer than `text` and this.
  [[nodiscard]] virtual std::unique_ptr<display::AreaLines> Lines(
      const display::scene::TextRope &text) = 0;
  [[nodiscard]] virtual double Scale() const = 0;
  [[nodiscard]] virtual double ViewHeight() const = 0;
  [[nodiscard]] virtual double ViewTop(
      const display::scene::TextRope &text) = 0;
};

/// Where the worker says a press or drag in an area landed: the byte where
/// the pressed visual line's paragraph starts in the text of `serial`, and
/// the device pixels `x` and `y` within that paragraph.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value that one call reads.
struct AreaPoint {
  std::uint32_t serial = 0;
  std::size_t paragraph = 0;
  double x = 0;
  double y = 0;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// What lays a field's text out for its editor: the layout of `text` as the
/// field draws it, at the scale it is drawn in; null while it can't be laid.
class FieldLayouts {
 public:
  FieldLayouts() = default;
  FieldLayouts(const FieldLayouts &) = delete;
  FieldLayouts &operator=(const FieldLayouts &) = delete;
  FieldLayouts(FieldLayouts &&) = delete;
  FieldLayouts &operator=(FieldLayouts &&) = delete;
  virtual ~FieldLayouts() = default;
  [[nodiscard]] virtual std::shared_ptr<const display::TextLayout> Lay(
      const FieldKey &field, std::string_view text) = 0;
  [[nodiscard]] virtual double Scale() const = 0;
};

class TextInput {
 public:
  /// An input whose edits go to `steps` and `out`, which outlive it.
  TextInput(EditSteps &steps, TextOut &out) : steps_(&steps), out_(&out) {}

  /// Makes `copy`, `pending` and `geometry`, which outlive their
  /// registration, the model, the kept ropes and the layout of the area
  /// `area`.
  void AddArea(const FieldKey &area, AreaCopy &copy, AreaPending &pending,
               AreaGeometry &geometry);
  /// Ends the registration of `area`; none is a no-op.
  void RemoveArea(const FieldKey &area);

  /// `typed` was typed in `area` at `time` milliseconds, replacing its
  /// selection. False when it made no change: no such area, nothing typed,
  /// or the text could not be held. An input that waits (see `Resume`)
  /// returns false and is done later.
  bool Type(const FieldKey &area, std::string_view typed, std::int64_t time);
  /// `command` was pressed in `area`: an edit or a move; the same results.
  /// An undo or a redo is the stack's, so it changes nothing here.
  bool KeyInArea(const FieldKey &area, display::TextCommand command, bool shift,
                 std::int64_t time);
  /// A left press, a drag with the button held and the button's release in
  /// `area`, the press and the drag at `at`, which is mapped forward over the
  /// changes the worker has not answered yet. The same results.
  bool PressInArea(const FieldKey &area, const AreaPoint &at, bool shift,
                   std::int64_t time);
  bool DragInArea(const FieldKey &area, const AreaPoint &at, std::int64_t time);
  bool ReleaseInArea(const FieldKey &area);

  /// Presses, drags and keys that need the layout wait, with every input
  /// after them, in order, up to 1,024, until the fonts have come. Call this
  /// when the layout has been made: it does what waits, in order, until an
  /// input still has no layout.
  void Resume();
  /// How many inputs wait.
  [[nodiscard]] std::size_t Waiting() const { return waiting_.size(); }

  /// Makes `model` and `layouts`, which outlive the registration, the model
  /// and the layout of the field `field`, which holds at most `max_length`
  /// code points. The editor's caret starts where the model's is.
  void AddField(const FieldKey &field, FieldModel &model, FieldLayouts &layouts,
                std::uint16_t max_length);
  /// Ends the registration of `field`, and its Typing steps; none is a no-op.
  void RemoveField(const FieldKey &field);
  /// `field` now holds at most `max_length` code points; none is a no-op.
  void LimitField(const FieldKey &field, std::uint16_t max_length);

  /// `typed` was typed in `field` at `time` milliseconds. False when it made
  /// no change: no such field, nothing printable, too long, or no layout.
  bool TypeInField(const FieldKey &field, std::string_view typed,
                   std::int64_t time);
  /// `command` was pressed in `field`: an edit or a move. False when nothing
  /// changed, and for an undo or a redo, which the stack does.
  bool KeyInField(const FieldKey &field, display::TextCommand command,
                  bool shift, std::int64_t time);
  /// Enter was pressed in `field`: it is submitted. False when none is.
  bool Enter(const FieldKey &field);
  /// `field` lost the keyboard focus: its Typing steps go (R40).
  void FieldFocusLost(const FieldKey &field);
  /// A left press in `field` at `x` device pixels of its text, and a drag
  /// with the button held to `x`; the same results as a key.
  bool PressInField(const FieldKey &field, double x, bool shift,
                    std::int64_t time);
  bool DragInField(const FieldKey &field, double x, std::int64_t time);

 private:
  /// Work that needs the layout: nothing while there is none, else whether
  /// it changed anything.
  using Work = std::function<std::optional<bool>()>;
  /// Does `work` now, unless some waits; else keeps it, in order.
  bool Submit(Work work);

  struct Field {
    FieldKey key;
    FieldModel *model = nullptr;
    FieldLayouts *layouts = nullptr;
    std::uint16_t max_length = 0;
    std::unique_ptr<display::FieldEditor> editor;
    std::uint32_t serial = 0;
  };

  [[nodiscard]] Field *FindField(const FieldKey &field);
  /// What an editor does to a field: the new text, if it changed it.
  using FieldAction = std::function<std::optional<std::string>(
      Field &, const display::FieldView &)>;
  /// Does `act` to `field` and gives its result as the model's; nothing
  /// while it has no layout.
  [[nodiscard]] std::optional<bool> InField(const FieldKey &field,
                                            const FieldAction &act,
                                            std::int64_t time);
  /// Gives the result of an editor's call on `held` as the model's change.
  bool Edited(Field &held, const std::optional<std::string> &next,
              std::size_t caret_before, std::size_t anchor_before,
              std::int64_t time);

  struct Area {
    FieldKey key;
    AreaCopy *copy = nullptr;
    AreaPending *pending = nullptr;
    AreaGeometry *geometry = nullptr;
    std::unique_ptr<display::AreaEditor> editor;
    std::uint32_t serial = 0;
  };

  [[nodiscard]] Area *Find(const FieldKey &area);
  /// Makes the editor's caret and anchor the model's, if they differ.
  static void Sync(Area &held);
  /// Gives the result of an editor's call on `held`, made on `before`, as the
  /// model's change, or as a move of the caret.
  bool AreaEdited(Area &held, const std::optional<display::AreaChange> &made,
                  const display::scene::TextRope &before,
                  std::size_t caret_before, std::size_t anchor_before,
                  std::int64_t time);
  /// What an editor does to an area: the change it makes, if any.
  using AreaAction = std::function<std::optional<display::AreaChange>(
      Area &, const display::scene::TextRope &, display::AreaLines &)>;
  /// Does `act` to `area`, over the lines of its text, and gives its result
  /// as the model's; nothing while it has no layout.
  [[nodiscard]] std::optional<bool> InArea(const FieldKey &area,
                                           const AreaAction &act,
                                           std::int64_t time);
  /// Where `at` is in the lines of the model's text, `lines`.
  [[nodiscard]] static display::PointF PointOf(const Area &held,
                                               display::AreaLines &lines,
                                               const AreaPoint &at);

  EditSteps *steps_;
  TextOut *out_;
  std::vector<Area> areas_;
  std::vector<Field> fields_;
  std::deque<Work> waiting_;
};

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_CORE_TEXT_INPUT_H_
