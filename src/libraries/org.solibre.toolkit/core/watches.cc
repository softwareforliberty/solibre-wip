#include "watches.h"

#include <algorithm>
#include <cstddef>
#include <expected>
#include <functional>
#include <utility>
#include <vector>

#include <solibre/toolkit/error.h>

namespace solibre::toolkit::detail {

std::expected<Watches::Id, Error> Watches::Add(
    int descriptor, std::function<void()> on_readable) {
  const bool watched =
      std::ranges::any_of(watches_, [descriptor](const Watch &each) {
        return each.descriptor == descriptor;
      });
  if (descriptor < 0 || watched) {
    return std::unexpected(Error::kOutOfRange);
  }
  if (watches_.size() >= kMost) {
    return std::unexpected(Error::kLimit);
  }
  const Id id = next_++;
  watches_.push_back({.id = id,
                      .descriptor = descriptor,
                      .on_readable = std::move(on_readable)});
  return id;
}

void Watches::Remove(Id id) {
  std::erase_if(watches_, [id](const Watch &each) { return each.id == id; });
}

std::vector<int> Watches::Descriptors() const {
  std::vector<int> descriptors;
  descriptors.reserve(watches_.size());
  for (const Watch &each : watches_) {
    descriptors.push_back(each.descriptor);
  }
  return descriptors;
}

void Watches::Run(const std::vector<int> &ready) {
  // The watches the call starts with, by id, so that a handler that adds or
  // ends a watch changes what runs next and nothing else.
  std::vector<Id> due;
  for (const Watch &each : watches_) {
    if (std::ranges::find(ready, each.descriptor) != ready.end()) {
      due.push_back(each.id);
    }
  }
  for (const Id id : due) {
    const auto found = std::ranges::find(watches_, id, &Watch::id);
    if (found == watches_.end()) {
      continue;
    }
    // A copy: the handler may end its own watch, which destroys the original.
    const std::function<void()> handler = found->on_readable;
    handler();
  }
}

}  // namespace solibre::toolkit::detail
