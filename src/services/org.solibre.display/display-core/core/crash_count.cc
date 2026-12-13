#include "crash_count.h"

namespace solibre::display {

bool CrashCount::Record(Millis now) {
  ends_.push_back(now);
  if (ends_.size() > kLimit) {
    ends_.pop_front();
  }
  return ends_.size() == kLimit && now - ends_.front() <= kWindow;
}

}  // namespace solibre::display
