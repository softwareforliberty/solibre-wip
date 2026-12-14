#include "run_files.h"

#include <string>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/error.h>

#include "browse/core/files_ports.h"
#include "files_main.h"

namespace solibre::files {

int RunFiles(toolkit::Application &application, FolderSource &source,
             Clock &clock, const std::string &home, const Say &say) {
  const auto connected = application.Connect();
  if (!connected && connected.error() != toolkit::Error::kAlreadyConnected) {
    say("files: cannot connect to the display");
    return 1;
  }
  FilesMain files(application, source, clock, home);
  if (!files.Start()) {
    say("files: cannot make the window");
    return 1;
  }
  const int status = application.Run();
  if (status != 0) {
    const std::string failure = application.LastFailure();
    if (!failure.empty()) {
      say("files: " + failure);
    }
  }
  return status;
}

}  // namespace solibre::files
