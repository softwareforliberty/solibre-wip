// The applications folders as the core reads them at its start (desktop R6):
// each entry of a root, and the manifest of each bundle folder, read with no
// symlink followed and no wait on a file that isn't regular. The decisions
// are `FindApps`'s; this only reads.
#ifndef SOLIBRE_DISPLAY_DISPLAY_CORE_SYS_APP_FOLDERS_H_
#define SOLIBRE_DISPLAY_DISPLAY_CORE_SYS_APP_FOLDERS_H_

#include <string>
#include <vector>

#include "core/found_apps.h"

namespace solibre::display {

/// Lists the entries of the folder at `path`, which belong to `root`, that
/// are named `*.app`: each name, whether it is a folder (a symlink is not),
/// and for a folder whose name fits R6's limit its manifest's text, up to one
/// byte past 4 KiB, or the problem reading it gave (`not a regular file` for
/// a FIFO, a device or a folder, which is never waited on). A folder that
/// can't be listed gives none.
[[nodiscard]] std::vector<BundleEntry> ListBundles(const std::string &path,
                                                   BundleRoot root);

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_CORE_SYS_APP_FOLDERS_H_
