#include "text_models.h"

#include <algorithm>
#include <string_view>
#include <vector>

#include "area_copy.h"
#include "field_model.h"
#include "typing_record.h"
#include "typing_steps.h"

namespace solibre::toolkit::detail {

bool ApplyToField(FieldModel &model, const TextChange &change, bool reverse) {
  // Applied, the change turns `removed` into `inserted`; reversed, back.
  const std::string_view taken = reverse ? change.inserted : change.removed;
  const std::string_view given = reverse ? change.removed : change.inserted;
  if (change.start > model.text.size() ||
      taken.size() > model.text.size() - change.start) {
    return false;
  }
  model.text.replace(change.start, taken.size(), given);
  model.caret = reverse ? change.caret_before : change.caret_after;
  model.anchor = reverse ? change.anchor_before : change.anchor_after;
  return true;
}

void TextModels::AddArea(const FieldKey &area, AreaCopy &copy) {
  Remove(area);
  areas_.Add(area, copy);
}

void TextModels::AddField(const FieldKey &field, FieldModel &model) {
  Remove(field);
  fields_.emplace_back(field, &model);
}

void TextModels::Remove(const FieldKey &field) {
  areas_.Remove(field);
  std::erase_if(fields_,
                [&field](const auto &entry) { return entry.first == field; });
}

void TextModels::Apply(const FieldKey &field, const TextChange &change,
                       bool reverse) {
  if (areas_.Find(field) != nullptr) {
    areas_.Apply(field, change, reverse);
    return;
  }
  const auto found = std::ranges::find_if(
      fields_, [&field](const auto &entry) { return entry.first == field; });
  if (found == fields_.end()) {
    return;
  }
  [[maybe_unused]] const bool fit =
      ApplyToField(*found->second, change, reverse);
}

}  // namespace solibre::toolkit::detail
