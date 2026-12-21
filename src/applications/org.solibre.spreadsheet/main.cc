// Spreadsheet (spreadsheet R25): a basic spreadsheet. It connects through the
// toolkit, opens a window on an untitled sheet or on the CSV files it is asked
// to open, and runs the event loop until it quits.
// jscpd:ignore-start (a file names the headers it uses, as the include check
// asks)
#include <solibre/toolkit/application.h>
#include <solibre/toolkit/document_files.h>
#include <solibre/toolkit/memory.h>
#include <solibre/toolkit/run.h>

#include <solibre/file-operations/system.h>
#include "browse/sys/bundle_folder.h"
#include "run_spreadsheet.h"
// jscpd:ignore-end

int main() {
  solibre::toolkit::Application application;
  solibre::toolkit::SystemDocumentFiles files;
  solibre::fileoperations::SysFolders folders;
  return solibre::spreadsheet::RunSpreadsheet(
      application, files, folders, solibre::fileoperations::HomeFolder(),
      solibre::files::FilesBundleFolder(), solibre::toolkit::HeapMemory(),
      solibre::toolkit::SayOnStandardError);
}
