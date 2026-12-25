# Tutorial: a document app

You will wire the pieces of a document app: a `Document` that holds your data,
a `DocumentController` that gives it a window, a `File` menu and the alerts,
and the Save and Open windows. It takes the shape of Text Editor's `main.cc`.

## 1. Connect and make the choosers

```cpp
#include <solibre/app-framework/document.h>
#include <solibre/app-framework/save_and_open.h>
#include <solibre/toolkit/application.h>

solibre::toolkit::Application application;
solibre::appframework::SystemDocumentFiles files;
auto choosers = solibre::appframework::MakeFileChoosers(application);
```

`MakeFileChoosers` builds the Save and Open windows over the file-chooser
library and the system's folders. Your app names neither library: the
framework does.

## 2. Make a document

Derive from `appframework::Document` and say how to show it, how to settle it
(finish pending edits before a save) and how to write its bytes. Hand a
`MakeDocument` function that builds a new one to the controller.

## 3. Start the controller

```cpp
solibre::appframework::DocumentController controller(
    application, files, *choosers, MakeMyDocument, {});
auto started = controller.Start();
```

`Start` adds the `File` menu (New, Open, Save, Save as, Close, Quit), hears the
`open`, `reopen` and `quit` messages, and opens one untitled document, or none
when the app was started to open files.

## 4. Run the loop

Hand the application to the toolkit's `Run`, as any toolkit app does. Closing
the last window ends the program; a document with unsaved changes asks first.
