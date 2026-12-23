// A select (toolkit-showcase R24).
#ifndef SOLIBRE_TOOLKIT_SELECT_H_
#define SOLIBRE_TOOLKIT_SELECT_H_

// jscpd:ignore-start (each header names the toolkit headers it uses, as the
// include check asks)
#include <algorithm>
#include <cstddef>
#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <solibre/toolkit/error.h>
#include <solibre/toolkit/export.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/widget.h>
// jscpd:ignore-end

namespace solibre::toolkit {

class Application;

/// The part of a select that does not depend on the app's value type: its
/// button and its menu, by the options' places. Use `Select<T>`.
class SOLIBRE_TOOLKIT_EXPORT SelectCore : public Widget {
 public:
  /// A select with no option; `application` outlives it.
  explicit SelectCore(Application &application);
  SelectCore(const SelectCore &) = delete;
  SelectCore &operator=(const SelectCore &) = delete;
  SelectCore(SelectCore &&) = delete;
  SelectCore &operator=(SelectCore &&) = delete;
  /// Takes the select out of its window.
  ~SelectCore() override;

  /// Adds an option titled `title`, 1 to 64 bytes. `Error::kOutOfRange` for a
  /// title outside that or a thirty-third entry. The first option added is
  /// selected.
  [[nodiscard]] std::expected<void, Error> AddOptionTitle(std::string title);
  /// Adds a separator. `Error::kOutOfRange` for a thirty-third entry.
  [[nodiscard]] std::expected<void, Error> AddSeparatorEntry();
  /// Sets whether the entry at `index` is enabled. `Error::kOutOfRange` for a
  /// separator or an index past the last. Disabling the selected entry keeps
  /// it selected.
  [[nodiscard]] std::expected<void, Error> SetEntryEnabled(std::size_t index,
                                                           bool enabled);
  /// Selects the entry at `index`, calling no handler. `Error::kOutOfRange`
  /// for a separator, a disabled entry or an index past the last.
  [[nodiscard]] std::expected<void, Error> SetSelectedEntry(std::size_t index);
  /// The selected entry's index.
  [[nodiscard]] std::optional<std::size_t> SelectedEntry() const;
  /// Sets whether the select opens and takes keys.
  [[nodiscard]] std::expected<void, Error> SetEnabled(bool enabled);
  /// Sets what runs with the index of an entry the user picks.
  void OnPickedEntry(std::function<void(std::size_t)> handler);

 private:
  struct State;
  // Selects the entry a pick named and tells the app.
  void PickEntry(std::size_t index);
  // Whether `key` stepped the selection.
  [[nodiscard]] bool StepByKey(const Key &key);

  std::unique_ptr<State> state_;
};

/// A button showing its selected option's title and a down chevron, which
/// opens a pop-up menu of its options below it; picking one selects it.
template <typename T>
class Select final : public SelectCore {
 public:
  /// A select with no option.
  explicit Select(Application &application) : SelectCore(application) {
    OnPickedEntry([this](std::size_t entry) {
      const auto handler = on_changed_;
      if (handler && values_.at(entry)) {
        handler(*values_.at(entry));
      }
    });
  }
  Select(const Select &) = delete;
  Select &operator=(const Select &) = delete;
  Select(Select &&) = delete;
  Select &operator=(Select &&) = delete;
  ~Select() override = default;

  /// Adds an option of `title` giving `value`.
  [[nodiscard]] std::expected<void, Error> AddOption(std::string title,
                                                     T value) {
    const auto added = AddOptionTitle(std::move(title));
    if (added) {
      values_.emplace_back(std::move(value));
    }
    return added;
  }
  /// Adds a separator.
  [[nodiscard]] std::expected<void, Error> AddSeparator() {
    const auto added = AddSeparatorEntry();
    if (added) {
      values_.emplace_back(std::nullopt);
    }
    return added;
  }
  /// Sets whether the entry at `index`, from 0 and counting separators, is
  /// enabled.
  [[nodiscard]] std::expected<void, Error> SetEnabled(std::size_t index,
                                                      bool enabled) {
    return SetEntryEnabled(index, enabled);
  }
  using SelectCore::SetEnabled;
  /// Selects the option of `value`, calling no handler. `Error::kOutOfRange`
  /// for a value no option has or a disabled option.
  [[nodiscard]] std::expected<void, Error> SetSelected(const T &value) {
    const auto at = std::ranges::find_if(
        values_, [&](const std::optional<T> &each) { return each == value; });
    if (at == values_.end()) {
      return std::unexpected(Error::kOutOfRange);
    }
    return SetSelectedEntry(static_cast<std::size_t>(at - values_.begin()));
  }
  /// The selected option's value.
  [[nodiscard]] std::optional<T> Selected() const {
    const auto entry = SelectedEntry();
    return entry ? values_.at(*entry) : std::nullopt;
  }
  /// Sets what runs with the value the user picks.
  void OnChanged(std::function<void(T)> handler) {
    on_changed_ = std::move(handler);
  }

 private:
  std::vector<std::optional<T>> values_;
  std::function<void(T)> on_changed_;
};

}  // namespace solibre::toolkit

#endif  // SOLIBRE_TOOLKIT_SELECT_H_
