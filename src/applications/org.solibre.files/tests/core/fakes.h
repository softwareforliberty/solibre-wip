// Fakes of Files' system ports for the pure layer's tests (files-app R33,
// R34): an in-memory file system whose calls can be made to fail, Trash
// records, a clock and the stores of the pinned folders and the windows.
#ifndef SOLIBRE_FILES_TESTS_CORE_FAKES_H_
#define SOLIBRE_FILES_TESTS_CORE_FAKES_H_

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
#include <string_view>
#include <utility>
#include <vector>

#include "browse/core/files_ports.h"
#include "core/operations.h"
#include "core/path_text.h"
#include "core/system_ports.h"

namespace solibre::files::fakes {

// jscpd:ignore-start (fakes of ports that differ in what they keep)
// NOLINTBEGIN(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
// Plain values that a test sets and reads.

// The modes of the entries the fake makes.
constexpr std::uint32_t kFolderMode = 0755;
constexpr std::uint32_t kFileMode = 0644;
constexpr std::uint32_t kPrivateFolderMode = 0700;

/// An entry of the fake file system.
struct Node {
  Kind kind = Kind::kFolder;
  std::uint64_t size = 0;
  std::uint32_t mode = 0;
  Identity identity;
};

/// A file system in memory. A call fails with the errno in `failing` for its
/// name, once, and every call is noted in `calls`.
class FileSystem final : public files::FileSystem {
 public:
  /// Adds an entry with a new identity, replacing the one at `path`.
  void Add(const std::string &path, Kind kind, std::uint64_t size = 0) {
    nodes[path] = Node{.kind = kind,
                       .size = size,
                       .mode = kind == Kind::kFolder ? kFolderMode : kFileMode,
                       .identity = {.device = 1, .inode = ++last_inode_}};
  }

  /// Adds a folder and the folders above it that are missing.
  void AddFolders(const std::string &path) {
    for (std::size_t at = path.find('/', 1); at != std::string::npos;
         at = path.find('/', at + 1)) {
      if (!nodes.contains(path.substr(0, at))) {
        Add(path.substr(0, at), Kind::kFolder);
      }
    }
    if (!nodes.contains(path)) {
      Add(path, Kind::kFolder);
    }
  }

  [[nodiscard]] bool Has(const std::string &path) const {
    return nodes.contains(path);
  }

  /// The names of the entries directly in `folder`.
  [[nodiscard]] std::set<std::string> Below(const std::string &folder) const {
    std::set<std::string> names;
    for (const auto &[path, node] : nodes) {
      if (path != folder && Parent(path) == folder) {
        names.insert(BaseName(path));
      }
    }
    return names;
  }

  std::expected<Described, int> Describe(const std::string &path) override {
    if (const auto failed = Fails("Describe")) {
      return std::unexpected(*failed);
    }
    const auto found = nodes.find(path);
    if (found == nodes.end()) {
      return std::unexpected(ENOENT);
    }
    const Node &node = found->second;
    return Described{.entry = {.name = BaseName(path),
                               .kind = node.kind,
                               .size = node.size,
                               .modified = std::nullopt,
                               .mode = node.mode},
                     .identity = node.identity};
  }

  bool Exists(const std::string &path) override {
    calls.push_back("Exists " + path);
    return nodes.contains(path);
  }

  std::expected<std::vector<std::string>, int> Names(
      const std::string &path, std::size_t limit) override {
    if (const auto failed = Fails("Names")) {
      return std::unexpected(*failed);
    }
    if (!nodes.contains(path)) {
      return std::unexpected(ENOENT);
    }
    std::vector<std::string> names;
    for (const std::string &name : Below(path)) {
      if (names.size() < limit) {
        names.push_back(name);
      }
    }
    return names;
  }

  std::expected<void, int> MakeFolder(const std::string &path,
                                      Privacy privacy) override {
    calls.push_back("MakeFolder " + path);
    if (const auto failed = Fails("MakeFolder")) {
      return std::unexpected(*failed);
    }
    if (nodes.contains(path)) {
      return std::unexpected(EEXIST);
    }
    if (!nodes.contains(Parent(path))) {
      return std::unexpected(ENOENT);
    }
    Add(path, Kind::kFolder);
    nodes.at(path).mode =
        privacy == Privacy::kPrivate ? kPrivateFolderMode : kFolderMode;
    return {};
  }

