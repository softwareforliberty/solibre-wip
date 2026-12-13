// What one request gives, over any generated interface. Pure: both helpers'
// sessions return it and the service carries it out.
#ifndef SOLIBRE_DISPLAY_HELPER_COMMON_CORE_STEP_H_
#define SOLIBRE_DISPLAY_HELPER_COMMON_CORE_STEP_H_

#include <string>
#include <vector>

namespace solibre::display {

/// What the edge does next: the messages to send, in order, with any
/// descriptors borrowed until the send; whether the connection ends (display-
/// core R6), in which case nothing is sent; whether the helper ends with it, a
/// fatal error that takes nothing back (R4, R35); and the lines to print.
template <typename Message>
struct Step {
  std::vector<Message> send;
  bool end = false;
  bool fatal = false;
  std::vector<std::string> lines;

  /// The step that ends the connection with nothing sent.
  static Step Ends() { return {{}, true, false, {}}; }

  /// The step that sends one message.
  static Step Sends(const Message &message) {
    return {{message}, false, false, {}};
  }
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_HELPER_COMMON_CORE_STEP_H_
