// What the demo decides, apart from the toolkit (toolkit-demo R58): the count
// its button adds to, the text its echo shows, and the digits its digits field
// keeps, and what its status bar says of the pop-up menu's and the dialog's
// answer and of the search field's text (toolkit-parts R62). Pure.
#ifndef SOLIBRE_DEMO_CORE_DEMO_STATE_H_
#define SOLIBRE_DEMO_CORE_DEMO_STATE_H_

#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

namespace solibre::demo {

/// What a checkbox that can show the state between two shows.
enum class Tick : unsigned char { kOff, kOn, kMixed };

class DemoState {
 public:
  /// The fruit the Controls page's checkboxes list, in order.
  static constexpr std::size_t kFruitCount = 3;

  /// Ticks or clears fruit `index`; an index past the fruit changes nothing.
  void SetFruit(std::size_t index, bool ticked);
  /// Whether fruit `index` is ticked; false for an index past the fruit.
  [[nodiscard]] bool Fruit(std::size_t index) const;
  /// Whether `All fruit` is off, on or mixed: by how many fruit are ticked.
  [[nodiscard]] Tick AllFruit() const;
  /// The caption under the checkboxes: `Ticked: ` and the ticked fruit's names
  /// in order, or `none`.
  [[nodiscard]] std::string FruitCaption() const;

  /// How many times the count button has been clicked.
  [[nodiscard]] int Count() const { return count_; }

  /// Adds 1 to the count.
  void Click() { ++count_; }
  /// Sets the count, as undoing a click does.
  void SetCount(int count) { count_ = count; }

  /// A caption under a widget: `<label>: <value>`, such as `Size: Medium`.
  [[nodiscard]] static std::string Caption(std::string_view label,
                                           std::string_view value);
  /// A caption of an answer that may be none: `<label>: <value>`, or
  /// `<label>: none` for no value.
  [[nodiscard]] static std::string Answered(
      std::string_view label, std::optional<std::string_view> value);
  /// The path a save chooser answered: `<folder>/<name>`.
  [[nodiscard]] static std::string SavePath(std::string_view folder,
                                            std::string_view name);

  /// The text the echo shows for `text`: `You typed: ` and the text.
  [[nodiscard]] static std::string Echo(std::string_view text);

  /// `text` with every character but the ASCII digits dropped.
  [[nodiscard]] static std::string Digits(std::string_view text);

 private:
  std::array<bool, kFruitCount> fruit_{};
  int count_ = 0;
};

}  // namespace solibre::demo

#endif  // SOLIBRE_DEMO_CORE_DEMO_STATE_H_
