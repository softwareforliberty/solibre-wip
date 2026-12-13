// A container whose children are laid out down the window (toolkit-demo R12).
#ifndef SOLIBRE_TOOLKIT_COLUMN_H_
#define SOLIBRE_TOOLKIT_COLUMN_H_

#include <solibre/toolkit/container.h>
#include <solibre/toolkit/export.h>

namespace solibre::toolkit {

/// A container that lays its children out one below another.
class SOLIBRE_TOOLKIT_EXPORT Column final : public Container {
 public:
  /// An empty column.
  Column();
  Column(const Column &) = delete;
  Column &operator=(const Column &) = delete;
  Column(Column &&) = delete;
  Column &operator=(Column &&) = delete;
  /// Takes the column's children out of its window with it.
  ~Column() override;
};

}  // namespace solibre::toolkit

#endif  // SOLIBRE_TOOLKIT_COLUMN_H_
