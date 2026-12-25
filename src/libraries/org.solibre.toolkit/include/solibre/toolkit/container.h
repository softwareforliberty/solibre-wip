// What `Column`, `Row` and `Box` share: children, and a box's look and layout
// (toolkit-demo R27, R51).
#ifndef SOLIBRE_TOOLKIT_CONTAINER_H_
#define SOLIBRE_TOOLKIT_CONTAINER_H_

// jscpd:ignore-start (each header names the toolkit headers it uses, as the
// include check asks)
#include <concepts>
#include <expected>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <solibre/toolkit/error.h>
#include <solibre/toolkit/export.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/widget.h>
// jscpd:ignore-end

namespace solibre::toolkit {

/// A widget that holds other widgets, and may be filled, bordered and
/// rounded. `Column`, `Row` and `Box` are its concrete classes.
///
/// A container owns its children. A call that adds a child takes ownership of
/// it even when it fails, so a child that would break a rule of the scene is
/// destroyed.
class SOLIBRE_TOOLKIT_EXPORT Container : public Widget {
 public:
  Container(const Container &) = delete;
  Container &operator=(const Container &) = delete;
  Container(Container &&) = delete;
  Container &operator=(Container &&) = delete;
  /// Takes the container's children out of its window with it.
  ~Container() override;

  /// The space between children along the main axis: a role or token of the
  /// theme, or 0 to 1,000 units.
  [[nodiscard]] std::expected<void, Error> SetGap(const Metric &gap);
  /// The same space between the container's edges and its children on every
  /// side.
  [[nodiscard]] std::expected<void, Error> SetPadding(const Metric &all);
  /// The space between the container's edges and its children, side by side.
  [[nodiscard]] std::expected<void, Error> SetPadding(const Metric &top,
                                                      const Metric &right,
                                                      const Metric &bottom,
                                                      const Metric &left);
  /// How the container lays its children out along its main axis.
  [[nodiscard]] std::expected<void, Error> SetJustify(Justify justify);
  /// How the container places its children across its main axis.
  [[nodiscard]] std::expected<void, Error> SetAlign(Align align);
  /// The container's fill: a colour role or token of the theme, or `#rrggbb`,
  /// of at most 64 bytes. An empty fill draws none.
  [[nodiscard]] std::expected<void, Error> SetFill(const std::string &colour);
  /// The container's border, drawn inside its box: a colour as `SetFill`
  /// takes, and a width of 0 to 64 units.
  [[nodiscard]] std::expected<void, Error> SetBorder(const std::string &colour,
                                                     int width);
  /// The radius of the container's corners: a role or token of the theme, or
  /// 0 to 1,000 units.
  [[nodiscard]] std::expected<void, Error> SetRadius(const Metric &radius);
  /// Which corners take the radius (`SetRadius`): each on or off alone, a
  /// corner that is off square, its fill and border included. All on until
  /// set.
  [[nodiscard]] std::expected<void, Error> SetCorners(const Corners &corners);
  /// Which edges carry the border (`SetBorder`): each on or off alone; the
  /// width of the others is unchanged. The border follows a rounded corner's
  /// curve only when both edges that meet there are on; with one on, that
  /// edge's line ends where the curve begins. All on until set.
  [[nodiscard]] std::expected<void, Error> SetBorderEdges(const Edges &edges);
  /// Whether the container clips its children to its box.
  [[nodiscard]] std::expected<void, Error> SetClip(bool clip);

  /// Adds `child` after the others, and gives a reference to it, or the rule
  /// that was broken.
  template <std::derived_from<Widget> W>
  [[nodiscard]] std::expected<std::reference_wrapper<W>, Error> Add(
      std::unique_ptr<W> child) {
    const auto placed =
        Place(std::unique_ptr<Widget>(std::move(child)), nullptr);
    if (!placed) {
      return std::unexpected(placed.error());
    }
    return std::ref(static_cast<W &>(placed->get()));
  }

  /// Adds `child` before `before`, which is one of the container's children,
  /// and gives a reference to it, or the rule that was broken.
  template <std::derived_from<Widget> W>
  [[nodiscard]] std::expected<std::reference_wrapper<W>, Error> Insert(
      const Widget &before, std::unique_ptr<W> child) {
    const auto placed =
        Place(std::unique_ptr<Widget>(std::move(child)), &before);
    if (!placed) {
      return std::unexpected(placed.error());
    }
    return std::ref(static_cast<W &>(placed->get()));
  }

  /// Takes `child` out of the container and gives it back, or
  /// `Error::kOutOfRange` when it is not a child of this container.
  template <std::derived_from<Widget> W>
  [[nodiscard]] std::expected<std::unique_ptr<W>, Error> Remove(W &child) {
    std::unique_ptr<Widget> taken = Take(child);
    if (!taken) {
      return std::unexpected(Error::kOutOfRange);
    }
    return std::unique_ptr<W>(static_cast<W *>(taken.release()));
  }

  /// Removes every child and destroys them.
  void Clear();

 protected:
  /// A container of the node, which only the library can make.
  explicit Container(std::unique_ptr<detail::WidgetNode> node);

 private:
  [[nodiscard]] std::expected<std::reference_wrapper<Widget>, Error> Place(
      std::unique_ptr<Widget> child, const Widget *before);
  [[nodiscard]] std::unique_ptr<Widget> Take(Widget &child);

  std::vector<std::unique_ptr<Widget>> children_;
};

/// The type of `AddTo`, a function object for the reason `Ignore` is one
/// (error.h).
struct AddToFn {
  /// Adds `child` to `parent` after the others, as `Container::Add` does, and
  /// gives a reference to it as its own type, or the rule that was broken.
  template <std::derived_from<Widget> W>
  [[nodiscard]] std::expected<std::reference_wrapper<W>, Error> operator()(
      Container &parent, std::unique_ptr<W> child) const {
    return parent.Add(std::move(child));
  }
};

/// Adds a child to a parent, as `AddToFn` says.
// NOLINTNEXTLINE(readability-identifier-naming): called as a function.
inline constexpr AddToFn AddTo{};

}  // namespace solibre::toolkit

#endif  // SOLIBRE_TOOLKIT_CONTAINER_H_
