// A radio group (toolkit-showcase R23).
#ifndef SOLIBRE_TOOLKIT_RADIO_GROUP_H_
#define SOLIBRE_TOOLKIT_RADIO_GROUP_H_

// jscpd:ignore-start (each header names the toolkit headers it uses, as the
// include check asks)
#include <cstddef>
#include <expected>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include <solibre/toolkit/error.h>
#include <solibre/toolkit/export.h>
#include <solibre/toolkit/widget.h>
// jscpd:ignore-end

namespace solibre::toolkit {

namespace detail {
class RadioOption;
}  // namespace detail

/// 2 to 16 options, one per line, exactly one selected: the first unless set.
/// The scene worker draws the group and sends the app a click on an option or
/// its text, and the arrow keys while the group has focus; the toolkit, which
/// holds the selection, then moves it, the focus ring following. So a busy or
/// hung app's group doesn't change until the app answers.
class SOLIBRE_TOOLKIT_EXPORT RadioGroup final : public Widget {
 public:
  /// A group of options of `texts`, each 1 to 255 bytes of display text.
  /// `Error::kOutOfRange` for fewer than 2 or more than 16 options, or a text
  /// outside that range.
  [[nodiscard]] static std::expected<std::unique_ptr<RadioGroup>, Error> Make(
      const std::vector<std::string> &texts);
  RadioGroup(const RadioGroup &) = delete;
  RadioGroup &operator=(const RadioGroup &) = delete;
  RadioGroup(RadioGroup &&) = delete;
  RadioGroup &operator=(RadioGroup &&) = delete;
  /// Takes the group out of its window.
  ~RadioGroup() override;

  /// Selects the option at `index`. `Error::kOutOfRange` for an option the
  /// group does not have, changing nothing.
  [[nodiscard]] std::expected<void, Error> SetSelected(std::size_t index);
  /// The index of the selected option, read from the options' states: the
  /// user's latest choice the app has handled, or what the app last set.
  [[nodiscard]] std::size_t Selected() const;
  /// Sets what runs, on the thread of the event loop, when the user's clicks
  /// and arrow keys leave an option selected other than the one last set or
  /// last heard here, given its index, which `Selected` then gives. It runs
  /// once for all the clicks and keys that wait when the loop reads, after the
  /// last.
  void OnSelected(std::function<void(std::size_t index)> handler);

 private:
  RadioGroup();

  // Adds an option of `text` after the others, which tells the group's handler
  // when the user selects it.
  [[nodiscard]] std::expected<void, Error> AddOption(const std::string &text);

  std::vector<std::unique_ptr<detail::RadioOption>> options_;
  std::function<void(std::size_t)> on_selected_;
};

}  // namespace solibre::toolkit

#endif  // SOLIBRE_TOOLKIT_RADIO_GROUP_H_
