// A watch on a descriptor of the app (toolkit-parts R17).
#ifndef SOLIBRE_TOOLKIT_DESCRIPTOR_WATCH_H_
#define SOLIBRE_TOOLKIT_DESCRIPTOR_WATCH_H_

#include <cstdint>
#include <memory>

#include <solibre/toolkit/export.h>

namespace solibre::toolkit {

class Application;

namespace detail {
class Watches;
}  // namespace detail

/// What `Application::Watch` gives: the watch lasts as long as this does.
/// Destroying it, which a handler may do to its own watch, ends the watch; it
/// does nothing once the application has gone. It never closes the descriptor,
/// which its owner still holds, and which must outlive the watch: the
/// `OwnedFd` given to `Watch`, or whatever owns the `int` given to it.
class SOLIBRE_TOOLKIT_EXPORT DescriptorWatch {
 public:
  DescriptorWatch(const DescriptorWatch &) = delete;
  DescriptorWatch &operator=(const DescriptorWatch &) = delete;
  /// Takes `other`'s watch, which then watches nothing.
  DescriptorWatch(DescriptorWatch &&other) noexcept;
  /// Ends this watch, then takes `other`'s, which then watches nothing.
  DescriptorWatch &operator=(DescriptorWatch &&other) noexcept;
  /// Ends the watch.
  ~DescriptorWatch();

 private:
  friend class Application;

  DescriptorWatch(std::weak_ptr<detail::Watches> watches, std::uint32_t id);
  // Ends the watch, once.
  void End();

  std::weak_ptr<detail::Watches> watches_;
  std::uint32_t id_ = 0;
};

}  // namespace solibre::toolkit

#endif  // SOLIBRE_TOOLKIT_DESCRIPTOR_WATCH_H_
