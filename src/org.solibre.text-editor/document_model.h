// One document's view model (text-editor R20, R24): the text it has saved,
// against which each edit of its text area says whether the document is
// edited.
#ifndef SOLIBRE_TEXT_EDITOR_DOCUMENT_MODEL_H_
#define SOLIBRE_TEXT_EDITOR_DOCUMENT_MODEL_H_

#include <functional>
#include <utility>

#include <solibre/toolkit/area_text.h>

namespace solibre::texteditor {

class DocumentModel {
 public:
  /// What the model tells its owner after each edit: whether the text now
  /// differs from the saved one.
  using Edited = std::function<void(bool edited)>;

  /// A model whose saved text is empty.
  explicit DocumentModel(Edited edited) : edited_(std::move(edited)) {}

  /// The text now saved: what `TextArea::SetText` gave when it returned, or
  /// the text a save wrote.
  void SetSaved(toolkit::AreaText saved);
  /// The text area's text is `now`, after an edit: tells the owner whether it
  /// is edited.
  void OnEdited(const toolkit::AreaText &now);

 private:
  Edited edited_;
  toolkit::AreaText saved_;
};

}  // namespace solibre::texteditor

#endif  // SOLIBRE_TEXT_EDITOR_DOCUMENT_MODEL_H_
