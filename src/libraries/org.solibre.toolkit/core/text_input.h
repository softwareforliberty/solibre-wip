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
#include <string_view>
#include <vector>

#include "area_copy.h"
#include "area_pending.h"
#include "scene/area_editor.h"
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

 private:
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
};

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_CORE_TEXT_INPUT_H_
