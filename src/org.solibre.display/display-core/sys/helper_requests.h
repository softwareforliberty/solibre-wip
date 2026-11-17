// What the core asks of the seat helper besides devices: the port the worker
// channels start and signal workers through, which the seat client
// implements (R18, R41, R45).
#ifndef SOLIBRE_DISPLAY_DISPLAY_CORE_SYS_HELPER_REQUESTS_H_
#define SOLIBRE_DISPLAY_DISPLAY_CORE_SYS_HELPER_REQUESTS_H_

#include <expected>
#include <string>

#include "core/seat_queue.h"
#include "protocol/seat.h"
#include "shared/interface.h"
#include "shared/unique_fd.h"

namespace solibre::display {

class HelperRequests : public Interface {
 public:
  /// Sends `start-worker` with the app's connection and the worker's end of
  /// its channel, to be answered with `purpose`; the descriptors are closed
  /// whether or not it is sent. The errno when it can't be sent.
  virtual std::expected<void, int> StartWorker(const SeatPurpose &purpose,
                                               UniqueFd app,
                                               UniqueFd channel) = 0;

  /// Sends `signal`, to be answered with `purpose`.
  virtual std::expected<void, int> Signal(
      const SeatPurpose &purpose, const protocol::seat::Signal &signal) = 0;

  /// Sends `start-app` for the test client with this title, to be answered
  /// with `purpose`. `EINVAL`, sending nothing, for a title the protocol
  /// can't carry.
  virtual std::expected<void, int> StartApp(const SeatPurpose &purpose,
                                            const std::string &title) = 0;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_CORE_SYS_HELPER_REQUESTS_H_
