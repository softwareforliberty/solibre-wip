#include "document_model.h"

#include <utility>

#include <solibre/toolkit/area_text.h>

namespace solibre::texteditor {

void DocumentModel::SetSaved(toolkit::AreaText saved) {
  saved_ = std::move(saved);
}

void DocumentModel::OnEdited(const toolkit::AreaText &now) {
  edited_(!(now == saved_));
}

}  // namespace solibre::texteditor
