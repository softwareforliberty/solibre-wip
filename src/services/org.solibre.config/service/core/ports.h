// What the service's pure core takes from, and gives to, its edges: the files,
// the watches and the log, and the core's own form of a config's address, a
// file's stamp, a user id and what a connection received. `service/sys`
// implements the ports. Pure; no system call.
#ifndef SOLIBRE_CONFIG_SERVICE_CORE_PORTS_H_
#define SOLIBRE_CONFIG_SERVICE_CORE_PORTS_H_

#include <compare>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "core/types.h"

namespace solibre::config {

// Plain values: their members are their interface.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)

/// A user id, as `SO_PEERCRED` gives it.
using Uid = std::uint32_t;

/// R40's class of a caller, which decides whose share of the failing-config cap
/// its writes count for: `app`'s, or the `exempt` uid 0 and `display`, which
/// the cap never refuses, or any `other` uid.
enum class CapClass : std::uint8_t { kApp, kExempt, kOther };

/// A config's address: scope, app id, schema version and config name.
struct Address {
  Scope scope = Scope::kEdition;
  std::string app;
  int version = 0;
  std::string name;

  auto operator<=>(const Address &) const = default;
};

/// What tells one state of a file from another (R30, R31).
struct Stamp {
  std::uint64_t dev = 0;
  std::uint64_t ino = 0;
  std::uint64_t size = 0;
  std::int64_t mtime_ns = 0;
  std::int64_t ctime_ns = 0;

  bool operator==(const Stamp &) const = default;
};

/// A file operation that failed: its errno. The core only hands it to
/// `messages.h` for the log and never decides on its value.
struct FileFailure {
  int error = 0;
};

/// A file's text with its stamp.
struct FileText {
  std::string text;
  Stamp stamp;
};

/// What `Prepare` found at the config file after repairing the way to it: no
/// file, or one it moved aside (R24's file it can neither read nor replace,
/// R28's wrong kind), which is never taken for a missing one (R33).
struct Missing {};
struct MovedAside {};

/// The file's `Stamp`, `Missing` or `MovedAside`.
using Prepared = std::variant<Stamp, Missing, MovedAside>;

/// The newest stored version below the one asked for (R33).
struct Source {
  int version = 0;
  /// The text, or why it can't be read.
  std::expected<std::string, FileFailure> text;
};

/// One config's text for `Files::Flush`.
struct PendingWrite {
  Address address;
  std::string text;
};

/// A config's files, which `service/sys` reaches by walking from a scope
/// root's descriptor.
class Files {
 public:
  Files() = default;
  Files(const Files &) = delete;
  Files &operator=(const Files &) = delete;
  Files(Files &&) = delete;
  Files &operator=(Files &&) = delete;
  virtual ~Files() = default;

  /// R20's leftover, a leftover staging copy, and R24, R28 and R76 for the
  /// folders and the file's entry.
  virtual std::expected<Prepared, FileFailure> Prepare(
      const Address &address) = 0;
  /// The file's text, read up to the file limit and one byte.
  virtual std::expected<FileText, FileFailure> Read(const Address &address) = 0;
  /// R27: moves the file aside, and gives its new name.
  virtual std::expected<std::string, FileFailure> MoveAside(
      const Address &address) = 0;
  /// R33: the newest version below, whose file is a regular file.
  virtual std::optional<Source> FindSource(const Address &address) = 0;
  /// R20: writes the file atomically and gives its new stamp, a failed `fsync`
  /// of the file or the folder included.
  virtual std::expected<Stamp, FileFailure> Write(const Address &address,
                                                  std::string_view text) = 0;
  /// R52: writes every item as `Write` does, but with every file written
  /// before any is synced and each folder synced once, so a full set fits the
  /// stop limit. It gives one result per item, in order.
  virtual std::vector<std::expected<Stamp, FileFailure>> Flush(
      std::span<const PendingWrite> batch) = 0;
  /// The file's stamp now, with no repair, for R31 before a write.
  virtual std::optional<Stamp> StampOf(const Address &address) = 0;
  /// The config names stored in the address's version folder.
  virtual std::vector<std::string> StoredNames(const Address &address) = 0;
};

/// R30's watches.
class Watches {
 public:
  Watches() = default;
  Watches(const Watches &) = delete;
  Watches &operator=(const Watches &) = delete;
  Watches(Watches &&) = delete;
  Watches &operator=(Watches &&) = delete;
  virtual ~Watches() = default;

  virtual void Watch(const Address &address) = 0;
  virtual void Unwatch(const Address &address) = 0;
};

/// The log: one line to the kernel log.
class Log {
 public:
  Log() = default;
  Log(const Log &) = delete;
  Log &operator=(const Log &) = delete;
  Log(Log &&) = delete;
  Log &operator=(Log &&) = delete;
  virtual ~Log() = default;

  virtual void Line(const std::string &text) = 0;
};

/// What a connection received, in the core's own form.
struct Packet {
  std::vector<std::byte> bytes;
  bool truncated = false;
  bool had_control = false;
  bool closed = false;
};

// NOLINTEND(misc-non-private-member-variables-in-classes)

}  // namespace solibre::config

#endif  // SOLIBRE_CONFIG_SERVICE_CORE_PORTS_H_
