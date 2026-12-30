// The udev_list_entry functions, and the helpers that build a list.
#include <cstddef>
#include <vector>

#include "api/handles.h"
#include "libudev.h"

namespace solibre::udev {

void LinkEntries(std::vector<udev_list_entry> &entries) {
  for (std::size_t i = 1; i < entries.size(); ++i) {
    entries[i - 1].next = &entries[i];
  }
}

udev_list_entry *FirstEntry(std::vector<udev_list_entry> &entries) {
  return entries.empty() ? nullptr : &entries.front();
}

}  // namespace solibre::udev

extern "C" {
// The signatures are libudev's, which take each handle as non-const.
// NOLINTBEGIN(misc-const-correctness)

struct udev_list_entry *udev_list_entry_get_next(
    struct udev_list_entry *list_entry) {
  return list_entry == nullptr ? nullptr : list_entry->next;
}

const char *udev_list_entry_get_name(struct udev_list_entry *list_entry) {
  return list_entry == nullptr ? nullptr : list_entry->name.c_str();
}

const char *udev_list_entry_get_value(struct udev_list_entry *list_entry) {
  if (list_entry == nullptr || !list_entry->value) {
    return nullptr;
  }
  return list_entry->value->c_str();
}

// NOLINTEND(misc-const-correctness)
}  // extern "C"
