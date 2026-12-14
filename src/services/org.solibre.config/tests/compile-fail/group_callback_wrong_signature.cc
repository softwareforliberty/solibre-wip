// Covers: config-service R2
//
// Compile-fail (R2): a group callback of the wrong signature.
// expect: GroupCallback
#include "config.h"

struct Settings {
  struct Inner {
    bool on = false;
  } inner;
};

auto schema = solibre::config::Schema<Settings>::Builder(1)
                  .Group("inner", &Settings::inner, [](int) {})
                  .Build();
