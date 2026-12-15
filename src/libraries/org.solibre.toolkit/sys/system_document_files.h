// The system's files of documents (text-editor R22, R24, R25): reading a
// document's bytes and writing its text back whole.
#ifndef SOLIBRE_TOOLKIT_SYS_SYSTEM_DOCUMENT_FILES_H_
#define SOLIBRE_TOOLKIT_SYS_SYSTEM_DOCUMENT_FILES_H_

#include <cstddef>
#include <expected>
#include <limits>
#include <string>

#include <solibre/toolkit/document_files.h>
#include <solibre/toolkit/types.h>

#include "system_file_calls.h"
// jscpd:ignore-start (a copy of Text Editor's code, until the shared-file-parts
// adoption run makes Text Editor use this one)

namespace solibre::toolkit::detail {

class SysDocumentFiles final : public DocumentFiles {
 public:
  /// Files that read at most `most_bytes` of a file: a larger one is
  /// `kNoMemory`, whatever memory is free. They make the system calls `calls`
  /// holds, which a test replaces to make one fail.
  explicit SysDocumentFiles(
      std::size_t most_bytes = std::numeric_limits<std::ptrdiff_t>::max(),
      FileCalls calls = FileCalls())
      : most_bytes_(most_bytes), calls_(calls) {}

  [[nodiscard]] std::expected<FileBytes, ReadFailure> Read(
      const std::string &path) override;
  [[nodiscard]] std::expected<FileId, int> Save(const std::string &path,
                                                const TextChunks &chunks,
                                                bool replace) override;
  [[nodiscard]] bool Exists(const std::string &folder,
                            const std::string &name) override;

 private:
  std::size_t most_bytes_;
  FileCalls calls_;
};

}  // namespace solibre::toolkit::detail

// jscpd:ignore-end
#endif  // SOLIBRE_TOOLKIT_SYS_SYSTEM_DOCUMENT_FILES_H_
