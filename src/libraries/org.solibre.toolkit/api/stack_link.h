// What joins an undo library stack to the toolkit (app-framework R6): the
// worker's Typing steps standing in the stack, the stack's Undo and Redo asked
// by the ready-made items, and the text history the worker keeps. One link
// serves every user of a stack, the windows that use it and the application
// when it is the application's. Private to `api/`.
#ifndef SOLIBRE_TOOLKIT_API_STACK_LINK_H_
#define SOLIBRE_TOOLKIT_API_STACK_LINK_H_

#include <cstddef>
#include <cstdint>

#include <solibre/toolkit/application.h>
#include <solibre/undo/undo_stack.h>

#include "core/events.h"
#include "core/text_models.h"
#include "core/typing_record.h"
#include "core/typing_steps.h"

namespace solibre::toolkit::detail {

/// The link of one stack, which the toolkit keeps for as long as a window or
/// the application uses the stack.
class StackLink final : public StackEvents,
                        public TextHistory,
                        public TextModel {
 public:
  /// A link of `stack`, whose Typing steps ask `application`'s worker; both
  /// outlive it.
  StackLink(Application &application, undo::UndoStack &stack);
  StackLink(const StackLink &) = delete;
  StackLink &operator=(const StackLink &) = delete;
  StackLink(StackLink &&) = delete;
  StackLink &operator=(StackLink &&) = delete;
  /// Takes the Typing steps out of the stack, unrun, as the stack's own
  /// destruction would, and the application's loop's hold of the link.
  ~StackLink() override;

  /// The stack.
  [[nodiscard]] undo::UndoStack &Stack() const { return *stack_; }

  /// One more user of the link.
  void Use() { ++users_; }
  /// One user less; whether none is left.
  [[nodiscard]] bool Release() { return --users_ == 0; }

  // What the worker tells the stack (toolkit-parts R51, R52).
  void TextStep(const FieldKey &field, Change change,
                std::uint32_t serial) override;
  void Forget(const FieldKey &field) override;
  void ForgetWindow(std::uint32_t window) override;
  void BreakAll() override;
  void UndoAsked(bool redo) override;
  [[nodiscard]] EditSteps &Steps() override { return typing_; }

  // What the Typing steps ask of the worker (R51). Before the application is
  // connected there is no worker, and no field to have a step.
  void UndoText(const FieldKey &field, std::uint32_t serial,
                bool redo) override;
  void TextBreak(const FieldKey &field, std::uint32_t serial) override;

  /// The models of the fields and areas of this stack, which its Typing steps
  /// of their own edits change.
  void Apply(const FieldKey &field, const TextChange &change,
             bool reverse) override;

 private:
  Application *application_;
  undo::UndoStack *stack_;
  TextModels models_;
  TypingSteps typing_;
  std::size_t users_ = 0;
};

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_API_STACK_LINK_H_
