// Covers: config-service R2
//
// Compile-fail (R2): a Range on a string.
// expect: EveryConstraintFits
#include "config.h"

struct Settings {
  std::string text;
};

auto schema = solibre::config::Schema<Settings>::Builder(1)
                  .Key("text", &Settings::text, solibre::config::Range{0, 5})
                  .Build();
