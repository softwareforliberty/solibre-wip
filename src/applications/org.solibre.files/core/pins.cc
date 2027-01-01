#include "pins.h"

// jscpd:ignore-start (a file names the headers it uses, as the include check
// asks)
#include <algorithm>
#include <cstddef>
#include <expected>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include <solibre/file-operations/entry_texts.h>
#include <solibre/file-operations/path_text.h>
#include <solibre/file-operations/places.h>

#include <solibre/file-chooser/pins_port.h>
// jscpd:ignore-end

namespace solibre::files {

bool Pins::IsPlace(const std::string &path) const {
  // The place folders are places 1 to 6; place 0 is the home folder itself.
  for (std::size_t place = 1; place < fileoperations::kPlaces; ++place) {
    if (fileoperations::PlacePath(places_, place) == path) {
      return true;
    }
  }
  return false;
}

Pins::Pins(filechooser::PinStore &store, fileoperations::Places places)
    : store_(&store), places_(std::move(places)) {}

const std::vector<std::string> &Pins::List() const { return store_->Pinned(); }

bool Pins::CanAdd(const std::string &path) const {
  return List().size() < kMostPins && fileoperations::Printable(path) == path &&
         fileoperations::IsPlain(path) && path != places_.home &&
         !fileoperations::ShowsTrash(places_, path) && !CanRemove(path) &&
         !IsPlace(path);
}

std::expected<void, PinTooLong> Pins::Add(const std::string &path) {
  if (!CanAdd(path)) {
    return {};
  }
  const auto answer = store_->Pin(path);
  // Only a path the service doesn't take as a pin path is told, and the one
  // `CanAdd` leaves is over 1,024 bytes (R19); a full list `CanAdd` met.
  if (answer.has_value() ||
      answer.error() != filechooser::PinRefusal::kInvalidPath) {
    return {};
  }
  return std::unexpected(PinTooLong{
      .name = fileoperations::DisplayName(fileoperations::BaseName(path))});
}

bool Pins::CanRemove(const std::string &path) const {
  return std::ranges::find(List(), path) != List().end();
}

bool Pins::Remove(const std::string &path) {
  return CanRemove(path) && store_->Unpin(path).value_or(false);
}

bool Pins::Follow(const std::string &from, const std::string &to) {
  return AnyAtOrBelow(from) && store_->Follow(from, to).value_or(false);
}

bool Pins::RemoveBelow(const std::string &path) {
  return AnyAtOrBelow(path) && store_->Drop(path).value_or(false);
}

void Pins::OnChanged(std::function<void()> listener) {
  store_->OnChanged(std::move(listener));
}

bool Pins::AnyAtOrBelow(const std::string &folder) const {
  return std::ranges::any_of(List(), [&folder](const std::string &pin) {
    return fileoperations::AtOrBelow(pin, folder);
  });
}

}  // namespace solibre::files
