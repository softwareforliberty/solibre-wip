#include <solibre/app-framework/document_files.h>

#include <span>

#include "core/text_bytes.h"

namespace solibre::appframework {

bool IsText(std::span<const char> bytes) { return detail::BytesAreText(bytes); }

}  // namespace solibre::appframework
