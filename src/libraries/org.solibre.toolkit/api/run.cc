#include <solibre/toolkit/run.h>

#include <cstdio>
#include <functional>
#include <string>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/error.h>

namespace solibre::toolkit {

int RunApplication(Application &application, const std::string &name,
                   const std::function<bool()> &start, const Say &say,
                   const std::string &made) {
  const auto connected = application.Connect();
  if (!connected && connected.error() != Error::kAlreadyConnected) {
    say(name + ": cannot connect to the display");
    return 1;
  }
  if (!start()) {
    say(name + ": cannot make the " + made);
    return 1;
  }
  const int status = application.Run();
  if (status != 0) {
    const std::string failure = application.LastFailure();
    if (!failure.empty()) {
      say(name + ": " + failure);
    }
  }
  return status;
}

void SayOnStandardError(const std::string &line) {
  std::fputs((line + "\n").c_str(), stderr);
}

}  // namespace solibre::toolkit
