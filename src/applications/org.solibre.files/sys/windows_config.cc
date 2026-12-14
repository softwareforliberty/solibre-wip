#include "windows_config.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "browse/core/listing.h"
#include "browse/sys/config_driver.h"
#include "core/system_ports.h"

namespace solibre::files {

namespace {

namespace cfg = solibre::config;

// The name of a window's sort in the file.
enum class SortName : std::uint8_t { kName, kKind, kSize, kModified };

// The config `windows` of the spec's Files config: four lists, index for
// index, one entry for each remembered window.
struct WindowsConfig {
  std::vector<std::string> folders;
  std::vector<SortName> sorts;
  std::vector<bool> descending;
  std::vector<bool> hidden;
};

constexpr int kSchemaVersion = 1;
constexpr std::string_view kName = "windows";
// At most 8 windows, each folder's path of at most 1,024 bytes.
constexpr std::uint32_t kMostWindows = 8;
constexpr std::uint32_t kMostPathBytes = 1024;

// The constraints come with config.h, which only the driver's header names.
// NOLINTBEGIN(misc-include-cleaner)
cfg::Schema<WindowsConfig> WindowsSchema() {
  const cfg::OneOf<SortName> sort_names{{SortName::kName, "name"},
                                        {SortName::kKind, "kind"},
                                        {SortName::kSize, "size"},
                                        {SortName::kModified, "modified"}};
  auto schema =
      cfg::Schema<WindowsConfig>::Builder(kSchemaVersion)
          .Key("folders", &WindowsConfig::folders, cfg::MaxCount{kMostWindows},
               cfg::MaxLength{kMostPathBytes})
          .Key("sorts", &WindowsConfig::sorts, cfg::MaxCount{kMostWindows},
               sort_names)
          .Key("descending", &WindowsConfig::descending,
               cfg::MaxCount{kMostWindows})
          .Key("hidden", &WindowsConfig::hidden, cfg::MaxCount{kMostWindows})
          .Build();
  // The schema is fixed in this file, so it builds or the code is wrong.
  return *schema;
}
// NOLINTEND(misc-include-cleaner)

SortName SortNameOf(Column column) {
  switch (column) {
    case Column::kName:
      return SortName::kName;
    case Column::kKind:
      return SortName::kKind;
    case Column::kSize:
      return SortName::kSize;
    case Column::kModified:
      return SortName::kModified;
  }
  return SortName::kName;
}

Column ColumnOf(SortName name) {
  switch (name) {
    case SortName::kName:
      return Column::kName;
    case SortName::kKind:
      return Column::kKind;
    case SortName::kSize:
      return Column::kSize;
    case SortName::kModified:
      return Column::kModified;
  }
  return Column::kName;
}

}  // namespace

class ConfigWindows::Impl {
 public:
  explicit Impl(ConfigDriver<WindowsConfig> opened)
      : driver_(std::move(opened)) {}

  [[nodiscard]] ConfigDriver<WindowsConfig> &Driver() { return driver_; }

 private:
  ConfigDriver<WindowsConfig> driver_;
};

ConfigWindows::ConfigWindows(std::unique_ptr<Impl> impl)
    : impl_(std::move(impl)) {}

ConfigWindows::~ConfigWindows() = default;

ConfigWindows ConfigWindows::Open() {
  return ConfigWindows(std::make_unique<Impl>(
      ConfigDriver<WindowsConfig>::Open(kName, WindowsSchema())));
}

ConfigWindows ConfigWindows::OpenAt(const std::string &socket_path) {
  return ConfigWindows(
      std::make_unique<Impl>(ConfigDriver<WindowsConfig>::OpenAt(
          kName, WindowsSchema(), socket_path)));
}

double ConfigWindows::NowMs() { return ConfigDriver<WindowsConfig>::NowMs(); }

std::vector<WindowRecord> ConfigWindows::Load() {
  const WindowsConfig &held = impl_->Driver().Values();
  const std::size_t count =
      std::min({held.folders.size(), held.sorts.size(), held.descending.size(),
                held.hidden.size()});
  std::vector<WindowRecord> records;
  for (std::size_t at = 0; at < count; ++at) {
    records.push_back({.folder = held.folders.at(at),
                       .column = ColumnOf(held.sorts.at(at)),
                       .descending = held.descending.at(at),
                       .hidden = held.hidden.at(at)});
  }
  return records;
}

void ConfigWindows::Store(std::vector<WindowRecord> records) {
  WindowsConfig stored;
  for (const WindowRecord &record : records) {
    stored.folders.push_back(record.folder);
    stored.sorts.push_back(SortNameOf(record.column));
    stored.descending.push_back(record.descending);
    stored.hidden.push_back(record.hidden);
  }
  impl_->Driver().Set(std::move(stored));
}

void ConfigWindows::Dispatch() { impl_->Driver().Dispatch(); }

bool ConfigWindows::Synced() const { return impl_->Driver().Synced(); }

void ConfigWindows::AwaitFirst(double deadline_ms) {
  impl_->Driver().AwaitFirst(deadline_ms);
}

void ConfigWindows::Flush(double deadline_ms) {
  impl_->Driver().Flush(deadline_ms);
}

}  // namespace solibre::files
