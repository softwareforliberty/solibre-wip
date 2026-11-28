// The core's edge to its workers (R18, R19, R35, R46): the app connections it
// keeps, the core channel of each worker, the theme and font descriptors every
// worker is sent, and the mapping of the buffers workers send.
#ifndef SOLIBRE_DISPLAY_DISPLAY_CORE_SYS_WORKER_CHANNELS_H_
#define SOLIBRE_DISPLAY_DISPLAY_CORE_SYS_WORKER_CHANNELS_H_

#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "core/display_model.h"
#include "core/pixels.h"
#include "core/windows.h"
#include "kit/event_loop.h"
#include "kit/unique_fd.h"
#include "protocol/processes.h"
#include "sys/process_requests.h"

namespace solibre::display {

/// What every worker is sent after `hello` (R28): the theme's text in a sealed
/// memfd, the scale in 1/256 and the font files, in `FontFiles` order.
struct ThemeParcel {
  kit::UniqueFd text;
  std::uint32_t bytes = 0;
  std::uint32_t scale = 0;
  std::vector<kit::UniqueFd> fonts;
};

/// Seals `text` against writes and keeps the fonts: `E2BIG` for text of more
/// than 64 KiB, `EINVAL` for none, or for no font or more than 8, which the
/// `theme` message can't carry, or the errno of the memfd.
[[nodiscard]] std::expected<ThemeParcel, int> MakeThemeParcel(
    std::string_view text, std::uint32_t scale,
    std::vector<kit::UniqueFd> fonts);

/// Where the channels write and remove files.
struct RuntimePlaces {
  std::string workers_folder;  // the workers' reconnect sockets (R47)
  std::string record_folder;   // the folder of `core/windows` (R43)
  std::string record_file;     // its name
  std::string apps_file;       // the name of `core/apps` (desktop R21)
};

class WorkerChannels final : public CoreOutput, public PixelMapper {
 public:
  /// The most packets taken from one worker's channel for one readiness
  /// (R35).
  static constexpr int kBatch = 64;

  WorkerChannels(ProcessRequests &helper, kit::EventLoop &loop,
                 ThemeParcel parcel, RuntimePlaces places);

  /// Where what workers send goes. Set before the loop runs.
  void SetEvents(WorkerEvents &events) { events_ = &events; }
  /// Called after each channel is served, for the composition to draw what
  /// that changed.
  void SetAfter(std::function<void()> after) { after_ = std::move(after); }

  /// Keeps the app's connection, the core's own copy (R18).
  void Adopt(AppId app, kit::UniqueFd connection);

  /// Takes up to `kBatch` packets from the worker's channel, giving each to
  /// the events; one that ends or that the decoder refuses closes it.
  void OnReadable(WorkerId id);

  [[nodiscard]] std::size_t AppCount() const { return apps_.size(); }
  [[nodiscard]] std::size_t ChannelCount() const { return channels_.size(); }

  // CoreOutput.
  bool Send(WorkerId worker, const CoreMessage &message) override;
  void SendTheme(WorkerId worker,
                 protocol::worker::ThemeVariant variant) override;
  std::expected<void, int> StartWorker(AppId app, WorkerId worker) override;
  void Request(ProcessPurpose purpose,
               const protocol::processes::Signal &signal) override;
  std::expected<void, int> StartTestClient(std::size_t entry,
                                           const std::string &title) override;
  std::expected<void, int> StartBundle(AppId app, std::size_t index,
                                       const FoundApp &found) override;
  std::expected<void, int> StartDesktop(AppId app) override;
  bool WriteAppsRecord(const std::string &text) override;
  void CloseApp(AppId app) override { apps_.erase(app); }
  void CloseChannel(WorkerId worker) override;
  void RemoveReconnectSocket(std::int32_t pid) override;
  void Print(const std::string &line) override;
  bool WriteRecord(const std::string &text) override;
  [[nodiscard]] std::string Reason(int error) const override;

  // PixelMapper.
  [[nodiscard]] std::expected<std::unique_ptr<PixelLease>, std::string> Map(
      protocol::worker::Memfd &&buffer, const PixelSize &size) override;

 private:
  /// Makes the connection of `app`: the core keeps one end and gives the
  /// other, which the process takes as its descriptor 3 (desktop R7).
  std::expected<kit::UniqueFd, int> MakeConnection(AppId app);

  /// Takes packets from the channel `fd` of the worker, up to the batch.
  void Serve(WorkerId id, int fd);

  ProcessRequests *helper_;
  kit::EventLoop *loop_;
  WorkerEvents *events_ = nullptr;
  std::function<void()> after_;
  ThemeParcel parcel_;
  RuntimePlaces places_;
  std::map<AppId, kit::UniqueFd> apps_;
  std::map<WorkerId, kit::UniqueFd> channels_;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_CORE_SYS_WORKER_CHANNELS_H_
