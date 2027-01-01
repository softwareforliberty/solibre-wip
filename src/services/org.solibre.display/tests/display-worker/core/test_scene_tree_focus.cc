// Covers: controls-state-in-app-part-1 R12
//
// The scene trees' focus moves: a `focus-field` with `within` set.
#include "core/scene_tree.h"

#include <cstdint>
#include <string>
#include <vector>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"
#include "placed.h"
#include "protocol/app.h"

// The numbers are the cases' nodes.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::CommitResult;
using solibre::display::FocusMove;
using solibre::display::FocusRequest;
using solibre::display::SceneTrees;
using solibre::display::protocol::app::NodeKind;
using solibre::display::testing::Added;
using solibre::display::testing::FixedWindow;
using solibre::testing::Expect;
namespace app = solibre::display::protocol::app;

// The message's problem, or `ok`.
std::string Says(SceneTrees &trees, const app::FromApp &message) {
  const auto done = trees.Apply(message);
  return done ? "ok" : done.error();
}

// Window 1, shown, with a box 4 holding radio options 5 and 6, and a field 7
// outside it, committed.
SceneTrees WithAGroupAndAField() {
  SceneTrees trees(1);
  Expect(Says(trees, FixedWindow(100, 80)) == "ok");
  Expect(Says(trees, Added(4, NodeKind::kBox)) == "ok");
  Expect(Says(trees, Added(5, NodeKind::kChoice, 4)) == "ok");
  Expect(Says(trees, Added(6, NodeKind::kChoice, 4)) == "ok");
  Expect(Says(trees, Added(7, NodeKind::kField)) == "ok");
  (void)trees.Commit();
  return trees;
}

app::FocusField Move(std::uint32_t node, int within, bool reveal = true) {
  return app::FocusField{
      .window = 1, .node = node, .within = within, .reveal = reveal};
}

// Covers: controls-state-in-app-part-1 R12: every move of a commit is given,
// in the app's order, apart from the commit's one focus request.
void TestACommitGivesItsMovesInOrderApartFromTheRequest() {
  SceneTrees trees = WithAGroupAndAField();
  Expect(Says(trees, Move(6, 4)) == "ok");
  Expect(Says(trees, app::FocusField{.window = 1, .node = 7}) == "ok");
  Expect(Says(trees, Move(5, 4, false)) == "ok");
  const CommitResult result = trees.Commit();
  const std::vector<FocusMove> moves = {
      {.window = 1, .within = 4, .node = 6, .reveal = true},
      {.window = 1, .within = 4, .node = 5, .reveal = false}};
  Expect(result.moves == moves);
  Expect(result.focus == std::vector<FocusRequest>{{.window = 1, .node = 7U}});
  Expect(trees.Commit().moves.empty());
}

// Covers: controls-state-in-app-part-1 R12: a move names a node of the window
// to stay within.
void TestAMoveWithinANodeThatIsNotInUseIsRefused() {
  SceneTrees trees = WithAGroupAndAField();
  Expect(Says(trees, Move(5, 9)) == "node 9 is not in use");
  Expect(trees.Commit().moves.empty());
}

// Covers: controls-state-in-app-part-1 R12: a move's node is below the node it
// is to stay within.
void TestAMoveWithinANodeThatDoesNotHoldItsNodeIsRefused() {
  SceneTrees trees = WithAGroupAndAField();
  Expect(Says(trees, Move(7, 4)) == "node 7 is not inside node 4");
  Expect(trees.Commit().moves.empty());
}

// Covers: files-app R39; controls-state-in-app-part-1 R12: a request without
// `within` is the app's own, of which the commit's last still wins.
void TestOfTheRequestsWithoutWithinTheLastStillWins() {
  SceneTrees trees = WithAGroupAndAField();
  Expect(Says(trees, app::FocusField{.window = 1, .node = 5}) == "ok");
  Expect(Says(trees, app::FocusField{.window = 1, .node = 7}) == "ok");
  const CommitResult result = trees.Commit();
  Expect(result.moves.empty());
  Expect(result.focus == std::vector<FocusRequest>{{.window = 1, .node = 7U}});
}

}  // namespace

int main() {
  TestOfTheRequestsWithoutWithinTheLastStillWins();
  TestAMoveWithinANodeThatDoesNotHoldItsNodeIsRefused();
  TestACommitGivesItsMovesInOrderApartFromTheRequest();
  TestAMoveWithinANodeThatIsNotInUseIsRefused();
  return check_status();
}
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
