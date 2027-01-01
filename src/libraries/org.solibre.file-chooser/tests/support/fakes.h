// What the file-chooser library's tests share, and other bundles' tests may
// include (file-libraries R10, R28): a folder source over a map and a pin store
// that are set by hand.
#ifndef SOLIBRE_FILE_CHOOSER_TESTS_SUPPORT_FAKES_H_
#define SOLIBRE_FILE_CHOOSER_TESTS_SUPPORT_FAKES_H_

// jscpd:ignore-start (a file names the headers it uses, as the include check
// asks)
#include <algorithm>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include <solibre/file-chooser/browser.h>
#include <solibre/file-chooser/pins_port.h>
#include <solibre/file-chooser/reach.h>
#include <solibre/file-operations/path_text.h>
#include <solibre/file-operations/ports.h>
// jscpd:ignore-end

// The fakes keep what the tests read and set.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
namespace solibre::filechooser::testing {

/// The home folder the tests give the apps.
inline const std::string kHome = "/users/user";

/// A reach of the home folder and below, with the Trash.
inline constexpr Reach kHomeWithTrash{.extent = Extent::kHome,
                                      .with_trash = true};
/// A reach of the home folder and below, without the Trash.
inline constexpr Reach kHomeOnly{.extent = Extent::kHome, .with_trash = false};
/// A reach of the whole filesystem, with the Trash.
inline constexpr Reach kWholeWithTrash{.extent = Extent::kWhole,
                                       .with_trash = true};

/// A folder tree in memory: what reading a path gives, or ENOENT for a path it
/// does not hold. It keeps each path it was asked for.
class FakeFolders : public fileoperations::FolderSource {
 public:
  using Result = std::expected<std::vector<fileoperations::Entry>, int>;

  [[nodiscard]] Result Read(const std::string &path) override {
    reads.push_back(path);
    const auto found = folders_.find(path);
    return found == folders_.end() ? Result(std::unexpected(ENOENT))
                                   : found->second;
  }

  /// As the real one: the entries but `.` and `..`, those starting with a dot
  /// only when asked, up to `limit + 1`. It keeps each path it was asked for.
  [[nodiscard]] std::expected<std::size_t, int> Count(
      const std::string &path, bool dot_names, std::size_t limit) override {
    counts.push_back(path);
    const auto found = folders_.find(path);
    if (found == folders_.end()) {
      return std::unexpected(ENOENT);
    }
    if (!found->second) {
      return std::unexpected(found->second.error());
    }
    const auto counted = std::ranges::count_if(
        *found->second, [dot_names](const fileoperations::Entry &entry) {
          return entry.name != "." && entry.name != ".." &&
                 (dot_names || !entry.name.starts_with('.'));
        });
    return std::min(static_cast<std::size_t>(counted), limit + 1);
  }

  /// A path resolves to itself when it is a folder the fake holds, or an entry
  /// of one that it holds; a document or other entry is no folder.
  [[nodiscard]] std::expected<fileoperations::Resolved, int> Resolve(
      const std::string &path) override {
    if (folders_.contains(path)) {
      return fileoperations::Resolved{.path = path, .folder = true};
    }
    const std::size_t slash = path.rfind('/');
    const auto parent = folders_.find(slash == 0 ? "/" : path.substr(0, slash));
    if (slash == std::string::npos || parent == folders_.end() ||
        !parent->second) {
      return std::unexpected(ENOENT);
    }
    for (const fileoperations::Entry &entry : *parent->second) {
      if (entry.name == path.substr(slash + 1)) {
        return fileoperations::Resolved{
            .path = path,
            .folder = entry.kind == fileoperations::Kind::kFolder};
      }
    }
    return std::unexpected(ENOENT);
  }

  [[nodiscard]] bool Writable(const std::string &path) override {
    return !unwritable.contains(path);
  }

  void Set(const std::string &path,
           std::vector<fileoperations::Entry> entries) {
    folders_[path] = std::move(entries);
  }
  void Fail(const std::string &path, int error) {
    folders_[path] = std::unexpected(error);
  }

  std::vector<std::string> reads;
  std::vector<std::string> counts;
  /// The folders that answer not writable; every other is.
  std::set<std::string> unwritable;

