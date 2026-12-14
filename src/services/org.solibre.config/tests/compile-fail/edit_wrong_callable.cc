// Covers: config-service R2
//
// Compile-fail (R2): an Edit whose callable doesn't take the settings.
// expect: invocable
#include "config.h"

struct Settings {
  bool on = false;
};

void Use(solibre::config::Config<Settings> &config) {
  config.Edit([](int) {});
}
