// The demo app (toolkit-demo R4, R58, R59): connects through the toolkit, shows
// its window and runs the event loop. It takes no option and never changes the
// identity it was started with: the process helper starts it as `app` (R6).
#include <chrono>
#include <thread>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/run.h>

#include <solibre/file-operations/system.h>

#include "file_chooser/pinned_places_store.h"
#include "run_demo.h"

int main() {
  solibre::toolkit::Application application;
  // The folders its Save and Open windows list, below the home folder.
  solibre::fileoperations::SysFolders folders;
  // The pinned folders of the pinned-places service, which this app never waits
  // for and only reads: the loop watches its descriptor.
  solibre::pinned_places::PinnedPlacesStore pins =
      solibre::pinned_places::PinnedPlacesStore::Open("demo: ");
  return solibre::demo::RunDemo(
      application, folders, pins,
      {.name = "pinned-places",
       .descriptor = pins.EventFd(),
       .dispatch = [&pins] { pins.Dispatch(); }},
      solibre::fileoperations::HomeFolder(),
      [](std::chrono::seconds time) { std::this_thread::sleep_for(time); },
      solibre::toolkit::SayOnStandardError);
}
