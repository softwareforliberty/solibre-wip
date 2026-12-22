// Text Editor (text-editor R18): a plain-text editor. It connects through the
// toolkit, opens a window on an untitled document or on the documents it is
// asked to open, and runs the event loop until it quits.
// jscpd:ignore-start (a file names the headers it uses, as the include check
// asks)
#include <solibre/toolkit/application.h>
#include <solibre/toolkit/document_files.h>
#include <solibre/toolkit/memory.h>
#include <solibre/toolkit/run.h>

#include <solibre/file-operations/system.h>
#include "browse/sys/bundle_folder.h"
#include "file_chooser/pinned_places_store.h"
#include "run_text_editor.h"
// jscpd:ignore-end

int main() {
  solibre::toolkit::Application application;
  solibre::toolkit::SystemDocumentFiles files;
  solibre::fileoperations::SysFolders folders;
  // The pinned folders of the pinned-places service, which this app never waits
  // for and only reads: the loop watches its descriptor.
  solibre::pinned_places::PinnedPlacesStore pins =
      solibre::pinned_places::PinnedPlacesStore::Open("text-editor: ");
  return solibre::texteditor::RunTextEditor(
      application, files, folders, pins,
      {.name = "pinned-places",
       .descriptor = pins.EventFd(),
       .dispatch = [&pins] { pins.Dispatch(); }},
      solibre::fileoperations::HomeFolder(),
      solibre::files::FilesBundleFolder(), solibre::toolkit::HeapMemory(),
      solibre::toolkit::SayOnStandardError);
}
