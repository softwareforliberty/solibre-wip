// The pieces of an absolute path that the cores name (files-app R3, R7, R19,
// R20; file-libraries R15): the folder an entry is in, its own name, a path
// made of the two, whether a path is plain and whether one is at or below
// another. Pure; nothing reads the file system.
#ifndef SOLIBRE_FILE_OPERATIONS_PATH_TEXT_H_
#define SOLIBRE_FILE_OPERATIONS_PATH_TEXT_H_

#include <string>
#include <string_view>

namespace solibre::fileoperations {

/// The folder `path` is in: all but its last segment, `/` for a path at the
/// root, empty for a path with no `/`.
[[nodiscard]] std::string Parent(std::string_view path);

/// The last segment of `path`, empty for `/`.
[[nodiscard]] std::string BaseName(std::string_view path);

/// The path of the entry `name` in `folder`.
[[nodiscard]] std::string Join(std::string_view folder, std::string_view name);

/// Whether `path` is absolute and each of its segments, at least one, is
/// neither empty, `.` nor `..`: no trailing `/` and no `//`.
[[nodiscard]] bool IsPlain(std::string_view path);

/// Whether `path` is `/`, the root.
[[nodiscard]] bool IsRoot(std::string_view path);

/// Whether `path` is `/` or `IsPlain`: the paths Files may show, the root
/// included (files-whole-filesystem R6).
[[nodiscard]] bool IsRootOrPlain(std::string_view path);

/// Whether `path` is `folder` or below it, whole segments only.
[[nodiscard]] bool AtOrBelow(std::string_view path, std::string_view folder);

/// Whether `path` is below `folder`, and not `folder` itself, whole segments
/// only.
[[nodiscard]] bool Below(std::string_view path, std::string_view folder);

}  // namespace solibre::fileoperations

#endif  // SOLIBRE_FILE_OPERATIONS_PATH_TEXT_H_
