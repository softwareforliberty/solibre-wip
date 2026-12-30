// The DRM edge's system calls.
#include "sys/drm.h"

#include <drm/drm.h>
#include <drm/drm_fourcc.h>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>

#include <array>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include "core/session.h"

namespace solibre::display {

// The kernel's ioctls take addresses as 64-bit integers, and a variable
// number of arguments through `ioctl`.
// NOLINTBEGIN(cppcoreguidelines-pro-type-reinterpret-cast,cppcoreguidelines-pro-type-vararg,hicpp-vararg,cppcoreguidelines-pro-bounds-pointer-arithmetic,cppcoreguidelines-pro-bounds-array-to-pointer-decay,cppcoreguidelines-pro-type-member-init,hicpp-member-init,misc-include-cleaner)

namespace {

// The `type` property's value of a primary plane, as the kernel's
// `enum drm_plane_type` has it.
constexpr std::uint64_t kPlaneTypePrimary = 1;
constexpr std::uint32_t kBitsPerPixel = 32;
constexpr std::uint32_t kBytesPerPixel = 4;
constexpr int kFixedPointShift = 16;
constexpr std::uint32_t kConnected = 1;
constexpr std::size_t kEventBytes = 1024;
// A mask holds one bit for each of the first 32 CRTCs.
constexpr std::size_t kMaskBits = 32;

// Whether the CRTC at `index` is in a mask of possible CRTCs.
bool CanDrive(std::uint32_t mask, std::size_t index) {
  return index < kMaskBits && ((mask >> index) & 1U) != 0;
}

// The type `ioctl` takes its request as: `int` in musl, `unsigned long` in
// glibc, which the tests are built with. The device helper's
// `sys/device_ops.cc` has the same lines, as the two programs share only
// `shared/`; keep them alike.
template <typename Request>
[[maybe_unused]] Request RequestTypeOf(int (*)(int, Request, ...));
using IoctlRequest = decltype(RequestTypeOf(&::ioctl));

/// `ioctl`, taken up again after a signal, as libdrm's `drmIoctl` does.
// The kernel writes its answer through `argument`, which the lint cannot see
// through ioctl's variadic declaration.
// NOLINTNEXTLINE(misc-const-correctness)
int Ioctl(int fd, unsigned request, void *argument) {
  const auto number = static_cast<IoctlRequest>(request);
  int result = ::ioctl(fd, number, argument);
  while (result < 0 && (errno == EINTR || errno == EAGAIN)) {
    result = ::ioctl(fd, number, argument);
  }
  return result;
}

std::uint64_t Address(const void *pointer) {
  return reinterpret_cast<std::uint64_t>(pointer);
}

/// A property of a DRM object, found by name.
struct Property {
  std::uint32_t id = 0;
  std::uint64_t value = 0;
};

std::optional<Property> FindProperty(int fd, std::uint32_t object,
                                     std::uint32_t type, const char *name) {
  drm_mode_obj_get_properties get{};
  get.obj_id = object;
  get.obj_type = type;
  if (Ioctl(fd, DRM_IOCTL_MODE_OBJ_GETPROPERTIES, &get) < 0) {
    return std::nullopt;
  }
  std::vector<std::uint32_t> ids(get.count_props);
  std::vector<std::uint64_t> values(get.count_props);
  get.props_ptr = Address(ids.data());
  get.prop_values_ptr = Address(values.data());
  if (Ioctl(fd, DRM_IOCTL_MODE_OBJ_GETPROPERTIES, &get) < 0) {
    return std::nullopt;
  }
  for (std::size_t i = 0; i < ids.size() && i < get.count_props; ++i) {
    drm_mode_get_property property{};
    property.prop_id = ids[i];
    if (Ioctl(fd, DRM_IOCTL_MODE_GETPROPERTY, &property) == 0 &&
        std::strcmp(property.name, name) == 0) {
      return Property{.id = ids[i], .value = values[i]};
    }
  }
  return std::nullopt;
}

std::expected<std::uint32_t, int> CreateBlob(int fd, const void *data,
                                             std::size_t size) {
  drm_mode_create_blob blob{};
  blob.data = Address(data);
  blob.length = static_cast<std::uint32_t>(size);
  if (Ioctl(fd, DRM_IOCTL_MODE_CREATEPROPBLOB, &blob) < 0) {
    return std::unexpected(errno);
  }
  return blob.blob_id;
}

void DestroyBlob(int fd, std::uint32_t id) {
  drm_mode_destroy_blob blob{};
  blob.blob_id = id;
  Ioctl(fd, DRM_IOCTL_MODE_DESTROYPROPBLOB, &blob);
}

/// Whether the descriptor holds DRM master: authenticating a magic number is
/// refused with `EACCES` for a client that doesn't.
bool HoldsMaster(int fd) {
  drm_auth auth{};
  if (Ioctl(fd, DRM_IOCTL_AUTH_MAGIC, &auth) < 0) {
    return errno != EACCES;
  }
  return true;
}

// The ids a card lists, read in two calls, the first for how many.
struct Resources {
  std::vector<std::uint32_t> crtcs;
  std::vector<std::uint32_t> connectors;
};

std::expected<Resources, int> ReadResources(int fd) {
  drm_mode_card_res counts{};
  if (Ioctl(fd, DRM_IOCTL_MODE_GETRESOURCES, &counts) < 0) {
    return std::unexpected(errno);
  }
  Resources resources;
  resources.crtcs.resize(counts.count_crtcs);
  resources.connectors.resize(counts.count_connectors);
  drm_mode_card_res res{};
  res.count_crtcs = counts.count_crtcs;
  res.count_connectors = counts.count_connectors;
  res.crtc_id_ptr = Address(resources.crtcs.data());
  res.connector_id_ptr = Address(resources.connectors.data());
  if (Ioctl(fd, DRM_IOCTL_MODE_GETRESOURCES, &res) < 0) {
    return std::unexpected(errno);
  }
  return resources;
}

}  // namespace

std::expected<Screen, int> Screen::Read(int fd) {
  drm_set_client_cap universal{};
  universal.capability = DRM_CLIENT_CAP_UNIVERSAL_PLANES;
  universal.value = 1;
  drm_set_client_cap atomic{};
  atomic.capability = DRM_CLIENT_CAP_ATOMIC;
  atomic.value = 1;
  if (Ioctl(fd, DRM_IOCTL_SET_CLIENT_CAP, &universal) < 0 ||
      Ioctl(fd, DRM_IOCTL_SET_CLIENT_CAP, &atomic) < 0) {
    return std::unexpected(errno);
  }
  auto resources = ReadResources(fd);
  if (!resources) {
    return std::unexpected(resources.error());
  }
  Screen screen(fd);
  screen.info_.holds_master = HoldsMaster(fd);
  screen.crtcs_ = std::move(resources->crtcs);
  for (const std::uint32_t id : resources->connectors) {
    drm_mode_get_connector counts{};
    counts.connector_id = id;
    if (Ioctl(fd, DRM_IOCTL_MODE_GETCONNECTOR, &counts) < 0) {
      return std::unexpected(errno);
    }
    Connector connector;
    connector.id = id;
    connector.modes.resize(counts.count_modes);
    connector.encoders.resize(counts.count_encoders);
    drm_mode_get_connector get{};
    get.connector_id = id;
    get.count_modes = counts.count_modes;
    get.count_encoders = counts.count_encoders;
    get.modes_ptr = Address(connector.modes.data());
    get.encoders_ptr = Address(connector.encoders.data());
    if (Ioctl(fd, DRM_IOCTL_MODE_GETCONNECTOR, &get) < 0) {
      return std::unexpected(errno);
    }
    ConnectorInfo info;
    info.connected = get.connection == kConnected;
    for (const drm_mode_modeinfo &mode : connector.modes) {
      info.modes.push_back(
          {.width = mode.hdisplay,
           .height = mode.vdisplay,
           .preferred = (mode.type & DRM_MODE_TYPE_PREFERRED) != 0});
    }
    screen.info_.connectors.push_back(std::move(info));
    screen.connectors_.push_back(std::move(connector));
  }
  return screen;
}

const ScreenInfo &Screen::Info() const { return info_; }

Screen::Screen(Screen &&other) noexcept
    : fd_(std::exchange(other.fd_, -1)),
      info_(std::move(other.info_)),
      connectors_(std::move(other.connectors_)),
      crtcs_(std::move(other.crtcs_)),
      connector_(other.connector_),
      crtc_(other.crtc_),
      plane_(other.plane_),
      mode_(other.mode_),
      mode_blob_(std::exchange(other.mode_blob_, 0)),
      properties_(other.properties_),
      buffers_(std::move(other.buffers_)) {
  other.buffers_.clear();
}

Screen::~Screen() { Release(); }

void Screen::Release() {
  if (fd_ < 0) {
    return;
  }
  for (const Buffer &buffer : buffers_) {
    if (buffer.memory != nullptr) {
      ::munmap(buffer.memory, buffer.size);
    }
    if (buffer.framebuffer != 0) {
      std::uint32_t id = buffer.framebuffer;
      Ioctl(fd_, DRM_IOCTL_MODE_RMFB, &id);
    }
    if (buffer.handle != 0) {
      drm_mode_destroy_dumb destroy{};
      destroy.handle = buffer.handle;
      Ioctl(fd_, DRM_IOCTL_MODE_DESTROY_DUMB, &destroy);
    }
  }
  buffers_.clear();
  if (mode_blob_ != 0) {
    DestroyBlob(fd_, mode_blob_);
    mode_blob_ = 0;
  }
}

std::expected<void, int> Screen::ChoosePlane(std::size_t crtc_index) {
  drm_mode_get_plane_res counts{};
  if (Ioctl(fd_, DRM_IOCTL_MODE_GETPLANERESOURCES, &counts) < 0) {
    return std::unexpected(errno);
  }
  std::vector<std::uint32_t> planes(counts.count_planes);
  drm_mode_get_plane_res res{};
  res.count_planes = counts.count_planes;
  res.plane_id_ptr = Address(planes.data());
  if (Ioctl(fd_, DRM_IOCTL_MODE_GETPLANERESOURCES, &res) < 0) {
    return std::unexpected(errno);
  }
  for (const std::uint32_t id : planes) {
    drm_mode_get_plane plane{};
    plane.plane_id = id;
    if (Ioctl(fd_, DRM_IOCTL_MODE_GETPLANE, &plane) < 0 ||
        !CanDrive(plane.possible_crtcs, crtc_index)) {
      continue;
    }
    // The primary plane, whatever order the kernel lists them in: a cursor or
    // an overlay can take a framebuffer too.
    const auto type = FindProperty(fd_, id, DRM_MODE_OBJECT_PLANE, "type");
    if (type && type->value == kPlaneTypePrimary) {
      plane_ = id;
      return {};
    }
  }
  return std::unexpected(ENODEV);
}

std::expected<void, int> Screen::FindProperties() {
  struct Wanted {
    std::uint32_t *slot;
    std::uint32_t object;
    std::uint32_t type;
    const char *name;
  };
  // A table, one property a row, of Wanted's members in order.
  // NOLINTBEGIN(modernize-use-designated-initializers)
  const std::array required = std::to_array<Wanted>({
      {&properties_.connector_crtc, connector_, DRM_MODE_OBJECT_CONNECTOR,
       "CRTC_ID"},
      {&properties_.crtc_mode, crtc_, DRM_MODE_OBJECT_CRTC, "MODE_ID"},
      {&properties_.crtc_active, crtc_, DRM_MODE_OBJECT_CRTC, "ACTIVE"},
      {&properties_.plane_fb, plane_, DRM_MODE_OBJECT_PLANE, "FB_ID"},
      {&properties_.plane_crtc, plane_, DRM_MODE_OBJECT_PLANE, "CRTC_ID"},
      {&properties_.plane_src_x, plane_, DRM_MODE_OBJECT_PLANE, "SRC_X"},
      {&properties_.plane_src_y, plane_, DRM_MODE_OBJECT_PLANE, "SRC_Y"},
      {&properties_.plane_src_w, plane_, DRM_MODE_OBJECT_PLANE, "SRC_W"},
      {&properties_.plane_src_h, plane_, DRM_MODE_OBJECT_PLANE, "SRC_H"},
      {&properties_.plane_crtc_x, plane_, DRM_MODE_OBJECT_PLANE, "CRTC_X"},
      {&properties_.plane_crtc_y, plane_, DRM_MODE_OBJECT_PLANE, "CRTC_Y"},
      {&properties_.plane_crtc_w, plane_, DRM_MODE_OBJECT_PLANE, "CRTC_W"},
      {&properties_.plane_crtc_h, plane_, DRM_MODE_OBJECT_PLANE, "CRTC_H"},
  });
  // NOLINTEND(modernize-use-designated-initializers)
  for (const Wanted &entry : required) {
    const auto found = FindProperty(fd_, entry.object, entry.type, entry.name);
    if (!found) {
      return std::unexpected(ENOENT);
    }
    *entry.slot = found->id;
  }
  // A plane without damage clips is redrawn whole by the kernel; that's all.
  const auto damage =
      FindProperty(fd_, plane_, DRM_MODE_OBJECT_PLANE, "FB_DAMAGE_CLIPS");
  properties_.plane_damage = damage ? damage->id : 0;
  return {};
}

std::expected<void, int> Screen::MakeBuffer(Buffer &buffer) const {
  drm_mode_create_dumb create{};
  create.width = mode_.hdisplay;
  create.height = mode_.vdisplay;
  create.bpp = kBitsPerPixel;
  if (Ioctl(fd_, DRM_IOCTL_MODE_CREATE_DUMB, &create) < 0) {
    return std::unexpected(errno);
  }
  buffer.handle = create.handle;
  buffer.pitch = create.pitch;
  buffer.size = create.size;
  drm_mode_map_dumb map{};
  map.handle = create.handle;
  if (Ioctl(fd_, DRM_IOCTL_MODE_MAP_DUMB, &map) < 0) {
    return std::unexpected(errno);
  }
  void *const memory = ::mmap(nullptr, create.size, PROT_READ | PROT_WRITE,
                              MAP_SHARED, fd_, static_cast<off_t>(map.offset));
  if (memory == MAP_FAILED) {
    return std::unexpected(errno);
  }
  buffer.memory = memory;
  drm_mode_fb_cmd2 add{};
  add.width = create.width;
  add.height = create.height;
  add.pixel_format = DRM_FORMAT_XRGB8888;
  add.handles[0] = create.handle;
  add.pitches[0] = create.pitch;
  if (Ioctl(fd_, DRM_IOCTL_MODE_ADDFB2, &add) < 0) {
    return std::unexpected(errno);
  }
  buffer.framebuffer = add.fb_id;
  return {};
}

std::expected<std::size_t, int> Screen::PickCrtc(const Connector &chosen) {
  // The first CRTC any of the connector's encoders can drive.
  for (const std::uint32_t id : chosen.encoders) {
    drm_mode_get_encoder encoder{};
    encoder.encoder_id = id;
    if (Ioctl(fd_, DRM_IOCTL_MODE_GETENCODER, &encoder) < 0) {
      return std::unexpected(errno);
    }
    for (std::size_t i = 0; i < crtcs_.size(); ++i) {
      if (CanDrive(encoder.possible_crtcs, i)) {
        return i;
      }
    }
  }
  return std::unexpected(ENODEV);
}

std::expected<void, int> Screen::MakeBuffers() {
  buffers_.resize(Session::kBuffers);
  for (Buffer &buffer : buffers_) {
    if (auto made = MakeBuffer(buffer); !made) {
      return made;
    }
  }
  // A new buffer is zeroed before its first frame (R26).
  std::memset(buffers_[0].memory, 0, buffers_[0].size);
  return {};
}

std::expected<void, int> Screen::Start(std::size_t connector,
                                       std::size_t mode) {
  if (connector >= connectors_.size() ||
      mode >= connectors_[connector].modes.size()) {
    return std::unexpected(EINVAL);
  }
  const Connector &chosen = connectors_[connector];
  mode_ = chosen.modes[mode];
  connector_ = chosen.id;
  const auto crtc_index = PickCrtc(chosen);
  if (!crtc_index) {
    return std::unexpected(crtc_index.error());
  }
  crtc_ = crtcs_[*crtc_index];
  if (auto plane = ChoosePlane(*crtc_index); !plane) {
    return plane;
  }
  if (auto found = FindProperties(); !found) {
    return found;
  }
  const auto blob = CreateBlob(fd_, &mode_, sizeof(mode_));
  if (!blob) {
    return std::unexpected(blob.error());
  }
  mode_blob_ = *blob;
  if (auto made = MakeBuffers(); !made) {
    return made;
  }
  // Buffer 0 is shown cleared with a blocking modeset, so the kernel refusing
  // the mode fails here; every later commit is non-blocking.
  if (auto shown = Commit(0, Region(), true); !shown) {
    return shown;
  }
  return SetNonBlocking();
}

// Makes the device's descriptor non-blocking, so that reading its events never
// waits.
std::expected<void, int> Screen::SetNonBlocking() const {
  const int flags = ::fcntl(fd_, F_GETFL);
  if (flags < 0 || ::fcntl(fd_, F_SETFL, flags | O_NONBLOCK) < 0) {
    return std::unexpected(errno);
  }
  return {};
}

PixelTarget Screen::Target(std::size_t index) const {
  const Buffer &buffer = buffers_[index];
  return {.pixels = std::span<std::uint32_t>(
              static_cast<std::uint32_t *>(buffer.memory),
              buffer.size / kBytesPerPixel),
          .width = mode_.hdisplay,
          .height = mode_.vdisplay,
          .stride = static_cast<int>(buffer.pitch / kBytesPerPixel)};
}

std::expected<void, int> Screen::Present(std::size_t index,
                                         const Region &kernel) {
  return Commit(index, kernel, false);
}

// The properties of one commit, in the groups the atomic ioctl takes: for each
// object, how many properties and their ids and values.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value that the ioctl reads through its members.
struct AtomicRequest {
  std::vector<std::uint32_t> objects;
  std::vector<std::uint32_t> counts;
  std::vector<std::uint32_t> properties;
  std::vector<std::uint64_t> values;

