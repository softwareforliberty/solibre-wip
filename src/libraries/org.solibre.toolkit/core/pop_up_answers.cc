#include "pop_up_answers.h"

#include <cstdint>
#include <functional>
#include <utility>

namespace solibre::toolkit::detail {

void PopUpAnswers::Wait(std::uint32_t id,
                        std::function<void(std::uint32_t)> answer) {
  waiting_[id] = std::move(answer);
  if (waiting_.size() > kMostWaiting) {
    waiting_.erase(waiting_.begin());
  }
}

bool PopUpAnswers::Answer(std::uint32_t id, std::uint32_t item) {
  const auto found = waiting_.find(id);
  if (found == waiting_.end()) {
    return false;
  }
  // Let go first: the answer may open a pop-up of its own.
  const auto answer = std::move(found->second);
  waiting_.erase(found);
  answer(item);
  return true;
}

}  // namespace solibre::toolkit::detail
