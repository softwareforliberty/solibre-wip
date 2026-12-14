// The pieces of an absolute path that Files' cores name (files-app R3, R7,
// R19, R20): the folder an entry is in, its own name, and a path made of the
// two. Pure; nothing reads the file system.
#ifndef SOLIBRE_FILES_CORE_PATH_TEXT_H_
#define SOLIBRE_FILES_CORE_PATH_TEXT_H_

#include <string>
#include <string_view>

namespace solibre::files {

/// The folder `path` is in: all but its last segment, `/` for a path at the
/// root, empty for a path with no `/`.
[[nodiscard]] std::string Parent(std::string_view path);

/// The last segment of `path`, empty for `/`.
[[nodiscard]] std::string BaseName(std::string_view path);

/// The path of the entry `name` in `folder`.
[[nodiscard]] std::string Join(std::string_view folder, std::string_view name);

/// Whether `path` is `folder` or below it, whole segments only.
[[nodiscard]] bool AtOrBelow(std::string_view path, std::string_view folder);

/// Whether `path` is absolute and each of its segments, at least one, is
/// neither empty, `.` nor `..`: no trailing `/` and no `//`.
[[nodiscard]] bool IsPlain(std::string_view path);

}  // namespace solibre::files

#endif  // SOLIBRE_FILES_CORE_PATH_TEXT_H_
