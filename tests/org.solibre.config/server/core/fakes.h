// Fakes of the server core's ports for its tests: files kept in memory with
// faults to inject, watches and a log that remember what they were asked.
#ifndef SOLIBRE_TESTS_CONFIG_SERVER_CORE_FAKES_H_
#define SOLIBRE_TESTS_CONFIG_SERVER_CORE_FAKES_H_

#include <cstdint>
#include <expected>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "../../../support/check.h"
#include "core/schema.h"
#include "core/types.h"
#include "core/values.h"
#include "server/core/configs.h"
#include "server/core/entry.h"
#include "server/core/layout.h"
#include "server/core/ports.h"

namespace solibre::config::testing {

// Plain values: their members are their interface.
// The fakes are for the tests to set and read, so their members are public
// and their numbers are the tests' own.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes,cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,modernize-use-emplace)

/// Files in memory. A write or an edit gives the file a stamp of its own.
class FakeFiles : public Files {
 public:
  struct File {
    std::string text;
    Stamp stamp;
  };

  /// What `Prepare` gives when there is no stamp to give.
  enum class Outcome : std::uint8_t { kNormal, kMovedAside };

  std::expected<Prepared, FileFailure> Prepare(
      const Address &address) override {
    calls.push_back("prepare");
    if (prepare_error != 0) {
      return std::unexpected(FileFailure{.error = prepare_error});
    }
    if (prepare_outcome == Outcome::kMovedAside) {
      files.erase(address);
      return Prepared(MovedAside{});
    }
    const auto found = files.find(address);
    if (found == files.end()) {
      return Prepared(Missing{});
    }
    return Prepared(found->second.stamp);
  }

  std::expected<FileText, FileFailure> Read(const Address &address) override {
    calls.push_back("read");
    if (read_error != 0) {
      return std::unexpected(FileFailure{.error = read_error});
    }
    const auto found = files.find(address);
    if (found == files.end()) {
      return std::unexpected(FileFailure{.error = 2});
    }
    return FileText{.text = found->second.text, .stamp = found->second.stamp};
  }

  std::expected<std::string, FileFailure> MoveAside(
      const Address &address) override {
    calls.push_back("move-aside");
    if (move_aside_error != 0) {
      return std::unexpected(FileFailure{.error = move_aside_error});
    }
    files.erase(address);
    return std::string("settings.kdl.broken-20261115T101010Z");
  }

  std::optional<Source> FindSource(const Address &address) override {
    calls.push_back("find-source");
    static_cast<void>(address);
    return source;
  }

  std::expected<Stamp, FileFailure> Write(const Address &address,
                                          std::string_view text) override {
    calls.push_back("write");
    if (write_error != 0) {
      return std::unexpected(FileFailure{.error = write_error});
    }
    File &file = files[address];
    file.text = std::string(text);
    file.stamp = NextStamp(file.text.size());
    ++writes;
    return file.stamp;
  }

  /// A batch is one call, "flush"; each item is written, or fails with
  /// `write_error`, as a `Write` would.
  std::vector<std::expected<Stamp, FileFailure>> Flush(
      std::span<const PendingWrite> batch) override {
    calls.push_back("flush");
    std::vector<Address> addresses;
    std::vector<std::expected<Stamp, FileFailure>> results;
    for (const PendingWrite &item : batch) {
      addresses.push_back(item.address);
      if (write_error != 0 &&
          (failing_only.empty() || failing_only.contains(item.address))) {
        results.emplace_back(
            std::unexpected(FileFailure{.error = write_error}));
        continue;
      }
      File &file = files[item.address];
      file.text = item.text;
      file.stamp = NextStamp(file.text.size());
      ++writes;
      results.emplace_back(file.stamp);
    }
    batches.push_back(std::move(addresses));
    return results;
  }

  std::optional<Stamp> StampOf(const Address &address) override {
    calls.push_back("stamp-of");
    const auto found = files.find(address);
    if (found == files.end()) {
      return std::nullopt;
    }
    return found->second.stamp;
  }

  std::vector<std::string> StoredNames(const Address & /*address*/) override {
    return stored_names;
  }

  /// A hand edit: the file gets new text and a new stamp.
  void Edit(const Address &address, const std::string &text) {
    File &file = files[address];
    file.text = text;
    file.stamp = NextStamp(text.size());
  }

  /// A hand delete.
  void Delete(const Address &address) { files.erase(address); }

  std::map<Address, File> files;
  std::optional<Source> source;
  std::vector<std::string> stored_names;
  std::vector<std::string> calls;
  /// When not empty, only these addresses fail with `write_error` in a
  /// `Flush`.
  std::set<Address> failing_only;
  /// The addresses of each `Flush` batch, in order.
  std::vector<std::vector<Address>> batches;
  Outcome prepare_outcome = Outcome::kNormal;
  int prepare_error = 0;
  int read_error = 0;
  int write_error = 0;
  int move_aside_error = 0;
  int writes = 0;

 private:
  Stamp NextStamp(std::size_t size) {
    ++clock_;
    return Stamp{.dev = 1,
                 .ino = clock_,
                 .size = size,
                 .mtime_ns = static_cast<std::int64_t>(clock_),
                 .ctime_ns = static_cast<std::int64_t>(clock_)};
  }

