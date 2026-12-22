// The selected row of Files' folder list, held by the toolkit's list
// (toolkit-parts R6, R9) and read and set by the browser through its port.
#ifndef SOLIBRE_FILES_BROWSE_LIST_SELECTION_H_
#define SOLIBRE_FILES_BROWSE_LIST_SELECTION_H_

#include <cstddef>
#include <optional>

#include <solibre/toolkit/list.h>

#include <solibre/file-chooser/browser.h>

namespace solibre::files {

/// The selection of the list the folder view has built for the rows shown.
/// While no list is attached, as between a new arrangement and the list built
/// for it, it holds the row the browser chose, and gives it to the list at
/// `Attach`.
class ListSelection final : public filechooser::RowSelection {
 public:
  [[nodiscard]] std::optional<std::size_t> Selected() const override;
  void Select(std::optional<std::size_t> row) override;
  void Reset(std::optional<std::size_t> row) override;

  /// Makes `list`, which has its rows, the list that holds the selection,
  /// selecting the row held meanwhile. The list outlives the attachment.
  void Attach(toolkit::List &list);
  /// The list is going: the selection it held is held here until the next
  /// `Attach`.
  void Detach();

 private:
  toolkit::List *list_ = nullptr;
  std::optional<std::size_t> held_;
};

}  // namespace solibre::files

#endif  // SOLIBRE_FILES_BROWSE_LIST_SELECTION_H_
