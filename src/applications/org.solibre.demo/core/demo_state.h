// What the demo decides, apart from the toolkit (toolkit-demo R58): the count
// its button adds to, the text its echo shows, and the digits its digits field
// keeps. Pure.
#ifndef SOLIBRE_DEMO_CORE_DEMO_STATE_H_
#define SOLIBRE_DEMO_CORE_DEMO_STATE_H_

#include <string>
#include <string_view>

namespace solibre::demo {

class DemoState {
 public:
  /// How many times the count button has been clicked.
  [[nodiscard]] int Count() const { return count_; }

  /// Adds 1 to the count.
  void Click() { ++count_; }

  /// The text the echo shows for `text`: `You typed: ` and the text.
  [[nodiscard]] static std::string Echo(std::string_view text);

  /// `text` with every character but the ASCII digits dropped.
  [[nodiscard]] static std::string Digits(std::string_view text);

 private:
  int count_ = 0;
};

}  // namespace solibre::demo

#endif  // SOLIBRE_DEMO_CORE_DEMO_STATE_H_
