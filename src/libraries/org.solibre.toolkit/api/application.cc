#include <solibre/toolkit/application.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <expected>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <solibre/toolkit/color_picker.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/image.h>
#include <solibre/toolkit/menu.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/window.h>

#include "core/desktop_events.h"
#include "core/desktop_port.h"
#include "core/events.h"
#include "core/icons.h"
#include "core/menu_model.h"
#include "core/platform.h"
#include "core/ports.h"
#include "core/toolkit_core.h"
#include "core/window_model.h"
#include "core_access.h"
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

  void OnEnvironment(const Environment &next) override {
    environment = next;
    // Each icon is shown again at the new scale, before the app hears of it.
    for (Image *image : images.Copy()) {
      if (images.Has(*image)) {
        image->Rescale(environment.scale);
      }
    }
    if (on_environment) {
      // A copy, as the handler may set another in its place.
      const auto handler = on_environment;
      handler(environment);
    }
  }

  [[nodiscard]] bool OnQuit() override {
    if (!on_quit) {
      return true;
    }
    const auto handler = on_quit;
    return handler();
  }

  void OnVariant(Variant next) override {
    variant = next;
    if (on_variant) {
      // A copy, as the handler may set another in its place.
      const auto handler = on_variant;
      handler(variant);
    }
  }

  void OnReopen() override {
    if (on_reopen) {
      const auto handler = on_reopen;
      handler();
    }
  }

  void OnSettings() override {
    if (on_settings) {
      const auto handler = on_settings;
      handler();
    }
  }

  [[nodiscard]] std::vector<detail::Outbound> FlushMenus() override {
    return menus.Flush();
  }

  [[nodiscard]] std::vector<detail::Outbound> ReplayMenus() override {
    return menus.Replay();
  }

  void Picked(std::uint32_t item) override { menus.Picked(item); }

  [[nodiscard]] bool OnOpen(const std::string &path) override {
    if (!on_open) {
      return false;
    }
    // A copy, as the handler may set another in its place.
    const auto handler = on_open;
    handler(path);
    return true;
  }

  std::unique_ptr<detail::Platform> platform;
  std::unique_ptr<detail::ToolkitCore> core;
  Environment environment;
  Variant variant = Variant::kLight;
  std::function<bool()> on_quit;
  std::function<void()> on_reopen;
  std::function<void()> on_settings;
  std::function<void(const Environment &)> on_environment;
  std::function<void(Variant)> on_variant;
  std::function<void(const std::string &)> on_open;
  detail::MenuModel menus;
  std::vector<std::unique_ptr<Menu>> menu_objects;
  detail::IconCache icons;
  // The images that show an icon, which each environment shows again.
  detail::ImageSet images;
  // What the picker and the wells share, which outlives the windows' wells.
  std::shared_ptr<detail::PickerLink> picker_link =
      std::make_shared<detail::PickerLink>();
  // Last, so that the windows go first: they are registered with the core.
  std::map<std::uint32_t, std::unique_ptr<Window>> windows;
  // After the windows, so that it goes before them: it keeps pointers into
  // its own window, which it does not touch as it goes.
  std::unique_ptr<ColorPicker> picker;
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
  return AttachAndAwait(*std::move(platform));
}

std::expected<void, Error> Application::AttachAndAwait(
    std::unique_ptr<detail::Platform> platform) {
  if (const auto attached = Attach(std::move(platform)); !attached) {
    return attached;
  }
  if (!impl_->core->AwaitEnvironment()) {
    return std::unexpected(Error::kNotConnected);
  }
  return {};
}

std::unique_ptr<ColorPicker> &detail::CoreAccess::PickerSlot(
    Application &application) {
  return application.impl_->picker;
}

std::shared_ptr<detail::PickerLink> detail::CoreAccess::Link(
    Application &application) {
  return application.impl_->picker_link;
}

detail::MenuModel &detail::CoreAccess::Menus(Application &application) {
  return application.impl_->menus;
}

void detail::CoreAccess::RemoveMenu(Application &application, Menu &menu) {
  auto &objects = application.impl_->menu_objects;
  const auto found = std::ranges::find_if(
      objects, [&menu](const auto &each) { return each.get() == &menu; });
  if (found == objects.end()) {
    return;
  }
  application.impl_->menus.RemoveMenu(menu.key_);
  objects.erase(found);
}

