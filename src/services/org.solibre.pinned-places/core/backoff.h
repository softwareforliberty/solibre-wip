// A wait that doubles up to a cap, a copy of the config library's on purpose
// (a pure layer includes only the standard library and its own bundle's
// headers). Pure; no system call.
#ifndef SOLIBRE_PINNED_PLACES_CORE_BACKOFF_H_
#define SOLIBRE_PINNED_PLACES_CORE_BACKOFF_H_

namespace solibre::pinned_places {

/// The wait before the next try, in milliseconds: `first` at first, then
/// doubling each time up to `cap` (R32).
class Backoff {
 public:
  Backoff(double first_ms, double cap_ms);

  /// The current wait, and doubles it for the next call.
  double Next();

  /// Goes back to the first wait, once a try has succeeded.
  void Reset();

 private:
  double first_;
  double cap_;
  double next_;
};

}  // namespace solibre::pinned_places

#endif  // SOLIBRE_PINNED_PLACES_CORE_BACKOFF_H_
