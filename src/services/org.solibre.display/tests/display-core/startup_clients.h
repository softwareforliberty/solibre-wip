// The test clients of a startup file, which the core's tests name.
#ifndef TESTS_ORG_SOLIBRE_DISPLAY_DISPLAY_CORE_STARTUP_CLIENTS_H_
#define TESTS_ORG_SOLIBRE_DISPLAY_DISPLAY_CORE_STARTUP_CLIENTS_H_

#include <string>
#include <utility>
#include <vector>

#include "core/startup.h"

namespace solibre::display::testing {

/// The startup entry of a test client of `title`.
[[nodiscard]] inline StartupEntry Client(std::string title) {
  return StartupEntry{.kind = StartupEntry::Kind::kTestClient,
                      .text = std::move(title)};
}

/// The test clients of these titles, as a startup file names them.
[[nodiscard]] inline std::vector<StartupEntry> Clients(
    std::vector<std::string> titles) {
  std::vector<StartupEntry> entries;
  entries.reserve(titles.size());
  for (std::string &title : titles) {
    entries.push_back(Client(std::move(title)));
  }
  return entries;
}

}  // namespace solibre::display::testing

#endif  // TESTS_ORG_SOLIBRE_DISPLAY_DISPLAY_CORE_STARTUP_CLIENTS_H_
