// The port through which the model keeps the variant (system-settings R4,
// R5): the edge implements it over the config service, the tests fake it.
#ifndef SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_VARIANT_STORE_H_
#define SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_VARIANT_STORE_H_

#include "drawing/theme.h"

namespace solibre::display {

class VariantStore {
 public:
  VariantStore() = default;
  VariantStore(const VariantStore &) = delete;
  VariantStore &operator=(const VariantStore &) = delete;
  VariantStore(VariantStore &&) = delete;
  VariantStore &operator=(VariantStore &&) = delete;
  virtual ~VariantStore() = default;

  /// Keeps the variant for the next start. Nothing waits, and nothing is
  /// reported: a store that cannot keep it says so itself.
  virtual void Store(Variant variant) = 0;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_VARIANT_STORE_H_
