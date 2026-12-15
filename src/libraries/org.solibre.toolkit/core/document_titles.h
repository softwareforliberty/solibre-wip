// What names a document window (text-editor R20): its file's display name as
// Files shows it, or `Untitled` and a number, and ` — Edited` while it is
// edited. Pure.
#ifndef SOLIBRE_TOOLKIT_CORE_DOCUMENT_TITLES_H_
#define SOLIBRE_TOOLKIT_CORE_DOCUMENT_TITLES_H_

#include <span>
#include <string>
#include <string_view>
// jscpd:ignore-start (a copy of Text Editor's code, until the shared-file-parts
// adoption run makes Text Editor use this one)

namespace solibre::toolkit::detail {

/// The name of a document: the display name of the last segment of `path`
/// when it has a file, else `Untitled`, followed by `untitled` from 2 up.
[[nodiscard]] std::string NameOf(std::string_view path, int untitled);

/// The title of a document's window: `NameOf`, and ` — Edited` when it is
/// edited.
[[nodiscard]] std::string TitleOf(std::string_view path, int untitled,
                                  bool edited);

/// The lowest untitled number from 1 up that none of `taken`, the numbers of
/// the open untitled windows, is. Numbers below 1 and repeats are ignored.
[[nodiscard]] int LowestFreeUntitled(std::span<const int> taken);

}  // namespace solibre::toolkit::detail

// jscpd:ignore-end
#endif  // SOLIBRE_TOOLKIT_CORE_DOCUMENT_TITLES_H_
