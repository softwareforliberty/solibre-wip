// What the demo's File chooser section makes its windows with (app-framework
// R17): the file-chooser library's types, so a test can stand in for the
// windows.
#ifndef SOLIBRE_DEMO_PAGES_CHOOSER_MAKER_H_
#define SOLIBRE_DEMO_PAGES_CHOOSER_MAKER_H_

#include <memory>

#include <solibre/file-chooser/chooser.h>

namespace solibre::demo {

/// Makes the Save and Open windows of the File chooser section.
class ChooserMaker {
 public:
  ChooserMaker() = default;
  ChooserMaker(const ChooserMaker &) = delete;
  ChooserMaker &operator=(const ChooserMaker &) = delete;
  ChooserMaker(ChooserMaker &&) = delete;
  ChooserMaker &operator=(ChooserMaker &&) = delete;
  virtual ~ChooserMaker() = default;

  /// A window, made but not shown, that tells `answers`, which outlives it.
  [[nodiscard]] virtual std::unique_ptr<filechooser::FileChooser> Make(
      filechooser::ChooserAnswers &answers) = 0;
};

}  // namespace solibre::demo

#endif  // SOLIBRE_DEMO_PAGES_CHOOSER_MAKER_H_
