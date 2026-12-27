// The models of the fields and text areas whose text the toolkit holds
// (file-tracking R39, R40): the `TextModel` the Typing steps ask to apply or
// reverse an edit, over the area copies and the field models, keyed by the
// field. Pure.
#ifndef SOLIBRE_TOOLKIT_CORE_TEXT_MODELS_H_
#define SOLIBRE_TOOLKIT_CORE_TEXT_MODELS_H_

#include <utility>
#include <vector>

#include "area_copy.h"
#include "area_models.h"
#include "field_model.h"
#include "typing_record.h"
#include "typing_steps.h"

namespace solibre::toolkit::detail {

/// Applies `change` to `model`, or reverses it when `reverse`, and puts the
/// caret and the anchor where the change had them. Whether it fit the text:
/// when it did not, nothing changes.
bool ApplyToField(FieldModel &model, const TextChange &change, bool reverse);

class TextModels final : public TextModel {
 public:
  /// Makes `copy`, which outlives its registration, the model of the area
  /// `area`, in place of any model it had.
  void AddArea(const FieldKey &area, AreaCopy &copy);
  /// Makes `model`, which outlives its registration, the model of the field
  /// `field`, in place of any model it had.
  void AddField(const FieldKey &field, FieldModel &model);
  /// Ends `field`'s registration, as an area or a field; none is a no-op.
  void Remove(const FieldKey &field);

  /// Applies `change` to the model of `field`, or reverses it when `reverse`.
  /// Nothing happens for a field with no model, or for a change that does not
  /// fit the field's text.
  void Apply(const FieldKey &field, const TextChange &change,
             bool reverse) override;

 private:
  AreaModels areas_;
  std::vector<std::pair<FieldKey, FieldModel *>> fields_;
};

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_CORE_TEXT_MODELS_H_