  std::expected<void, int> Move(const std::string &from,
                                const std::string &to) override {
    calls.push_back("Move " + from + " " + to);
    if (const auto failed = Fails("Move")) {
      return std::unexpected(*failed);
    }
    if (!nodes.contains(from)) {
      return std::unexpected(ENOENT);
    }
    if (nodes.contains(to)) {
      return std::unexpected(EEXIST);
    }
    if (!nodes.contains(Parent(to))) {
      return std::unexpected(ENOENT);
    }
    std::map<std::string, Node> moved;
    for (const auto &[path, node] : nodes) {
      if (AtOrBelow(path, from)) {
        moved[to + path.substr(from.size())] = node;
      }
    }
    std::erase_if(nodes, [&from](const auto &each) {
      return AtOrBelow(each.first, from);
    });
    nodes.merge(moved);
    return {};
  }

  std::expected<void, int> RemoveEmptyFolder(const std::string &path) override {
    calls.push_back("RemoveEmptyFolder " + path);
    if (const auto failed = Fails("RemoveEmptyFolder")) {
      return std::unexpected(*failed);
    }
    if (!nodes.contains(path)) {
      return std::unexpected(ENOENT);
    }
    if (!Below(path).empty()) {
      return std::unexpected(ENOTEMPTY);
    }
    nodes.erase(path);
    return {};
  }

  std::expected<void, int> RemoveTree(const std::string &path) override {
    calls.push_back("RemoveTree " + path);
    if (const auto failed = Fails("RemoveTree:" + BaseName(path))) {
      return std::unexpected(*failed);
    }
    if (!nodes.contains(path)) {
      return std::unexpected(ENOENT);
    }
    std::erase_if(nodes, [&path](const auto &each) {
      return AtOrBelow(each.first, path);
    });
    return {};
  }

  std::expected<Surveyed, int> Survey(const std::string &path,
                                      std::uint64_t most_bytes,
                                      std::size_t most_entries) override {
    if (const auto failed = Fails("Survey")) {
      return std::unexpected(*failed);
    }
    if (!nodes.contains(path)) {
      return std::unexpected(ENOENT);
    }
    Surveyed found;
    for (const auto &[each, node] : nodes) {
      if (!AtOrBelow(each, path)) {
        continue;
      }
      ++found.entries;
      found.bytes += node.kind == Kind::kDocument ? node.size : 0;
      found.special = found.special || node.kind == Kind::kOther;
      found.over = found.bytes > most_bytes || found.entries > most_entries;
    }
    return found;
  }

  std::expected<void, int> Copy(const std::string &from,
                                const std::string &to) override {
    calls.push_back("Copy " + from + " " + to);
    if (const auto failed = Fails("Copy")) {
      return std::unexpected(*failed);
    }
    if (!nodes.contains(from)) {
      return std::unexpected(ENOENT);
    }
    if (nodes.contains(to)) {
      return std::unexpected(EEXIST);
    }
    std::map<std::string, Node> copies;
    for (const auto &[path, node] : nodes) {
      if (AtOrBelow(path, from)) {
        Node copy = node;
        copy.identity = {.device = 1, .inode = ++last_inode_};
        copies[to + path.substr(from.size())] = copy;
      }
    }
    nodes.merge(copies);
    return {};
  }

  std::expected<std::string, int> Resolve(const std::string &path) override {
    if (const auto failed = Fails("Resolve:" + path)) {
      return std::unexpected(*failed);
    }
    if (const auto linked = resolved.find(path); linked != resolved.end()) {
      return linked->second;
    }
    if (!nodes.contains(path)) {
      return std::unexpected(ENOENT);
    }
    return path;
  }

