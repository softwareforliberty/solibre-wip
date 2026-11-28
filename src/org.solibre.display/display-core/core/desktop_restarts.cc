#include "desktop_restarts.h"

namespace solibre::display {

DesktopRestarts::End DesktopRestarts::Ended(Millis now) {
  if (given_up_) {
    return End::kGivenUp;
  }
  if (ends_.Record(now)) {
    given_up_ = true;
    restart_.reset();
    return End::kKeepsFailing;
  }
  restart_ = now + kDelay;
  return End::kRestart;
}

}  // namespace solibre::display
