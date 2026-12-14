// Covers: config-service R2
//
// Compile-fail (R2): a member of a type the table doesn't list.
// expect: ConfigMember
#include "config.h"

struct Settings {
  int number = 0;
};

auto schema = solibre::config::Schema<Settings>::Builder(1)
                  .Key("number", &Settings::number)
                  .Build();
