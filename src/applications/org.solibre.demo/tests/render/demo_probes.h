// What the demo's tests read of the messages its window sent: the node a text
// or a field is, its parent and its children, and a fake of the Save and Open
// windows that the Windows & dialogs page opens.
#ifndef TESTS_ORG_SOLIBRE_DEMO_RENDER_DEMO_PROBES_H_
#define TESTS_ORG_SOLIBRE_DEMO_RENDER_DEMO_PROBES_H_

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include <solibre/toolkit/application.h>

#include <solibre/file-chooser/chooser.h>

#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../libraries/org.solibre.toolkit/tests/api/harness.h"
#include "../../../../libraries/org.solibre.toolkit/tests/fake_platform.h"
#include "api/testing.h"
#include "pages/chooser_maker.h"
#include "protocol/app.h"

namespace solibre::demo::testing {

namespace app = solibre::display::protocol::app;
using solibre::toolkit::testing::FakePlatform;
using solibre::toolkit::testing::SentOf;

// The demo's bundle folder in the tests.
inline constexpr const char *kDemoBundle = "/demo.app";

// The icons of the demo's bundle: each page's, `about`, `demo` and
// `placeholder`, and the stock folder.
inline void AddDemoIcons(solibre::toolkit::testing::FakeIconFiles &icons) {
  constexpr int kSmall = 16;
  constexpr int kLarge = 48;
  for (const char *name : {"text", "controls", "collections", "icons", "layout",
                           "window-parts", "windows", "behavior", "about"}) {
    icons.AddIcon(kDemoBundle, name, kSmall);
  }
  icons.AddIcon(kDemoBundle, "demo", kLarge);
  icons.AddIcon(kDemoBundle, "placeholder", kLarge);
  icons.AddThemeIcon(icons.theme, "folder", kSmall);
  icons.AddThemeIcon(icons.default_theme, "folder", kSmall);
}

// An application over a fake platform whose first environment names the demo's
// bundle folder, with the demo's icons there, as the app has them when it
// makes its window; the test scripts what the worker sends next, and runs.
class DemoHarness {
 public:
  DemoHarness() {
    auto fake = std::make_unique<FakePlatform>();
    platform_ = fake.get();
    AddDemoIcons(platform_->icons);
    platform_->SealPixels(true);
    solibre::toolkit::testing::Received first =
        solibre::toolkit::testing::Handshake();
    for (auto &message : first.messages) {
      if (auto *environment = std::get_if<app::Environment>(&message)) {
        environment->bundle = kDemoBundle;
      }
    }
    platform_->script.push_back(std::move(first));
    solibre::testing::Expect(
        solibre::toolkit::detail::Connector::ConnectAwaiting(app_,
                                                             std::move(fake))
            .has_value());
  }

  [[nodiscard]] solibre::toolkit::Application &App() { return app_; }
  [[nodiscard]] FakePlatform &Platform() { return *platform_; }

  // Scripts what each wait gives, one batch to a wait, and runs the loop until
  // the connection ends. The status it gave.
  int Run(const std::vector<solibre::toolkit::testing::Batch> &later = {}) {
    Script(later);
    return app_.Run();
  }

  // Scripts what each wait gives after the handshake, one batch to a wait,
  // for a run the test makes itself, such as `RunDemo`.
  void Script(const std::vector<solibre::toolkit::testing::Batch> &later) {
    for (const auto &batch : later) {
      platform_->script.push_back(batch.Take());
    }
  }

 private:
  solibre::toolkit::Application app_;
  FakePlatform *platform_ = nullptr;
};

// The node whose `set-text` holds `text`; 0, the root, when none does.
inline std::uint32_t TextNode(const FakePlatform &platform,
                              const std::string &text,
                              std::uint32_t window = 0) {
  for (const auto &set : SentOf<app::SetText>(platform)) {
    if (set.text == text && (window == 0 || set.window == window)) {
      return set.node;
    }
  }
  return 0;
}

// The node of a heading: the `set-text` of `text` in the heading font; 0, the
// root, when none was set.
inline std::uint32_t HeadingNode(const FakePlatform &platform,
                                 const std::string &text) {
  for (const auto &set : SentOf<app::SetText>(platform)) {
    if (set.text == text && set.font == "font.heading") {
      return set.node;
    }
  }
  return 0;
}

// The node whose `set-field` holds the placeholder.
inline std::uint32_t FieldNode(const FakePlatform &platform,
                               const std::string &placeholder) {
  for (const auto &set : SentOf<app::SetField>(platform)) {
    if (set.placeholder == placeholder) {
      return set.node;
    }
  }
  return 0;
}

// The parent the worker was told a node has.
inline std::uint32_t ParentOf(const FakePlatform &platform, std::uint32_t node,
                              std::uint32_t window = 0) {
  for (const auto &add : SentOf<app::NodeAdd>(platform)) {
    if (add.node == node && (window == 0 || add.window == window)) {
      return add.parent;
    }
  }
  return 0;
}

// The button that holds the text, and the text's own node.
inline std::uint32_t ButtonWith(const FakePlatform &platform,
                                const std::string &text,
                                std::uint32_t window = 0) {
  return ParentOf(platform, TextNode(platform, text, window), window);
}

// The node of the last button the app set with `label`, which is a sidebar
// row when no widget of a page has it; 0, the root, when none was set.
inline std::uint32_t RowNode(const FakePlatform &platform,
                             const std::string &label) {
  std::uint32_t node = 0;
  for (const auto &set : SentOf<app::SetButton>(platform)) {
    if (set.item.label == label) {
      node = set.node;
    }
  }
  return node;
}

// A Save or Open window that only says it was shown, and what it was asked.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
struct ShownChooser {
  bool save = false;
  std::string name;
  bool closed = false;
  bool raised = false;
};
// NOLINTEND(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)

// The choosers of the demo's tests: each one made is kept, so a test sees how
// many were shown and answers the last.
class FakeChoosers final : public ChooserMaker {
 public:
  [[nodiscard]] std::unique_ptr<solibre::filechooser::FileChooser> Make(
      solibre::filechooser::ChooserAnswers &answers) override {
    answers_ = &answers;
    shown_.push_back(std::make_shared<ShownChooser>());
    return std::make_unique<Chooser>(shown_.back());
  }

  // Where the last chooser made tells what it answered, so a test answers as
  // the Save or Open window does; none before a chooser is made.
  [[nodiscard]] solibre::filechooser::ChooserAnswers *Answers() const {
    return answers_;
  }

  // Each chooser made, in order.
  [[nodiscard]] const std::vector<std::shared_ptr<ShownChooser>> &Shown()
      const {
    return shown_;
  }

 private:
  class Chooser final : public solibre::filechooser::FileChooser {
   public:
    explicit Chooser(std::shared_ptr<ShownChooser> shown)
        : shown_(std::move(shown)) {}

    [[nodiscard]] bool ShowSave(const std::string &name,
                                const std::string & /*folder*/,
                                const std::string & /*path*/) override {
      shown_->save = true;
      shown_->name = name;
      return true;
    }
    [[nodiscard]] bool ShowOpen(const std::string & /*folder*/,
                                const std::string & /*path*/) override {
      return true;
    }
    void Raise() override { shown_->raised = true; }
    void Close() override { shown_->closed = true; }

   private:
    std::shared_ptr<ShownChooser> shown_;
  };

  std::vector<std::shared_ptr<ShownChooser>> shown_;
  solibre::filechooser::ChooserAnswers *answers_ = nullptr;
};

}  // namespace solibre::demo::testing

#endif  // TESTS_ORG_SOLIBRE_DEMO_RENDER_DEMO_PROBES_H_
