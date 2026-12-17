// The edge line of a toolbar or a status bar (toolkit-parts R21, R20): a
// separator along one of its edges, there while it is asked for.
#ifndef SOLIBRE_TOOLKIT_API_EDGE_LINE_H_
#define SOLIBRE_TOOLKIT_API_EDGE_LINE_H_

// jscpd:ignore-start (each file names the headers it uses, as the include check
// asks)
#include <expected>
#include <memory>

#include <solibre/toolkit/error.h>
#include <solibre/toolkit/separator.h>
#include <solibre/toolkit/widget.h>
// jscpd:ignore-end

namespace solibre::toolkit::detail {

class EdgeLine {
 public:
  /// Puts the line under `parent`, before `before` or, with none, last, when
  /// `on` and it is not there; takes it out when not `on` and it is there.
  /// The error for the rule broken, and nothing changes.
  [[nodiscard]] std::expected<void, Error> Set(const Widget &parent, bool on,
                                               const Widget *before);

 private:
  std::unique_ptr<Separator> line_;
};

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_API_EDGE_LINE_H_
