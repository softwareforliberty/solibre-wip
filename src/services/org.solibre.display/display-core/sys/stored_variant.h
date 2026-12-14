// The variant the core keeps in the config service (system-settings R2 to R6
// and R33), at the core's edge: the only part of the core that names the
// config library, which this header hides behind `Impl`.
#ifndef SOLIBRE_DISPLAY_DISPLAY_CORE_SYS_STORED_VARIANT_H_
#define SOLIBRE_DISPLAY_DISPLAY_CORE_SYS_STORED_VARIANT_H_

#include <functional>
#include <memory>
#include <string>

#include "core/variant_store.h"
#include "drawing/theme.h"

namespace solibre::display {

/// The stored variant. It is used from the loop's thread alone.
class StoredVariant final : public VariantStore {
 public:
  /// Opens the config of the spec's Stored variant (R2). When the library
  /// refuses, for any reason, prints R33's line and gives a stored variant
  /// that is current at once in `light`, has no descriptor and stores
  /// nothing.
  [[nodiscard]] static StoredVariant Open();

  /// As `Open`, to the config service at `socket_path`: the seam the tests use
  /// to reach a scripted service.
  [[nodiscard]] static StoredVariant OpenAt(const std::string &socket_path);

  ~StoredVariant() override;
  StoredVariant(const StoredVariant &) = delete;
  StoredVariant &operator=(const StoredVariant &) = delete;
  StoredVariant(StoredVariant &&) = delete;
  StoredVariant &operator=(StoredVariant &&) = delete;

  /// Dispatches the config as its descriptor says until the values have
  /// arrived from the service, or until `deadline_ms` on the monotonic clock
  /// `kit::NowMs` reads: R3's wait. Returns at once when they have.
  void AwaitFirst(double deadline_ms);

  /// The variant the config holds now, `light` before any value has come.
  [[nodiscard]] Variant Current() const;

  /// A descriptor that is readable while `Dispatch` has work; -1 when there
  /// is none, after a refused `Open`.
  [[nodiscard]] int EventFd() const;

  /// Does the work that is due, without blocking, and calls `on_change` with
  /// the variant for each change that did not come from `Store` (R6).
  void Dispatch(const std::function<void(Variant)> &on_change);

  /// Keeps the variant in the config by an autosaved edit (R5); nothing after
  /// a refused `Open`.
  void Store(Variant variant) override;

 private:
  struct Impl;
  explicit StoredVariant(std::unique_ptr<Impl> impl);

  std::unique_ptr<Impl> impl_;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_CORE_SYS_STORED_VARIANT_H_
