#include "properties.h"

#include <cstddef>
#include <expected>
#include <optional>
#include <string>

#include "browse/core/files_ports.h"
#include "browse/core/listing.h"
#include "browse/core/places.h"
#include "path_text.h"
#include "system_ports.h"
#include "texts.h"

namespace solibre::files {

namespace {

constexpr const char *kLibrary = "library";

// A folder's count as the folder list gives it (R27): hidden entries only when
// the window shows them, which leaves out the home folder's `library` too.
std::string CountOf(const Places &places, FileSystem &files,
                    FolderSource &folders, const std::string &path,
                    bool hidden) {
  std::expected<std::size_t, int> count =
      folders.Count(path, hidden, kMostEntries);
  if (count && !hidden && path == places.home && *count <= kMostEntries &&
      *count > 0 && files.Exists(Join(path, kLibrary))) {
    --*count;
  }
  return CountText(count);
}

}  // namespace

std::optional<PropertiesView> PropertiesOf(
    const Places &places, FileSystem &files, FolderSource &folders,
    const std::string &path, bool hidden,
    const std::optional<std::string> &row_kind_text) {
  const auto described = files.Describe(path);
  if (!described) {
    return std::nullopt;
  }
  const bool is_folder = described->entry.kind == Kind::kFolder;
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
