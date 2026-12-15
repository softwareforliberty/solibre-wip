#include <solibre/toolkit/document_files.h>

#include <span>

#include "core/text_bytes.h"

namespace solibre::toolkit {

bool IsText(std::span<const char> bytes) { return detail::BytesAreText(bytes); }

}  // namespace solibre::toolkit
