// What the tests of the C interface share: a context over a fake tree, a
// device that unrefs itself, and the errno a failing call sets.
#ifndef SOLIBRE_UDEV_TESTS_API_SUPPORT_H_
#define SOLIBRE_UDEV_TESTS_API_SUPPORT_H_

#include <cerrno>
#include <string>
#include <string_view>

#include "api/handles.h"
#include "fake_tree.h"
#include "libudev.h"

namespace solibre::udev {

/// A device the case owns: it gives up its reference when it goes out of
/// scope. A null device is fine; libudev's unref accepts it.
class ScopedDevice {
 public:
  explicit ScopedDevice(udev_device *device) : device_(device) {}
  ~ScopedDevice() { udev_device_unref(device_); }
  ScopedDevice(const ScopedDevice &) = delete;
  ScopedDevice &operator=(const ScopedDevice &) = delete;
  ScopedDevice(ScopedDevice &&) = delete;
  ScopedDevice &operator=(ScopedDevice &&) = delete;

  // The device is passed to every libudev function by this conversion.
  // NOLINTNEXTLINE(google-explicit-constructor,hicpp-explicit-conversions)
  operator udev_device *() const { return device_; }

  /// Hands the reference over to the caller.
  [[nodiscard]] udev_device *Release() {
    udev_device *device = device_;
    device_ = nullptr;
    return device;
  }

 private:
  udev_device *device_;
};

/// A context over the tree, which the case makes and releases.
class Session {
 public:
  explicit Session(const Tree &tree)
      : tree_(tree), context_(MakeContext(tree.Root(), "/dev")) {}
  ~Session() { udev_unref(context_); }
  Session(const Session &) = delete;
  Session &operator=(const Session &) = delete;
  Session(Session &&) = delete;
  Session &operator=(Session &&) = delete;

  [[nodiscard]] ::udev *Context() const { return context_; }

  /// The device at `relative` beneath the root, null with errno set if none.
  [[nodiscard]] udev_device *OpenRaw(std::string_view relative) const {
    const std::string path = tree_.Root() + "/" + std::string(relative);
    return udev_device_new_from_syspath(context_, path.c_str());
  }
  /// The same device, released when the case ends.
  [[nodiscard]] ScopedDevice Open(std::string_view relative) const {
    return ScopedDevice(OpenRaw(relative));
  }

 private:
  const Tree &tree_;
  ::udev *context_;
};

/// The errno a call sets when it returns null, or 0 when it returns
/// something.
template <typename Call>
int NullSetsErrno(Call call) {
  errno = 0;
  return call() == nullptr ? errno : 0;
}

}  // namespace solibre::udev

#endif  // SOLIBRE_UDEV_TESTS_API_SUPPORT_H_
