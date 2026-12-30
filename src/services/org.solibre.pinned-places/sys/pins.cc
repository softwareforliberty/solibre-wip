#include <solibre/paths.h>

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdio>
#include <expected>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/pin_list.h"
#include "core/pin_types.h"
#include "pinned_places.h"
#include "sys/engine.h"

namespace solibre::pinned_places {

namespace {

// Room for the socket's path.
constexpr std::size_t kPathBytes = 256;

// The service's own socket (R26), in its bundle's runtime folder.
std::string DefaultSocketPath() {
  std::array<char, kPathBytes> path{};
  // The format is the generated header's literal; snprintf is variadic.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  std::snprintf(path.data(), path.size(),  // Flawfinder: ignore
                SOLIBRE_PATH_VIRTUAL_RUNTIME_MACHINE_BUNDLE_SOCKET_FMT,
                SOLIBRE_PINNED_PLACES_BUNDLE);
  return path.data();
}

}  // namespace

struct Pins::Impl {
  std::unique_ptr<Engine> engine;
  std::vector<std::function<void(const List &)>> listeners;
};

Pins::Pins(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}

Pins::Pins(Pins &&) noexcept = default;
Pins &Pins::operator=(Pins &&) noexcept = default;
Pins::~Pins() = default;

Pins Pins::Open(std::string_view lead, const Options &options) {
  auto impl = std::make_unique<Impl>();
  impl->engine = Engine::Open(lead, options.socket_path.empty()
                                        ? DefaultSocketPath()
                                        : std::string(options.socket_path));
  return Pins(std::move(impl));
}

const std::vector<std::string> &Pins::Pinned() const {
  return impl_->engine->Pinned();
}

std::expected<bool, Refusal> Pins::Pin(std::string_view path) {
  return impl_->engine->Request(PinRequest{std::string(path)});
}

std::expected<bool, Refusal> Pins::Unpin(std::string_view path) {
  return impl_->engine->Request(UnpinRequest{std::string(path)});
}

std::expected<bool, Refusal> Pins::Follow(std::string_view from,
                                          std::string_view to) {
  return impl_->engine->Request(
      FollowRequest{.from = std::string(from), .to = std::string(to)});
}

std::expected<bool, Refusal> Pins::Drop(std::string_view path) {
  return impl_->engine->Request(DropRequest{std::string(path)});
}

void Pins::OnChange(
    std::function<void(const std::vector<std::string> &)> listener) {
  impl_->listeners.push_back(std::move(listener));
}

int Pins::EventFd() const { return impl_->engine->EventFd(); }

void Pins::Dispatch() {
  for (const List &list : impl_->engine->Dispatch()) {
    for (const auto &listener : impl_->listeners) {
      listener(list);
    }
  }
}

bool Pins::Synced() const { return impl_->engine->Synced(); }

void Pins::AwaitSynced(std::chrono::steady_clock::time_point deadline) {
  Dispatch();
  while (!Synced() && impl_->engine->Block(deadline)) {
    Dispatch();
  }
}

}  // namespace solibre::pinned_places
