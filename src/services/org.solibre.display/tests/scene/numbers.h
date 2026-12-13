// A deterministic source of numbers for the scene's tests.
#ifndef TESTS_ORG_SOLIBRE_DISPLAY_SCENE_NUMBERS_H_
#define TESTS_ORG_SOLIBRE_DISPLAY_SCENE_NUMBERS_H_

#include <cstddef>
#include <cstdint>

namespace solibre::display::testing {

/// A deterministic source of numbers: the same seed gives the same run.
class Numbers {
 public:
  explicit Numbers(std::uint64_t seed) : state_(seed) {}

  /// The next number, below `limit`, which is above 0.
  std::size_t Below(std::size_t limit) {
    // The xorshift64 shifts.
    // NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
    state_ ^= state_ << 13U;
    state_ ^= state_ >> 7U;
    state_ ^= state_ << 17U;
    // NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
    return static_cast<std::size_t>(state_ % limit);
  }

 private:
  std::uint64_t state_;
};

}  // namespace solibre::display::testing

#endif  // TESTS_ORG_SOLIBRE_DISPLAY_SCENE_NUMBERS_H_
