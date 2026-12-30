// Covers: config-service R59
//
// The smallest app: it opens a config, edits it and dispatches. It is linked
// with libconfig.a, then libservicekit.a, and nothing else, which is R59's
// promise and the build's check of it. It is never run.
#include <cstdint>
#include <string>

#include "config.h"
#include "core/types.h"

namespace {

struct Settings {
  std::int64_t count = 1;
  std::string title = "app";
};

}  // namespace

int main() {
  const auto schema =
      solibre::config::Schema<Settings>::Builder(1)
          .Key("count", &Settings::count,
               solibre::config::Range<int>{.min = 0, .max = 100})
          .Key("title", &Settings::title, solibre::config::MaxLength{32})
          .Build();
  if (!schema.has_value()) {
    return 1;
  }
  auto config = solibre::config::Config<Settings>::Open(
      solibre::config::Options{.app = "org.solibre.link-check", .name = "app"},
      *schema);
  if (!config.has_value()) {
    return 2;
  }
  config->OnChange(
      [](const Settings &, const solibre::config::ChangedKeys &) {});
  config->Edit([](Settings &values) { values.count += 1; });
  config->Dispatch();
  return config->Synced() ? 0 : 3;
}
