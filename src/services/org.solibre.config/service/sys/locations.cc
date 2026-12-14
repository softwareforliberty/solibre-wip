#include "service/sys/locations.h"

#include <solibre/paths.h>

#include <cstddef>
#include <cstdio>
#include <functional>
#include <string>
#include <string_view>

#include "core/names.h"
#include "service/core/layout.h"

namespace solibre::config {

namespace {

// The text one `snprintf` call makes, sized by asking it first. The formats
// are the generated header's literals, which each call spells.
std::string Format(const std::function<int(char *, std::size_t)> &print) {
  const int length = print(nullptr, 0);
  if (length <= 0) {
    return {};
  }
  // snprintf writes a NUL after the text, which a string keeps for itself.
  std::string text(static_cast<std::size_t>(length) + 1, '\0');
  print(text.data(), text.size());
  text.resize(static_cast<std::size_t>(length));
  return text;
}

}  // namespace

bool IsEditionId(std::string_view text) { return IsConfigName(text); }

ScopeRoots SettingsRoots(std::string_view edition_id) {
  const std::string id(edition_id);
  ScopeRoots roots;
  roots.edition = Format([&id](char *out, std::size_t size) {
    // snprintf is variadic in its C declaration.
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
    return std::snprintf(out, size,  // Flawfinder: ignore
                         SOLIBRE_PATH_LIBRARY_SETTINGS_EDITIONS_EDITION_ID_FMT,
                         id.c_str());
  });
  roots.machine = SOLIBRE_PATH_LIBRARY_SETTINGS_MACHINE;
  return roots;
}

std::string SocketPath(std::string_view bundle) {
  const std::string name(bundle);
  return Format([&name](char *out, std::size_t size) {
    // snprintf is variadic in its C declaration.
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
    return std::snprintf(out, size,  // Flawfinder: ignore
                         SOLIBRE_PATH_VIRTUAL_RUNTIME_MACHINE_BUNDLE_SOCKET_FMT,
                         name.c_str());
  });
}

}  // namespace solibre::config
