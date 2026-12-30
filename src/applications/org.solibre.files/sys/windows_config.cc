#include "windows_config.h"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <solibre/file-chooser/listing.h>
#include "config.h"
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
// The line a refused open says first, before the library's message.
constexpr std::string_view kCannotKeepLead =
    "files: cannot keep the windows config: ";
// At most 8 windows, each folder's path of at most 1,024 bytes.
constexpr std::uint32_t kMostWindows = 8;
constexpr std::uint32_t kMostPathBytes = 1024;

// The constraints come with config.h through its own headers.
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

SortName SortNameOf(filechooser::Column column) {
  switch (column) {
    case filechooser::Column::kName:
      return SortName::kName;
    case filechooser::Column::kKind:
      return SortName::kKind;
    case filechooser::Column::kSize:
      return SortName::kSize;
    case filechooser::Column::kModified:
      return SortName::kModified;
  }
  return SortName::kName;
}

filechooser::Column ColumnOf(SortName name) {
  switch (name) {
    case SortName::kName:
      return filechooser::Column::kName;
    case SortName::kKind:
      return filechooser::Column::kKind;
    case SortName::kSize:
      return filechooser::Column::kSize;
    case SortName::kModified:
      return filechooser::Column::kModified;
  }
  return filechooser::Column::kName;
}

}  // namespace

class ConfigWindows::Impl {
 public:
  explicit Impl(const cfg::Options &options)
      : config_(cfg::Config<WindowsConfig>::OpenOrInMemory(
            options, WindowsSchema(), kCannotKeepLead)) {}

  [[nodiscard]] cfg::Config<WindowsConfig> &Held() { return config_; }

 private:
  cfg::Config<WindowsConfig> config_;
};

ConfigWindows::ConfigWindows(std::unique_ptr<Impl> impl)
    : impl_(std::move(impl)) {}

ConfigWindows::~ConfigWindows() = default;

ConfigWindows ConfigWindows::Open() {
  return ConfigWindows(std::make_unique<Impl>(
      cfg::Options{.app = "org.solibre.files", .name = kName}));
}

ConfigWindows ConfigWindows::OpenAt(const std::string &socket_path) {
  return ConfigWindows(std::make_unique<Impl>(cfg::Options{
      .app = "org.solibre.files", .name = kName, .socket_path = socket_path}));
}

std::vector<WindowRecord> ConfigWindows::Load() {
  const WindowsConfig &held = impl_->Held().Get();
  const std::size_t count =
      std::min({held.folders.size(), held.sorts.size(), held.descending.size(),
                held.hidden.size()});
  std::vector<WindowRecord> records;
  records.reserve(count);
  for (std::size_t at = 0; at < count; ++at) {
    records.push_back({.folder = held.folders.at(at),
                       .column = ColumnOf(held.sorts.at(at)),
                       .descending = held.descending.at(at),
                       .hidden = held.hidden.at(at)});
  }
  return records;
}

void ConfigWindows::Store(std::vector<WindowRecord> records) {
  impl_->Held().Edit([&records](WindowsConfig &held) {
    held = WindowsConfig{};
    for (const WindowRecord &record : records) {
      held.folders.push_back(record.folder);
      held.sorts.push_back(SortNameOf(record.column));
      held.descending.push_back(record.descending);
      held.hidden.push_back(record.hidden);
    }
  });
}

void ConfigWindows::Dispatch() { impl_->Held().Dispatch(); }

bool ConfigWindows::Synced() const { return impl_->Held().Synced(); }

int ConfigWindows::EventFd() const { return impl_->Held().EventFd(); }

void ConfigWindows::AwaitSynced(
    std::chrono::steady_clock::time_point deadline) {
  impl_->Held().AwaitSynced(deadline);
}

}  // namespace solibre::files
