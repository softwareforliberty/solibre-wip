// Where a field's or area's typed input becomes an edit of its model
// (file-tracking R39, R40): the editor of each area, run over the model the
// toolkit holds, gives the change; the change goes on the model's text, into
// the kept ropes, to the Typing steps, and out to the worker as one message.
// Pure. Not wired yet: typing still goes through the worker.
#ifndef SOLIBRE_TOOLKIT_CORE_TEXT_INPUT_H_
#define SOLIBRE_TOOLKIT_CORE_TEXT_INPUT_H_

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "area_copy.h"
#include "area_pending.h"
#include "field_model.h"
#include "scene/area_editor.h"
#include "scene/field_editor.h"
#include "scene/text_keys.h"
#include "scene/text_layout.h"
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
};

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
  TextInput(TypingSteps &steps, TextOut &out) : steps_(&steps), out_(&out) {}

  /// Makes `copy` and `pending`, which outlive their registration, the model
  /// and the kept ropes of the area `area`.
  void AddArea(const FieldKey &area, AreaCopy &copy, AreaPending &pending);
  /// Ends the registration of `area`; none is a no-op.
  void RemoveArea(const FieldKey &area);

  /// `typed` was typed in `area` at `time` milliseconds, replacing its
  /// selection. False when it made no change: no such area, nothing typed,
  /// or the text could not be held.
  bool Type(const FieldKey &area, std::string_view typed, std::int64_t time);

  /// Makes `model` and `layouts`, which outlive the registration, the model
  /// and the layout of the field `field`, which holds at most `max_length`
  /// code points. The editor's caret starts where the model's is.
  void AddField(const FieldKey &field, FieldModel &model, FieldLayouts &layouts,
                std::uint16_t max_length);
  /// Ends the registration of `field`, and its Typing steps; none is a no-op.
  void RemoveField(const FieldKey &field);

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

 private:
  struct Field {
    FieldKey key;
    FieldModel *model = nullptr;
    FieldLayouts *layouts = nullptr;
    std::uint16_t max_length = 0;
    std::unique_ptr<display::FieldEditor> editor;
    std::uint32_t serial = 0;
  };

  [[nodiscard]] Field *FindField(const FieldKey &field);
  /// Runs `command`, or types `typed` when it is empty, in `field`.
  bool Drive(const FieldKey &field, std::optional<display::TextCommand> command,
             bool shift, std::string_view typed, std::int64_t time);
  /// Gives the result of an editor's call on `held` as the model's change.
  bool Edited(Field &held, const std::optional<std::string> &next,
              std::size_t caret_before, std::size_t anchor_before,
              std::int64_t time);

  struct Area {
    FieldKey key;
    AreaCopy *copy = nullptr;
    AreaPending *pending = nullptr;
    std::unique_ptr<display::AreaEditor> editor;
    std::uint32_t serial = 0;
  };

  [[nodiscard]] Area *Find(const FieldKey &area);

  TypingSteps *steps_;
  TextOut *out_;
  std::vector<Area> areas_;
  std::vector<Field> fields_;
};

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_CORE_TEXT_INPUT_H_
