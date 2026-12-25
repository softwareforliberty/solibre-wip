#include "recent_documents.h"

#include <algorithm>
#include <cstddef>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include "display_name.h"
#include "document_titles.h"

namespace solibre::appframework::detail {

namespace {

// What follows a name that another entry shares: an em dash and the folder.
constexpr std::string_view kBeforeFolder = " \xE2\x80\x94 ";

constexpr char kSeparator = '/';

// The display name of the folder that holds `path`; the separator alone for
// the root.
std::string FolderName(const std::string &path) {
  const std::size_t last = path.rfind(kSeparator);
  const bool at_root = last == 0 || last == std::string::npos;
  return at_root ? std::string(1, kSeparator)
                 : NameOf(std::string_view(path).substr(0, last), 1);
}

// Whether `path` can be an entry: not empty (an untitled document) and valid
// UTF-8, which `Printable` leaves as it is (R20).
bool Admitted(const std::string &path) {
  return !path.empty() && Printable(path) == path;
}

}  // namespace

bool RecentDocuments::Add(const std::string &path) {
  if (!Admitted(path)) {
    return false;
  }
  std::erase(paths_, path);
  paths_.insert(paths_.begin(), path);
  if (paths_.size() > kMostRecent) {
    paths_.resize(kMostRecent);
  }
  return true;
}

bool RecentDocuments::Move(const std::string &from, const std::string &to) {
  if (std::ranges::find(paths_, from) == paths_.end()) {
    return false;
  }
  if (!Admitted(to)) {
    std::erase(paths_, from);
    return true;
  }
  if (from != to) {
    std::erase(paths_, to);
  }
  *std::ranges::find(paths_, from) = to;
  return true;
}

bool RecentDocuments::Drop(const std::string &path) {
  return std::erase(paths_, path) > 0;
}

bool RecentDocuments::Clear() {
  const bool held = !paths_.empty();
  paths_.clear();
  return held;
}

bool RecentDocuments::KeepExisting(
    const std::function<bool(const std::string &)> &exists) {
  return std::erase_if(paths_, [&exists](const std::string &path) {
           return !exists(path);
         }) > 0;
}

std::vector<std::string> RecentDocuments::Titles() const {
  std::vector<std::string> names;
  names.reserve(paths_.size());
  for (const std::string &path : paths_) {
    names.push_back(NameOf(path, 1));
  }
  std::vector<std::string> titles = names;
  for (std::size_t i = 0; i < titles.size(); ++i) {
    if (std::ranges::count(names, names[i]) > 1) {
      titles[i] += kBeforeFolder;
      titles[i] += FolderName(paths_[i]);
    }
  }
  for (std::string &title : titles) {
    title = Shortened(title, kMostItemBytes, kCutItemBytes);
  }
  return titles;
}

}  // namespace solibre::appframework::detail
