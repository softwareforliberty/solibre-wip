// The edits of one text area that the worker keeps for an app whose connection
// can't take them (text-editor R9): each as it was made, in a group that ends
// at a barrier (another kept message), up to 256 edits or 64 KiB of inserted
// text in a group, and then one change covering the range they changed, in
// the text as it stood before them, with the newest serial. It holds
// `AreaChange`s, never protocol messages, so it holds no descriptor. Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_AREA_EDITS_H_
#define SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_AREA_EDITS_H_

#include <cstddef>
#include <cstdint>
#include <deque>

#include "scene/area_editor.h"
#include "scene/text_rope.h"

namespace solibre::display {

/// An edit kept: the serial it took, and what it changed.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value that the outbox reads.
struct KeptEdit {
  std::uint32_t serial = 0;
  AreaChange change;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

class AreaEdits {
 public:
  /// Edits kept through `allocator`, which outlives them.
  explicit AreaEdits(
      scene::RopeAllocator &allocator = scene::DefaultRopeAllocator())
      : allocator_(&allocator) {}

  /// Keeps the edit that took `serial`, after those kept; in the group the
  /// last barrier began, or in a new one. Whether the edit began a group.
  bool Add(std::uint32_t serial, AreaChange change);

  /// Another message is kept after the edits so far: the next edit begins a
  /// new group.
  void Barrier() { open_ = false; }

  /// The group after the `index`th is joined to it, as the message between
  /// them is gone: its edits follow that group's, coalesced past the limits.
  void Join(std::size_t index);

  /// The oldest edit kept, or none.
  [[nodiscard]] const KeptEdit *Front() const;

  /// Drops the oldest edit kept, which was sent. Whether it was the last of
  /// its group.
  bool Pop();

  [[nodiscard]] bool Empty() const { return groups_.empty(); }

 private:
  struct Group {
    std::deque<KeptEdit> edits;
    /// The bytes the edits insert.
    std::size_t bytes = 0;
  };

  /// Replaces the group's edits by one covering their range, unless the
  /// memory for it is not there, when they stay as they are.
  void Coalesce(Group &group) const;

  scene::RopeAllocator *allocator_;
  std::deque<Group> groups_;
  /// Whether the newest group takes more edits.
  bool open_ = false;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_AREA_EDITS_H_
