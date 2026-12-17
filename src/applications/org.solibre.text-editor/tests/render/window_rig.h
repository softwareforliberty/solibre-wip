// What Text Editor's window render tests share: the stage a window is shown
// on, and the checks that every kind of window is held to over the worker.
#ifndef TESTS_ORG_SOLIBRE_TEXT_EDITOR_RENDER_WINDOW_RIG_H_
#define TESTS_ORG_SOLIBRE_TEXT_EDITOR_RENDER_WINDOW_RIG_H_

#include <cstdint>
#include <string>
#include <utility>

#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../libraries/org.solibre.toolkit/tests/loopback_platform.h"
#include "protocol/app.h"
#include "protocol/worker.h"
#include "solibre/toolkit/types.h"

namespace solibre::texteditor::testing {

inline constexpr std::uint32_t kWindow = 1;
inline constexpr std::uint32_t kReturn = 0xff0d;
inline constexpr std::uint32_t kEscape = 0xff1b;
inline constexpr int kScreenWidth = 1280;
inline constexpr int kScreenHeight = 720;
// The most windows that one connection holds.
inline constexpr int kMostWindows = 256;

/// The stage of the text editor's windows: one display, the bundle of the app.
inline solibre::toolkit::testing::StageOptions TextEditorStage() {
  return solibre::toolkit::testing::StageOptions{
      1, false, "/system/current/applications/text-editor.app", kScreenWidth,
      kScreenHeight};
}

/// Makes the rig settle the worker each turn and keep the frames it draws.
template <typename Rig>
void SettleAndKeepFrames(Rig &rig) {
  rig.joined.loop->WhenIdle([&rig] { return rig.Worker().Settle(); });
  rig.Worker().KeepFrames();
}

/// Gives the window focus.
template <typename Rig>
void GiveFocus(Rig &rig) {
  namespace worker_if = solibre::display::protocol::worker;
  solibre::testing::Expect(
      rig.Worker().Core().OnCore(worker_if::Focus{kWindow, true}).has_value());
}

/// Gives the window focus and presses the key with the keysym.
template <typename Rig>
void PressKey(Rig &rig, std::uint32_t keysym) {
  namespace worker_if = solibre::display::protocol::worker;
  GiveFocus(rig);
  solibre::testing::Expect(
      rig.Worker()
          .Core()
          .OnCore(worker_if::Key{kWindow, keysym, "", true})
          .has_value());
}

/// Sends the worker the close button of the window.
template <typename Rig>
void PressCloseButton(Rig &rig) {
  namespace worker_if = solibre::display::protocol::worker;
  solibre::testing::Expect(
      rig.Worker().Core().OnCore(worker_if::Close{kWindow}).has_value());
}

/// Makes every window the display allows, so that it refuses the next.
template <typename Rig>
void FillTheDisplayWithWindows(Rig &rig) {
  const solibre::toolkit::Size small{64, 64};
  for (int made = 0; made < kMostWindows; ++made) {
    solibre::testing::Expect(
        rig.joined.application.CreateWindow("w", small, {.minimum = small})
            .has_value());
  }
}

/// The one window the app asked the display to create; a blank one, and a
/// failed check, when it asked for any other number.
template <typename Rig>
solibre::display::protocol::app::CreateWindow TheCreatedWindow(const Rig &rig) {
  const auto creates = solibre::toolkit::testing::Sent<
      solibre::display::protocol::app::CreateWindow>(rig);
  solibre::testing::Expect(creates.size() == 1);
  return creates.empty() ? solibre::display::protocol::app::CreateWindow{}
                         : creates.front();
}

/// Runs `close` in a turn of the loop, which has to close the window and tell
/// its owner (which counts it in `closed`) in the turn after, once, and
/// destroy the window.
template <typename Rig, typename Close>
void ExpectCloseTellsTheOwnerOnceAfterward(Rig &rig, const Close &close) {
  namespace app = solibre::display::protocol::app;
  rig.Loop().Then([&rig, &close] {
    close();
    solibre::testing::Expect(rig.closed == 0);
  });
  rig.Loop().Then([&rig] { solibre::testing::Expect(rig.closed == 1); });

  rig.RunWithNothingRejected();

  solibre::testing::Expect(rig.closed == 1);
  solibre::testing::Expect(
      solibre::toolkit::testing::Sent<app::DestroyWindow>(rig).size() == 1);
}

}  // namespace solibre::texteditor::testing

#endif  // TESTS_ORG_SOLIBRE_TEXT_EDITOR_RENDER_WINDOW_RIG_H_
