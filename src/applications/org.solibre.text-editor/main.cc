// Text Editor (text-editor R18): a plain-text editor. It connects through the
// toolkit, opens a window on an untitled document or on the documents it is
// asked to open, and runs the event loop until it quits.
#include <solibre/toolkit/application.h>
#include <solibre/toolkit/document_files.h>
#include <solibre/toolkit/memory.h>
#include <solibre/toolkit/run.h>

#include "browse/sys/folders.h"
#include "browse/sys/pinned_places_store.h"
#include "run_text_editor.h"

int main() {
  solibre::toolkit::Application application;
  solibre::toolkit::SystemDocumentFiles files;
  solibre::files::SysFolders folders;
  // The pinned folders of the pinned-places service, which this app never waits
  // for and only reads: the loop watches its descriptor.
  solibre::files::PinnedPlacesStore pins =
      solibre::files::PinnedPlacesStore::Open("text-editor: ");
  return solibre::texteditor::RunTextEditor(
      application, files, folders, pins,
      {.name = "pinned-places",
       .descriptor = pins.EventFd(),
       .dispatch = [&pins] { pins.Dispatch(); }},
      solibre::files::HomeFolder(), solibre::files::FilesBundleFolder(),
      solibre::toolkit::HeapMemory(), solibre::toolkit::SayOnStandardError);
}
