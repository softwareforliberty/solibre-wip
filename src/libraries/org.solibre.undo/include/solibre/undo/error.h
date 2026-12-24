// What a call of the undo stack that cannot be made gives back (app-framework
// R3).
#ifndef SOLIBRE_UNDO_ERROR_H_
#define SOLIBRE_UNDO_ERROR_H_

#include <cstdint>

/// The undo library: a stack of undo steps that knows no window and no event
/// loop.
namespace solibre::undo {

/// The two ways a call of the undo stack fails. A call that gives one has
/// changed nothing.
enum class Error : std::uint8_t {
  /// A value outside what the stack takes: a step name that is not 1 to 59
  /// bytes of display text, a limit over 1,000, a group or pause that is not
  /// open, or a call that cannot be made while a group is open or a reversal
  /// runs.
  kOutOfRange,
  /// A step the stack cannot hold, for want of memory.
  kNoMemory,
};

}  // namespace solibre::undo

#endif  // SOLIBRE_UNDO_ERROR_H_
