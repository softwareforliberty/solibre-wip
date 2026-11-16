// The probe's two versions of its settings and their schemas (R60).
#ifndef SOLIBRE_CONFIG_PROBE_SYS_SCHEMAS_H_
#define SOLIBRE_CONFIG_PROBE_SYS_SCHEMAS_H_

#include <cstdint>
#include <expected>
#include <string>
#include <vector>

#include "config.h"
#include "core/types.h"

// The colour is the spec's own (R60).
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace solibre::config::probe {

enum class Tool { kBrush, kPen };

/// Version 1 of the probe's settings.
struct SettingsV1 {
  struct View {
    double zoom = 1.0;
    Colour tint{0xFF0000};
  };
  std::int64_t count = 1;
  std::string title = "probe";
  Tool tool = Tool::kBrush;
  View view;
  std::vector<std::string> tags{"a"};
  bool enabled = true;
};

/// Version 2: `tool` moved into `view`, and `grid` added.
struct SettingsV2 {
  struct View {
    double zoom = 1.0;
    Colour tint{0xFF0000};
    Tool tool = Tool::kBrush;
    bool grid = false;
  };
  std::int64_t count = 1;
  std::string title = "probe";
  View view;
  std::vector<std::string> tags{"a"};
  bool enabled = true;
};

std::expected<Schema<SettingsV1>, Error> SchemaV1();
std::expected<Schema<SettingsV2>, Error> SchemaV2();

}  // namespace solibre::config::probe
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

#endif  // SOLIBRE_CONFIG_PROBE_SYS_SCHEMAS_H_
