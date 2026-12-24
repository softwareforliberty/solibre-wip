// The mark of the app framework's public symbols (app-framework R7): the
// library is built with hidden symbols, and only what carries this mark is
// exported.
#ifndef SOLIBRE_APP_FRAMEWORK_EXPORT_H_
#define SOLIBRE_APP_FRAMEWORK_EXPORT_H_

/// Marks a public class of the app framework as exported from the shared
/// library.
#define SOLIBRE_APP_FRAMEWORK_EXPORT __attribute__((visibility("default")))

#endif  // SOLIBRE_APP_FRAMEWORK_EXPORT_H_
