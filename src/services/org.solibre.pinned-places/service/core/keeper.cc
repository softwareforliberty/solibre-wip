#include "service/core/keeper.h"

#include <expected>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "core/pin_list.h"
#include "core/pin_types.h"
#include "service/core/messages.h"
#include "service/core/ports.h"

namespace solibre::pinned_places::service {

Keeper::Keeper(ListStore &store, Log &log) : store_(store), log_(log) {}

void Keeper::Load(const std::vector<std::string> &values) {
  list_ = Clean(values);
}

Applied Keeper::Apply(const Request &request) {
  const std::expected<bool, Refusal> result =
      pinned_places::Apply(request, list_);
  if (result.value_or(false)) {
    store_.Store(list_);
  }
  return {.result = result, .list = list_};
}

std::optional<List> Keeper::Stored(const std::vector<std::string> &values) {
  List cleaned = Clean(values);
  if (cleaned == list_) {
    return std::nullopt;
  }
  list_ = std::move(cleaned);
  return list_;
}

List Keeper::Clean(const std::vector<std::string> &values) {
  Cleaned cleaned = pinned_places::Clean(values);
  if (cleaned.dropped > 0) {
    store_.Store(cleaned.list);
    log_.Line(messages::Dropped(cleaned.dropped));
  }
  return std::move(cleaned.list);
}

}  // namespace solibre::pinned_places::service
