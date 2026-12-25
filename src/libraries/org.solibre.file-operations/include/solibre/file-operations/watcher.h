// The file watcher (file-tracking R1 to R7): follows open files as the system
// moves, deletes and changes them, behind a port so users test with a fake.
// Names standard headers and `ports.h` alone.
#ifndef SOLIBRE_FILE_OPERATIONS_WATCHER_H_
#define SOLIBRE_FILE_OPERATIONS_WATCHER_H_

#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <string>
#include <vector>

// `Identity`, the device and inode a caller read, to check a watch against.
#include <solibre/file-operations/ports.h>

namespace solibre::fileoperations {

/// The caller's name for one watch.
using WatchKey = std::uint64_t;

/// What a watch found, once per event (R2).
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// Plain values.
struct WatchReport {
  /// What happened to the file.
  enum class Kind : std::uint8_t {
    /// The file was renamed or moved on its file system.
    kMoved,
    /// The file has no name left.
    kDeleted,
    /// Its bytes were written, or another file took its path.
    kChanged,
  };
  /// The key the watch was made with.
  WatchKey key = 0;
  /// What happened.
  Kind kind = Kind::kChanged;
  /// For `kMoved`, where the file is now.
  std::string path;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// What `Watch` found at the path (R3).
enum class WatchStart : std::uint8_t {
  /// The file there is the identity the caller read.
  kSame,
  /// Another file is there: it is the one watched now.
  kChanged,
};

/// Watches files. One descriptor serves all watches (R4).
class FileWatcher {
 public:
  FileWatcher() = default;
  virtual ~FileWatcher() = default;
  FileWatcher(const FileWatcher &) = delete;
  FileWatcher &operator=(const FileWatcher &) = delete;
  FileWatcher(FileWatcher &&) = delete;
  FileWatcher &operator=(FileWatcher &&) = delete;

  /// Readable while a report waits; for the caller's event loop (R4).
  [[nodiscard]] virtual int Descriptor() const = 0;

  /// Watches the regular file at the absolute `path` under `key`; the
  /// system's error number when it refuses, nothing then watched (R5).
  [[nodiscard]] virtual std::expected<WatchStart, int> Watch(
      const std::string &path, Identity identity, WatchKey key) = 0;

  /// Moves the watch `key` to the file now at `path`, reporting nothing for
  /// the swap (R6).
  [[nodiscard]] virtual std::expected<void, int> Follow(
      WatchKey key, const std::string &path) = 0;

  /// Where the watched file is now, none when it has no name left or `key`
  /// watches nothing (R7).
  [[nodiscard]] virtual std::optional<std::string> Path(WatchKey key) = 0;

  /// Ends the watch `key`; no report for it comes after.
  virtual void End(WatchKey key) = 0;

  /// The reports made since the last call; never blocks (R4).
  [[nodiscard]] virtual std::vector<WatchReport> TakeReports() = 0;
};

/// The system's watcher over inotify: one descriptor for the program and one
/// `O_PATH` descriptor for each watch.
class SysFileWatcher final : public FileWatcher {
 public:
  /// The error number of what fails.
  [[nodiscard]] static std::expected<std::unique_ptr<SysFileWatcher>, int>
  Open();
  ~SysFileWatcher() override;
  SysFileWatcher(const SysFileWatcher &) = delete;
  SysFileWatcher &operator=(const SysFileWatcher &) = delete;
  SysFileWatcher(SysFileWatcher &&) = delete;
  SysFileWatcher &operator=(SysFileWatcher &&) = delete;

  [[nodiscard]] int Descriptor() const override;
  [[nodiscard]] std::expected<WatchStart, int> Watch(const std::string &path,
                                                     Identity identity,
                                                     WatchKey key) override;
  [[nodiscard]] std::expected<void, int> Follow(
      WatchKey key, const std::string &path) override;
  [[nodiscard]] std::optional<std::string> Path(WatchKey key) override;
  void End(WatchKey key) override;
  [[nodiscard]] std::vector<WatchReport> TakeReports() override;

 private:
  class Impl;
  explicit SysFileWatcher(std::unique_ptr<Impl> impl);
  std::unique_ptr<Impl> impl_;
};

}  // namespace solibre::fileoperations

#endif  // SOLIBRE_FILE_OPERATIONS_WATCHER_H_
