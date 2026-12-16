// Whether the document is edited (spreadsheet R27): how many cells' inputs
// differ from the file's, as last read or saved. Only the cells changed since
// keep their earlier input, so a document's memory isn't doubled by it. Pure.
#ifndef SOLIBRE_SPREADSHEET_CORE_SAVED_H_
#define SOLIBRE_SPREADSHEET_CORE_SAVED_H_

#include <expected>
#include <string_view>

#include <solibre/toolkit/memory.h>

#include "address.h"
#include "sheet.h"

// Plain data: its members are its interface.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
namespace solibre::spreadsheet {

class Saved {
 public:
  /// A baseline equal to the sheet it goes with (an empty one, or one just
  /// read: its texts were moved in, so none is copied here), or none when
  /// there is no memory.
  static std::expected<Saved, NoMemory> Create(toolkit::MemoryPort &memory);

  /// Before a cell's input changes from `before`: keeps `before` as the
  /// file's input of that cell unless it is kept already. False, changing
  /// nothing, when there is no memory.
  [[nodiscard]] bool Hold(Address address, std::string_view before);
  /// After the cell's input is `after` (it was held first), changed or, when
  /// the change failed, as it was. Never allocates; frees what it kept for a
  /// cell that is the file's again.
  void Changed(Address address, std::string_view after);
  /// The sheet's inputs are now the file's. Never allocates.
  void MarkSaved();
  /// How many cells differ.
  [[nodiscard]] int Differing() const { return differing_; }

 private:
  // A cell's entry: its file's input while it is held, and whether the cell
  // differs from it. A cell not held is the file's.
  struct Entry {
    explicit Entry(toolkit::MemoryPort &memory) : text(memory) {}
    toolkit::FallibleText text;
    bool held = false;
    bool differs = false;
  };

  explicit Saved(toolkit::FallibleArray<Entry> entries)
      : entries_(std::move(entries)) {}

  toolkit::FallibleArray<Entry> entries_;
  int differing_ = 0;
};

}  // namespace solibre::spreadsheet
// NOLINTEND(misc-non-private-member-variables-in-classes)

#endif  // SOLIBRE_SPREADSHEET_CORE_SAVED_H_
