// Spreadsheet (spreadsheet R25): a basic spreadsheet. It connects through the
// toolkit, opens a window on an untitled sheet or on the CSV files it is asked
// to open, and runs the event loop until it quits.
#include <cstdio>
#include <string>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/document_files.h>
#include <solibre/toolkit/memory.h>

#include "browse/sys/folders.h"
#include "run_spreadsheet.h"

int main() {
  solibre::toolkit::Application application;
  solibre::toolkit::SystemDocumentFiles files;
  solibre::files::SysFolders folders;
  solibre::files::SysClock clock;
  return solibre::spreadsheet::RunSpreadsheet(
      application, files, folders, clock, solibre::files::HomeFolder(),
      solibre::files::FilesBundleFolder(), solibre::toolkit::HeapMemory(),
      [](const std::string &line) {
        std::fputs((line + "\n").c_str(), stderr);
      });
}
