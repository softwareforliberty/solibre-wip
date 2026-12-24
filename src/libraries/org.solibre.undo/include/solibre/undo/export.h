// The mark of the undo library's public symbols (app-framework R1): the
// library is built with hidden symbols, and only what carries this mark is
// exported.
#ifndef SOLIBRE_UNDO_EXPORT_H_
#define SOLIBRE_UNDO_EXPORT_H_

/// Marks a public class of the undo library as exported from the shared
/// library.
#define SOLIBRE_UNDO_EXPORT __attribute__((visibility("default")))

#endif  // SOLIBRE_UNDO_EXPORT_H_
