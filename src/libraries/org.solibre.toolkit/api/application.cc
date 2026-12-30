#include <solibre/toolkit/application.h>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <solibre/toolkit/descriptor_watch.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/image.h>
#include <solibre/toolkit/menu.h>
#include <solibre/toolkit/owned_fd.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/window.h>
#include <solibre/undo/undo_stack.h>

#include "about_window.h"
#include "core/about_lines.h"
#include "core/desktop_events.h"
#include "core/desktop_port.h"
#include "core/events.h"
#include "core/field_texts.h"
#include "core/icons.h"
#include "core/menu_model.h"
#include "core/platform.h"
#include "core/pop_up_answers.h"
#include "core/ports.h"
#include "core/timers.h"
#include "core/toolkit_core.h"
#include "core/typing_steps.h"
#include "core/watches.h"
#include "core/window_model.h"
#include "core_access.h"
#include "undo_registry.h"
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

  void OnAbout() override {
    if (on_about) {
      // A copy, as the handler may set another in its place.
      const auto handler = on_about;
      handler();
    } else if (owner != nullptr) {
      // The window is the toolkit's own; a refusal leaves the item doing
      // nothing, as an app without a window would.
      [[maybe_unused]] const auto shown = owner->ShowAbout();
    }
  }

  [[nodiscard]] std::vector<detail::Outbound> FlushMenus() override {
    return menus.Flush();
  }

  [[nodiscard]] std::vector<detail::Outbound> ReplayMenus() override {
    return menus.Replay();
  }

  void Picked(std::uint32_t item) override { menus.Picked(item); }

  [[nodiscard]] detail::StackEvents *AppStack() override {
    return undo.AppStackEvents();
  }

  void EndTurn() override {
    undo.EndTurn([this] { return ActiveStackEvents(); });
  }

  // The stack Undo and Redo act on (R50).
  [[nodiscard]] detail::StackEvents *ActiveStackEvents() {
    return core ? core->Stacks().PickAs(AppStack()) : AppStack();
  }

  [[nodiscard]] bool OnOpen(const std::string &path) override {
    if (!on_open) {
      return false;
    }
    // A copy, as the handler may set another in its place.
    const auto handler = on_open;
    handler(path);
    return true;
  }

  [[nodiscard]] detail::StackEvents &OwnStackOf(
      const detail::FieldKey &field) override {
    return undo.OwnStackOf(*owner, field);
  }

  void OwnStackGone(const detail::FieldKey &field) override {
    undo.OwnStackGone(field);
  }

  std::unique_ptr<detail::Platform> platform;
  std::unique_ptr<detail::ToolkitCore> core;
  Environment environment;
  Variant variant = Variant::kLight;
  std::function<bool()> on_quit;
  std::function<void()> on_reopen;
  std::function<void()> on_settings;
  std::function<void()> on_about;
  AboutOptions about_options;
  // The About window, while it is open.
  std::optional<std::uint32_t> about_window;
  Application *owner = nullptr;
  std::function<void(const Environment &)> on_environment;
  std::function<void(Variant)> on_variant;
  std::function<void(const std::string &)> on_open;
  detail::MenuModel menus;
  std::vector<std::unique_ptr<Menu>> menu_objects;
  // What each menu keeps besides its items, by the menu.
  std::map<const Menu *, detail::MenuEntries> menu_entries;
  detail::IconCache icons;
  // The images that show an icon, which each environment shows again.
  detail::ImageSet images;
  // The undo stacks, which go before the windows' own.
  detail::UndoRegistry undo;
  // Last, so that the windows go first: they are registered with the core.
  std::map<std::uint32_t, std::unique_ptr<Window>> windows;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

Application::Application() : impl_(std::make_unique<Impl>()) {
  impl_->owner = this;
}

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

detail::MenuModel &detail::CoreAccess::Menus(Application &application) {
  return application.impl_->menus;
}

detail::MenuEntries &detail::CoreAccess::EntriesOf(Application &application,
                                                   const Menu &menu) {
  return application.impl_->menu_entries[&menu];
}

void detail::CoreAccess::RemoveMenu(Application &application, Menu &menu) {
  auto &objects = application.impl_->menu_objects;
  const auto found = std::ranges::find_if(
      objects, [&menu](const auto &each) { return each.get() == &menu; });
  if (found == objects.end()) {
    return;
  }
  application.impl_->undo.RemoveMenu(menu);
  application.impl_->menus.RemoveMenu(menu.key_);
  application.impl_->menu_entries.erase(&menu);
  objects.erase(found);
}

