#include "probe/sys/schemas.h"

#include <cstdint>
#include <expected>

#include "config.h"
#include "core/types.h"

// The limits are the spec's own (R60).
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace solibre::config::probe {

namespace {

const auto kTools = OneOf<Tool>{{Tool::kBrush, "brush"}, {Tool::kPen, "pen"}};

}  // namespace

std::expected<Schema<SettingsV1>, Error> SchemaV1() {
  return Schema<SettingsV1>::Builder(1)
      .Key(
          "count", &SettingsV1::count,
          Range<std::int64_t>{.min = std::int64_t{0}, .max = std::int64_t{100}})
      .Key("title", &SettingsV1::title, MaxLength{32})
      .Key("tool", &SettingsV1::tool, kTools)
      .Group("view", &SettingsV1::view,
             [](auto &view) {
               view.Key("zoom", &SettingsV1::View::zoom,
                        Range<double>{.min = 0.5, .max = 8.0});
               view.Key("tint", &SettingsV1::View::tint);
             })
      .Key("tags", &SettingsV1::tags, MaxCount{4})
      .Key("enabled", &SettingsV1::enabled)
      .Build();
}

std::expected<Schema<SettingsV2>, Error> SchemaV2() {
  return Schema<SettingsV2>::Builder(2)
      .Key(
          "count", &SettingsV2::count,
          Range<std::int64_t>{.min = std::int64_t{0}, .max = std::int64_t{100}})
      .Key("title", &SettingsV2::title, MaxLength{32})
      .Group("view", &SettingsV2::view,
             [](auto &view) {
               view.Key("zoom", &SettingsV2::View::zoom,
                        Range<double>{.min = 0.5, .max = 8.0});
               view.Key("tint", &SettingsV2::View::tint);
               view.Key("tool", &SettingsV2::View::tool, kTools);
               view.Key("grid", &SettingsV2::View::grid);
             })
      .Key("tags", &SettingsV2::tags, MaxCount{4})
      .Key("enabled", &SettingsV2::enabled)
      .MigrateFrom(1, {Rename("tool", "view/tool")})
      .Build();
}

}  // namespace solibre::config::probe
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
