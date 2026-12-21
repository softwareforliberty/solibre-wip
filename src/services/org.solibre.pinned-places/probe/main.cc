// The pinned-places probe: a client built on the library, for the smoke test
// (R52).
// jscpd:ignore-start (a counterpart of the config service's, each bundle
// keeping its own)
#include <cstddef>
#include <span>
#include <string_view>
#include <vector>

#include "probe/core/commands.h"
#include "probe/sys/opener.h"

int main(int argc, char **argv) {
  const std::span<char *> words(argv, static_cast<std::size_t>(argc));
  std::vector<std::string_view> args;
  for (const char *word : words.subspan(1)) {
    args.emplace_back(word);
  }
  solibre::pinned_places::probe::LibraryOpener opener;
  // jscpd:ignore-end
  solibre::pinned_places::probe::StdoutOutput output;
  return solibre::pinned_places::probe::RunProbe(args, opener, output);
}
