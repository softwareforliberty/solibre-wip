// Spreadsheet (spreadsheet R25): a basic spreadsheet. It connects through the
// toolkit, opens a window on an untitled sheet or on the CSV files it is asked
// to open, and runs the event loop until it quits.
#include <solibre/toolkit/application.h>
#include <solibre/toolkit/document_files.h>
#include <solibre/toolkit/memory.h>
#include <solibre/toolkit/run.h>

#include "browse/sys/folders.h"
#include "run_spreadsheet.h"

int main() {
  solibre::toolkit::Application application;
  solibre::toolkit::SystemDocumentFiles files;
  solibre::files::SysFolders folders;
  return solibre::spreadsheet::RunSpreadsheet(
      application, files, folders, solibre::files::HomeFolder(),
      solibre::files::FilesBundleFolder(), solibre::toolkit::HeapMemory(),
      solibre::toolkit::SayOnStandardError);
}
