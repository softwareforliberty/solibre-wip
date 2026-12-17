#include "edge_line.h"

// jscpd:ignore-start (each file names the headers it uses, as the include check
// asks)
#include <expected>
#include <memory>
#include <utility>

#include <solibre/toolkit/error.h>
#include <solibre/toolkit/separator.h>
#include <solibre/toolkit/widget.h>
// jscpd:ignore-end

#include "parts.h"

namespace solibre::toolkit::detail {

std::expected<void, Error> EdgeLine::Set(const Widget &parent, bool on,
                                         const Widget *before) {
  if (on == (line_ != nullptr)) {
    return {};
  }
  if (!on) {
    Parts::Leave(parent, *line_);
    line_.reset();
    return {};
  }
  auto line = std::make_unique<Separator>(Orientation::kHorizontal);
  if (const auto joined = Parts::Join(parent, *line, before); !joined) {
    return joined;
  }
  line_ = std::move(line);
  return {};
}

}  // namespace solibre::toolkit::detail
