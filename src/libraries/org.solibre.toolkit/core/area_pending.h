// The text of an area before each change the worker has not answered yet
// (file-tracking R40): a refusal puts the area back on the text of the last
// serial the worker applied, and a press or scroll the worker placed on that
// text is mapped forward through the later changes onto the model's. The
// texts are shared ropes, so keeping one costs a node, not a copy. Pure.
#ifndef SOLIBRE_TOOLKIT_CORE_AREA_PENDING_H_
#define SOLIBRE_TOOLKIT_CORE_AREA_PENDING_H_

#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>

#include "scene/text_rope.h"

namespace solibre::toolkit::detail {

class AreaPending {
 public:
  /// The change of serial `serial` was made on the text of serial `after`,
  /// which is `before`, and replaced `[start, end)` of it by `inserted`
  /// bytes. Nothing is capped here: the app's own bounds on what it sends
  /// are the bound.
  void Changed(std::uint32_t serial, std::uint32_t after,
               display::scene::TextRope before, std::size_t start,
               std::size_t end, std::size_t inserted);

  /// The worker applied the text of `serial`: the texts kept for it and the
  /// serials before it are freed.
  void Set(std::uint32_t serial);

  /// What a refusal of the change of `serial` gives back.
  struct Refusal {
    /// The text the worker applied last, which the model goes back to.
    display::scene::TextRope text;
    /// Its serial, which the model's next change is made `after`.
    std::uint32_t serial = 0;
  };
  /// The change of `serial` was refused: it and every change after it is
  /// forgotten. None when no change of `serial` is kept.
  [[nodiscard]] std::optional<Refusal> Refused(std::uint32_t serial);

  /// The text of serial `serial`, if a change made on it is kept.
  [[nodiscard]] std::optional<display::scene::TextRope> TextAt(
      std::uint32_t serial) const;

  /// The place in the model's text of byte `offset` of the text of serial
  /// `serial`: through each kept change made after it, an offset before a
  /// replaced range stays, one inside goes to the range's start, one after
  /// it moves by the change's growth.
  [[nodiscard]] std::size_t MapForward(std::uint32_t serial,
                                       std::size_t offset) const;

  /// How many changes are kept.
  [[nodiscard]] std::size_t Count() const { return changes_.size(); }

 private:
  struct Change {
    std::uint32_t serial = 0;
    std::uint32_t after = 0;
    display::scene::TextRope before;
    std::size_t start = 0;
    std::size_t end = 0;
    std::size_t inserted = 0;
  };

  std::deque<Change> changes_;
};

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_CORE_AREA_PENDING_H_
