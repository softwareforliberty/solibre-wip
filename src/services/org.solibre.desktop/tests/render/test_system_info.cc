// Covers: desktop About windows
//
// What About Solibre reads of the system: the kernel from `uname`. The edition
// comes from the kernel's command line, which a test machine has no
// `/virtual/processes/cmdline` for, so it is empty there.
#include "sys/system_info.h"

#include <string>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "core/about_content.h"

namespace {

using solibre::desktop::ReadSystemInfo;
using solibre::desktop::SystemInfo;
using solibre::testing::Expect;

void TestTheKernelsReleaseAndMachineComeFromUname() {
  const SystemInfo info = ReadSystemInfo();

  Expect(!info.release.empty());
  Expect(!info.machine.empty());
  Expect(info.edition.find('\n') == std::string::npos);
}

}  // namespace

int main() {
  TestTheKernelsReleaseAndMachineComeFromUname();
  return check_status();
}
