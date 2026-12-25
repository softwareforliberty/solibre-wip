#include <solibre/app-framework/document_files.h>

#include <cstddef>
#include <expected>
#include <memory>
#include <string>

#include "system_document_files.h"

namespace solibre::appframework {

SystemDocumentFiles::SystemDocumentFiles(std::size_t most_bytes)
    : files_(std::make_unique<detail::SysDocumentFiles>(most_bytes)) {}

SystemDocumentFiles::~SystemDocumentFiles() = default;

std::expected<FileBytes, ReadFailure> SystemDocumentFiles::Read(
    const std::string &path) {
  return files_->Read(path);
}

std::expected<FileId, int> SystemDocumentFiles::Save(const std::string &path,
                                                     const Chunks &chunks,
                                                     bool replace) {
  return files_->Save(path, chunks, replace);
}

bool SystemDocumentFiles::Exists(const std::string &folder,
                                 const std::string &name) {
  return files_->Exists(folder, name);
}

}  // namespace solibre::appframework
