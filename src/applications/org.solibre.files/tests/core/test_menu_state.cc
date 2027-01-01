// Covers: files-app R3, R4, R7, R9, R10, R11, R12, R19, R24, R28, R32, R45;
// file-libraries R18; files-whole-filesystem R7, R11, R13
//
// The state of each of Files' menu items from the facts about the target
// window: which are enabled while their rule holds, and the two titles that
// change.
#include "core/command.h"
#include "core/menu_state.h"

#include <string>
#include <utility>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"

namespace {

using solibre::files::Command;
using solibre::files::MenuFacts;
using solibre::files::MenuState;
using solibre::files::MenuStateOf;
using solibre::files::Selection;
using solibre::testing::Expect;

// A window on an ordinary folder with a document selected.
MenuFacts Window() {
  MenuFacts facts;
  facts.target = true;
  facts.can_close = true;
  facts.selection = Selection::kDocument;
  return facts;
}

void TestWithNoWindowOnlyNewWindowIsEnabled() {
  MenuFacts facts;
  facts.trash_holds = true;
  facts.can_undo = true;

  const MenuState state = MenuStateOf(facts);

  Expect(state.new_window);
  Expect(!state.empty_trash);
  Expect(!state.undo);
  Expect(!state.close_window);
  Expect(!state.new_folder);
  Expect(!state.open);
  Expect(!state.properties);
  Expect(!state.rename);
  Expect(!state.duplicate);
  Expect(!state.move_to_trash);
  Expect(!state.put_back);
  Expect(!state.add_to_sidebar);
  Expect(!state.remove_from_sidebar);
  Expect(!state.toggle_hidden);
  Expect(!state.filter);
  Expect(!state.back);
  Expect(!state.forward);
  Expect(!state.enclosing_folder);
  Expect(!state.go_to);
}

void TestAWindowEnablesTheItemsThatNeedOnlyIt() {
  const MenuState state = MenuStateOf(Window());

  Expect(state.new_window);
  Expect(state.close_window);
  Expect(state.new_folder);
  Expect(state.properties);
  Expect(state.toggle_hidden);
  Expect(state.filter);
  Expect(state.go_to);
  Expect(!state.back);
  Expect(!state.forward);
  Expect(!state.enclosing_folder);
  Expect(!state.empty_trash);
  Expect(!state.undo);
  Expect(!state.put_back);
}

void TestCloseWindowFollowsFilesHavingAWindow() {
  MenuFacts facts = Window();
  facts.can_close = false;

  Expect(!MenuStateOf(facts).close_window);
}

void TestNewFolderNeedsAFolderThatCanBeReadOutsideTheTrash() {
  MenuFacts facts = Window();
  facts.readable = false;
  Expect(!MenuStateOf(facts).new_folder);

  facts = Window();
  facts.in_trash = true;
  Expect(!MenuStateOf(facts).new_folder);
}

// Covers: files-whole-filesystem R11
void TestTheItemsThatChangeTheFolderNeedItToBeWritable() {
  MenuFacts facts = Window();
  Expect(MenuStateOf(facts).new_folder);
  Expect(MenuStateOf(facts).rename);
  Expect(MenuStateOf(facts).duplicate);
  Expect(MenuStateOf(facts).move_to_trash);

  facts.writable = false;
  Expect(!MenuStateOf(facts).new_folder);
  Expect(!MenuStateOf(facts).rename);
  Expect(!MenuStateOf(facts).duplicate);
  Expect(!MenuStateOf(facts).move_to_trash);
  Expect(MenuStateOf(facts).open);
  Expect(MenuStateOf(facts).properties);
}

// Covers: files-whole-filesystem R13
void TestOpenNeedsASelectedFolderOrDocument() {
  MenuFacts facts = Window();
  Expect(MenuStateOf(facts).open);
  facts.selection = Selection::kFolder;
  Expect(MenuStateOf(facts).open);
  facts.selection = Selection::kOther;
  Expect(!MenuStateOf(facts).open);
  facts.selection = Selection::kNone;
  Expect(!MenuStateOf(facts).open);
}

void TestRenameAndMoveToTrashNeedAnUnprotectedEntryOutsideTheTrash() {
  MenuFacts facts = Window();
  Expect(MenuStateOf(facts).rename);
  Expect(MenuStateOf(facts).move_to_trash);

  facts.selection_protected = true;
  Expect(!MenuStateOf(facts).rename);
  Expect(!MenuStateOf(facts).move_to_trash);

  facts = Window();
  facts.in_trash = true;
  Expect(!MenuStateOf(facts).rename);
  Expect(!MenuStateOf(facts).move_to_trash);

  facts = Window();
  facts.selection = Selection::kNone;
  Expect(!MenuStateOf(facts).rename);
  Expect(!MenuStateOf(facts).move_to_trash);
}

void TestDuplicateNeedsASelectedEntryOutsideTheTrash() {
  MenuFacts facts = Window();
  facts.selection_protected = true;
  Expect(MenuStateOf(facts).duplicate);
  facts.selection = Selection::kOther;
  Expect(MenuStateOf(facts).duplicate);

  facts.in_trash = true;
  Expect(!MenuStateOf(facts).duplicate);
  facts = Window();
  facts.selection = Selection::kNone;
  Expect(!MenuStateOf(facts).duplicate);
}

void TestPutBackNeedsASelectedTrashEntryWithARecord() {
  MenuFacts facts = Window();
  facts.in_trash = true;
  facts.can_put_back = true;
  Expect(MenuStateOf(facts).put_back);

  facts.can_put_back = false;
  Expect(!MenuStateOf(facts).put_back);

  facts.can_put_back = true;
  facts.selection = Selection::kNone;
  Expect(!MenuStateOf(facts).put_back);

  facts = Window();
  facts.can_put_back = true;
  Expect(!MenuStateOf(facts).put_back);
}

void TestEmptyTrashFollowsTheTrashHoldingAnEntry() {
  MenuFacts facts = Window();
  facts.trash_holds = true;

  Expect(MenuStateOf(facts).empty_trash);
}

void TestTheSidebarItemsFollowWhatMayBePinnedOrUnpinned() {
  MenuFacts facts = Window();
  facts.can_add_pin = true;
  Expect(MenuStateOf(facts).add_to_sidebar);
  Expect(!MenuStateOf(facts).remove_from_sidebar);

  facts.can_add_pin = false;
  facts.can_remove_pin = true;
  Expect(!MenuStateOf(facts).add_to_sidebar);
  Expect(MenuStateOf(facts).remove_from_sidebar);
}

void TestTheUndoItemTakesItsTitleAndStateFromTheStep() {
  MenuFacts facts = Window();
  facts.undo_title = "Undo Rename";
  facts.can_undo = true;

  const MenuState state = MenuStateOf(facts);

  Expect(state.undo);
  Expect(state.undo_title == "Undo Rename");
  Expect(MenuStateOf(Window()).undo_title == "Undo");
  Expect(!MenuStateOf(Window()).undo);
}

void TestTheHiddenFilesItemsTitleFollowsTheWindow() {
  MenuFacts facts = Window();
  Expect(MenuStateOf(facts).hidden_title == "Show Hidden Files");
  facts.hidden_shown = true;
  Expect(MenuStateOf(facts).hidden_title == "Hide Hidden Files");
}

void TestBackAndForwardFollowTheHistoryEnds() {
  MenuFacts facts = Window();
  facts.can_back = true;
  Expect(MenuStateOf(facts).back);
  Expect(!MenuStateOf(facts).forward);
  facts.can_forward = true;
  Expect(MenuStateOf(facts).forward);
}

// Covers: files-whole-filesystem R7
void TestEnclosingFolderNeedsAWindowWithAnEnclosingFolder() {
  MenuFacts facts = Window();
  Expect(!MenuStateOf(facts).enclosing_folder);
  facts.can_enclose = true;
  Expect(MenuStateOf(facts).enclosing_folder);

  facts.target = false;
  Expect(!MenuStateOf(facts).enclosing_folder);
}

// Covers: file-libraries R18: each command is the state of its own item and no
// other: with only one item enabled, only its command is.
void TestEnabledGivesTheStateOfEachCommandsItem() {
  const std::vector<std::pair<Command, bool MenuState::*>> items = {
      {Command::kNewWindow, &MenuState::new_window},
      {Command::kNewFolder, &MenuState::new_folder},
      {Command::kOpen, &MenuState::open},
      {Command::kCloseWindow, &MenuState::close_window},
      {Command::kProperties, &MenuState::properties},
      {Command::kRename, &MenuState::rename},
      {Command::kDuplicate, &MenuState::duplicate},
      {Command::kMoveToTrash, &MenuState::move_to_trash},
      {Command::kPutBack, &MenuState::put_back},
      {Command::kEmptyTrash, &MenuState::empty_trash},
      {Command::kAddToSidebar, &MenuState::add_to_sidebar},
      {Command::kRemoveFromSidebar, &MenuState::remove_from_sidebar},
      {Command::kUndo, &MenuState::undo},
      {Command::kToggleHidden, &MenuState::toggle_hidden},
      {Command::kFilter, &MenuState::filter},
      {Command::kBack, &MenuState::back},
      {Command::kForward, &MenuState::forward},
      {Command::kEnclosingFolder, &MenuState::enclosing_folder},
      {Command::kGoTo, &MenuState::go_to}};
  for (const auto &[enabled, field] : items) {
    MenuState state;
    state.*field = true;
    for (const auto &[command, unused] : items) {
      Expect(state.Enabled(command) == (command == enabled));
    }
  }
}

}  // namespace

int main() {
  TestWithNoWindowOnlyNewWindowIsEnabled();
  TestAWindowEnablesTheItemsThatNeedOnlyIt();
  TestCloseWindowFollowsFilesHavingAWindow();
  TestNewFolderNeedsAFolderThatCanBeReadOutsideTheTrash();
  TestTheItemsThatChangeTheFolderNeedItToBeWritable();
  TestOpenNeedsASelectedFolderOrDocument();
  TestRenameAndMoveToTrashNeedAnUnprotectedEntryOutsideTheTrash();
  TestDuplicateNeedsASelectedEntryOutsideTheTrash();
  TestPutBackNeedsASelectedTrashEntryWithARecord();
  TestEmptyTrashFollowsTheTrashHoldingAnEntry();
  TestTheSidebarItemsFollowWhatMayBePinnedOrUnpinned();
  TestTheUndoItemTakesItsTitleAndStateFromTheStep();
  TestTheHiddenFilesItemsTitleFollowsTheWindow();
  TestBackAndForwardFollowTheHistoryEnds();
  TestEnclosingFolderNeedsAWindowWithAnEnclosingFolder();
  TestEnabledGivesTheStateOfEachCommandsItem();
  return check_status();
}
