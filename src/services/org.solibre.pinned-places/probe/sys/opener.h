// The probe's edge over the client library, and the standard output (R52).
#ifndef SOLIBRE_PINNED_PLACES_PROBE_SYS_OPENER_H_
#define SOLIBRE_PINNED_PLACES_PROBE_SYS_OPENER_H_

#include <memory>
#include <string>

#include "probe/core/commands.h"

namespace solibre::pinned_places::probe {

/// `ProbeOpener` over the library: the pins are opened as an app opens them,
/// with the lead `pinned-places-probe: `. A socket path other than the
/// service's own is for the tests.
class LibraryOpener final : public ProbeOpener {
 public:
  LibraryOpener() = default;
  explicit LibraryOpener(std::string socket_path)
      : socket_path_(std::move(socket_path)) {}

  std::unique_ptr<ProbePins> Open() override;

 private:
  /// The socket to connect to, or empty for the service's own.
  std::string socket_path_;
};

/// `Output` over the standard output: each line flushed as it is made.
class StdoutOutput final : public Output {
 public:
  void Line(const std::string &text) override;
};

}  // namespace solibre::pinned_places::probe

#endif  // SOLIBRE_PINNED_PLACES_PROBE_SYS_OPENER_H_
