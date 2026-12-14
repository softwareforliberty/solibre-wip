// The probe's edge: the two versions' schemas and configs over the library, and
// the standard output (R60).
#ifndef SOLIBRE_CONFIG_PROBE_SYS_OPENER_H_
#define SOLIBRE_CONFIG_PROBE_SYS_OPENER_H_

#include <memory>
#include <string>
#include <vector>

#include "core/schema.h"
#include "probe/core/commands.h"

namespace solibre::config::probe {

/// `ProbeOpener` over the library: each version's keys come from its schema,
/// and its config is opened as an app opens one. A socket path other than the
/// service's own is for the tests.
class LibraryOpener final : public ProbeOpener {
 public:
  LibraryOpener() = default;
  explicit LibraryOpener(std::string socket_path)
      : socket_path_(std::move(socket_path)) {}

  std::vector<KeySpec> Keys(int version) override;
  std::unique_ptr<ProbeConfig> Open(int version) override;

 private:
  /// The socket to connect to, or empty for the service's own.
  std::string socket_path_;
};

/// `Output` over the standard output: each line flushed as it is made.
class StdoutOutput final : public Output {
 public:
  void Line(const std::string &text) override;
};

}  // namespace solibre::config::probe

#endif  // SOLIBRE_CONFIG_PROBE_SYS_OPENER_H_
