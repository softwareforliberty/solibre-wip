// The pinned folders as the pinned-places service keeps them (pinned-folders
// R36, R38; file-libraries R11): the file-chooser library's `PinStore` over a
// client of the service's library, which this header hides behind `Impl`.
// Files and Text Editor both open it, each with the lead of its own first
// line.
#ifndef SOLIBRE_PINNED_PLACES_FILE_CHOOSER_PINNED_PLACES_STORE_H_
#define SOLIBRE_PINNED_PLACES_FILE_CHOOSER_PINNED_PLACES_STORE_H_

#include <chrono>
#include <expected>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include <solibre/file-chooser/pins_port.h>

namespace solibre::pinned_places {

/// The pinned folders in the pinned-places service. Used from the thread of the
/// event loop alone.
class PinnedPlacesStore final : public filechooser::PinStore {
 public:
  /// Opens a client of the service, without waiting and never failing. `lead`
  /// begins the line it says the first time the service is unreachable, such
  /// as `files: `.
  [[nodiscard]] static PinnedPlacesStore Open(std::string_view lead);

  /// As `Open`, to the service at `socket_path`: the seam the tests use to
  /// reach a scripted service.
  [[nodiscard]] static PinnedPlacesStore OpenAt(std::string_view socket_path,
                                                std::string_view lead);

  ~PinnedPlacesStore() override;
  PinnedPlacesStore(const PinnedPlacesStore &) = delete;
  PinnedPlacesStore &operator=(const PinnedPlacesStore &) = delete;
  PinnedPlacesStore(PinnedPlacesStore &&) = delete;
  PinnedPlacesStore &operator=(PinnedPlacesStore &&) = delete;

  /// The list last received or asked for, in order: a plain read.
  [[nodiscard]] const std::vector<std::string> &Pinned() const override;
  /// Pins `path`, as `Pins::Pin` does; the refusal as the port's.
  [[nodiscard]] std::expected<bool, filechooser::PinRefusal> Pin(
      const std::string &path) override;
  /// Unpins `path`, as `Pins::Unpin` does.
  [[nodiscard]] std::expected<bool, filechooser::PinRefusal> Unpin(
      const std::string &path) override;
  /// Moves each pin at or below `from` to below `to`, as `Pins::Follow` does.
  [[nodiscard]] std::expected<bool, filechooser::PinRefusal> Follow(
      const std::string &from, const std::string &to) override;
  /// Removes each pin at or below `path`, as `Pins::Drop` does.
  [[nodiscard]] std::expected<bool, filechooser::PinRefusal> Drop(
      const std::string &path) override;
  /// Adds a listener of the changes that aren't this store's own requests,
  /// as `Pins::OnChange` does, without the list.
  void OnChanged(std::function<void()> listener) override;

  /// Does the work that is due, without blocking.
  void Dispatch();
  /// Whether the store holds a list from the service and every request is
  /// answered.
  [[nodiscard]] bool Synced() const;
  /// A descriptor that is readable while `Dispatch` has work; -1 when none
  /// could be made.
  [[nodiscard]] int EventFd() const;
  /// Dispatches until `Synced()` or `deadline`.
  void AwaitSynced(std::chrono::steady_clock::time_point deadline);

 private:
  class Impl;
  explicit PinnedPlacesStore(std::unique_ptr<Impl> impl);

  std::unique_ptr<Impl> impl_;
};

}  // namespace solibre::pinned_places

#endif  // SOLIBRE_PINNED_PLACES_FILE_CHOOSER_PINNED_PLACES_STORE_H_
