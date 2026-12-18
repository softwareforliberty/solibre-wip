// What the demo decides, apart from the toolkit (toolkit-demo R58): the count
// its button adds to, the text its echo shows, and the digits its digits field
// keeps, and what its status bar says of the pop-up menu's and the dialog's
// answer and of the search field's text (toolkit-parts R62). Pure.
#ifndef SOLIBRE_DEMO_CORE_DEMO_STATE_H_
#define SOLIBRE_DEMO_CORE_DEMO_STATE_H_

#include <optional>
#include <string>
#include <string_view>

namespace solibre::demo {

class DemoState {
 public:
  /// How many times the count button has been clicked.
  [[nodiscard]] int Count() const { return count_; }

  /// Adds 1 to the count.
  void Click() { ++count_; }
  /// Sets the count, as undoing a click does.
  void SetCount(int count) { count_ = count; }
  /// Records what the pop-up menu or the dialog answered: the picked item's
  /// title, or none for nothing chosen.
  void Answer(std::optional<std::string_view> title);
  /// Records the search field's text.
  void Search(std::string_view text);
  /// The status bar's text: `Answer: <answer>, search: <text>`, the answer
  /// being `none` until something answers or when it answered nothing.
  [[nodiscard]] std::string Status() const;

  /// The text the echo shows for `text`: `You typed: ` and the text.
  [[nodiscard]] static std::string Echo(std::string_view text);

  /// `text` with every character but the ASCII digits dropped.
  [[nodiscard]] static std::string Digits(std::string_view text);

 private:
  int count_ = 0;
  std::optional<std::string> answer_;
  std::string search_;
};

}  // namespace solibre::demo

#endif  // SOLIBRE_DEMO_CORE_DEMO_STATE_H_
