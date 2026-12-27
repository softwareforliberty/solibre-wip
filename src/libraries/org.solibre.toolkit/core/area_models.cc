#include "area_models.h"

#include <algorithm>
#include <vector>

#include "area_copy.h"
#include "typing_record.h"
#include "typing_steps.h"

namespace solibre::toolkit::detail {

void AreaModels::Add(const FieldKey &field, AreaCopy &copy) {
  Remove(field);
  copies_.emplace_back(field, &copy);
}

void AreaModels::Remove(const FieldKey &field) {
  std::erase_if(copies_,
                [&field](const auto &entry) { return entry.first == field; });
}

AreaCopy *AreaModels::Find(const FieldKey &field) const {
  const auto found = std::ranges::find_if(
      copies_, [&field](const auto &entry) { return entry.first == field; });
  return found == copies_.end() ? nullptr : found->second;
}

void AreaModels::Apply(const FieldKey &field, const TextChange &change,
                       bool reverse) {
  if (AreaCopy *copy = Find(field)) {
    const auto applied = copy->ApplyChange(change, reverse);
    if (!applied) {
      return;  // The copy could not hold the text and keeps the text it had.
    }
  }
}

}  // namespace solibre::toolkit::detail
