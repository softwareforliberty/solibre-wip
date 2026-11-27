#include <solibre/toolkit/application.h>

#include <chrono>
#include <cstdint>
#include <expected>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <utility>

#include <solibre/toolkit/error.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/window.h>

#include "core/events.h"
#include "core/platform.h"
#include "core/ports.h"
#include "core/toolkit_core.h"
#include "core/window_model.h"
#include "window_node.h"

namespace solibre::toolkit {

// The application's state, kept out of the interface. Hidden, as the rest of
// the library's internals are, even though its class is exported. Its members
// are the application's own, which no other code reaches.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct __attribute__((visibility("hidden"))) Application::Impl final
    : detail::AppEvents {
  Impl() = default;
  Impl(const Impl &) = delete;
  Impl &operator=(const Impl &) = delete;
  Impl(Impl &&) = delete;
  Impl &operator=(Impl &&) = delete;
  ~Impl() override = default;

  void DestroyWindow(std::uint32_t window) override { windows.erase(window); }

  std::unique_ptr<detail::Platform> platform;
  std::unique_ptr<detail::ToolkitCore> core;
  // Last, so that the windows go first: they are registered with the core.
  std::map<std::uint32_t, std::unique_ptr<Window>> windows;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

Application::Application() : impl_(std::make_unique<Impl>()) {}

Application::~Application() = default;

std::expected<void, Error> Application::Attach(
    std::unique_ptr<detail::Platform> platform) {
  if (impl_->core) {
    return std::unexpected(Error::kAlreadyConnected);
  }
  impl_->platform = std::move(platform);
  impl_->core = std::make_unique<detail::ToolkitCore>(*impl_->platform, *impl_);
  return {};
}

std::expected<void, Error> Application::Connect() {
  if (impl_->core) {
    return std::unexpected(Error::kAlreadyConnected);
  }
  auto platform = detail::ConnectPlatform();
  if (!platform) {
    return std::unexpected(platform.error());
  }
  return Attach(*std::move(platform));
}

detail::PixelSealer *Application::Sealer() const {
  return impl_->platform ? &impl_->platform->Sealer() : nullptr;
}

int Application::Run() {
  constexpr int kNotConnectedStatus = 1;
  return impl_->core ? impl_->core->Run() : kNotConnectedStatus;
}

std::string Application::LastFailure() const {
  return impl_->core ? impl_->core->Failure() : std::string();
}

void Application::Quit(int code) {
  if (impl_->core) {
    impl_->core->Quit(code);
  }
}

void Application::Post(std::function<void()> function) {
  if (impl_->core) {
    impl_->core->Post(std::move(function));
  }
}

void Application::After(std::chrono::milliseconds delay,
                        std::function<void()> function) {
  if (impl_->core) {
    impl_->core->After(delay, std::move(function));
  }
}

std::expected<std::reference_wrapper<Window>, Error> Application::CreateWindow(
    std::string title, Size size, Size minimum, bool resizable) {
  if (!impl_->core) {
    return std::unexpected(Error::kNotConnected);
  }
  detail::WindowSpec spec{std::move(title), size, minimum, resizable};
  if (const auto fits =
          detail::WindowModel::CheckWindow(spec, impl_->core->WindowCount());
      !fits) {
    return std::unexpected(fits.error());
  }
  const std::uint32_t id = impl_->core->NextWindowId();
  // The constructor is private to this class, so make_unique cannot call it.
  std::unique_ptr<Window> window(new Window(
      std::make_unique<detail::WindowNode>(*impl_->core, id, std::move(spec))));
  Window &made = *window;
  impl_->windows.emplace(id, std::move(window));
  return std::ref(made);
}

}  // namespace solibre::toolkit
