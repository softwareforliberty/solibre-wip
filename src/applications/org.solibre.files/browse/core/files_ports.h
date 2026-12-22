// What Files' folder list needs of the world (desktop R54, R55; files-app R23,
// R27, R33) besides the file-operations library's ports: the selected row of
// the list. The views implement it; the core and its tests do not touch the
// system.
#ifndef SOLIBRE_FILES_CORE_FILES_PORTS_H_
#define SOLIBRE_FILES_CORE_FILES_PORTS_H_

#include <cstddef>
#include <optional>

namespace solibre::files {

// jscpd:ignore-start (a port class's deleted copies and virtual destructor)
/// What holds the selected row of the shown rows: the folder list's, which the
/// toolkit's list owns (toolkit-parts R6, R9). The browser reads and sets it
/// there, and keeps none of its own.
class RowSelection {
 public:
  RowSelection() = default;
  RowSelection(const RowSelection &) = delete;
  RowSelection &operator=(const RowSelection &) = delete;
  RowSelection(RowSelection &&) = delete;
  RowSelection &operator=(RowSelection &&) = delete;
  virtual ~RowSelection() = default;

  /// The selected row of the rows shown, or none.
  [[nodiscard]] virtual std::optional<std::size_t> Selected() const = 0;
  /// Selects `row` of the rows shown, or none.
  virtual void Select(std::optional<std::size_t> row) = 0;
  /// The rows shown are other rows now, and `row` of them is selected, or
  /// none: the list of the old rows is not asked again.
  virtual void Reset(std::optional<std::size_t> row) = 0;
};
// jscpd:ignore-end

}  // namespace solibre::files

#endif  // SOLIBRE_FILES_CORE_FILES_PORTS_H_
