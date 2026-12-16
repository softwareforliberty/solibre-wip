# How do the main undo managers behave (NSUndoManager, QUndoStack, SerenityOS GUI::UndoStack)?

Checked: 2026-12-16, against the macOS 27 SDK headers (Foundation `NSUndoManager.h`, AppKit `NSDocument.h`, `NSTextView.h`), Apple's current reference pages and archived Undo Architecture guide; Qt `qtbase` tag v6.8.0 (`src/gui/util/qundostack.cpp`, `qundogroup.cpp`); SerenityOS `master` (tip 5ed64982, 2026-12-15) `Userland/Libraries/LibGUI/UndoStack.{h,cpp}`, `Command.h`, `TextDocument.{h,cpp}`, `TextEditor.cpp`.

## Answer

- **NSUndoManager.** By default it opens a group the first time an action is registered in a run-loop pass and closes it at the end of that pass (`groupsByEvent` = YES). `levelsOfUndo` defaults to 0, which means no limit. Disable and enable calls are counted and must balance. Actions registered while undoing go onto the redo stack, and actions registered while redoing go onto the undo stack. The action name is set per group and shown as "Undo <name>", or as plain "Undo" when no name was set. NSDocument's edited state follows the manager's notifications: a group closing counts as Done, an undo as Undone, a redo as Redone.
- **NSTextView.** Apple documents only this much: typing is coalesced until `breakUndoCoalescing` is called, which you should call at save points. For text fields and cells, "once the insertion point leaves the field or cell, prior operations cannot be undone". Apple does not document what stays on the window's undo manager after editing ends.
- **QUndoStack.** Two commands merge only if both share an `id()` that is not -1, `mergeWith` returns true, and the stack is not at its clean index (inside a macro, the clean index is not checked). It keeps a clean index, which `setClean` sets and `resetClean` sets to -1, and it emits `cleanChanged` when the clean state changes. `undoLimit` defaults to 0 (unlimited) and can only be set while the stack is empty. Obsolete commands are deleted. While a macro is open the stack is disabled. `QUndoGroup` sends undo and redo to one active stack.
- **SerenityOS GUI::UndoStack.** It merges the pushed command into the top one only when the stack is modified, that is, not at its clean index. It keeps an optional clean index through `set_current_unmodified` and `is_current_modified`. It fires a single `on_state_change` callback. A command's `action_text` gives menu text like "&Undo Insert Text". It has no undo limit, no grouping and no macros.

## Findings

### (a) NSUndoManager and AppKit

- `groupsByEvent`: "If `true`, the receiver automatically creates undo groups around each pass of the run loop. The default is `true`. If you turn automatic grouping off, you must close groups explicitly before invoking either `undo` or `undoNestedGroup`." [1][3]
- Run-loop grouping: "The first time it is asked to record an undo operation in the run loop, it creates a new group. Then, at the end of the loop, it closes the group." All operations registered in one run-loop cycle are undone together. [4] The header gives the run-loop ordering used for the close, `NSUndoCloseGroupingRunLoopOrdering = 350000`, and `runLoopModes` sets which modes the close runs in (by default only the default mode). [1]
- `undo` closes the top-level group if its nesting level is 1. It raises `NSInternalInconsistencyException` if more than one group is open. Groups can nest. `undoNestedGroup` undoes the last group, whether top-level or nested. [1][5]
- `levelsOfUndo` limits the number of top-level groups. "A limit of 0 indicates no limit … The default is 0." When closing a group pushes the count over the limit, the oldest groups are dropped, and lowering the limit drops them at once. [1][4]
- `disableUndoRegistration` "can be invoked multiple times by multiple clients. The `enableUndoRegistration` method must be invoked an equal number of times to re-enable undo registration". An enable without a matching disable raises `NSInternalInconsistencyException`. [1]
- Undo becomes redo: `undo` "applies all the undo operations in that group (recording any undo operations as redo operations instead)". While undoing, the manager "records these operations as redo operations on the redo stack". Redo "pull[s] the operations off the redo stack … and push[es] them back onto the undo stack". `redo` records its operations "on the undo stack as a single group". Registering a new undo operation clears the redo stack. [1][4][5]
- `setActionName:` names the current group, so call it when you register the operation. An empty string removes the name. `undoActionName` returns "" when there is no name or nothing to undo. [1][6]
- `undoMenuItemTitle` returns "Undo <name>". It returns "Undo" when no name was set, and per the header it returns nil when there is nothing to undo, although the comment a few lines above in the same header says "Undo" in that case. `undoMenuItemTitle` calls `undoMenuTitleForUndoActionName:`, which subclasses can override to localize the pattern (the default pattern comes from `undo.strings`). The manager localizes "Undo"/"Redo" but only appends the action name, so apps must localize action names themselves. [1][6]
- `removeAllActionsWithTarget:` "Clears the undo and redo stacks of all operations involving the specified target". It does not re-enable a disabled manager. `removeAllActions` clears both stacks and re-enables the manager. A client that shares a manager should call `removeAllActionsWithTarget:self` before it is deallocated, because the manager does not retain targets. [1][3][7]
- Notifications [1][8]:
  - `NSUndoManagerCheckpointNotification` posts when a group opens or closes (except when a top-level group opens), on undo and redo, and when `canRedo` is checked.
  - `DidOpenUndoGroup` posts from `beginUndoGrouping`.
  - `WillCloseUndoGroup` posts before a group closes. Its userInfo may hold `NSUndoManagerGroupIsDiscardableKey`.
  - `DidCloseUndoGroup` posts after a group closes (macOS 10.7 and later).
  - `WillUndoChange`/`DidUndoChange` post around `undo` and `undoNestedGroup`, and `WillRedoChange`/`DidRedoChange` post around `redo`.
