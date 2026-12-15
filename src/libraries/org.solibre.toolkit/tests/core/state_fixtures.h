// What Text Editor's state tests share: the kinds of a run of effects, and
// opening a file through the read it takes.
#ifndef TESTS_ORG_SOLIBRE_TOOLKIT_CORE_STATE_FIXTURES_H_
#define TESTS_ORG_SOLIBRE_TOOLKIT_CORE_STATE_FIXTURES_H_

#include <cstdint>
#include <string>
#include <vector>

#include <solibre/toolkit/types.h>
#include "../../../../../tests/support/cxx/expect.h"
#include "core/document_state.h"
// jscpd:ignore-start (a copy of Text Editor's code, until the shared-file-parts
// adoption run makes Text Editor use this one)

namespace solibre::toolkit::detail::testing {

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

/// What a call that waits on the documents' settle (spreadsheet R27) does once
/// each document it asked of has settled to true: the effects of the last
/// settle, or `effects` themselves when it asked for none.
inline Effects Through(DocumentState &state, const Effects &effects) {
  Effects result = effects;
  for (const Effect &effect : effects) {
    if (effect.kind == Kind::kSettle) {
      result = state.Settled(effect.doc, true);
    }
  }
  return result;
}

/// Opens `path`: checks it asks for a read, and tells the state the read gave
/// `result`. Gives the effects of the result.
inline Effects OpenWith(DocumentState &state, const std::string &path,
                        const OpenResult &result) {
  ExpectKinds(DocumentState::Open(path), {Kind::kRead});
  return state.ReadDone(path, result);
}

/// Opens `path` as text of the file with the inode, and gives the id of the
/// one document that opened.
inline DocId OpenFile(DocumentState &state, const std::string &path,
                      std::uint64_t inode) {
  const Effects shown = OpenWith(state, path, FileId{1, inode});
  solibre::testing::Expect(shown.size() == 1);
  return shown.empty() ? 0 : shown.front().doc;
}

}  // namespace solibre::toolkit::detail::testing

// jscpd:ignore-end
#endif  // TESTS_ORG_SOLIBRE_TOOLKIT_CORE_STATE_FIXTURES_H_
