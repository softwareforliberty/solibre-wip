// Spreadsheet (spreadsheet R25): a basic spreadsheet. It connects through the
// toolkit, opens a window on an untitled sheet or on the CSV files it is asked
// to open, and runs the event loop until it quits.
// jscpd:ignore-start (a file names the headers it uses, as the include check
// asks)
#include <functional>

#include <solibre/app-framework/document_files.h>
#include <solibre/app-framework/save_and_open.h>
#include <solibre/memory/memory.h>
#include <solibre/toolkit/application.h>
#include <solibre/toolkit/run.h>

#include <solibre/file-chooser/pins_port.h>
#include "file_chooser/pinned_places_store.h"
#include "run_spreadsheet.h"
// jscpd:ignore-end

// jscpd:ignore-start (the document apps' mains open the same pin store and
// hand its descriptor to the loop, as Text Editor's does)
int main() {
  solibre::toolkit::Application application;
  solibre::appframework::SystemDocumentFiles files;
  // The pinned folders of the pinned-places service, which this app never waits
  // for and only reads: the loop watches its descriptor.
  solibre::pinned_places::PinnedPlacesStore pins =
      solibre::pinned_places::PinnedPlacesStore::Open("spreadsheet: ");
  // Each Save or Open window reads the pins when it opens, and follows a change
  // while it is open (pinned-folders R39).
  const auto choosers = solibre::appframework::MakeFileChoosers(
      application,
      solibre::appframework::Pins(
          std::reference_wrapper<solibre::filechooser::PinStore>(pins)));
  return solibre::spreadsheet::RunSpreadsheet(
      application, files, *choosers,
      {.name = "pinned-places",
       .descriptor = pins.EventFd(),
       .dispatch = [&pins] { pins.Dispatch(); }},
      solibre::memory::HeapMemory(), solibre::toolkit::SayOnStandardError);
}
// jscpd:ignore-end
