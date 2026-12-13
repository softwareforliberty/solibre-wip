// What Text Editor's state tests share: the kinds of a run of effects, and
// opening a file through the read it takes.
#ifndef TESTS_ORG_SOLIBRE_TEXT_EDITOR_CORE_STATE_FIXTURES_H_
#define TESTS_ORG_SOLIBRE_TEXT_EDITOR_CORE_STATE_FIXTURES_H_

#include <cstdint>
#include <string>
#include <vector>

#include "../../../../../tests/support/cxx/expect.h"
#include "core/editor_ports.h"
#include "core/editor_state.h"

namespace solibre::texteditor::testing {

using Kind = Effect::Kind;

/// The kind of each of `effects`, in order.
inline std::vector<Kind> KindsOf(const Effects &effects) {
  std::vector<Kind> kinds;
  kinds.reserve(effects.size());
  for (const Effect &effect : effects) {
    kinds.push_back(effect.kind);
  }
  return kinds;
}

/// Checks that `effects` are of exactly these kinds, in order.
inline void ExpectKinds(const Effects &effects,
                        const std::vector<Kind> &kinds) {
  solibre::testing::Expect(KindsOf(effects) == kinds);
}

/// Opens `path`: checks it asks for a read, and tells the state the read gave
/// `result`. Gives the effects of the result.
inline Effects OpenWith(EditorState &state, const std::string &path,
                        const OpenResult &result) {
  ExpectKinds(EditorState::Open(path), {Kind::kRead});
  return state.ReadDone(path, result);
}

/// Opens `path` as text of the file with the inode, and gives the id of the
/// one document that opened.
inline DocId OpenFile(EditorState &state, const std::string &path,
                      std::uint64_t inode, Ending ending = Ending::kLf) {
  const Effects shown =
      OpenWith(state, path, ReadText{FileId{1, inode}, ending});
  solibre::testing::Expect(shown.size() == 1);
  return shown.empty() ? 0 : shown.front().doc;
}

}  // namespace solibre::texteditor::testing

#endif  // TESTS_ORG_SOLIBRE_TEXT_EDITOR_CORE_STATE_FIXTURES_H_
