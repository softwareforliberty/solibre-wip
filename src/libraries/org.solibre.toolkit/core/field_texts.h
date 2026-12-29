// The text input of the plain fields and the text areas (file-tracking R39,
// R40): it hears the worker's keys, presses and focus of a field or area,
// finds its node and model in the window the message names, and gives them to
// the text input. What the input changes goes back to the node: a field's
// record follows the model, the window sends the model whole, and the app
// hears `Edited` or `Submitted`; an area's copy has the change, the window
// sends it as `change-area-text`, and the app hears `AreaEdited`. A field's or
// area's edits go to the Typing steps of its window's undo stack when it joins
// one, else to none. Pure.
#ifndef SOLIBRE_TOOLKIT_CORE_FIELD_TEXTS_H_
#define SOLIBRE_TOOLKIT_CORE_FIELD_TEXTS_H_

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string_view>
#include <vector>

#include "active_stack.h"
#include "area_copy.h"
#include "area_pending.h"
#include "area_view.h"
#include "dispatch.h"
#include "events.h"
#include "node_state.h"
#include "protocol/app.h"
#include "scene/text_layout.h"
#include "text_events.h"
#include "text_input.h"
#include "text_layouts.h"
#include "typing_record.h"
#include "typing_steps.h"

namespace solibre::toolkit::detail {

class FieldTexts final : public TextEvents,
                         public TextModel,
                         private TextOut,
                         private FieldLayouts,
                         private EditSteps {
 public:
  /// The text input of the fields of `windows`, whose stacks `stacks` names
  /// and whose fields are laid out by `layouts`, with the stacks `own` keeps
  /// for the fields no window stack holds; all four outlive it.
  FieldTexts(const WindowMap &windows, const ActiveStack &stacks,
             TextLayouts &layouts, OwnStacks &own)
      : windows_(&windows), stacks_(&stacks), layouts_(&layouts), own_(&own) {}

  /// The layout was made: what waited for it is done now, in order.
  void LayoutReady() { input_.Resume(); }

  /// How many changes of text area `area` wait for the worker's `area-set`.
  [[nodiscard]] std::size_t KeptChanges(const FieldKey &area) const;
  /// The byte of the model's text where the paragraph at the top of text
  /// area `area`'s view starts, as the worker's viewport last said and the
  /// later changes moved it; 0 for an area the input does not hold.
  [[nodiscard]] std::size_t TopParagraph(const FieldKey &area) const;

  /// The field or text area `field` left its window.
  void Left(const FieldKey &field);
  /// Every field of `window` left with it.
  void WindowGone(std::uint32_t window);

  // What the worker tells the input, for a field or a text area. An area's
  // keys and presses reach its copy once the worker forwards them (R40).
  bool Key(const FieldKey &field,
           const display::protocol::app::Key &key) override;
  void Pointer(const FieldKey &field,
               const display::protocol::app::TextPointer &pointer) override;
  void Focus(const FieldKey &field, bool focused) override;
  void Viewport(const FieldKey &field,
                const display::protocol::app::TextViewport &viewport) override;
  void AreaSet(const FieldKey &area, std::uint32_t serial) override;
  void AreaRefused(const FieldKey &area, std::uint32_t serial) override;

  /// A step of the field's own edits was undone or redone: its model takes
  /// the change, and the node follows it like any edit.
  void Apply(const FieldKey &field, const TextChange &change,
             bool reverse) override;

 private:
  /// A step of the area's own edits was undone or redone: its copy takes the
  /// change, as a new one made after the last.
  void ApplyToArea(const FieldKey &area, const TextChange &change,
                   bool reverse);

  /// The app hears where the area's caret is, read from its copy.
  void ReportCaret(const FieldKey &area);

  // What the input sends: a field's text and caret, and its submission.
  void ChangeArea(const FieldKey &area, const AreaChangeOut &change) override;
  void SetField(const FieldKey &field, std::string_view text, std::size_t caret,
                std::size_t anchor) override;
  void Submitted(const FieldKey &field) override;
  void SetCaret(const FieldKey &area, std::size_t caret,
                std::size_t anchor) override;

  // What lays a field's text out.
  [[nodiscard]] std::shared_ptr<const display::TextLayout> Lay(
      const FieldKey &field, std::string_view text) override;
  [[nodiscard]] double Scale() const override { return layouts_->Scale(); }

  // The Typing steps the field's edits go to.
  [[nodiscard]] bool OnEdit(const FieldKey &field, const TextChange &change,
                            std::uint32_t serial, std::int64_t time) override;
  void Dropped(const FieldKey &field, std::uint32_t after) override;
  void Forget(const FieldKey &field) override;

  /// A key of the Text keys table in `field`, a field or an area: an undo or
  /// redo is the stack's, any other is the input's.
  void CommandKey(const FieldKey &field, const NodeState &node,
                  display::TextCommand command, bool shift, std::int64_t time);
  /// The node of `field` when it is a field in a window, else null.
  [[nodiscard]] NodeState *FieldNode(const FieldKey &field) const;
  /// The same for a text area.
  [[nodiscard]] NodeState *AreaNode(const FieldKey &area) const;
  /// The node of `field` when it is a field or a text area in a window.
  [[nodiscard]] NodeState *TextNode(const FieldKey &field) const;
  /// What the input holds of the area, made when it first has a node and a
  /// window; null when the area is not one in a window.
  [[nodiscard]] NodeState *ReadyArea(const FieldKey &area);
  /// A key in an area, a press or drag or release in it.
  bool AreaKey(const FieldKey &area, const NodeState &node,
               const display::protocol::app::Key &key);
  void AreaPointer(const FieldKey &area,
                   const display::protocol::app::TextPointer &pointer);
  /// Registers the field with the input, again when its model is another or
  /// its limit changed; the node, or null, which ends a registration.
  [[nodiscard]] NodeState *Ready(const FieldKey &field);
  /// The stack of the field's window, when the field joins it, else null.
  [[nodiscard]] StackEvents *JoinedStack(const FieldKey &field) const;
  /// The stack of the field's window when the field joins it, else the field's
  /// own.
  [[nodiscard]] StackEvents &StackOf(const FieldKey &field);
  /// The steps of `StackOf` the field.
  [[nodiscard]] EditSteps &StepsOf(const FieldKey &field);
  /// The node follows its model, and the app hears of a changed text; its
  /// amendment is set.
  void Follow(const FieldKey &field);

  const WindowMap *windows_;
  const ActiveStack *stacks_;
  TextLayouts *layouts_;
  OwnStacks *own_;
  /// What the input holds of each field, to tell another model or limit from
  /// the same.
  struct Registered {
    FieldKey field;
    const FieldModel *model = nullptr;
    std::uint16_t max_length = 0;
  };
  std::vector<Registered> registered_;
  /// What the input holds of each area: the kept texts and the view the
  /// worker's viewport sizes. Boxed, for the input holds them by address.
  struct HeldArea {
    FieldKey area;
    const AreaCopy *copy = nullptr;
    /// The copy's `Epoch` when the input took it.
    std::uint32_t epoch = 0;
    std::unique_ptr<AreaPending> pending;
    std::unique_ptr<AreaView> view;
  };
  std::vector<HeldArea> areas_;
  TextInput input_{*this, *this};
};

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_CORE_FIELD_TEXTS_H_
