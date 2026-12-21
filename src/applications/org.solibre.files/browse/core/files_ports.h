// What Files' folder list needs of the world (desktop R54, R55; files-app R23,
// R27, R33) besides the file-operations library's ports: the selected row of
// the list and the pinned folders. The edges implement them; the core and its
// tests do not touch the system.
#ifndef SOLIBRE_FILES_CORE_FILES_PORTS_H_
#define SOLIBRE_FILES_CORE_FILES_PORTS_H_

#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace solibre::files {

// jscpd:ignore-start (a port class's deleted copies and virtual destructor)
/// What holds the selected row of the shown rows: the folder list's, which the
/// toolkit's list owns (toolkit-parts R6, R9). The browser reads and sets it
/// there, and keeps none of its own.
class RowSelection {
 public:
  RowSelection() = default;
  RowSelection(const RowSelection &) = delete;
  RowSelection &operator=(const RowSelection &) = delete;
  RowSelection(RowSelection &&) = delete;
  RowSelection &operator=(RowSelection &&) = delete;
  virtual ~RowSelection() = default;

  /// The selected row of the rows shown, or none.
  [[nodiscard]] virtual std::optional<std::size_t> Selected() const = 0;
  /// Selects `row` of the rows shown, or none.
  virtual void Select(std::optional<std::size_t> row) = 0;
  /// The rows shown are other rows now, and `row` of them is selected, or
  /// none: the list of the old rows is not asked again.
  virtual void Reset(std::optional<std::size_t> row) = 0;
};
// jscpd:ignore-end

/// Why the pinned folders' service refused a request (pinned-folders R1 to
/// R4).
enum class PinRefusal : std::uint8_t {
  /// The path is not a pin path.
  kInvalidPath,
  /// 16 folders are pinned and the path is not one of them.
  kFull,
};

/// What keeps the pinned folders (files-app R19, R20; pinned-folders R36):
/// the four requests of the pinned-places service, the list it last gave and
/// a listener of its changes.
class PinStore {
 public:
  PinStore() = default;
  PinStore(const PinStore &) = delete;
  PinStore &operator=(const PinStore &) = delete;
  PinStore(PinStore &&) = delete;
  PinStore &operator=(PinStore &&) = delete;
  virtual ~PinStore() = default;

  /// The pinned folders last heard or asked for, in order: a plain read.
  [[nodiscard]] virtual const std::vector<std::string> &Pinned() const = 0;
  /// Each of the four gives whether `Pinned()` changed, or the refusal; a
  /// refusal sends nothing.
  [[nodiscard]] virtual std::expected<bool, PinRefusal> Pin(
      const std::string &path) = 0;
  [[nodiscard]] virtual std::expected<bool, PinRefusal> Unpin(
      const std::string &path) = 0;
  [[nodiscard]] virtual std::expected<bool, PinRefusal> Follow(
      const std::string &from, const std::string &to) = 0;
  [[nodiscard]] virtual std::expected<bool, PinRefusal> Drop(
      const std::string &path) = 0;
  /// Adds a listener of the changes that don't come from this store's own
  /// requests, called in the order added. A listener lasts as long as the
  /// store, which may outlive its caller: one that captures anything shorter
  /// lived must check that it is still there before it uses it.
  virtual void OnChanged(std::function<void()> listener) = 0;
};

}  // namespace solibre::files

#endif  // SOLIBRE_FILES_CORE_FILES_PORTS_H_
