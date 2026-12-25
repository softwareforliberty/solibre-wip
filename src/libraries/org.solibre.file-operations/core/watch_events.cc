#include "watch_events.h"

#include <cstdint>
#include <optional>

#include <solibre/file-operations/watcher.h>

namespace solibre::fileoperations {

namespace {

using Report = WatchReport::Kind;

// What the link count's fall to 0 means: Changed when another file took the
// path, else Deleted, each once (R2).
std::optional<Report> Unlinked(const WatchFacts &facts) {
  if (facts.links != 0 || facts.gone_reported) {
    return std::nullopt;
  }
  return facts.file_at_last_path ? Report::kChanged : Report::kDeleted;
}

// After the queue overflowed, events are lost: what differs from the last
// report gives it (R2). A write in place shows by its times, which can't be
// told from a change of times alone.
std::optional<Report> AfterOverflow(const WatchFacts &facts) {
  if (const auto unlinked = Unlinked(facts)) {
    return unlinked;
  }
  if (facts.path_differs) {
    return Report::kMoved;
  }
  if (facts.times_differ) {
    return Report::kChanged;
  }
  return std::nullopt;
}

}  // namespace

std::optional<WatchReport::Kind> Decide(std::uint32_t mask,
                                        const WatchFacts &facts) {
  if ((mask & kEventMoveSelf) != 0) {
    return Report::kMoved;
  }
  if ((mask & kEventQueueOverflow) != 0) {
    return AfterOverflow(facts);
  }
  // An attribute change is how the link count's fall to 0 comes.
  if ((mask & kEventAttrib) != 0) {
    return Unlinked(facts);
  }
  if ((mask & kEventCloseWrite) != 0 && facts.modified && facts.links > 0) {
    return Report::kChanged;
  }
  return std::nullopt;
}

}  // namespace solibre::fileoperations