detail::UndoRegistry *detail::CoreAccess::Undo(Application &application) {
  return application.impl_ ? &application.impl_->undo : nullptr;
}

void detail::CoreAccess::StackGone(Application &application,
                                   const StackEvents &stack) {
  if (application.impl_ && application.impl_->core) {
    application.impl_->core->Stacks().Detach(&stack);
  }
}

detail::StackEvents *detail::CoreAccess::ActiveStack(Application &application) {
  return application.impl_->ActiveStackEvents();
}

detail::StackEvents *detail::CoreAccess::EventsOf(
    Application &application, const undo::UndoStack &stack) {
  return application.impl_->undo.EventsOf(stack);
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
  // None while the application is being destroyed, when its windows let go of
  // their stacks and a stack link may still ask.
  return application.impl_ && application.impl_->core
             ? &application.impl_->core->DesktopRequests()
             : nullptr;
}

std::optional<std::reference_wrapper<detail::FieldTexts>>
detail::CoreAccess::Texts(Application &application) {
  // None while the application is being destroyed, as for `Requests`.
  if (application.impl_ && application.impl_->core) {
    return std::ref(application.impl_->core->Texts());
  }
  return std::nullopt;
}

detail::PopUpAnswers *detail::CoreAccess::PopUps(Application &application) {
  return application.impl_->core ? &application.impl_->core->PopUps() : nullptr;
}

std::optional<std::uint32_t> detail::CoreAccess::NewWindowId(
    Application &application) {
  if (!application.impl_->core) {
    return std::nullopt;
  }
  return application.impl_->core->NextWindowId();
}

detail::TimePoint detail::CoreAccess::Now(Application &application) {
  return application.impl_->core ? application.impl_->core->Now()
                                 : detail::TimePoint{};
}

// `impl_` is null while the application is being destroyed, when a widget
// going can still cancel a timer.
std::optional<detail::TimerHandle> detail::CoreAccess::SetTimer(
    Application &application, std::chrono::milliseconds delay,
    std::function<void()> function) {
  if (!application.impl_ || !application.impl_->core) {
    return std::nullopt;
  }
  return application.impl_->core->After(delay, std::move(function));
}

void detail::CoreAccess::CancelTimer(Application &application,
                                     const TimerHandle &handle) {
  if (application.impl_ && application.impl_->core) {
    application.impl_->core->CancelTimer(handle);
  }
}

std::size_t detail::CoreAccess::TimersWaiting(Application &application) {
  return application.impl_ && application.impl_->core
             ? application.impl_->core->TimersWaiting()
             : 0;
}

bool detail::CoreAccess::IsDesktop(const Application &application) {
  return application.impl_->environment.desktop;
}

std::expected<std::reference_wrapper<Window>, Error>
detail::CoreAccess::MakeWindow(Application &application, WindowSpec spec) {
  return application.MakeWindow(std::move(spec));
}

bool detail::CoreAccess::OwnsShownNormalWindow(const Application &application,
                                               const Window &window) {
  return application.OwnsShownNormalWindow(window);
}

undo::UndoStack &Application::UndoStack() {
  return impl_->undo.AppStack(*this);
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
    // The app's windows go with it: one left would stay, unresponsive.
    impl_->core->CloseAll();
    impl_->core->Quit(code);
  }
}

void Application::OnQuit(std::function<bool()> handler) {
  impl_->on_quit = std::move(handler);
}

void Application::OnReopen(std::function<void()> handler) {
  impl_->on_reopen = std::move(handler);
}

std::expected<void, Error> Application::ShowAbout() {
  if (!impl_->core) {
    return std::unexpected(Error::kNotConnected);
  }
  if (const auto id = impl_->about_window) {
    const auto open = impl_->windows.find(*id);
    if (open != impl_->windows.end()) {
      // A window made in this turn is on its way to the screen already.
      return detail::CoreAccess::NodeOf(*open->second).Model().Created()
                 ? open->second->Raise()
                 : std::expected<void, Error>();
    }
  }
  const detail::AboutLines lines =
      detail::MakeAboutLines(impl_->environment.about, impl_->about_options);
  const Size size{.width = detail::kAboutWidth, .height = lines.height};
  auto made =
      CreateWindow(lines.title, size, {.resizable = false, .minimum = size});
  if (!made) {
    return std::unexpected(made.error());
  }
  impl_->about_window = detail::CoreAccess::WindowId(made->get());
  return detail::FillAboutWindow(*this, made->get(), lines);
}

