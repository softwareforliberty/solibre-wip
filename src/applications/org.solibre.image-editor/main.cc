// Image Editor (image-editor R16): a raster image editor. It connects through
// the toolkit, opens a window on an untitled image or on the images it is asked
// to open, and runs the event loop until it quits.
#include <cstdio>
#include <string>

#include <solibre/toolkit/application.h>

#include "browse/sys/folders.h"
#include "documents/sys/document_files.h"
#include "run_image_editor.h"

int main() {
  solibre::toolkit::Application application;
  solibre::documents::SysDocumentFiles files;
  solibre::files::SysFolders folders;
  return solibre::imageeditor::RunImageEditor(
      application, files, folders, solibre::files::HomeFolder(),
      solibre::files::FilesBundleFolder(), [](const std::string &line) {
        std::fputs((line + "\n").c_str(), stderr);
      });
}
