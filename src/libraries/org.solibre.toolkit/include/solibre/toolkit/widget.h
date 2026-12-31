// The base of every widget: one node in a window, from its creation to its
// removal, through sessions (toolkit-demo R51).
#ifndef SOLIBRE_TOOLKIT_WIDGET_H_
#define SOLIBRE_TOOLKIT_WIDGET_H_

// jscpd:ignore-start (each header names what it uses)
#include <concepts>
#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <string>

#include <solibre/toolkit/error.h>
#include <solibre/toolkit/export.h>
#include <solibre/toolkit/types.h>
// jscpd:ignore-end

namespace solibre::toolkit {

namespace detail {
class CoreAccess;
class NodeState;
struct Parts;
class WidgetNode;
}  // namespace detail

class Widget;

namespace detail {

/// A widget a call placed, as the type it was made as: what `SetContent`
/// gives back for the content it was given.
template <std::derived_from<Widget> W>
[[nodiscard]] std::expected<std::reference_wrapper<W>, Error> AsPlaced(
    std::expected<std::reference_wrapper<Widget>, Error> placed) {
  if (!placed) {
    return std::unexpected(placed.error());
  }
  return std::ref(static_cast<W &>(placed->get()));
}

}  // namespace detail

/// A widget, which a window shows. Its parent owns it through a `unique_ptr`.
///
/// Each setter takes effect at the next commit, which the event loop makes
/// when its callback returns. A setter that would break a rule of the scene
/// gives the `Error` for the rule and changes nothing. Apps do not derive
/// from widgets: every concrete widget is final.
class SOLIBRE_TOOLKIT_EXPORT Widget {
 public:
  Widget(const Widget &) = delete;
  Widget &operator=(const Widget &) = delete;
  Widget(Widget &&) = delete;
  Widget &operator=(Widget &&) = delete;
  /// Takes the widget out of its window, with its children.
  virtual ~Widget();

  /// Where the widget is, from the top left of its parent's content, when its
  /// parent is a `Box`: `x` across and `y` down, 0 to 32,768 units each.
  [[nodiscard]] std::expected<void, Error> SetPosition(int x, int y);
  /// The widget's width: `auto`, or 0 to 32,768 units.
  [[nodiscard]] std::expected<void, Error> SetWidth(Length width);
  /// The widget's height: `auto`, or 0 to 32,768 units.
  [[nodiscard]] std::expected<void, Error> SetHeight(Length height);
  /// The least size the widget shrinks to, each side 0 to 32,768 units.
  [[nodiscard]] std::expected<void, Error> SetMinSize(Size size);
  /// The most the widget grows to, each side `auto` (no maximum) or 0 to
  /// 32,768 units. A maximum below the minimum is refused.
  [[nodiscard]] std::expected<void, Error> SetMaxSize(Length width,
                                                      Length height);
  /// How much of the free space along its parent's main axis the widget takes,
  /// against its siblings' factors: 0 to 1,000.
  [[nodiscard]] std::expected<void, Error> SetGrow(int grow);
  /// How much of the shortfall along its parent's main axis the widget takes,
  /// against its siblings' factors: 0 to 1,000.
  [[nodiscard]] std::expected<void, Error> SetShrink(int shrink);
  /// How the widget places itself across its parent's main axis.
  [[nodiscard]] std::expected<void, Error> SetAlignSelf(AlignSelf align);
  /// The widget's opacity, and its children's, 0 (clear) to 255 (solid).
  [[nodiscard]] std::expected<void, Error> SetOpacity(int opacity);
  /// Moves the widget and its children after layout, each axis in units or as
  /// a percentage of the parent's box, without moving any other widget.
  [[nodiscard]] std::expected<void, Error> SetOffset(Offset x, Offset y);
  /// Makes each later change of the property run over `duration`, eased as
  /// `easing` says. A duration of 0 milliseconds removes the transition.
  [[nodiscard]] std::expected<void, Error> SetTransition(
      Property property, const Duration &duration, Easing easing);
  /// Runs the property from one value to another by itself, in the scene
  /// worker, until `StopAnimation` or its last repeat.
  [[nodiscard]] std::expected<void, Error> Animate(Property property,
                                                   const Animation &animation);
  /// Stops the animation of the property; it shows the widget's own value.
  [[nodiscard]] std::expected<void, Error> StopAnimation(Property property);
  /// Sets the widget's own setting: whether it takes input and draws enabled.
  /// A widget is enabled in its window only when it and every widget above it
  /// are, and a widget disabled through a widget above it draws and behaves
  /// as one disabled itself; its own setting comes back when they are
  /// enabled again (toolkit-polish R1 to R4).
  [[nodiscard]] std::expected<void, Error> SetEnabled(bool enabled);
  /// Whether the widget's own setting is enabled; true until the app sets it.
  [[nodiscard]] bool IsEnabled() const;
  /// Whether the widget and every widget above it are enabled.
  [[nodiscard]] bool IsEnabledInWindow() const;
  /// The label that assistive tools read, which a widget with a text sets to
  /// that text until this is called: at most 256 bytes.
  [[nodiscard]] std::expected<void, Error> SetLabel(std::string label);
  /// Sets the widget's tooltip, 1 to 255 bytes of display text, which the
  /// scene worker shows inside the window once the pointer has rested on the
  /// widget for 500 ms, also while the app is busy; none removes it. A widget
  /// has none unless the app sets one, and its tooltip is also its accessible
  /// description. `Error::kOutOfRange` for an empty or longer text or one that
  /// is not display text, changing nothing.
  [[nodiscard]] std::expected<void, Error> SetTooltip(
      const std::optional<std::string> &text);
  /// The widget's tooltip, or none.
  [[nodiscard]] const std::optional<std::string> &Tooltip() const;