std::expected<void, Error> Application::SetAboutOptions(AboutOptions options) {
  if (!detail::AboutOptionsAreValid(options)) {
    return std::unexpected(Error::kOutOfRange);
  }
  impl_->about_options = std::move(options);
  return {};
}

void Application::OnAbout(std::function<void()> handler) {
  impl_->on_about = std::move(handler);
}

void Application::OnSettings(std::function<void()> handler) {
  impl_->menus.SetSettings(static_cast<bool>(handler));
  impl_->on_settings = std::move(handler);
}

double Application::Scale() const { return impl_->environment.scale; }

Size Application::ScreenSize() const { return impl_->environment.screen; }

std::optional<std::string> Application::BundleFolder() const {
  return impl_->environment.bundle;
}

std::optional<std::string> Application::AppId() const {
  const std::string &id = impl_->environment.about.id;
  if (id.empty()) {
    return std::nullopt;
  }
  return id;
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

// `impl_` is null while the application is being destroyed (the unique pointer
// clears it before it deletes), when a window going can still post.
void Application::Post(std::function<void()> function) {
  if (impl_ && impl_->core) {
    impl_->core->Post(std::move(function));
  }
}

void Application::After(std::chrono::milliseconds delay,
                        std::function<void()> function) {
  if (impl_ && impl_->core) {
    impl_->core->After(delay, std::move(function));
  }
}

std::expected<DescriptorWatch, Error> Application::Watch(
    const OwnedFd &descriptor, std::function<void()> on_readable) {
  return Watch(descriptor.Get(), std::move(on_readable));
}

std::expected<DescriptorWatch, Error> Application::Watch(
    int descriptor, std::function<void()> on_readable) {
  if (!impl_ || !impl_->core) {
    return std::unexpected(Error::kNotConnected);
  }
  const std::shared_ptr<detail::Watches> &watches = impl_->core->Watched();
  const auto id = watches->Add(descriptor, std::move(on_readable));
  if (!id) {
    return std::unexpected(id.error());
  }
  return DescriptorWatch(watches, *id);
}

namespace {

// The spec of a window of `kind` made with `options`.
detail::WindowSpec SpecFor(std::string title, Size size,
                           const WindowOptions &options,
                           detail::WindowKind kind) {
  detail::WindowSpec spec{.title = std::move(title),
                          .size = size,
                          .minimum = options.minimum,
                          .resizable = options.resizable,
                          .kind = kind};
  spec.buttons = static_cast<std::uint8_t>((options.buttons.close ? 1 : 0) |
                                           (options.buttons.minimize ? 2 : 0) |
                                           (options.buttons.zoom ? 4 : 0));
  return spec;
}

}  // namespace

std::expected<std::reference_wrapper<Window>, Error> Application::CreateWindow(
    std::string title, Size size, WindowOptions options) {
  return MakeWindow(
      SpecFor(std::move(title), size, options, detail::WindowKind::kNormal));
}

std::expected<std::reference_wrapper<Window>, Error>
Application::CreatePanelWindow(
    std::optional<std::reference_wrapper<Window>> owner, std::string title,
    Size size, WindowOptions options) {
  if (detail::CoreAccess::IsDesktop(*this)) {
    return std::unexpected(Error::kOutOfRange);
  }
  if (owner && !OwnsShownNormalWindow(owner->get())) {
    return std::unexpected(Error::kOutOfRange);
  }
  auto made = MakeWindow(
      SpecFor(std::move(title), size, options, detail::WindowKind::kPanel));
  if (made && owner) {
    // The panel window closes with its owner, whichever way the owner closes.
    Window &panel = made->get();
    const auto life = std::make_shared<int>(0);
    detail::CoreAccess::NodeOf(panel).Hold(life);
    detail::CoreAccess::NodeOf(owner->get()).OnClosing(life, [&panel] {
      panel.Close();
    });
  }
  return made;
}

bool detail::CoreAccess::IsClosing(const Application &application,
                                   std::uint32_t window) {
  return application.impl_->core && application.impl_->core->IsClosing(window);
}

bool Application::OwnsShownNormalWindow(const Window &window) const {
  const auto found = impl_->windows.find(detail::CoreAccess::WindowId(window));
  return found != impl_->windows.end() && found->second.get() == &window &&
         detail::CoreAccess::KindOf(window) == detail::WindowKind::kNormal &&
         detail::CoreAccess::NodeOf(*found->second).Model().Created();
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
      *this,
      std::make_unique<detail::WindowNode>(*impl_->core, id, std::move(spec))));
  Window &made = *window;
  impl_->windows.emplace(id, std::move(window));
  return std::ref(made);
}

}  // namespace solibre::toolkit
