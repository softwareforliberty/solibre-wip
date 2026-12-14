#include "pins_config.h"

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "config_driver.h"

namespace solibre::files {

namespace {

namespace cfg = solibre::config;

// The config `sidebar` of the spec's Files config: `pinned`, a list of paths.
struct SidebarConfig {
  std::vector<std::string> pinned;
};

constexpr int kSchemaVersion = 1;
constexpr std::string_view kName = "sidebar";
// At most 16 pinned folders, each path of at most 1,024 bytes (R19).
constexpr std::uint32_t kMostPinned = 16;
constexpr std::uint32_t kMostPathBytes = 1024;

// The constraints come with config.h, which only the driver's header names.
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
  explicit Impl(ConfigDriver<SidebarConfig> opened)
      : driver_(std::move(opened)) {}

  [[nodiscard]] ConfigDriver<SidebarConfig> &Driver() { return driver_; }

 private:
  ConfigDriver<SidebarConfig> driver_;
};

ConfigPins::ConfigPins(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}

ConfigPins::~ConfigPins() = default;

ConfigPins ConfigPins::Open() {
  return ConfigPins(std::make_unique<Impl>(
      ConfigDriver<SidebarConfig>::Open(kName, SidebarSchema())));
}

ConfigPins ConfigPins::OpenAt(const std::string &socket_path) {
  return ConfigPins(std::make_unique<Impl>(ConfigDriver<SidebarConfig>::OpenAt(
      kName, SidebarSchema(), socket_path)));
}

double ConfigPins::NowMs() { return ConfigDriver<SidebarConfig>::NowMs(); }

std::vector<std::string> ConfigPins::Pinned() {
  return impl_->Driver().Values().pinned;
}

void ConfigPins::Store(std::vector<std::string> paths) {
  impl_->Driver().Set(SidebarConfig{.pinned = std::move(paths)});
}

void ConfigPins::Dispatch() { impl_->Driver().Dispatch(); }

bool ConfigPins::Synced() const { return impl_->Driver().Synced(); }

void ConfigPins::AwaitFirst(double deadline_ms) {
  impl_->Driver().AwaitFirst(deadline_ms);
}

void ConfigPins::Flush(double deadline_ms) {
  impl_->Driver().Flush(deadline_ms);
}

}  // namespace solibre::files
