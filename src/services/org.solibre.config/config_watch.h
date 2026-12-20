// The loop watch helper: watches Configs' descriptors on any event loop that
// offers a watch of a descriptor (config R20). It names neither `config.h` nor
// the toolkit, so the library stays below the toolkit (ADR 0026).
#ifndef SOLIBRE_CONFIG_CONFIG_WATCH_H_
#define SOLIBRE_CONFIG_CONFIG_WATCH_H_

/// The config library: the values an app declares, reads, edits and hears of.
namespace solibre::config {}  // namespace solibre::config

#endif  // SOLIBRE_CONFIG_CONFIG_WATCH_H_
