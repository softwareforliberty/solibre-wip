// What Text Editor's render tests share: documents' files over a map.
#ifndef TESTS_ORG_SOLIBRE_TEXT_EDITOR_RENDER_FAKES_H_
#define TESTS_ORG_SOLIBRE_TEXT_EDITOR_RENDER_FAKES_H_

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <expected>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "documents/core/document_ports.h"

// The fakes keep what the tests read and set.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
namespace solibre::texteditor::testing {

using documents::ByteChunks;
using documents::DocumentFiles;
using documents::FileBytes;
using documents::FileId;
using documents::ReadFailure;

/// Files in memory: a path reads as the bytes put there, or as the failure put
/// there, and a save is kept. Each path has an identity of its own unless two
/// are made one with `Link`.
class FakeFiles : public DocumentFiles {
 public:
  [[nodiscard]] std::expected<FileBytes, ReadFailure> Read(
      const std::string &path) override {
    reads.push_back(path);
    const auto failure = failures_.find(path);
    if (failure != failures_.end()) {
      return std::unexpected(failure->second);
    }
    const auto found = files_.find(path);
    if (found == files_.end()) {
      return std::unexpected(ReadFailure{ReadFailure::Kind::kError, 2});
    }
    FileBytes bytes;
    const std::size_t size = found->second.size() + 1;
    // The block is `malloc`'d, as the real read's is.
    // NOLINTNEXTLINE(cppcoreguidelines-no-malloc,cppcoreguidelines-owning-memory)
    char *const block = static_cast<char *>(std::malloc(size));
    bytes.data.reset(block);
    std::memcpy(bytes.data.get(), found->second.data(), found->second.size());
    bytes.size = found->second.size();
    bytes.file = IdOf(path);
    return bytes;
  }

  [[nodiscard]] std::expected<FileId, int> Save(const std::string &path,
                                                const ByteChunks &chunks,
                                                bool replace) override {
    saves.push_back({path, replace});
    if (save_error != 0) {
      return std::unexpected(save_error);
    }
    std::string text;
    chunks([&text](std::string_view chunk) { text += chunk; });
    files_[path] = text;
    saved_texts[path] = text;
    return IdOf(path);
  }

  [[nodiscard]] bool Exists(const std::string &folder,
                            const std::string &name) override {
    return files_.contains(folder + '/' + name);
  }

  void Put(const std::string &path, std::string bytes) {
    files_[path] = std::move(bytes);
  }
  void Fail(const std::string &path, ReadFailure failure) {
    failures_[path] = failure;
  }
  /// Makes `path` another name for the file at `target`.
  void Link(const std::string &path, const std::string &target) {
    ids_[path] = IdOf(target);
  }

  struct SaveCall {
    std::string path;
    bool replace = false;
  };

  std::vector<std::string> reads;
  std::vector<SaveCall> saves;
  std::map<std::string, std::string> saved_texts;
  int save_error = 0;

 private:
  FileId IdOf(const std::string &path) {
    const auto found = ids_.find(path);
    if (found != ids_.end()) {
      return found->second;
    }
    return ids_[path] = FileId{1, ids_.size() + 1};
  }

  std::map<std::string, std::string> files_;
  std::map<std::string, ReadFailure> failures_;
  std::map<std::string, FileId> ids_;
};

}  // namespace solibre::texteditor::testing
// NOLINTEND(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)

#endif  // TESTS_ORG_SOLIBRE_TEXT_EDITOR_RENDER_FAKES_H_
