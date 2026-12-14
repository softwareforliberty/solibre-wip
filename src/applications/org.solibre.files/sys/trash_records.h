// The Trash's records on the file system (files-app R7, R9, Trash folder): one
// KDL v2 file for each entry, `records/<entry name>.kdl`, holding
// `trashed origin="<absolute path>" date="<RFC 3339 UTC>"`.
#ifndef SOLIBRE_FILES_SYS_TRASH_RECORDS_H_
#define SOLIBRE_FILES_SYS_TRASH_RECORDS_H_

#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <string>
#include <utility>

#include "core/system_ports.h"

namespace solibre::files {

/// The most bytes a record has.
inline constexpr std::size_t kMostRecordBytes = 4096;

class SysTrashRecords final : public TrashRecords {
 public:
  /// Records in the folder at `folder`, which holds nothing but them, and need
  /// not exist until the first is written.
  explicit SysTrashRecords(std::string folder) : folder_(std::move(folder)) {}

  /// The origin of the record of `name`: a regular file of at most 4 KiB, read
  /// with no link followed, of KDL v2 holding one `trashed` node whose
  /// `origin` property is a string. Nothing for any other file.
  [[nodiscard]] std::optional<std::string> Origin(
      const std::string &name) override;

  /// Writes the record with mode 0600 and `O_EXCL`, so that no record is
  /// replaced, `date` being `utc` as RFC 3339 in UTC; removes a record it
  /// can't write whole.
  [[nodiscard]] std::expected<void, int> Write(const std::string &name,
                                               const std::string &origin,
                                               std::int64_t utc) override;

  [[nodiscard]] std::expected<void, int> Remove(
      const std::string &name) override;

  /// Whether a file, of any kind, is at the record's path.
  [[nodiscard]] bool Exists(const std::string &name) override;

 private:
  std::string folder_;
};

}  // namespace solibre::files

#endif  // SOLIBRE_FILES_SYS_TRASH_RECORDS_H_