- Discardable actions: `setActionIsDiscardable:` marks an action that can be dropped if the document can't be saved, such as a change of the visible area. NSDocument has a matching `NSChangeDiscardable` mask. [1][2]
- NSDocument [2][9][10]:
  - Its built-in undo support calls `updateChangeCount:NSChangeDone` on `NSUndoManagerWillCloseUndoGroupNotification`, `NSChangeUndone` on `DidUndoChange`, and `NSChangeRedone` on `DidRedoChange`. `setUndoManager:` registers the document for these notifications.
  - Saving and reverting use `NSChangeCleared`. Revert also calls `removeAllActions`.
  - `isDocumentEdited` is NO right after `NSChangeCleared` and YES once later changes are recorded. The `updateChangeCount:` reference says a change count of 0 means there is nothing to save.
  - `updateChangeCount:` also sends `setDocumentEdited:` to the window controllers.
  - Apps that use the built-in undo should never need to call `updateChangeCount:` themselves.
- Window undo manager: `NSResponder` walks the responder chain to find an `undoManager`. NSWindow asks its delegate through `windowWillReturnUndoManager:`, and if the delegate doesn't answer, the window makes its own manager for itself and its views. Document apps usually return the document's manager. [9]
- NSTextView [9][11][12]:
  - Undo is opt-in (`allowsUndo`). A text view uses the window's manager unless its delegate supplies one through `undoManagerForTextView:`.
  - `breakUndoCoalescing` makes "successive typing operations" coalesce "in a new undo grouping". Call it "when saving the receiver's contents to preserve proper tracking of unsaved changes and the document's dirty state".
  - `isCoalescingUndo` reports whether coalescing is in progress (macOS 10.6 and later).
- Text fields and cells (the field editor): "The default undo and redo behavior applies to text fields and text in cells as long as the field or cell is the first responder … Once the insertion point leaves the field or cell, prior operations cannot be undone." [9]

### (b) Qt QUndoStack and QUndoCommand (6.8.0) [13]

- `id()` returns -1 by default, which means "no compression". `push` calls `mergeWith` on the current command only when all of these hold:
  - there is a current command,
  - `cur->id() != -1 && cur->id() == cmd->id()`,
  - `(macro || index != clean_index)`.

  So a command at the clean index never absorbs a new one, which means a save point always separates two merged runs. Inside a macro the clean check is skipped. When a merge succeeds the new command is deleted. The default `mergeWith` returns false. Its contract is that the merged `redo()`/`undo()` must have the same effect as both commands together.
