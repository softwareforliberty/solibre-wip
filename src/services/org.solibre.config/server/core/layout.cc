#include "layout.h"

#include <algorithm>
#include <optional>
#include <string>
#include <string_view>

#include "core/names.h"
#include "core/types.h"
#include "ports.h"

namespace solibre::config {

namespace {

constexpr std::string_view kFileSuffix = ".kdl";
constexpr std::string_view kStagingFileSuffix = ".kdl.new";
constexpr std::string_view kStagingFolderSuffix = ".Copy";
constexpr int kMaxVersion = 65535;
constexpr int kBase = 10;
// A character, which the gate's rule on hierarchy paths lets through.
constexpr char kSeparator = '/';

}  // namespace

const std::string &Layout::Root(Scope scope) const {
  return scope == Scope::kEdition ? roots_.edition : roots_.machine;
}

std::string Layout::AppPath(const Address &address) const {
  return Root(address.scope) + kSeparator + address.app;
}

std::string Layout::VersionPath(const Address &address) const {
  return AppPath(address) + kSeparator + VersionFolder(address.version);
}

std::string Layout::FilePath(const Address &address) const {
  return VersionPath(address) + kSeparator + FileName(address.name);
}

std::string Layout::VersionFolder(int version) {
  return std::to_string(version);
}

std::string Layout::FileName(std::string_view name) {
  return std::string(name) + std::string(kFileSuffix);
}

std::string Layout::StagingFile(std::string_view name) {
  return std::string(name) + std::string(kStagingFileSuffix);
}

std::string Layout::StagingFolder(std::string_view name) {
  return std::string(name) + std::string(kStagingFolderSuffix);
}

std::optional<int> VersionOfFolder(std::string_view name) {
  const bool plain =
      !name.empty() && name.front() != '0' &&
      std::ranges::all_of(name, [](char c) { return c >= '0' && c <= '9'; });
  if (!plain || name.size() > std::to_string(kMaxVersion).size()) {
    return std::nullopt;
  }
  int version = 0;
  for (const char c : name) {
    version = version * kBase + (c - '0');
  }
  return version <= kMaxVersion ? std::optional<int>(version) : std::nullopt;
}

std::optional<std::string> ConfigNameOfFile(std::string_view name) {
  if (!name.ends_with(kFileSuffix)) {
    return std::nullopt;
  }
  name.remove_suffix(kFileSuffix.size());
  if (!IsConfigName(name)) {
    return std::nullopt;
  }
  return std::string(name);
}

}  // namespace solibre::config
