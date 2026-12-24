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
#include "file_chooser/pinned_places_store.h"
#include "run_spreadsheet.h"
// jscpd:ignore-end

// jscpd:ignore-start (the document apps' mains open the same pin store and
// hand its descriptor to the loop, as Text Editor's does)
int main() {
  solibre::toolkit::Application application;
  solibre::toolkit::SystemDocumentFiles files;
  solibre::fileoperations::SysFolders folders;
  // The pinned folders of the pinned-places service, which this app never waits
  // for and only reads: the loop watches its descriptor.
  solibre::pinned_places::PinnedPlacesStore pins =
      solibre::pinned_places::PinnedPlacesStore::Open("spreadsheet: ");
  return solibre::spreadsheet::RunSpreadsheet(
      application, files, folders, pins,
      {.name = "pinned-places",
       .descriptor = pins.EventFd(),
       .dispatch = [&pins] { pins.Dispatch(); }},
      solibre::fileoperations::HomeFolder(), solibre::toolkit::HeapMemory(),
      solibre::toolkit::SayOnStandardError);
}
// jscpd:ignore-end
