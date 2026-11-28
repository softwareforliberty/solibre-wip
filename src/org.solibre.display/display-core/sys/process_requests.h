// What the core asks of the process helper: the port the worker channels start
// and signal workers through, which the process client implements (R19;
// scene-workers R18, R41, R45). A request the helper has not answered is kept
// with its descriptors and sent again after a crash, so none of the calls
// fails: a send that cannot be made is the client's change.
#ifndef SOLIBRE_DISPLAY_DISPLAY_CORE_SYS_PROCESS_REQUESTS_H_
#define SOLIBRE_DISPLAY_DISPLAY_CORE_SYS_PROCESS_REQUESTS_H_

#include <expected>
#include <string>

#include "core/process_queue.h"
#include "kit/unique_fd.h"
#include "protocol/processes.h"
#include "shared/interface.h"

namespace solibre::display {

class ProcessRequests : public Interface {
 public:
  /// Sends `start-worker` with the app's connection and the worker's end of
  /// its channel, to be answered with `purpose`; the descriptors are the
  /// client's until the reply.
  virtual void StartWorker(const ProcessPurpose &purpose, kit::UniqueFd app,
                           kit::UniqueFd channel) = 0;

  /// Sends `signal`, to be answered with `purpose`.
  virtual void Signal(const ProcessPurpose &purpose,
                      const protocol::processes::Signal &signal) = 0;

  /// Sends `start-test-client` with this title, to be answered with
  /// `purpose`. `EINVAL`, sending nothing, for a title the protocol can't
  /// carry.
  virtual std::expected<void, int> StartTestClient(
      const ProcessPurpose &purpose, const std::string &title) = 0;

  /// Sends `start-bundle` or `start-desktop`, with the helper's end of the
  /// app's connection, which is the client's until the reply. `EINVAL`,
  /// sending nothing, for strings the protocol can't carry.
  virtual std::expected<void, int> StartBundle(
      const ProcessPurpose &purpose, protocol::processes::BundleRoot root,
      const std::string &folder, const std::string &entry,
      kit::UniqueFd app) = 0;
  virtual void StartDesktop(const ProcessPurpose &purpose,
                            kit::UniqueFd app) = 0;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_CORE_SYS_PROCESS_REQUESTS_H_
