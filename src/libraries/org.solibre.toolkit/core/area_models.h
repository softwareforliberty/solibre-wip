// The models of the text areas whose text the toolkit holds (file-tracking
// R40): the `TextModel` the Typing steps ask to apply or reverse an edit,
// keyed by the field. Pure.
#ifndef SOLIBRE_TOOLKIT_CORE_AREA_MODELS_H_
#define SOLIBRE_TOOLKIT_CORE_AREA_MODELS_H_

#include <utility>
#include <vector>

#include "area_copy.h"
#include "typing_record.h"
#include "typing_steps.h"

namespace solibre::toolkit::detail {

class AreaModels final : public TextModel {
 public:
  /// Makes `copy`, which outlives its registration, the model of `field`,
  /// in place of any it had.
  void Add(const FieldKey &field, AreaCopy &copy);
  /// Ends `field`'s registration; none is a no-op.
  void Remove(const FieldKey &field);
  /// The copy that models `field`, or null.
  [[nodiscard]] AreaCopy *Find(const FieldKey &field) const;

  /// Applies `change` to `field`'s copy, or reverses it. Nothing happens for
  /// a field with no copy, or when the copy cannot hold the text: it then
  /// keeps the text it had.
  void Apply(const FieldKey &field, const TextChange &change,
             bool reverse) override;

 private:
  std::vector<std::pair<FieldKey, AreaCopy *>> copies_;
};

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_CORE_AREA_MODELS_H_
