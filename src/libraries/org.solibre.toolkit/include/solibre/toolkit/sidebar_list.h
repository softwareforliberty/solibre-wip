// A sidebar list: rows of an icon and a title, one selected (toolkit-showcase
// R1 to R8).
#ifndef SOLIBRE_TOOLKIT_SIDEBAR_LIST_H_
#define SOLIBRE_TOOLKIT_SIDEBAR_LIST_H_

// jscpd:ignore-start (each header names the toolkit headers it uses, as the
// include check asks)
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include <solibre/toolkit/error.h>
#include <solibre/toolkit/export.h>
#include <solibre/toolkit/stock_icon.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/widget.h>
// jscpd:ignore-end

namespace solibre::toolkit {

class Application;

/// An icon of the app's bundle, by its name.
// A plain value: its member is its interface.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct BundleIcon {
  /// The icon's name in the bundle.
  std::string name;

  /// Whether both name the same icon.
  bool operator==(const BundleIcon &) const = default;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// The icon of a row, 16 units: a stock icon, or an icon of the app's bundle.
class RowIcon {
 public:
  /// The stock icon `icon`.
  [[nodiscard]] static RowIcon Stock(StockIcon icon) { return RowIcon(icon); }
  /// The icon `name` of the app's bundle. A list refuses an empty name.
  [[nodiscard]] static RowIcon Bundle(std::string name) {
    return RowIcon(BundleIcon{std::move(name)});
  }

  /// Where the icon comes from.
  [[nodiscard]] const std::variant<StockIcon, BundleIcon> &Source() const {
    return source_;
  }
  /// Whether both are the same icon.
  bool operator==(const RowIcon &) const = default;

 private:
  explicit RowIcon(std::variant<StockIcon, BundleIcon> source)
      : source_(std::move(source)) {}

  std::variant<StockIcon, BundleIcon> source_;
};

/// What a click on a parent row's title does (R6).
enum class ParentClick : std::uint8_t {
  /// Selects the parent, which shows its page.
  kShowsPage,
  /// Expands or collapses the parent, selecting nothing.
  kOnlyExpands,
};

/// A row as the untyped core takes it.
// Plain values that the core reads.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct SidebarCoreRow {
  /// What a row is: a header, a page row or a child row.
  enum class Kind : std::uint8_t { kHeader, kPage, kChild };

  /// Which kind of row it is.
  Kind kind = Kind::kPage;
  /// The row's title, 1 to 255 bytes.
  std::string title;
  /// The row's icon, if it has one.
  std::optional<RowIcon> icon;
  /// Words other than the title that a search matches.
  std::vector<std::string> keywords;

  /// Whether both rows are the same.
  bool operator==(const SidebarCoreRow &) const = default;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// The part of a sidebar list that does not depend on the app's value type:
/// the rows by their place in order, and showing them. Use `SidebarList<T>`.
class SOLIBRE_TOOLKIT_EXPORT SidebarListCore : public Widget {
 public:
  SidebarListCore(const SidebarListCore &) = delete;
  SidebarListCore &operator=(const SidebarListCore &) = delete;
  SidebarListCore(SidebarListCore &&) = delete;
  SidebarListCore &operator=(SidebarListCore &&) = delete;
  /// Takes the list out of its window.
  ~SidebarListCore() override;

  /// Sets what a click on a parent's title does; the selection stays (R6).
  void SetParentClick(ParentClick click);
  /// Filters the rows as R7 says; empty shows every row again, with the
  /// expansion it had.
  void SetSearchText(const std::string &text);

 protected:
  /// An empty list over `application`, which outlives it, naming `class_name`
  /// as its class, which the template that derives from it gives.
  SidebarListCore(Application &application, const char *class_name);

 private:
  template <typename T>
  friend class SidebarList;

  struct State;

  // Draws each row as the state of the rows says.
  void Show();
  // Selects the row at `place` as a click does, and tells the app.
  void ClickRow(std::size_t place);
  // Expands or collapses the parent at `place` as its arrow does.
  void ToggleRow(std::size_t place);
  // Takes an arrow, Home or End key that moves among the rows (R4).
  bool TakeKey(const Key &key);
  // Selects the row at `place` as a key does, and tells the app.
  void SelectByKey(std::size_t place);

  // Replaces the rows (at most 512): titles 1 to 255 bytes, up to 16 keywords
  // of 1 to 64 bytes, a bundle icon named, a child only after a page row or a
  // child. `Error::kOutOfRange` for any other, changing nothing. The nodes
  // follow at once, and reach the worker with the turn's other changes.
  [[nodiscard]] std::expected<void, Error> SetRows(
      std::vector<SidebarCoreRow> rows);
  // Selects the row at `place` of the latest `SetRows`, or none, calling no
  // handler. `Error::kOutOfRange` for a header or a place past the last.
  [[nodiscard]] std::expected<void, Error> SetSelectedPlace(
      std::optional<std::size_t> place);
  [[nodiscard]] std::optional<std::size_t> SelectedPlace() const;
  // Sets what runs with the place of a row the user selects.
  void OnSelectedPlace(std::function<void(std::size_t)> handler);
  // Expands or collapses the parent at `place`. `Error::kOutOfRange` for a row
  // with no child.
  [[nodiscard]] std::expected<void, Error> SetExpandedPlace(std::size_t place,
                                                            bool expanded);
  // The place of the first shown row that matches the search text itself.
  [[nodiscard]] std::optional<std::size_t> FirstMatchingPlace() const;

