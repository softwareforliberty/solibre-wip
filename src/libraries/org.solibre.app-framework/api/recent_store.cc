#include <solibre/app-framework/recent_store.h>

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <solibre/toolkit/application.h>

#include "core/state_names.h"
#include "sys/system_recent_store.h"

namespace solibre::appframework {

namespace {

// A store that keeps the list for the run only, for an app whose state
// folder can't be named (R27).
class MemoryRecentStore final : public RecentStore {
 public:
  [[nodiscard]] std::vector<std::string> Load() override { return paths_; }
  [[nodiscard]] bool Store(const std::vector<std::string> &paths) override {
    paths_ = paths;
    return true;
  }

 private:
  std::vector<std::string> paths_;
};

}  // namespace

std::unique_ptr<RecentStore> MakeRecentStore(
    const toolkit::Application &application) {
  const std::optional<std::string> id = application.AppId();
  const std::string edition = detail::SystemEdition();
  if (!id || !detail::IsAppId(*id) || !detail::IsEditionId(edition)) {
    return std::make_unique<MemoryRecentStore>();
  }
  return detail::MakeStateRecentStore(edition, *id);
}

}  // namespace solibre::appframework