detail::PixelSealer *detail::CoreAccess::Sealer(
    const Application &application) {
  return application.impl_->platform ? &application.impl_->platform->Sealer()
                                     : nullptr;
}

detail::TextMemory *detail::CoreAccess::Memory(const Application &application) {
  return application.impl_->platform ? &application.impl_->platform->Text()
                                     : nullptr;
}

detail::IconFiles *detail::CoreAccess::Files(const Application &application) {
  return application.impl_->platform ? &application.impl_->platform->Icons()
                                     : nullptr;
}

detail::IconCache &detail::CoreAccess::Icons(Application &application) {
  return application.impl_->icons;
}

detail::ImageSet &detail::CoreAccess::Images(Application &application) {
  return application.impl_->images;
}

detail::DesktopEvents *detail::CoreAccess::Events(Application &application) {
  return application.impl_->core ? &application.impl_->core->Desktop()
                                 : nullptr;
}

detail::DesktopPort *detail::CoreAccess::Requests(Application &application) {
  return application.impl_->core ? &application.impl_->core->DesktopRequests()
                                 : nullptr;
}

bool detail::CoreAccess::IsDesktop(const Application &application) {
  return application.impl_->environment.desktop;
}

std::expected<std::reference_wrapper<Window>, Error>
detail::CoreAccess::MakeWindow(Application &application, WindowSpec spec) {
  return application.MakeWindow(std::move(spec));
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

void Application::OnQuit(std::function<bool()> handler) {
  impl_->on_quit = std::move(handler);
}

void Application::OnReopen(std::function<void()> handler) {
  impl_->on_reopen = std::move(handler);
}

void Application::OnSettings(std::function<void()> handler) {
  impl_->menus.SetSettings(static_cast<bool>(handler));
  impl_->on_settings = std::move(handler);
}

double Application::Scale() const { return impl_->environment.scale; }

Size Application::ScreenSize() const { return impl_->environment.screen; }

std::string Application::BundleFolder() const {
  return impl_->environment.bundle;
}

bool Application::StartedToOpen() const { return impl_->environment.opening; }

void Application::OnEnvironment(
    std::function<void(const Environment &)> handler) {
  impl_->on_environment = std::move(handler);
}

Variant Application::CurrentVariant() const { return impl_->variant; }

void Application::OnVariant(std::function<void(Variant)> handler) {
  impl_->on_variant = std::move(handler);
}

std::expected<void, Error> Application::SetVariant(Variant variant) {
  if (!impl_->core) {
    return std::unexpected(Error::kNotConnected);
  }
  if (!impl_->environment.theme) {
    return std::unexpected(Error::kNotPermitted);
  }
  const auto asked = impl_->core->DesktopRequests().SetVariant(variant);
  if (asked) {
    // The display never sends a `variant` back to the app that asked.
    impl_->variant = variant;
  }
  return asked;
}

void Application::OnOpen(std::function<void(const std::string &)> handler) {
  impl_->on_open = std::move(handler);
  if (!impl_->core) {
    return;
  }
  for (const std::string &path : impl_->core->TakeOpens()) {
    if (!impl_->OnOpen(path)) {
      return;
    }
  }
}

std::expected<void, Error> Application::OpenDocument(const std::string &path) {
  if (!impl_->core) {
    return std::unexpected(Error::kNotConnected);
  }
  return impl_->core->DesktopRequests().OpenDocument(path);
}

std::expected<std::reference_wrapper<Menu>, Error> Application::AddMenu(
    std::string title) {
  const auto key = impl_->menus.AddMenu(std::move(title));
  if (!key) {
    return std::unexpected(key.error());
  }
  // The constructor is private to this class, so make_unique cannot call it.
  impl_->menu_objects.push_back(std::unique_ptr<Menu>(new Menu(*this, *key)));
  return std::ref(*impl_->menu_objects.back());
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
  return MakeWindow(
      detail::WindowSpec{std::move(title), size, minimum, resizable});
}

std::expected<std::reference_wrapper<Window>, Error> Application::MakeWindow(
    detail::WindowSpec spec) {
  if (!impl_->core) {
    return std::unexpected(Error::kNotConnected);
  }
  if (const auto fits = detail::WindowModel::CheckWindow(
          spec, impl_->core->WindowCount(),
          impl_->core->WindowCountOf(spec.kind),
          impl_->core->WindowPixels(Scale()), Scale());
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