- `push` runs `cmd->redo()` first (unless the command is obsolete) and then deletes every command above the index. If the clean index was among the deleted commands, the clean index becomes -1 and the clean state can't come back.
- Clean state:
  - `setClean()` sets the clean index to the current index and emits `cleanChanged(true)` if the stack was not already clean. It warns and does nothing inside a macro.
  - `isClean()` is `clean_index == index`, and is false while a macro is open.
  - `resetClean()` sets the clean index to -1 and emits `cleanChanged(false)` if the stack was clean.
  - `cleanChanged` fires whenever undo or redo enters or leaves the clean index.
  - `clear()` makes the stack clean (index 0, clean index 0).
- `undoLimit` defaults to 0 (no limit). It may be set only while the stack is empty, otherwise Qt warns and ignores it. Excess commands are deleted from the bottom, and a macro counts as one command. If the clean command is deleted, the clean index becomes -1. The limit is not applied while a macro is open.
- `setObsolete(true)`:
  - Checked after redo or merge in `push`: an obsolete command is deleted instead of pushed, and a merged command that becomes obsolete is removed, so the index steps back.
  - Checked in `undo()` and `redo()`, where an obsolete command is deleted. If the clean index lay beyond it, `resetClean()` is called. An example is a move followed by a move back.
- `beginMacro(text)`:
  - Pushes an empty parent command, and later pushes become its children. Macros can nest.
  - While a macro is open, `canUndo` and `canRedo` are false, `undo`/`redo` do nothing (they only warn), `indexChanged`/`cleanChanged` are not emitted, and the actions are disabled.
  - The outermost `endMacro()` applies the limit and emits `indexChanged` once. A macro's own `id()` is -1, so a macro never merges with the next command.
- Text: `setText("a\nb")` splits the text into `text()` (shown in QUndoView) and `actionText()` (used in menus). `undoText()` returns the `actionText()` of the command below the index, or "" when there is none or a macro is open.
- `createUndoAction(parent, prefix)` returns a QAction that tracks `canUndoChanged` and `undoTextChanged`. With an empty prefix its text is `tr("Undo %1")`, falling back to `tr("Undo")` when there is no undo text. Other signals: `indexChanged`, `canUndoChanged`, `canRedoChanged`, `undoTextChanged`, `redoTextChanged`, `cleanChanged`.
- `QUndoGroup` [14]:
  - It holds many stacks and at most one active stack. A stack belongs to one group at most.
  - The app must call `setActive()` or `setActiveStack()` itself, usually when a document window gains focus.
  - The group's `undo()`/`redo()` and its created actions forward to the active stack and re-emit that stack's signals. With no active stack, the actions are disabled and their text is empty.
  - Removing or deleting the active stack sets the active stack to null. `setActive` on a stack with no group has no effect.

### (c) SerenityOS GUI::UndoStack and GUI::Command (master) [15][16]

- `Command` has virtual `undo()`, `redo()`, `action_text()` (default empty) and `merge_with(Command const&)` (default false). It has no id.
- `push`/`try_push`:
  - Deletes every command above the index, and clears the clean index if it now lies past the end.
  - If the stack is not empty and `is_current_modified()`, calls `m_stack.last()->merge_with(*command)`. If that returns true the new command is dropped, and `on_state_change` is not called.
  - Otherwise appends the command and calls `on_state_change`.
  - So, as in Qt, a command at the clean point never absorbs new edits.
  - `push` does not run `redo()`: the caller applies the change itself.
- Clean state:
  - `set_current_unmodified()` sets the clean index to the current index, records a timestamp (`last_unmodified_timestamp`) and calls `on_state_change` if the clean index changed.
  - `is_current_modified()` is false for an empty stack, true when there is no clean index, and otherwise true when the index differs from the clean index.
  - `clear()` empties the stack and removes the clean index.
- `on_state_change` is a single `Function<void()>` callback, called after `undo`, `redo`, a push that did not merge, `set_current_unmodified` and `clear`. It has no undo limit, macros or grouping.
- `undo_action_text()` and `redo_action_text()` return the command's `action_text()`, or an empty Optional when there is nothing to undo or redo.
- `TextEditor` builds the menu text "&Undo" plus a space and the text, for example "&Undo Insert Text" or "&Undo Remove Text". It re-reads that text and `is_modified()` on every state change.
- Text merge rule in `TextDocument`:
  - `InsertTextCommand` merges only with another insert that starts where it ends on the same line, within `COMMAND_COMMIT_TIME` = 400 ms of the last merge, and not when a whitespace insert follows non-whitespace (so words break the run).
  - `RemoveTextCommand` merges backspaces the same way.

