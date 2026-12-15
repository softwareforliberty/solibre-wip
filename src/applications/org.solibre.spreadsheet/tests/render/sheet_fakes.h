// What Spreadsheet's render tests share: documents' files over a map, and the
// stage of its windows.
#ifndef TESTS_ORG_SOLIBRE_SPREADSHEET_RENDER_SHEET_FAKES_H_
#define TESTS_ORG_SOLIBRE_SPREADSHEET_RENDER_SHEET_FAKES_H_

#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <expected>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <solibre/toolkit/document_files.h>
#include <solibre/toolkit/types.h>

// The fakes keep what the tests read and set.
// NOLINTBEGIN(cppcoreguidelines-no-malloc,cppcoreguidelines-owning-memory,bugprone-not-null-terminated-result,misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
namespace solibre::spreadsheet::testing {

// jscpd:ignore-start (a copy of Text Editor's fake files, until the
// shared-file-parts adoption run)
/// Files in memory: a path reads as the bytes put there, and a save is kept.
class FakeFiles final : public toolkit::DocumentFiles {
 public:
  [[nodiscard]] std::expected<toolkit::FileBytes, toolkit::ReadFailure> Read(
      const std::string &path) override {
    reads.push_back(path);
    const auto found = files_.find(path);
    if (found == files_.end()) {
      return std::unexpected(
          toolkit::ReadFailure{toolkit::ReadFailure::Kind::kError, 2});
    }
    toolkit::FileBytes bytes;
    // The block is `malloc`'d, as the real read's is.
    // NOLINTNEXTLINE(cppcoreguidelines-no-malloc,cppcoreguidelines-owning-memory)
    char *const block =
        static_cast<char *>(std::malloc(found->second.size() + 1));
    bytes.data.reset(block);
    std::memcpy(block, found->second.data(), found->second.size());
    bytes.size = found->second.size();
    bytes.file = toolkit::FileId{1, std::hash<std::string>()(path)};
    return bytes;
  }

  [[nodiscard]] std::expected<toolkit::FileId, int> Save(
      const std::string &path, const toolkit::TextChunks &chunks,
      bool replace) override {
    saves.push_back({path, replace});
    std::string text;
    chunks([&text](std::string_view chunk) { text += chunk; });
    files_[path] = text;
    saved_texts[path] = text;
    return toolkit::FileId{1, std::hash<std::string>()(path)};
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
}  // namespace solibre::spreadsheet::testing
// NOLINTEND(cppcoreguidelines-no-malloc,cppcoreguidelines-owning-memory,bugprone-not-null-terminated-result,misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)

#endif  // TESTS_ORG_SOLIBRE_SPREADSHEET_RENDER_SHEET_FAKES_H_
