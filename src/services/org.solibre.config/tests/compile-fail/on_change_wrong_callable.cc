// Covers: config-service R2
//
// Compile-fail (R2): a listener of the wrong signature.
// expect: invocable
#include "config.h"

struct Settings {
  bool on = false;
};

void Use(solibre::config::Config<Settings> &config) {
  config.OnChange([](int) {});
}
