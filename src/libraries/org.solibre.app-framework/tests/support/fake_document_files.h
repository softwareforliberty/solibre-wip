// Documents' files over a map, for the render tests of every app that edits
// documents.
#ifndef TESTS_ORG_SOLIBRE_APP_FRAMEWORK_SUPPORT_FAKE_DOCUMENT_FILES_H_
#define TESTS_ORG_SOLIBRE_APP_FRAMEWORK_SUPPORT_FAKE_DOCUMENT_FILES_H_

#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <expected>
#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <solibre/app-framework/document_files.h>

// The fake keeps what the tests read and set.
// NOLINTBEGIN(cppcoreguidelines-no-malloc,cppcoreguidelines-owning-memory,bugprone-not-null-terminated-result,misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
namespace solibre::appframework::testing {

// jscpd:ignore-start (the document layer's own rig has its own fake, which
// keeps failures and inodes the apps' tests have no use for)
/// Files in memory: a path reads as the bytes put there, and a save is kept.
class FakeFiles final : public DocumentFiles {
 public:
  [[nodiscard]] std::expected<FileBytes, ReadFailure> Read(
      const std::string &path) override {
    reads.push_back(path);
    const auto found = files_.find(path);
    if (found == files_.end()) {
      return std::unexpected(
          ReadFailure{.kind = ReadFailure::Kind::kError, .error = 2});
    }
    FileBytes bytes;
    // The block is `malloc`'d, as the real read's is.
    // NOLINTNEXTLINE(cppcoreguidelines-no-malloc,cppcoreguidelines-owning-memory)
    char *const block =
        static_cast<char *>(std::malloc(found->second.size() + 1));
    bytes.data.reset(block);
    std::memcpy(block, found->second.data(), found->second.size());
    bytes.size = found->second.size();
    bytes.file = FileId{.device = 1, .inode = std::hash<std::string>()(path)};
    return bytes;
  }

  [[nodiscard]] std::expected<FileId, int> Save(const std::string &path,
                                                const Chunks &chunks,
                                                bool replace) override {
    saves.push_back({.path = path, .replace = replace});
    std::string text;
    chunks([&text](std::string_view chunk) { text += chunk; });
    files_[path] = text;
    saved_texts[path] = text;
    return FileId{.device = 1, .inode = std::hash<std::string>()(path)};
  }

  [[nodiscard]] bool Exists(const std::string &folder,
                            const std::string &name) override {
    return files_.contains(folder + '/' + name);
  }

  void Put(const std::string &path, std::string bytes) {
    files_[path] = std::move(bytes);
  }

  struct SaveCall {
    std::string path;
    bool replace = false;
  };

  std::vector<std::string> reads;
  std::vector<SaveCall> saves;
  std::map<std::string, std::string> saved_texts;

 private:
  std::map<std::string, std::string> files_;
};
// jscpd:ignore-end

}  // namespace solibre::appframework::testing
// NOLINTEND(cppcoreguidelines-no-malloc,cppcoreguidelines-owning-memory,bugprone-not-null-terminated-result,misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)

#endif  // TESTS_ORG_SOLIBRE_APP_FRAMEWORK_SUPPORT_FAKE_DOCUMENT_FILES_H_