  void Begin(std::uint32_t object) {
    objects.push_back(object);
    counts.push_back(0);
  }
  void Set(std::uint32_t property, std::uint64_t value) {
    properties.push_back(property);
    values.push_back(value);
    ++counts.back();
  }
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

void Screen::AddPlane(AtomicRequest &request, std::size_t index) const {
  request.Begin(plane_);
  request.Set(properties_.plane_fb, buffers_[index].framebuffer);
  request.Set(properties_.plane_crtc, crtc_);
  request.Set(properties_.plane_src_x, 0);
  request.Set(properties_.plane_src_y, 0);
  request.Set(properties_.plane_src_w,
              static_cast<std::uint64_t>(mode_.hdisplay) << kFixedPointShift);
  request.Set(properties_.plane_src_h,
              static_cast<std::uint64_t>(mode_.vdisplay) << kFixedPointShift);
  request.Set(properties_.plane_crtc_x, 0);
  request.Set(properties_.plane_crtc_y, 0);
  request.Set(properties_.plane_crtc_w, mode_.hdisplay);
  request.Set(properties_.plane_crtc_h, mode_.vdisplay);
}

// Adds the damage clips of `kernel` as a blob; the blob's id, or 0 when there
// are none or the kernel has no damage property.
std::uint32_t Screen::AddDamage(AtomicRequest &request,
                                const Region &kernel) const {
  std::vector<drm_mode_rect> clips;
  for (const PixelRect &rect : kernel.Rects()) {
    clips.push_back(
        {.x1 = rect.x, .y1 = rect.y, .x2 = rect.Right(), .y2 = rect.Bottom()});
  }
  if (clips.empty() || properties_.plane_damage == 0) {
    return 0;
  }
  const auto blob =
      CreateBlob(fd_, clips.data(), clips.size() * sizeof(drm_mode_rect));
  if (!blob) {
    return 0;
  }
  request.Set(properties_.plane_damage, *blob);
  return *blob;
}

std::expected<void, int> Screen::Commit(std::size_t index, const Region &kernel,
                                        bool modeset) {
  AtomicRequest request;
  if (modeset) {
    request.Begin(connector_);
    request.Set(properties_.connector_crtc, crtc_);
    request.Begin(crtc_);
    request.Set(properties_.crtc_mode, mode_blob_);
    request.Set(properties_.crtc_active, 1);
  }
  AddPlane(request, index);
  const std::uint32_t damage_blob = AddDamage(request, kernel);
  drm_mode_atomic atomic{};
  atomic.flags = modeset
                     ? DRM_MODE_ATOMIC_ALLOW_MODESET
                     : (DRM_MODE_PAGE_FLIP_EVENT | DRM_MODE_ATOMIC_NONBLOCK);
  atomic.count_objs = static_cast<std::uint32_t>(request.objects.size());
  atomic.objs_ptr = Address(request.objects.data());
  atomic.count_props_ptr = Address(request.counts.data());
  atomic.props_ptr = Address(request.properties.data());
  atomic.prop_values_ptr = Address(request.values.data());
  const int result = Ioctl(fd_, DRM_IOCTL_MODE_ATOMIC, &atomic);
  const int error = errno;
  if (damage_blob != 0) {
    DestroyBlob(fd_, damage_blob);
  }
  if (result < 0) {
    return std::unexpected(error);
  }
  return {};
}

int Screen::ReadEvents() const {
  int flips = 0;
  alignas(drm_event) std::array<char, kEventBytes> bytes{};
  while (true) {
    const ssize_t got = ::read(fd_, bytes.data(), bytes.size());
    if (got <= 0) {
      break;
    }
    std::size_t at = 0;
    while (at + sizeof(drm_event) <= static_cast<std::size_t>(got)) {
      drm_event event{};
      std::memcpy(&event, bytes.data() + at, sizeof(event));
      if (event.type == DRM_EVENT_FLIP_COMPLETE) {
        ++flips;
      }
      if (event.length == 0) {
        break;
      }
      at += event.length;
    }
  }
  return flips;
}

// NOLINTEND(cppcoreguidelines-pro-type-reinterpret-cast,cppcoreguidelines-pro-type-vararg,hicpp-vararg,cppcoreguidelines-pro-bounds-pointer-arithmetic,cppcoreguidelines-pro-bounds-array-to-pointer-decay,cppcoreguidelines-pro-type-member-init,hicpp-member-init,misc-include-cleaner)

}  // namespace solibre::display