  std::uint64_t clock_ = 0;
};

/// Watches that remember which addresses are watched.
class FakeWatches : public Watches {
 public:
  void Watch(const Address &address) override {
    watched.insert(address);
    ++watch_calls;
  }
  void Unwatch(const Address &address) override { watched.erase(address); }

  std::set<Address> watched;
  int watch_calls = 0;
};

/// A log that keeps its lines.
class FakeLog : public Log {
 public:
  void Line(const std::string &text) override { lines.push_back(text); }

  /// How many lines contain `part`.
  [[nodiscard]] int Count(const std::string &part) const {
    int count = 0;
    for (const std::string &line : lines) {
      count += line.find(part) == std::string::npos ? 0 : 1;
    }
    return count;
  }

  std::vector<std::string> lines;
};

// NOLINTEND(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes,cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,modernize-use-emplace)

// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

/// A key or group for a test schema.
inline KeySpec KeyEntry(const std::string &path, Kind kind, Value fallback,
                        unsigned depth, bool group = false) {
  KeySpec spec;
  spec.path = path;
  const std::size_t slash = path.rfind('/');
  spec.name = path.substr(slash == std::string::npos ? 0 : slash + 1);
  spec.depth = depth;
  spec.is_group = group;
  spec.kind = kind;
  spec.default_value = std::move(fallback);
  return spec;
}

/// Version 2 with foo (a string, "bar"), g/a (an int, 1), g/h/b (a bool, true)
/// and last (a double, 2.5), as key ids 0 to 3.
inline SchemaTree NestedTree() {
  SchemaTree tree;
  tree.version = 2;
  tree.Add(
      KeyEntry("foo", Kind{Base::kString, false}, Value::String("bar"), 0));
  tree.Add(KeyEntry("g", Kind{}, Value::Bool(false), 0, true));
  tree.Add(KeyEntry("g/a", Kind{Base::kInt, false}, Value::Int(1), 1));
  tree.Add(KeyEntry("g/h", Kind{}, Value::Bool(false), 1, true));
  tree.Add(KeyEntry("g/h/b", Kind{Base::kBool, false}, Value::Bool(true), 2));
  tree.Add(KeyEntry("last", Kind{Base::kDouble, false}, Value::Double(2.5), 0));
  return tree;
}

/// Version 2 with a (a string, "x"), n (an int from 0 to 10, 1) and g/b (a
/// bool, true), as key ids 0 to 2.
inline SchemaTree SettingsTree() {
  SchemaTree tree;
  tree.version = 2;
  tree.Add(KeyEntry("a", Kind{Base::kString, false}, Value::String("x"), 0));
  KeySpec number = KeyEntry("n", Kind{Base::kInt, false}, Value::Int(1), 0);
  number.constraints.has_range = true;
  number.constraints.int_min = 0;
  number.constraints.int_max = 10;
  tree.Add(number);
  tree.Add(KeyEntry("g", Kind{}, Value::Bool(false), 0, true));
  tree.Add(KeyEntry("g/b", Kind{Base::kBool, false}, Value::Bool(true), 1));
  return tree;
}

/// `SettingsTree` with one more key, so a different shape.
inline SchemaTree WiderSettingsTree() {
  SchemaTree tree = SettingsTree();
  tree.Add(KeyEntry("extra", Kind{Base::kBool, false}, Value::Bool(false), 0));
  return tree;
}

/// An address of version 2 in the edition scope.
inline Address SettingsAddress(const std::string &name = "settings",
                               const std::string &app = "org.example") {
  return Address{
      .scope = Scope::kEdition, .app = app, .version = 2, .name = name};
}

/// A key path and a value.
inline PathValue Path(const std::string &path, Value value) {
  return PathValue{.path = path, .value = std::move(value)};
}

/// The registry over fake files, watches and log.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct ConfigsRig {
  FakeFiles files;
  FakeWatches watches;
  FakeLog log;
  Layout layout{ScopeRoots{.edition = "/s", .machine = "/m"}};
  Configs configs{files, watches, log, layout};

  /// Opens `address` for `client`, which must succeed, and gives its values.
  Values Open(ClientRef client, const SchemaTree &tree = SettingsTree(),
              const Address &address = SettingsAddress(), double now = 0,
              CapClass cap_class = CapClass::kApp) {
    const auto opened = configs.Open(client, cap_class, address, tree, now);
    CHECK(opened.has_value());
    return opened.has_value() ? opened->values : Values{};
  }

  /// A write that must succeed, and the change events it caused.
  std::vector<Notice> Write(ClientRef client,
                            const std::vector<PathValue> &keys, double now) {
    auto written = configs.Write(client, keys, now);
    CHECK(written.has_value());
    return written.has_value() ? written->notices : std::vector<Notice>{};
  }

  /// The registry's calls whose change events a test may leave unread.
  std::vector<Notice> Tick(double now) { return configs.Tick(now); }
  std::vector<Notice> Close(ClientRef client, double now) {
    return configs.Close(client, now);
  }
  std::vector<Notice> CloseAll(std::uint32_t conn, double now) {
    return configs.CloseAll(conn, now);
  }

  /// The text of the config file `address` holds.
  [[nodiscard]] const std::string &Text(
      const Address &address = SettingsAddress()) const {
    return files.files.at(address).text;
  }
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

}  // namespace solibre::config::testing

#endif  // SOLIBRE_TESTS_CONFIG_SERVER_CORE_FAKES_H_
