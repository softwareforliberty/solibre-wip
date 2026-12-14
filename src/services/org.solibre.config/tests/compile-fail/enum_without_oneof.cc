// Covers: config-service R2
//
// Compile-fail (R2): an enum member without OneOf.
// expect: EnumHasOneOf
#include "config.h"

struct Settings {
  enum class Mode { kA } mode = Mode::kA;
};

auto schema = solibre::config::Schema<Settings>::Builder(1)
                  .Key("mode", &Settings::mode)
                  .Build();