 private:
  std::map<std::string, Result> folders_;
};

// jscpd:ignore-start (fakes of ports that differ in what they keep)
/// A pin store that answers as the service does and records what it was
/// asked: each request applies to `paths` and gives whether it changed, unless
/// `refusal` is set, which refuses each request and sends nothing.
class FakePins final : public filechooser::PinStore {
 public:
  [[nodiscard]] const std::vector<std::string> &Pinned() const override {
    ++reads;
    return paths;
  }
  [[nodiscard]] std::expected<bool, PinRefusal> Pin(
      const std::string &path) override {
    return Answer("pin " + path, [&] {
      if (std::ranges::find(paths, path) != paths.end()) {
        return false;
      }
      paths.push_back(path);
      return true;
    });
  }
  [[nodiscard]] std::expected<bool, PinRefusal> Unpin(
      const std::string &path) override {
    return Answer("unpin " + path, [&] { return std::erase(paths, path) > 0; });
  }
  [[nodiscard]] std::expected<bool, PinRefusal> Follow(
      const std::string &from, const std::string &to) override {
    return Answer("follow " + from + " " + to, [&] {
      bool changed = false;
      for (std::string &pin : paths) {
        if (fileoperations::AtOrBelow(pin, from)) {
          pin.replace(0, from.size(), to);
          changed = true;
        }
      }
      return changed;
    });
  }
  [[nodiscard]] std::expected<bool, PinRefusal> Drop(
      const std::string &path) override {
    return Answer("drop " + path, [&] {
      return std::erase_if(paths, [&path](const std::string &pin) {
               return fileoperations::AtOrBelow(pin, path);
             }) > 0;
    });
  }
  void OnChanged(std::function<void()> listener) override {
    listeners.push_back(std::move(listener));
  }
  /// Another client's change: the list is now `list`, and each listener hears.
  void Change(std::vector<std::string> list) {
    paths = std::move(list);
    for (const auto &listener : listeners) {
      listener();
    }
  }

  std::vector<std::string> paths;
  /// How many times the pinned folders were read.
  mutable std::size_t reads = 0;
  /// What was asked, as `pin /a`, `follow /a /b`, in order.
  std::vector<std::string> requests;
  std::optional<PinRefusal> refusal;
  std::vector<std::function<void()>> listeners;

 private:
  std::expected<bool, PinRefusal> Answer(std::string request,
                                         const std::function<bool()> &apply) {
    if (refusal.has_value()) {
      return std::unexpected(*refusal);
    }
    requests.push_back(std::move(request));
    return apply();
  }
};

// jscpd:ignore-end

/// A folder entry that is a folder, and one that is a document of `size`.
[[nodiscard]] inline fileoperations::Entry Folder(const std::string &name) {
  return {.name = name, .kind = fileoperations::Kind::kFolder};
}
[[nodiscard]] inline fileoperations::Entry Document(const std::string &name,
                                                    std::uint64_t size) {
  return {.name = name, .kind = fileoperations::Kind::kDocument, .size = size};
}

/// `count` documents of no size, named f0, f1 and on.
[[nodiscard]] inline std::vector<fileoperations::Entry> Numbered(
    std::size_t count) {
  std::vector<fileoperations::Entry> entries;
  entries.reserve(count);
  for (std::size_t each = 0; each < count; ++each) {
    entries.push_back(Document("f" + std::to_string(each), 0));
  }
  return entries;
}

/// A row selection held in a variable, as a list would hold it.
class FakeRowSelection final : public RowSelection {
 public:
  [[nodiscard]] std::optional<std::size_t> Selected() const override {
    return row;
  }
  void Select(std::optional<std::size_t> selected) override { row = selected; }
  void Reset(std::optional<std::size_t> selected) override {
    row = selected;
    ++resets;
  }

  std::optional<std::size_t> row;
  int resets = 0;
};

/// The side of a kind icon in the tests, in units, and the colour of a name
/// no test colours.
inline constexpr int kKindIconSide = 16;
inline constexpr std::uint32_t kPlainBlack = 0xFF000000;

/// The colour a test's kind icon has, by its name (`folder`, `document`,
/// `text`, `image`, `pdf`, `audio`, `video`, `archive` or `trash`), so a test
/// can tell one icon from another in the picture.
[[nodiscard]] inline std::uint32_t KindIconColour(const std::string &name) {
  static const std::map<std::string, std::uint32_t> kColours{
      {"folder", 0xFF3B95E6}, {"document", 0xFF9AA0A6}, {"text", 0xFF5B6573},
      {"image", 0xFF4CAF7A},  {"pdf", 0xFFD9534F},      {"audio", 0xFF7B61C9},
      {"video", 0xFFB85BA8},  {"archive", 0xFFC9A227},  {"trash", 0xFF7B8494},
  };
  const auto found = kColours.find(name);
  return found == kColours.end() ? kPlainBlack : found->second;
}

/// Puts the kind icon `name`, 16 units, in the default theme of `icons`, the
/// toolkit's fake icon files, where the chooser's views find it (R12, R31): a
/// test names the icons its picture shows.
template <typename FakeIconFiles>
void AddKindIcon(FakeIconFiles &icons, const std::string &name) {
  icons.AddThemeIcon(icons.default_theme, name, kKindIconSide,
                     KindIconColour(name));
}

}  // namespace solibre::filechooser::testing
// NOLINTEND(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)

#endif  // SOLIBRE_FILE_CHOOSER_TESTS_SUPPORT_FAKES_H_
