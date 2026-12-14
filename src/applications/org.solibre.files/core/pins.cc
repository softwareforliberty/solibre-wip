#include "pins.h"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "browse/core/files_ports.h"
#include "browse/core/listing.h"
#include "browse/core/places.h"
#include "failure.h"
#include "path_text.h"

namespace solibre::files {

bool Pins::IsPlace(const std::string &path) const {
  // The place folders are places 1 to 6; place 0 is the home folder itself.
  for (std::size_t place = 1; place < kPlaces; ++place) {
    if (PlacePath(places_, place) == path) {
      return true;
    }
  }
  return false;
}

Pins::Pins(PinStore &store, Places places)
    : store_(&store), places_(std::move(places)), paths_(store.Pinned()) {}

bool Pins::CanAdd(const std::string &path) const {
  return paths_.size() < kMostPins && Printable(path) == path &&
         path.starts_with(places_.home + '/') && !ShowsTrash(places_, path) &&
         !CanRemove(path) && !IsPlace(path);
}

std::optional<Failure> Pins::Add(const std::string &path) {
  if (!CanAdd(path)) {
    return std::nullopt;
  }
  if (path.size() > kMostPinBytes) {
    return Failure{.reason = Reason::kPinTooLong,
                   .name = DisplayName(BaseName(path)),
                   .error = 0,
                   .count = 0};
  }
  paths_.push_back(path);
  Keep();
  return std::nullopt;
}

bool Pins::CanRemove(const std::string &path) const {
  return std::ranges::find(paths_, path) != paths_.end();
}

bool Pins::Remove(const std::string &path) {
  if (std::erase(paths_, path) == 0) {
    return false;
  }
  Keep();
  return true;
}

bool Pins::Follow(const std::string &from, const std::string &to) {
  bool changed = false;
  for (std::string &pin : paths_) {
    if (AtOrBelow(pin, from)) {
      pin.replace(0, from.size(), to);
      changed = true;
    }
  }
  if (!changed) {
    return false;
  }
  std::erase_if(paths_, [](const std::string &pin) {
    return pin.size() > kMostPinBytes;
  });
  Keep();
  return true;
}

bool Pins::RemoveBelow(const std::string &path) {
  const std::size_t removed = std::erase_if(
      paths_, [&path](const std::string &pin) { return AtOrBelow(pin, path); });
  if (removed == 0) {
    return false;
  }
  Keep();
  return true;
}

void Pins::Keep() { store_->Store(paths_); }

}  // namespace solibre::files
