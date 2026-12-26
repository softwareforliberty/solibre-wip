// The worker's port to the system (R21, R26, R28, R33): its messages to the
// core and the app, the memory the core and the app send, the fonts and the
// buffers it draws into. It composes `CoreChannel`, `Buffers` and
// `DescriptorFonts`; it decides no rule of the protocol.
#ifndef SOLIBRE_DISPLAY_DISPLAY_WORKER_SYS_OUTPUT_H_
#define SOLIBRE_DISPLAY_DISPLAY_WORKER_SYS_OUTPUT_H_

#include <expected>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "core/worker_output.h"
#include "kit/unique_fd.h"
#include "render/cpu_renderer.h"
#include "sys/buffers.h"
#include "sys/core_channel.h"
#include "text/descriptor_fonts.h"
#include "text/fonts.h"

namespace solibre::display {

class Output final : public WorkerOutput {
 public:
  /// Sends to the app on `app`, which this owns, to the core on `core`, and
  /// keeps buffers in `buffers`; the last two outlive this.
  Output(kit::UniqueFd app, CoreChannel &core, Buffers &buffers)
      : app_(std::move(app)), core_(&core), buffers_(&buffers) {}

  std::expected<bool, std::string> ToCore(
      const ToCoreMessage &message) override;
  [[nodiscard]] bool ToApp(const protocol::app::FromWorker &message) override;
  [[nodiscard]] bool ToApp(
      const protocol::app::AreaEditedOut &message) override;
  [[nodiscard]] std::expected<protocol::app::Memfd, int> SealAreaText(
      const scene::TextRope &text) override;
  [[nodiscard]] std::expected<std::string, std::string> MapText(
      protocol::worker::Memfd &&text) override;
  [[nodiscard]] std::expected<SurfacePixels, std::string> MapPixels(
      protocol::app::Memfd &&pixels, int width, int height,
      int stride) override;
  [[nodiscard]] std::expected<MappedText, std::string> MapAreaText(
      protocol::app::Memfd &&text) override;
  [[nodiscard]] std::expected<void, std::string> UseTheme(
      const Theme &theme, double scale,
      std::vector<kit::UniqueFd> &&fonts) override;
  [[nodiscard]] bool SendTheme(std::string_view text,
                               protocol::app::ThemeVariant variant) override;
  [[nodiscard]] TextShaper &Shaper() override;
  [[nodiscard]] std::expected<BufferId, int> MakeBuffer(int width,
                                                        int height) override;
  void SendBuffer(BufferId buffer, WindowId window) override;
  void DropBuffer(BufferId buffer) override;
  void Draw(BufferId buffer, const DrawList &list,
            const Region &region) override;
  [[nodiscard]] std::int64_t Now() override;
  void Exit(int status) override { exit_ = status; }

  /// The app's descriptor, for the loop to watch; -1 once the app is gone.
  [[nodiscard]] int AppFd() const { return app_.Get(); }
  /// The app is gone (R31): its descriptor is closed and what is sent to it
  /// after is dropped.
  void DropApp() { app_.Reset(); }

  /// The status the worker asked to end with, once it has.
  [[nodiscard]] std::optional<int> ExitStatus() const { return exit_; }

 private:
  /// Sends the packet to the app, as `ToApp` says.
  bool SendToApp(const std::optional<Outgoing> &packet);

  kit::UniqueFd app_;
  CoreChannel *core_;
  Buffers *buffers_;
  CpuRenderer renderer_;
  // The files outlive the fonts that read them.
  std::unique_ptr<DescriptorFonts> files_;
  std::optional<Fonts> fonts_;
  std::optional<int> exit_;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_WORKER_SYS_OUTPUT_H_