## Sources

1. Foundation `NSUndoManager.h`, macOS 27 SDK, `/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk/System/Library/Frameworks/Foundation.framework/Versions/C/Headers/NSUndoManager.h`, read 2026-12-16.
2. AppKit `NSDocument.h`, macOS 27 SDK, same SDK `AppKit.framework/Versions/C/Headers/NSDocument.h` (lines 27-53, 226, 671-699), read 2026-12-16.
3. Apple reference, `UndoManager.groupsByEvent` and `removeAllActions(withTarget:)`, https://developer.apple.com/documentation/foundation/undomanager/groupsbyevent and …/removeallactions(withtarget:), read 2026-12-16.
4. Apple Undo Architecture guide, "Undo Manager", https://developer.apple.com/library/archive/documentation/Cocoa/Conceptual/UndoArchitecture/Articles/UndoManager.html, read 2026-12-16.
5. Same guide, "Performing Undo and Redo", …/Articles/PerformingUndo.html, read 2026-12-16.
6. Same guide, "Setting Action Names", …/Articles/SettingUndoNames.html, read 2026-12-16.
7. Same guide, "Clearing the Undo Stack", …/Articles/CleaningUndoStack.html, read 2026-12-16.
8. Same guide, "Using Undo Notifications", …/Articles/UndoNotifications.html, read 2026-12-16.
9. Same guide, "Using Undo in AppKit-Based Applications", …/Articles/AppKitUndo.html, read 2026-12-16.
10. Apple reference, `NSDocument.updateChangeCount(_:)`, https://developer.apple.com/documentation/appkit/nsdocument/updatechangecount(_:), read 2026-12-16.
11. AppKit `NSTextView.h`, macOS 27 SDK (lines 403-408, 669), read 2026-12-16.
12. Apple reference, `NSTextView.breakUndoCoalescing()`, `allowsUndo` and `isCoalescingUndo`, https://developer.apple.com/documentation/appkit/nstextview/breakundocoalescing(), read 2026-12-16.
13. Qt `qundostack.cpp` at v6.8.0, https://raw.githubusercontent.com/qt/qtbase/v6.8.0/src/gui/util/qundostack.cpp, read 2026-12-16.
14. Qt `qundogroup.cpp` at v6.8.0, https://raw.githubusercontent.com/qt/qtbase/v6.8.0/src/gui/util/qundogroup.cpp, read 2026-12-16.
15. SerenityOS `UndoStack.h`, `UndoStack.cpp` and `Command.h`, master at 5ed64982, https://github.com/SerenityOS/serenity/tree/master/Userland/Libraries/LibGUI, read 2026-12-16.
16. SerenityOS `TextDocument.h`, `TextDocument.cpp` (lines 687-832) and `TextEditor.cpp` (`document_did_update_undo_stack`), same tree, read 2026-12-16.

## Not settled

- **The field editor's undo after editing ends.** Apple says only that once the insertion point leaves a text field or cell, "prior operations cannot be undone". It does not document how this happens: whether the typing group is removed from the window's undo manager (for example through `removeAllActionsWithTarget:`), or left in place but made inert. Cocoa-dev mailing-list threads (secondary sources, 2002-2013) report both the stack being cleared at commit and a stale "Undo Typing" left behind. AppKit is closed source, so this needs a test on a Mac, not a citation.
- **The "Typing" action name.** None of the headers or Apple docs I read states that NSTextView names its coalesced group "Typing". "Undo Typing" is the visible menu title, but the docs don't specify it.
- **`undoMenuItemTitle` with nothing to undo.** The SDK header contradicts itself: the comment says "Undo", and the property doc says nil.
- **How long NSTextView coalesces.** Apple does not document when coalescing ends on its own (selection change, a pause, or a run-loop boundary), apart from `breakUndoCoalescing`.
- **NSDocument's change-count arithmetic.** The `updateChangeCount` reference describes it loosely ("decrement the change count when an undo or redo operation is performed"). The header puts the rule in terms of `isDocumentEdited` history instead. Neither states exactly how Redone is counted.
