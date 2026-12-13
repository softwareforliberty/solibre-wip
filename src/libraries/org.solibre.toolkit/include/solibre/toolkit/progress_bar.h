// An indeterminate progress bar (toolkit-demo R44, R51).
#ifndef SOLIBRE_TOOLKIT_PROGRESS_BAR_H_
#define SOLIBRE_TOOLKIT_PROGRESS_BAR_H_

#include <memory>

#include <solibre/toolkit/export.h>
#include <solibre/toolkit/widget.h>

namespace solibre::toolkit {

class Box;

/// A track with a bar that runs along it and back by itself, which the scene
/// worker animates, so it keeps moving while the app is busy.
class SOLIBRE_TOOLKIT_EXPORT ProgressBar final : public Widget {
 public:
  /// A progress bar, which is as wide as its parent gives it.
  ProgressBar();
  ProgressBar(const ProgressBar &) = delete;
  ProgressBar &operator=(const ProgressBar &) = delete;
  ProgressBar(ProgressBar &&) = delete;
  ProgressBar &operator=(ProgressBar &&) = delete;
  /// Takes the progress bar out of its window.
  ~ProgressBar() override;

 private:
  std::unique_ptr<Box> bar_;
  std::unique_ptr<Box> rest_;
};

}  // namespace solibre::toolkit

#endif  // SOLIBRE_TOOLKIT_PROGRESS_BAR_H_
