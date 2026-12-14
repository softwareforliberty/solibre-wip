// Text Editor (text-editor R18): a plain-text editor. It connects through the
// toolkit, opens a window on an untitled document or on the documents it is
// asked to open, and runs the event loop until it quits.
#include <cstdio>
#include <string>

#include <solibre/toolkit/application.h>

#include "browse/sys/folders.h"
#include "documents/sys/document_files.h"
#include "run_text_editor.h"

int main() {
  solibre::toolkit::Application application;
  solibre::documents::SysDocumentFiles files;
  solibre::files::SysFolders folders;
  return solibre::texteditor::RunTextEditor(
      application, files, folders, solibre::files::HomeFolder(),
      solibre::files::FilesBundleFolder(), [](const std::string &line) {
        std::fputs((line + "\n").c_str(), stderr);
      });
}
