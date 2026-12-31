// What a widget built from other widgets reaches of its parts: each part's
// node, to join under its own, and take out again. `Widget` names this
// struct its one friend for it, so each such widget needs none of its own.
#ifndef SOLIBRE_TOOLKIT_API_PARTS_H_
#define SOLIBRE_TOOLKIT_API_PARTS_H_

#include <expected>
#include <string>

#include <solibre/toolkit/error.h>
#include <solibre/toolkit/widget.h>

#include "core/edits.h"
#include "core/node_state.h"
#include "core/widget_node.h"

namespace solibre::toolkit::detail {

struct Parts {
  /// The node of `widget`.
  [[nodiscard]] static WidgetNode &Node(const Widget &widget) {
    return widget.Node();
  }
  /// Puts `child`'s node under `parent`'s, last, or before `before`, one of
  /// `parent`'s children; the error for the rule broken, and nothing
  /// changes.
  [[nodiscard]] static std::expected<void, Error> Join(
      const Widget &parent, const Widget &child,
      const Widget *before = nullptr) {
    Placement placement;
    if (before != nullptr) {
      placement.before = &before->Node().State();
    }
    return parent.Node().State().Adopt(child.Node().State(), placement);
  }
  /// Takes `child`'s node out from under `parent`'s.
  static void Leave(const Widget &parent, const Widget &child) {
    parent.Node().State().Release(child.Node().State());
  }
  /// Hides `widget`, a box, and all in it, or shows it.
  [[nodiscard]] static std::expected<void, Error> Hide(const Widget &widget,
                                                       bool hidden) {
    return edit::SetHidden(widget.Node().State(), hidden);
  }
  /// Makes `stop`, a control inside the box `box`, the one Tab stop of the
  /// box, or none for a null `stop`.
  [[nodiscard]] static std::expected<void, Error> SetFocusStop(
      const Widget &box, const Widget *stop) {
    return edit::SetFocusStop(
        box.Node().State(), stop == nullptr ? nullptr : &stop->Node().State());
  }
  /// Asks that the worker's keyboard focus go to `widget`, a button or a
  /// field, at the end of the turn.
  static void Focus(const Widget &widget) {
    widget.Node().State().RequestFocus();
  }
  /// Drops the typing steps `field` holds, so Super+Z undoes only what is
  /// typed from now on.
  static void ForgetTyping(const Widget &field) {
    field.Node().State().ForgetTyping();
  }
  /// Sets `widget`'s tooltip, which a null `beside` shows below `widget` and
  /// a widget of the same window shows after that widget's trailing edge.
  [[nodiscard]] static std::expected<void, Error> Tooltip(
      const Widget &widget, const std::string &text,
      const Widget *beside = nullptr) {
    return edit::SetTooltip(
        widget.Node().State(), text,
        beside != nullptr ? &beside->Node().State() : nullptr);
  }
  /// Gives `widget`'s node the look, whatever it was.
  [[nodiscard]] static std::expected<void, Error> Style(
      const Widget &widget, const Properties &look) {
    return edit::Restyle(widget.Node().State(), look);
  }
};

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_API_PARTS_H_
