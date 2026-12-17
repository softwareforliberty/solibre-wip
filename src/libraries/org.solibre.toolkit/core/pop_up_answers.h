// What waits for a pop-up menu's answer (toolkit-parts R25, R27): each open
// pop-up's id with what runs when the worker answers it, once. A pop-up whose
// menu has gone is answered to no one. Pure.
#ifndef SOLIBRE_TOOLKIT_CORE_POP_UP_ANSWERS_H_
#define SOLIBRE_TOOLKIT_CORE_POP_UP_ANSWERS_H_

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>

namespace solibre::toolkit::detail {

class PopUpAnswers {
 public:
  /// Takes the most pop-ups waiting that are kept.
  static constexpr std::size_t kMostWaiting = 64;

  /// Holds `answer` for the pop-up `id` until it is answered. Past
  /// `kMostWaiting` the one waiting longest is let go, since a menu the user
  /// walked away from may never be answered.
  void Wait(std::uint32_t id, std::function<void(std::uint32_t)> answer);
  /// Gives the pop-up `id` the worker's `item`, 0 for none, and lets it go. A
  /// second answer, and an id nothing waits on, do nothing. Whether one was
  /// waiting.
  bool Answer(std::uint32_t id, std::uint32_t item);

 private:
  std::map<std::uint32_t, std::function<void(std::uint32_t)>> waiting_;
};

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_CORE_POP_UP_ANSWERS_H_
