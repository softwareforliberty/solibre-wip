// The display core's program: blocks SIGTERM before anything else, so that
// one that arrives while the core starts waits for the loop and the core
// exits 0 (R20), and SIGUSR1, the settle request (steadier-speed-checks
// R19), runs it, and maps its outcome to a message and a status.
#include <cstring>

#include "core/messages.h"
#include "display.h"
#include "kit/event_loop.h"
#include "sys/output.h"
#include "sys/settle_signal.h"

int main() {
  using solibre::display::PrintError;
  if (const auto blocked = solibre::kit::BlockTermination(); !blocked) {
    PrintError(solibre::display::FatalMessage("cannot block SIGTERM",
                                              std::strerror(blocked.error())));
    return 1;
  }
  if (const auto blocked = solibre::display::BlockSettleRequests(); !blocked) {
    PrintError(solibre::display::FatalMessage("cannot block SIGUSR1",
                                              std::strerror(blocked.error())));
    return 1;
  }
  const auto failure = solibre::display::RunDisplay();
  if (failure) {
    PrintError(*failure);
    return 1;
  }
  return 0;
}
