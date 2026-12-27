#include "area_edits.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <iterator>
#include <utility>

#include "scene/area_editor.h"
#include "scene/limits.h"
#include "scene/text_rope.h"

namespace solibre::display {

bool AreaEdits::Add(std::uint32_t serial, AreaChange change) {
  const bool begins = !open_ || groups_.empty();
  if (begins) {
    groups_.emplace_back();
    open_ = true;
  }
  Group &group = groups_.back();
  group.bytes += change.inserted.Size();
  group.edits.push_back({serial, std::move(change)});
  if (group.edits.size() > scene::kMaxPendingAreaEdits ||
      group.bytes > scene::kMaxPendingAreaEditBytes) {
    Coalesce(group);
  }
  return begins;
}

void AreaEdits::Join(std::size_t index) {
  if (index + 1 >= groups_.size()) {
    return;
  }
  Group &into = groups_.at(index);
  Group &next = groups_.at(index + 1);
  into.bytes += next.bytes;
  std::ranges::move(next.edits, std::back_inserter(into.edits));
  groups_.erase(groups_.begin() + static_cast<std::ptrdiff_t>(index) + 1);
  Group &joined = groups_.at(index);
  if (joined.edits.size() > scene::kMaxPendingAreaEdits ||
      joined.bytes > scene::kMaxPendingAreaEditBytes) {
    Coalesce(joined);
  }
}

const KeptEdit *AreaEdits::Front() const {
  return groups_.empty() ? nullptr : &groups_.front().edits.front();
}

bool AreaEdits::Pop() {
  if (groups_.empty()) {
    return false;
  }
  Group &group = groups_.front();
  group.bytes -=
      std::min(group.bytes, group.edits.front().change.inserted.Size());
  group.edits.pop_front();
  if (!group.edits.empty()) {
    return false;
  }
  groups_.pop_front();
  open_ = open_ && !groups_.empty();
  return true;
}

void AreaEdits::Coalesce(Group &group) const {
  // The part of the text that differs from the text before the edits, as a
  // range of that text (`start` to `before_end`) and of the text now (`start`
  // to `now_end`): each edit joins it with the range it replaced.
  const KeptEdit &first = group.edits.front();
  std::size_t start = first.change.start;
  std::size_t before_end = first.change.end;
  std::size_t now_end = start + first.change.inserted.Size();
  for (auto edit = std::next(group.edits.begin()); edit != group.edits.end();
       ++edit) {
    const AreaChange &change = edit->change;
    const std::size_t reach = std::max(now_end, change.end);
    // Text to the right of the range that the edit reaches is the same as it
    // was before the edits.
    before_end += change.end > now_end ? change.end - now_end : 0;
    start = std::min(start, change.start);
    now_end = reach - (change.end - change.start) + change.inserted.Size();
  }
  const KeptEdit &newest = group.edits.back();
  auto inserted = newest.change.text.Slice(start, now_end, *allocator_);
  if (!inserted) {
    return;
  }
  const std::size_t bytes = inserted->Size();
  KeptEdit covering{
      newest.serial,
      {start, before_end, *std::move(inserted), newest.change.text}};
  group.edits.clear();
  group.edits.push_back(std::move(covering));
  group.bytes = bytes;
}

}  // namespace solibre::display
