// The mark of the toolkit's public symbols (toolkit-demo R3): the library is
// built with hidden symbols, and only what carries this mark is exported.
#ifndef SOLIBRE_TOOLKIT_EXPORT_H_
#define SOLIBRE_TOOLKIT_EXPORT_H_

/// Marks a public class of the toolkit as exported from the shared library.
#define SOLIBRE_TOOLKIT_EXPORT __attribute__((visibility("default")))

#endif  // SOLIBRE_TOOLKIT_EXPORT_H_
