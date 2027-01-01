#include <solibre/file-operations/path_text.h>

#include <algorithm>
#include <cstddef>
#include <string>
#include <string_view>

namespace solibre::fileoperations {

std::string Parent(std::string_view path) {
  const std::size_t slash = path.rfind('/');
  if (slash == std::string_view::npos) {
    return "";
  }
  // The root is a single slash, which is not written as a path.
  return std::string(slash == 0 ? path.substr(0, 1) : path.substr(0, slash));
}

std::string BaseName(std::string_view path) {
  return std::string(path.substr(path.rfind('/') + 1));
}

std::string Join(std::string_view folder, std::string_view name) {
  std::string path(folder);
  if (!path.ends_with('/')) {
    path += '/';
  }
  return path.append(name);
}

bool IsPlain(std::string_view path) {
  if (!path.starts_with('/')) {
    return false;
  }
  std::size_t start = 1;
  while (start <= path.size()) {
    const std::size_t end = std::min(path.find('/', start), path.size());
    const std::string_view segment = path.substr(start, end - start);
    if (segment.empty() || segment == "." || segment == "..") {
      return false;
    }
    start = end + 1;
  }
  return true;
}

// A character, not a string: a path literal is refused by the rules.
bool IsRoot(std::string_view path) {
  return path.size() == 1 && path.front() == '/';
}

bool IsRootOrPlain(std::string_view path) {
  return IsRoot(path) || IsPlain(path);
}

bool AtOrBelow(std::string_view path, std::string_view folder) {
  if (IsRoot(folder)) {
    return path.starts_with('/');
  }
  return path == folder ||
         (path.starts_with(folder) && path.at(folder.size()) == '/');
}

bool Below(std::string_view path, std::string_view folder) {
  return path != folder && AtOrBelow(path, folder);
}

}  // namespace solibre::fileoperations
