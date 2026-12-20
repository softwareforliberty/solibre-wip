#include "pins_config.h"

#include <chrono>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "config.h"
#include "core/files_ports.h"

namespace solibre::files {

namespace {

namespace cfg = solibre::config;

// The config `sidebar` of the spec's Files config: `pinned`, a list of paths.
struct SidebarConfig {
  std::vector<std::string> pinned;
};

constexpr int kSchemaVersion = 1;
constexpr std::string_view kName = "sidebar";
// The line a refused open says first, before the library's message.
constexpr std::string_view kCannotKeepLead =
    "files: cannot keep the sidebar config: ";
// At most 16 pinned folders, each path of at most 1,024 bytes (R19).
constexpr std::uint32_t kMostPinned = 16;
constexpr std::uint32_t kMostPathBytes = 1024;

// The constraints come with config.h through its own headers.
// NOLINTBEGIN(misc-include-cleaner)
cfg::Schema<SidebarConfig> SidebarSchema() {
  auto schema =
      cfg::Schema<SidebarConfig>::Builder(kSchemaVersion)
          .Key("pinned", &SidebarConfig::pinned, cfg::MaxCount{kMostPinned},
               cfg::MaxLength{kMostPathBytes})
          .Build();
  // The schema is fixed in this file, so it builds or the code is wrong.
  return *schema;
}
// NOLINTEND(misc-include-cleaner)

}  // namespace

class ConfigPins::Impl {
 public:
  explicit Impl(const cfg::Options &options)
      : config_(cfg::Config<SidebarConfig>::OpenOrInMemory(
            options, SidebarSchema(), kCannotKeepLead)) {}

  [[nodiscard]] cfg::Config<SidebarConfig> &Held() { return config_; }

 private:
  cfg::Config<SidebarConfig> config_;
};

ConfigPins::ConfigPins(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}

ConfigPins::~ConfigPins() = default;

ConfigPins ConfigPins::Open() {
  return ConfigPins(
      std::make_unique<Impl>(cfg::Options{.app = kFilesApp, .name = kName}));
}

ConfigPins ConfigPins::OpenAt(const std::string &socket_path) {
  return ConfigPins(std::make_unique<Impl>(cfg::Options{
      .app = kFilesApp, .name = kName, .socket_path = socket_path}));
}

std::vector<std::string> ConfigPins::Pinned() {
  return impl_->Held().Get().pinned;
}

void ConfigPins::Store(std::vector<std::string> paths) {
  impl_->Held().Edit(
      [&paths](SidebarConfig &held) { held.pinned = std::move(paths); });
}

void ConfigPins::Dispatch() { impl_->Held().Dispatch(); }

bool ConfigPins::Synced() const { return impl_->Held().Synced(); }

int ConfigPins::EventFd() const { return impl_->Held().EventFd(); }

void ConfigPins::AwaitSynced(std::chrono::steady_clock::time_point deadline) {
  impl_->Held().AwaitSynced(deadline);
}

}  // namespace solibre::files
