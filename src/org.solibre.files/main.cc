// Files (desktop R52): a simple browser of the user's folders. It connects
// through the toolkit, opens a window on the home folder and runs the event
// loop until it quits.
#include <cstdio>
#include <string>

#include <solibre/toolkit/application.h>

#include "run_files.h"
#include "sys/clock.h"
#include "sys/folders.h"

int main() {
  solibre::toolkit::Application application;
  solibre::files::SysFolders folders;
  solibre::files::SysClock clock;
  return solibre::files::RunFiles(application, folders, clock,
                                  solibre::files::HomeFolder(),
                                  [](const std::string &line) {
                                    std::fputs((line + "\n").c_str(), stderr);
                                  });
}
