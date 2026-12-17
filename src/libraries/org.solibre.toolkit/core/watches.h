// The descriptors the app watches (toolkit-parts R17): the set and its checks,
// and the handlers it runs for the ones the platform found ready. It reads no
// descriptor and makes no call to the system: the platform polls.
#ifndef SOLIBRE_TOOLKIT_CORE_WATCHES_H_
#define SOLIBRE_TOOLKIT_CORE_WATCHES_H_

#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <vector>

#include <solibre/toolkit/error.h>

namespace solibre::toolkit::detail {

class Watches {
 public:
  /// The most descriptors watched at once.
  static constexpr std::size_t kMost = 64;

  /// What names one watch.
  using Id = std::uint32_t;

  /// Watches `descriptor`, calling `on_readable` for it, and gives the watch.
  /// `Error::kOutOfRange` for a descriptor that is not open (below 0) or is
  /// watched already, and `Error::kLimit` for a 65th watch; nothing is watched
  /// then.
  [[nodiscard]] std::expected<Id, Error> Add(int descriptor,
                                             std::function<void()> on_readable);

  /// Ends the watch `id`, which does nothing for one that has ended already.
  void Remove(Id id);

  /// The descriptors watched now, in the order they were added.
  [[nodiscard]] std::vector<int> Descriptors() const;

  /// Calls the handler of each watched descriptor in `ready`, once, in the
  /// order the watches were added. A handler may end any watch, its own too: a
  /// watch ended before its turn runs no handler. A watch added meanwhile
  /// waits for the next call.
  void Run(const std::vector<int> &ready);

 private:
  struct Watch {
    Id id;
    int descriptor;
    std::function<void()> on_readable;
  };

  std::vector<Watch> watches_;
  Id next_ = 1;
};

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_CORE_WATCHES_H_
