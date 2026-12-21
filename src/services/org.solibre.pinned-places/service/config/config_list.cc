#include "service/config/config_list.h"

#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "config.h"
#include "core/pin_list.h"
#include "core/pin_types.h"

namespace solibre::pinned_places::service {

namespace {

namespace cfg = solibre::config;

// The config `pinned` of the spec's Stored config: key `pinned`.
struct PinnedConfig {
  std::vector<std::string> pinned;
};

constexpr int kSchemaVersion = 1;
constexpr std::string_view kName = "pinned";
constexpr std::uint32_t kMostBytes = 1024;

// The constraints come with config.h through its own headers.
// NOLINTBEGIN(misc-include-cleaner)
cfg::Schema<PinnedConfig> PinnedSchema() {
  auto schema = cfg::Schema<PinnedConfig>::Builder(kSchemaVersion)
                    .Key("pinned", &PinnedConfig::pinned,
                         cfg::MaxCount{static_cast<std::uint32_t>(kMostPins)},
                         cfg::MaxLength{kMostBytes})
                    .Build();
  // The schema is fixed in this file, so it builds or the code is wrong.
  return *schema;
}
// NOLINTEND(misc-include-cleaner)

}  // namespace

class ConfigList::Impl {
 public:
  Impl(std::string_view lead, std::string_view socket_path)
      : config_(cfg::Config<PinnedConfig>::OpenOrInMemory(
            cfg::Options{.app = SOLIBRE_PINNED_PLACES_BUNDLE,
                         .name = kName,
                         .socket_path = socket_path},
            PinnedSchema(), lead)) {}

  [[nodiscard]] cfg::Config<PinnedConfig> &Held() { return config_; }

 private:
  cfg::Config<PinnedConfig> config_;
};

ConfigList::ConfigList(std::string_view lead, std::string_view socket_path)
    : impl_(std::make_unique<Impl>(lead, socket_path)) {}

ConfigList::~ConfigList() = default;

void ConfigList::Store(const List &list) {
  impl_->Held().Edit([&list](PinnedConfig &held) { held.pinned = list; });
}

const std::vector<std::string> &ConfigList::Values() const {
  return impl_->Held().Get().pinned;
}

void ConfigList::OnChange(
    std::function<void(const std::vector<std::string> &)> fn) {
  impl_->Held().OnChange(
      [fn = std::move(fn)](const PinnedConfig &held, const cfg::ChangedKeys &) {
        fn(held.pinned);
      });
}

int ConfigList::EventFd() const { return impl_->Held().EventFd(); }

void ConfigList::Dispatch() { impl_->Held().Dispatch(); }

bool ConfigList::Synced() const { return impl_->Held().Synced(); }

void ConfigList::AwaitSynced(std::chrono::steady_clock::time_point deadline) {
  impl_->Held().AwaitSynced(deadline);
}

}  // namespace solibre::pinned_places::service
