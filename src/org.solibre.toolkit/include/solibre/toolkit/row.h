// A container whose children are laid out across the window (toolkit-demo
// R12).
#ifndef SOLIBRE_TOOLKIT_ROW_H_
#define SOLIBRE_TOOLKIT_ROW_H_

#include <solibre/toolkit/container.h>
#include <solibre/toolkit/export.h>

namespace solibre::toolkit {

/// A container that lays its children out side by side.
class SOLIBRE_TOOLKIT_EXPORT Row final : public Container {
 public:
  /// An empty row.
  Row();
  Row(const Row &) = delete;
  Row &operator=(const Row &) = delete;
  Row(Row &&) = delete;
  Row &operator=(Row &&) = delete;
  /// Takes the row's children out of its window with it.
  ~Row() override;
};

}  // namespace solibre::toolkit

#endif  // SOLIBRE_TOOLKIT_ROW_H_
