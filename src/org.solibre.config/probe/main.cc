// The config probe: a client built on the library, for the smoke test (R60).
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
  solibre::config::probe::LibraryOpener opener;
  solibre::config::probe::StdoutOutput output;
  return solibre::config::probe::RunProbe(args, opener, output);
}
