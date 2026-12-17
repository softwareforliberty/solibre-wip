// Text Editor (text-editor R18): a plain-text editor. It connects through the
// toolkit, opens a window on an untitled document or on the documents it is
// asked to open, and runs the event loop until it quits.
#include <cstdio>
#include <string>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/document_files.h>
#include <solibre/toolkit/memory.h>

#include "browse/sys/folders.h"
#include "browse/sys/pins_config.h"
#include "run_text_editor.h"

// jscpd:ignore-start (the document apps start alike, until the toolkit does)
int main() {
  solibre::toolkit::Application application;
  solibre::toolkit::SystemDocumentFiles files;
  solibre::files::SysFolders folders;
  // The pinned folders of the sidebar config, which this app never waits for
  // and only reads: each Save or Open window pumps it first.
  solibre::files::ConfigPins pins = solibre::files::ConfigPins::Open();
  return solibre::texteditor::RunTextEditor(
      application, files, folders, pins, [&pins] { pins.Dispatch(); },
      solibre::files::HomeFolder(), solibre::files::FilesBundleFolder(),
      solibre::toolkit::HeapMemory(),
      [](const std::string &line) {
        std::fputs((line + "\n").c_str(), stderr);
      });
}
// jscpd:ignore-end
