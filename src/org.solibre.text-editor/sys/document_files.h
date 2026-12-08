// Text Editor's files on the system (text-editor R22, R24, R25): reading a
// document's bytes and writing its text back whole.
#ifndef SOLIBRE_TEXT_EDITOR_SYS_DOCUMENT_FILES_H_
#define SOLIBRE_TEXT_EDITOR_SYS_DOCUMENT_FILES_H_

#include <cstddef>
#include <expected>
#include <limits>
#include <string>

#include "core/editor_ports.h"

namespace solibre::texteditor {

class SysDocumentFiles final : public DocumentFiles {
 public:
  /// Files that read at most `most_bytes` of a file: a larger one is
  /// `kNoMemory`, whatever memory is free.
  explicit SysDocumentFiles(
      std::size_t most_bytes = std::numeric_limits<std::ptrdiff_t>::max())
      : most_bytes_(most_bytes) {}

  [[nodiscard]] std::expected<FileBytes, ReadFailure> Read(
      const std::string &path) override;
  [[nodiscard]] std::expected<FileId, int> Save(const std::string &path,
                                                const TextChunks &chunks,
                                                bool replace) override;
  [[nodiscard]] bool Exists(const std::string &folder,
                            const std::string &name) override;

 private:
  std::size_t most_bytes_;
};

}  // namespace solibre::texteditor

#endif  // SOLIBRE_TEXT_EDITOR_SYS_DOCUMENT_FILES_H_