  /// Turns the widget's focus ring on or off (toolkit-polish R55). It is on
  /// until the app turns it off; while it is off the widget draws no ring
  /// when it has focus, and nothing else about it changes. It covers each
  /// place the widget's own focus lands, such as a `RadioGroup`'s options, a
  /// `TabView`'s tabs, a `BreadcrumbBar`'s segments and a `SplitView`'s
  /// divider, and no widget the app put inside it.
  [[nodiscard]] std::expected<void, Error> SetFocusRing(bool on);
  /// Whether the widget's focus ring setting is on, which it is by default.
  [[nodiscard]] bool HasFocusRing() const;

 protected:
  /// A widget of the node, which only the library can make.
  explicit Widget(std::unique_ptr<detail::WidgetNode> node);

  /// The widget's node.
  [[nodiscard]] detail::WidgetNode &Node() const { return *node_; }

  /// Names the class of the widget in its node, which a constructor of each
  /// widget class does: the tests read it to tell what a window holds. A
  /// template names itself, never its untyped core.
  void NameClass(std::string name);

  /// Takes the widget out of its parent, and its window, with its children,
  /// as one removal. A widget that owns children calls this first when it is
  /// destroyed, so the worker is not told of each child.
  void LeaveParent();

  /// Puts `content` in `slot` as the widget's one child, in place of the
  /// node `old_child` (null when there is none), and gives the child back;
  /// a refusal leaves both where they were.
  [[nodiscard]] std::expected<std::reference_wrapper<Widget>, Error>
  ReplaceContent(std::unique_ptr<Widget> &slot, detail::NodeState *old_child,
                 std::unique_ptr<Widget> content);

 private:
  friend class Container;
  friend class Button;
  friend class List;
  friend class ProgressBar;
  friend class ScrollView;
  friend class Switch;
  friend class Window;
  friend class detail::CoreAccess;
  friend struct detail::Parts;

  std::unique_ptr<detail::WidgetNode> node_;
  std::optional<std::string> tooltip_;
};

}  // namespace solibre::toolkit

#endif  // SOLIBRE_TOOLKIT_WIDGET_H_
