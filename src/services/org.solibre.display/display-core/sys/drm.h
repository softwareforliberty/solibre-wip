// The DRM/KMS edge: reads a screen's connectors, sets a mode with two dumb
// buffers, and presents a buffer with an atomic commit and its damage (R10,
// R11, R27, R30). Left out of the coverage floor: the smoke test proves it
// on the real device.
#ifndef SOLIBRE_DISPLAY_DISPLAY_CORE_SYS_DRM_H_
#define SOLIBRE_DISPLAY_DISPLAY_CORE_SYS_DRM_H_

#include <drm/drm_mode.h>

#include <cstddef>
#include <cstdint>
#include <expected>
#include <vector>

#include "core/output.h"
#include "drawing/draw_list.h"
#include "drawing/geometry.h"

namespace solibre::display {

struct AtomicRequest;

class Screen {
 public:
  /// Reads the connectors and modes of the DRM device `fd` and whether it
  /// holds master. The descriptor is the caller's, which keeps it open for
  /// the `Screen`'s life. The errno on a failure.
  static std::expected<Screen, int> Read(int fd);

  Screen(const Screen &) = delete;
  Screen &operator=(const Screen &) = delete;
  Screen(Screen &&other) noexcept;
  Screen &operator=(Screen &&) = delete;
  ~Screen();

  /// What the kernel said at `Read`.
  [[nodiscard]] const ScreenInfo &Info() const;

  /// Takes the connector's mode, makes `Session::kBuffers` dumb buffers of its
  /// size (each created, mapped and given a framebuffer as XRGB8888), checks
  /// the mode blob, clears buffer 0 and shows it with a blocking modeset
  /// commit, so the kernel refusing the mode fails here. The errno on a
  /// failure.
  std::expected<void, int> Start(std::size_t connector, std::size_t mode);

  /// Buffer `index`, below `Session::kBuffers`, as pixels to draw into.
  [[nodiscard]] PixelTarget Target(std::size_t index) const;

  /// Shows buffer `index` with a non-blocking atomic commit that carries
  /// `kernel` as the plane's damage clips and asks for a flip event. The
  /// errno on a failure.
  std::expected<void, int> Present(std::size_t index, const Region &kernel);

  /// Takes the events the kernel has queued, and gives how many were flips.
  [[nodiscard]] int ReadEvents() const;

 private:
  struct Connector {
    std::uint32_t id = 0;
    std::vector<std::uint32_t> encoders;
    std::vector<drm_mode_modeinfo> modes;
  };
  struct Buffer {
    std::uint32_t handle = 0;
    std::uint32_t framebuffer = 0;
    std::uint32_t pitch = 0;
    std::uint64_t size = 0;
    void *memory = nullptr;
  };
  // The ids of the properties a commit sets, found once at `Start`.
  struct Properties {
    std::uint32_t connector_crtc = 0;
    std::uint32_t crtc_mode = 0;
    std::uint32_t crtc_active = 0;
    std::uint32_t plane_fb = 0;
    std::uint32_t plane_crtc = 0;
    std::uint32_t plane_src_x = 0;
    std::uint32_t plane_src_y = 0;
    std::uint32_t plane_src_w = 0;
    std::uint32_t plane_src_h = 0;
    std::uint32_t plane_crtc_x = 0;
    std::uint32_t plane_crtc_y = 0;
    std::uint32_t plane_crtc_w = 0;
    std::uint32_t plane_crtc_h = 0;
    std::uint32_t plane_damage = 0;  // 0 when the plane has no damage clips
  };

  explicit Screen(int fd) : fd_(fd) {}

  std::expected<std::size_t, int> PickCrtc(const Connector &chosen);
  std::expected<void, int> MakeBuffers();
  [[nodiscard]] std::expected<void, int> SetNonBlocking() const;
  void AddPlane(AtomicRequest &request, std::size_t index) const;
  std::uint32_t AddDamage(AtomicRequest &request, const Region &kernel) const;
  std::expected<void, int> ChoosePlane(std::size_t crtc_index);
  std::expected<void, int> FindProperties();
  std::expected<void, int> MakeBuffer(Buffer &buffer) const;
  std::expected<void, int> Commit(std::size_t index, const Region &kernel,
                                  bool modeset);
  void Release();

  int fd_ = -1;
  ScreenInfo info_;
  std::vector<Connector> connectors_;
  std::vector<std::uint32_t> crtcs_;
  std::uint32_t connector_ = 0;
  std::uint32_t crtc_ = 0;
  std::uint32_t plane_ = 0;
  drm_mode_modeinfo mode_{};
  std::uint32_t mode_blob_ = 0;
  Properties properties_;
  std::vector<Buffer> buffers_;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_CORE_SYS_DRM_H_
