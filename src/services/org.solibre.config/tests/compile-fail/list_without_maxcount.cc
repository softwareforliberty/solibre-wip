// Covers: config-service R2
//
// Compile-fail (R2): a list member without MaxCount.
// expect: ListHasMaxCount
#include "config.h"

struct Settings {
  std::vector<std::string> tags;
};

auto schema = solibre::config::Schema<Settings>::Builder(1)
                  .Key("tags", &Settings::tags)
                  .Build();