  std::map<std::string, Node> nodes;
  /// The real path `Resolve` gives for a path, where it differs.
  std::map<std::string, std::string> resolved;
  /// The errno the next call of each name fails with.
  std::map<std::string, int> failing;
  /// How many calls of each name go through before `failing` takes effect.
  std::map<std::string, int> passes;
  std::vector<std::string> calls;

 private:
  std::optional<int> Fails(const std::string &call) {
    if (const auto pass = passes.find(call); pass != passes.end()) {
      if (pass->second > 0) {
        --pass->second;
        return std::nullopt;
      }
    }
    const auto found = failing.find(call);
    if (found == failing.end()) {
      return std::nullopt;
    }
    const int error = found->second;
    failing.erase(found);
    return error;
  }

  std::uint64_t last_inode_ = 0;
};

/// Trash records in memory.
class TrashRecords final : public files::TrashRecords {
 public:
  std::optional<std::string> Origin(const std::string &name) override {
    const auto found = origins.find(name);
    if (found == origins.end()) {
      return std::nullopt;
    }
    return found->second;
  }

  std::expected<void, int> Write(const std::string &name,
                                 const std::string &origin,
                                 std::int64_t utc) override {
    calls.push_back("Write " + name);
    if (failing_write != 0) {
      return std::unexpected(failing_write);
    }
    if (origins.contains(name) || unreadable.contains(name)) {
      return std::unexpected(EEXIST);
    }
    origins[name] = origin;
    time = utc;
    return {};
  }

  std::expected<void, int> Remove(const std::string &name) override {
    calls.push_back("Remove " + name);
    origins.erase(name);
    unreadable.erase(name);
    return {};
  }

  bool Exists(const std::string &name) override {
    return origins.contains(name) || unreadable.contains(name);
  }

  std::map<std::string, std::string> origins;
  /// Records that exist but can't be read.
  std::set<std::string> unreadable;
  int failing_write = 0;
  std::int64_t time = 0;
  std::vector<std::string> calls;
};

/// A clock whose time a test sets.
class Clock final : public files::Clock {
 public:
  [[nodiscard]] std::uint64_t Steady() const override { return steady; }
  [[nodiscard]] std::int64_t Utc() const override { return utc; }

  std::uint64_t steady = 0;
  std::int64_t utc = 0;
};

/// A pin store in memory.
/// The undo port's fake: the one step, as the app's stack of limit 1 keeps it.
class OneStep final : public files::UndoPort {
 public:
  void Keep(std::string_view name, std::function<Outcome()> reverse) override {
    name_ = std::string(name);
    reverse_ = std::move(reverse);
  }
  void Drop() override { reverse_ = nullptr; }

  /// Whether there is a step to undo.
  [[nodiscard]] bool CanUndo() const { return static_cast<bool>(reverse_); }
  /// The undo item's title: `Undo` and the operation's name, or `Undo`.
  [[nodiscard]] std::string Title() const {
    return CanUndo() ? "Undo " + name_ : "Undo";
  }
  /// Runs the step, which is gone either way.
  [[nodiscard]] Outcome Undo() {
    const auto reverse = std::exchange(reverse_, nullptr);
    return reverse ? reverse() : Outcome{};
  }

 private:
  std::string name_;
  std::function<Outcome()> reverse_;
};

/// A pin store that answers as the service does and records what it was
/// asked: each request applies to `paths` and gives whether it changed, unless
/// `refusal` is set, which refuses each request and sends nothing.
class PinStore final : public files::PinStore {
 public:
  [[nodiscard]] const std::vector<std::string> &Pinned() const override {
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
        if (AtOrBelow(pin, from)) {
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
               return AtOrBelow(pin, path);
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

/// A window store in memory.
class WindowStore final : public files::WindowStore {
 public:
  std::vector<WindowRecord> Load() override { return records; }
  void Store(std::vector<WindowRecord> stored) override {
    records = std::move(stored);
    ++stores;
  }

  std::vector<WindowRecord> records;
  int stores = 0;
};

// NOLINTEND(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
// jscpd:ignore-end

}  // namespace solibre::files::fakes

#endif  // SOLIBRE_FILES_TESTS_CORE_FAKES_H_