  std::unique_ptr<State> state_;
};

/// A header, in a list of rows.
struct SidebarHeader {
  /// The header's title.
  std::string title;
};

/// A child row, one level under a page row.
template <typename T>
struct SidebarChild {
  /// The row's title.
  std::string title;
  /// The app's value of the row.
  T value;
  /// Words other than the title that a search matches.
  std::vector<std::string> keywords;
};

/// A page row: an optional icon, a title, the app's value, and children.
template <typename T>
struct SidebarRow {
  /// The row's title.
  std::string title;
  /// The row's icon, if it has one.
  std::optional<RowIcon> icon;
  /// The app's value of the row.
  T value;
  /// Words other than the title that a search matches.
  std::vector<std::string> keywords;
  /// The rows under this one, which an arrow shows or hides.
  std::vector<SidebarChild<T>> children;
};

/// A header or a row.
template <typename T>
using SidebarEntry = std::variant<SidebarHeader, SidebarRow<T>>;

/// A list of rows in sidebar style, each valued by the app's `T`, which `==`
/// compares. A value shown twice selects its first row. The list is one stop
/// in its window's Tab order; Up, Down, Home, End, Left and Right move among
/// its rows while it has focus (R4).
template <typename T>
class SidebarList final : public SidebarListCore {
 public:
  /// An empty list.
  explicit SidebarList(Application &application)
      : SidebarListCore(application, "SidebarList") {
    OnSelectedPlace([this](std::size_t place) {
      const auto handler = on_selected_;
      if (handler) {
        handler(*values_.at(place));
      }
    });
  }
  SidebarList(const SidebarList &) = delete;
  SidebarList &operator=(const SidebarList &) = delete;
  SidebarList(SidebarList &&) = delete;
  SidebarList &operator=(SidebarList &&) = delete;
  ~SidebarList() override = default;

  /// Replaces the rows, which show at the end of the turn; the row of the
  /// same value stays selected, else none is (R8). `Error::kOutOfRange` for
  /// more than 512 rows, a title of 0 or over 255 bytes, more than 16
  /// keywords, a keyword of 0 or over 64 bytes or a bundle icon with no name,
  /// changing nothing.
  [[nodiscard]] std::expected<void, Error> SetRows(
      std::vector<SidebarEntry<T>> entries) {
    std::vector<SidebarCoreRow> rows;
    std::vector<std::optional<T>> values;
    for (auto &entry : entries) {
      if (auto *header = std::get_if<SidebarHeader>(&entry)) {
        rows.push_back(
            {SidebarCoreRow::Kind::kHeader, std::move(header->title), {}, {}});
        values.emplace_back(std::nullopt);
        continue;
      }
      auto &row = std::get<SidebarRow<T>>(entry);
      rows.push_back({SidebarCoreRow::Kind::kPage, std::move(row.title),
                      std::move(row.icon), std::move(row.keywords)});
      values.emplace_back(std::move(row.value));
      for (auto &child : row.children) {
        rows.push_back({SidebarCoreRow::Kind::kChild, std::move(child.title),
                        std::nullopt, std::move(child.keywords)});
        values.emplace_back(std::move(child.value));
      }
    }
    const std::optional<T> kept = Selected();
    if (const auto set = SidebarListCore::SetRows(std::move(rows)); !set) {
      return set;
    }
    values_ = std::move(values);
    // The row of the value that was selected stays selected; none when its
    // value is gone.
    const auto place = PlaceOf(kept);
    return SetSelectedPlace(place);
  }
  /// Selects the row of `value`, or none, calling no handler.
  /// `Error::kOutOfRange` for a value no row has, the selection staying.
  [[nodiscard]] std::expected<void, Error> SetSelected(
      const std::optional<T> &value) {
    if (!value) {
      return SetSelectedPlace(std::nullopt);
    }
    const auto place = PlaceOf(value);
    if (!place) {
      return std::unexpected(Error::kOutOfRange);
    }
    return SetSelectedPlace(place);
  }
  /// The selected row's value.
  [[nodiscard]] std::optional<T> Selected() const {
    const auto place = SelectedPlace();
    return place ? values_.at(*place) : std::nullopt;
  }
  /// Sets what runs with the value of a row the user selects, which a click
  /// on a selected row does again.
  void OnSelected(std::function<void(T)> handler) {
    on_selected_ = std::move(handler);
  }
  /// Expands or collapses the parent row of `value`. `Error::kOutOfRange` for
  /// a value that is no parent's.
  [[nodiscard]] std::expected<void, Error> SetExpanded(const T &value,
                                                       bool expanded) {
    const auto place = PlaceOf(value);
    if (!place) {
      return std::unexpected(Error::kOutOfRange);
    }
    return SetExpandedPlace(*place, expanded);
  }
  /// The value of the first shown row that matches the search text itself.
  [[nodiscard]] std::optional<T> FirstMatching() const {
    const auto place = FirstMatchingPlace();
    return place ? values_.at(*place) : std::nullopt;
  }

 private:
  // The place of the first row valued `value`.
  [[nodiscard]] std::optional<std::size_t> PlaceOf(
      const std::optional<T> &value) const {
    if (!value) {
      return std::nullopt;
    }
    const auto at = std::ranges::find(values_, value);
    return at == values_.end()
               ? std::nullopt
               : std::optional<std::size_t>(
                     static_cast<std::size_t>(at - values_.begin()));
  }

  std::vector<std::optional<T>> values_;
  std::function<void(T)> on_selected_;
};

}  // namespace solibre::toolkit

#endif  // SOLIBRE_TOOLKIT_SIDEBAR_LIST_H_
