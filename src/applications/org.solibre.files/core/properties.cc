#include "properties.h"
// jscpd:ignore-start (a file names the headers it uses, as the include check
// asks)
#include <solibre/file-operations/entry_texts.h>
#include <solibre/file-operations/path_text.h>
#include <solibre/file-operations/places.h>
#include <solibre/file-operations/ports.h>

#include <cstddef>
#include <expected>
#include <optional>
#include <string>

#include "texts.h"
// jscpd:ignore-end

namespace solibre::files {

namespace {

// A folder's count as the folder list gives it (R27): hidden entries only when
// the window shows them, which leaves out the home folder's `library` too.
std::string CountOf(const fileoperations::Places &places,
                    fileoperations::FileSystem &files,
                    fileoperations::FolderSource &folders,
                    const std::string &path, bool hidden) {
  std::expected<std::size_t, int> count =
      folders.Count(path, hidden, fileoperations::kMostEntries);
  if (count && !hidden && path == places.home &&
      *count <= fileoperations::kMostEntries && *count > 0 &&
      files.Exists(
          fileoperations::Join(path, fileoperations::kHiddenHomeFolder))) {
    --*count;
  }
  return fileoperations::CountText(count);
}

}  // namespace

std::optional<PropertiesView> PropertiesOf(
    const fileoperations::Places &places, fileoperations::FileSystem &files,
    fileoperations::FolderSource &folders, const std::string &path, bool hidden,
    const std::optional<std::string> &row_kind_text) {
  const auto described = files.Describe(path);
  if (!described) {
    return std::nullopt;
  }
  const bool is_folder = described->entry.kind == fileoperations::Kind::kFolder;
  std::string kind_text = is_folder ? "Folder" : "Document";
  if (row_kind_text) {
    kind_text = *row_kind_text;
  }
  return PropertiesView{
      .title = PropertiesTitle(path),
      .rows = PropertiesRows(path, described->entry, kind_text,
                             is_folder
                                 ? CountOf(places, files, folders, path, hidden)
                                 : std::string())};
}

}  // namespace solibre::files
