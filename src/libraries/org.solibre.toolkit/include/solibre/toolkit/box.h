// A container whose children are placed by their own positions (toolkit-demo
// R12).
#ifndef SOLIBRE_TOOLKIT_BOX_H_
#define SOLIBRE_TOOLKIT_BOX_H_

#include <solibre/toolkit/container.h>
#include <solibre/toolkit/export.h>

namespace solibre::toolkit {

/// A container that places each child at its own position, which the child's
/// `SetPosition` gives.
class SOLIBRE_TOOLKIT_EXPORT Box final : public Container {
 public:
  /// An empty box.
  Box();
  Box(const Box &) = delete;
  Box &operator=(const Box &) = delete;
  Box(Box &&) = delete;
  Box &operator=(Box &&) = delete;
  /// Takes the box's children out of its window with it.
  ~Box() override;
};

}  // namespace solibre::toolkit

#endif  // SOLIBRE_TOOLKIT_BOX_H_
