#include "pinned_places_store.h"

#include <chrono>
#include <expected>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <solibre/file-chooser/pins_port.h>
#include "pinned_places.h"

namespace solibre::files {

namespace pp = solibre::pinned_places;

namespace {

// The library's refusal as Files' own.
std::expected<bool, filechooser::PinRefusal> Mapped(
    const std::expected<bool, pp::Refusal> &answer) {
  if (answer.has_value()) {
    return *answer;
  }
  return std::unexpected(answer.error() == pp::Refusal::kFull
                             ? filechooser::PinRefusal::kFull
                             : filechooser::PinRefusal::kInvalidPath);
}

}  // namespace

class PinnedPlacesStore::Impl {
 public:
  Impl(std::string_view lead, const pp::Options &options)
      : pins_(pp::Pins::Open(lead, options)) {}

  [[nodiscard]] pp::Pins &Held() { return pins_; }
  [[nodiscard]] const pp::Pins &Held() const { return pins_; }

 private:
  pp::Pins pins_;
};

PinnedPlacesStore::PinnedPlacesStore(std::unique_ptr<Impl> impl)
    : impl_(std::move(impl)) {}

PinnedPlacesStore::~PinnedPlacesStore() = default;

PinnedPlacesStore PinnedPlacesStore::Open(std::string_view lead) {
  return PinnedPlacesStore(std::make_unique<Impl>(lead, pp::Options{}));
}

PinnedPlacesStore PinnedPlacesStore::OpenAt(std::string_view socket_path,
                                            std::string_view lead) {
  return PinnedPlacesStore(
      std::make_unique<Impl>(lead, pp::Options{.socket_path = socket_path}));
}

const std::vector<std::string> &PinnedPlacesStore::Pinned() const {
  return impl_->Held().Pinned();
}

std::expected<bool, filechooser::PinRefusal> PinnedPlacesStore::Pin(
    const std::string &path) {
  return Mapped(impl_->Held().Pin(path));
}

std::expected<bool, filechooser::PinRefusal> PinnedPlacesStore::Unpin(
    const std::string &path) {
  return Mapped(impl_->Held().Unpin(path));
}

std::expected<bool, filechooser::PinRefusal> PinnedPlacesStore::Follow(
    const std::string &from, const std::string &to) {
  return Mapped(impl_->Held().Follow(from, to));
}

std::expected<bool, filechooser::PinRefusal> PinnedPlacesStore::Drop(
    const std::string &path) {
  return Mapped(impl_->Held().Drop(path));
}

void PinnedPlacesStore::OnChanged(std::function<void()> listener) {
  impl_->Held().OnChange([listener = std::move(listener)](
                             const std::vector<std::string> &) { listener(); });
}

void PinnedPlacesStore::Dispatch() { impl_->Held().Dispatch(); }

bool PinnedPlacesStore::Synced() const { return impl_->Held().Synced(); }

int PinnedPlacesStore::EventFd() const { return impl_->Held().EventFd(); }

void PinnedPlacesStore::AwaitSynced(
    std::chrono::steady_clock::time_point deadline) {
  impl_->Held().AwaitSynced(deadline);
}

}  // namespace solibre::files
