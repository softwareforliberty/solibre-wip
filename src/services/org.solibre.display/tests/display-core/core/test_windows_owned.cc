// Covers: toolkit-parts R10, R11, R12, R13, R25, R26
//
// Owned windows stay directly above their owner through raises, presses and
// closes; panel windows float above the normal windows and hide while their
// app is not the focused app; title-bar buttons decide the close button; and
// a pop-up menu is placed above everything, for the focused window only.
#include <algorithm>
#include <iterator>
#include <optional>
#include <vector>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"
#include "core/windows.h"
#include "drawing/geometry.h"
#include "scene/menus.h"

// The keys and boxes are the cases' own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::FrameOf;
using solibre::display::FrameOfWindow;
using solibre::display::HasFrame;
using solibre::display::Hit;
using solibre::display::IsDesktopLayer;
using solibre::display::MenuClosed;
using solibre::display::Part;
using solibre::display::PixelRect;
using solibre::display::PointF;
using solibre::display::PopUpPlace;
using solibre::display::TitleBarButtons;
using solibre::display::Window;
using solibre::display::WindowKey;
using solibre::display::WindowKind;
using solibre::display::WindowStack;
using solibre::testing::Expect;

constexpr WindowKey kOwner{1, 1};
constexpr WindowKey kOther{1, 2};
constexpr WindowKey kDialog{1, 3};
constexpr WindowKey kNested{1, 4};
constexpr WindowKey kOtherApp{2, 1};
constexpr WindowKey kPanel{1, 5};
constexpr WindowKey kPanelTwo{1, 8};
constexpr WindowKey kOtherPanel{2, 2};
constexpr WindowKey kBar{9, 1};
constexpr WindowKey kPopUp{1, 6};
constexpr WindowKey kPopUpTwo{1, 7};
constexpr WindowKey kPopUpOfAnother{2, 9};
constexpr WindowKey kMenu{9, 2};

using Keys = std::vector<WindowKey>;

// The keys from the bottom, hidden windows too.
Keys Order(const WindowStack &stack) {
  Keys keys;
  for (const Window &window : stack.BottomToTop()) {
    keys.push_back(window.key);
  }
  return keys;
}

// The keys from the bottom, drawn and pressable windows only.
// The window a point is over, if one is.
std::optional<WindowKey> WindowAt(const WindowStack &stack, double x,
                                  double y) {
  const std::optional<Hit> hit = stack.At(PointF{x, y});
  return hit ? std::optional<WindowKey>(hit->window) : std::nullopt;
}

Keys Shown(const WindowStack &stack) {
  Keys keys;
  for (const Window &window : stack.Visible()) {
    keys.push_back(window.key);
  }
  return keys;
}

Window *PlaceOwned(WindowStack &stack, const WindowKey &key,
                   const WindowKey &owner, int size = 50) {
  return stack.Place(key, "w", size, size, std::nullopt, WindowKind::kNormal,
                     owner);
}

Window *PlacePanel(WindowStack &stack, const WindowKey &key,
                   std::optional<PixelRect> at = std::nullopt) {
  return stack.Place(key, "p", 50, 50, at, WindowKind::kPanel);
}

// ----- R12: a dialog is directly above its owner

void TestADialogIsDirectlyAboveItsOwnerWhateverIsAboveTheOwner() {
  WindowStack stack(800, 600);
  stack.Place(kOwner, "o", 100, 80);
  stack.Place(kOther, "x", 100, 80);
  Expect(PlaceOwned(stack, kDialog, kOwner) != nullptr);
  // The new dialog's group is the newest, the dialog above its owner.
  Expect(Order(stack) == (Keys{kOther, kOwner, kDialog}));
}

void TestPressingTheOwnerRaisesItsDialogsWithItNewestTopmost() {
  WindowStack stack(800, 600);
  stack.Place(kOwner, "o", 100, 80);
  PlaceOwned(stack, kDialog, kOwner);
  PlaceOwned(stack, kNested, kOwner);
  stack.Place(kOther, "x", 100, 80);
  Expect(Order(stack) == (Keys{kOwner, kDialog, kNested, kOther}));
  stack.Raise(kOwner);
  Expect(Order(stack) == (Keys{kOther, kOwner, kDialog, kNested}));
}

void TestRaisingTheDialogRaisesItsOwnerJustBelowIt() {
  WindowStack stack(800, 600);
  stack.Place(kOwner, "o", 100, 80);
  PlaceOwned(stack, kDialog, kOwner);
  stack.Place(kOther, "x", 100, 80);
  stack.Raise(kDialog);
  Expect(Order(stack) == (Keys{kOther, kOwner, kDialog}));
}

void TestAnOwnerOfAnOwnerKeepsTheWholeChainTogether() {
  WindowStack stack(800, 600);
  stack.Place(kOwner, "o", 100, 80);
  PlaceOwned(stack, kDialog, kOwner);
  PlaceOwned(stack, kNested, kDialog);
  stack.Place(kOther, "x", 100, 80);
  stack.Raise(kNested);
  Expect(Order(stack) == (Keys{kOther, kOwner, kDialog, kNested}));
  stack.Raise(kOther);
  Expect(Order(stack) == (Keys{kOwner, kDialog, kNested, kOther}));
}

void TestClosingTheDialogLeavesItsOwnerWhereItWas() {
  WindowStack stack(800, 600);
  stack.Place(kOwner, "o", 100, 80);
  stack.Place(kOther, "x", 100, 80);
  PlaceOwned(stack, kDialog, kOwner);
  stack.Remove(kDialog);
  Expect(Order(stack) == (Keys{kOther, kOwner}));
}

void TestRemovingAnOwnerLeavesItsDialogInPlaceAsARoot() {
  WindowStack stack(800, 600);
  stack.Place(kOwner, "o", 100, 80);
  PlaceOwned(stack, kDialog, kOwner);
  stack.Place(kOther, "x", 100, 80);
  stack.Remove(kOwner);
  Expect(Order(stack) == (Keys{kDialog, kOther}));
  Expect(!stack.Find(kDialog)->owner.has_value());
  stack.Raise(kDialog);
  Expect(Order(stack) == (Keys{kOther, kDialog}));
}

// An id its app reuses after the owner went is a new window, which owns
// nothing: the removal cleared the dialog's owner.
void TestAnIdReusedAfterItsOwnerWentOwnsNothing() {
  WindowStack stack(800, 600);
  stack.Place(kOwner, "o", 100, 80);
  PlaceOwned(stack, kDialog, kOwner);
  stack.Remove(kOwner);
  stack.Place(kOwner, "again", 100, 80);
  stack.Place(kOther, "x", 100, 80);
  Expect(Order(stack) == (Keys{kDialog, kOwner, kOther}));
  stack.Raise(kOwner);
  Expect(Order(stack) == (Keys{kDialog, kOther, kOwner}));
}

// A stack never loses a window: an owner cycle, which no call makes but a
// caller holding a `Window *` could, is still every window in the order.
void TestAnOwnerCycleLosesNoWindow() {
  WindowStack stack(800, 600);
  stack.Place(kOwner, "o", 100, 80);
  PlaceOwned(stack, kDialog, kOwner);
  stack.Place(kOther, "x", 100, 80);
  stack.Find(kOwner)->owner = kDialog;
  stack.Raise(kOwner);
  Keys order = Order(stack);
  Expect(order.size() == 3);
  std::ranges::sort(order);
  Expect((order == Keys{kOwner, kOther, kDialog}));
  stack.Raise(kOther);
  stack.Remove(kOther);
  Expect(Order(stack).size() == 2);
}

void TestAWindowOwnedByItselfLosesNoWindowEither() {
  WindowStack stack(800, 600);
  stack.Place(kOwner, "o", 100, 80);
  stack.Place(kOther, "x", 100, 80);
  stack.Find(kOwner)->owner = kOwner;
  stack.Raise(kOwner);
  Expect(Order(stack) == (Keys{kOther, kOwner}));
}

void TestAnOwnerIsAnExistingShownNormalWindowOfTheSameApp() {
  WindowStack stack(800, 600);
  stack.Place(kOwner, "o", 100, 80);
  stack.Place(kOtherApp, "y", 100, 80);
  stack.SetFocusedApp(1);
  PlacePanel(stack, kPanel);
  // No such window; another app's window; a panel window.
  Expect(PlaceOwned(stack, kDialog, WindowKey{1, 99}) == nullptr);
  Expect(PlaceOwned(stack, kDialog, kOtherApp) == nullptr);
  Expect(PlaceOwned(stack, kDialog, kPanel) == nullptr);
  Expect(!stack.CanOwn(kOtherApp, kDialog));
  Expect(!stack.CanOwn(kPanel, kDialog));
  Expect(stack.CanOwn(kOwner, kDialog));
  // A window cannot own itself.
  Expect(!stack.CanOwn(kOwner, kOwner));
  Expect(stack.Find(kDialog) == nullptr);
  Expect(PlaceOwned(stack, kDialog, kOwner) != nullptr);
  // A desktop window is no owner.
  stack.PlaceDesktop(kBar, WindowKind::kBar, "bar", PixelRect{0, 0, 800, 28});
  Expect(!stack.CanOwn(kBar, kNested));
}

void TestARaiseAndAPlaceNeverChangeTheWindowCount() {
  WindowStack stack(800, 600);
  stack.Place(kOwner, "o", 100, 80);
  PlaceOwned(stack, kDialog, kOwner);
  PlaceOwned(stack, kNested, kDialog);
  stack.SetFocusedApp(1);
  PlacePanel(stack, kPanel);
  stack.Place(kOther, "x", 100, 80);
  for (const WindowKey &key : {kOwner, kNested, kPanel, kOther, kDialog}) {
    stack.Raise(key);
    Expect(Order(stack).size() == 5);
  }
  stack.RaiseAll({kOwner, kOther});
  Expect(Order(stack).size() == 5);
}

void TestAPressOverTheOwnerBelowTheDialogHitsTheOwner() {
  WindowStack stack(800, 600);
  stack.Place(kOwner, "o", 300, 300, PixelRect{100, 100, 0, 0});
  stack.Place(kDialog, "d", 50, 50, PixelRect{120, 120, 0, 0},
              WindowKind::kNormal, kOwner);
  const std::optional<Hit> over_dialog = stack.At(PointF{130, 130});
  Expect(over_dialog && over_dialog->window == kDialog);
  const std::optional<Hit> over_owner = stack.At(PointF{300, 300});
  Expect(over_owner && over_owner->window == kOwner);
}

// ----- BottomToTop keeps every window; Visible is what is drawn and pressed

void TestBottomToTopKeepsHiddenWindowsAndVisibleDoesNot() {
  WindowStack stack(800, 600);
  stack.Place(kOwner, "o", 100, 80);
  stack.Place(kOtherApp, "y", 100, 80);
  PlacePanel(stack, kPanel);
  PlacePanel(stack, kOtherPanel);
  stack.SetFocusedApp(1);
  Expect(Order(stack).size() == 4);
  Expect(stack.Find(kOtherPanel)->hidden && !stack.Find(kPanel)->hidden);
  Expect(Shown(stack) == (Keys{kOwner, kOtherApp, kPanel}));
  stack.SetFocusedApp(std::nullopt);
  Expect(Order(stack).size() == 4);
  Expect(std::ranges::distance(stack.Visible()) == 2);
}

// ----- R11: panel windows

void TestAPanelWindowIsAboveEveryNormalWindowOfAnyApp() {
  WindowStack stack(800, 600);
  stack.Place(kOwner, "o", 100, 80);
  stack.SetFocusedApp(1);
  PlacePanel(stack, kPanel);
  stack.Place(kOther, "x", 100, 80);
  stack.Place(kOtherApp, "y", 100, 80);
  Expect(Order(stack) == (Keys{kOwner, kOther, kOtherApp, kPanel}));
  stack.Raise(kOwner);
  Expect(Order(stack) == (Keys{kOther, kOtherApp, kOwner, kPanel}));
}

void TestPanelWindowsOfAnAppThatIsNotFocusedAreHiddenAndComeBackInPlace() {
  WindowStack stack(800, 600);
  stack.Place(kOwner, "o", 100, 80, PixelRect{100, 100, 0, 0});
  stack.Place(kOtherApp, "y", 100, 80, PixelRect{400, 100, 0, 0});
  PlacePanel(stack, kPanel, PixelRect{110, 110, 0, 0});
  PlacePanel(stack, kOtherPanel, PixelRect{410, 110, 0, 0});
  stack.SetFocusedApp(1);
  Expect(!stack.Find(kPanel)->hidden);
  Expect(stack.Find(kOtherPanel)->hidden);
  Expect(WindowAt(stack, 415, 115) == kOtherApp);
  Expect(WindowAt(stack, 115, 115) == kPanel);
  stack.SetFocusedApp(2);
  Expect(stack.Find(kPanel)->hidden && !stack.Find(kOtherPanel)->hidden);
  // The hidden panel window takes no press: the window below it does.
  Expect(WindowAt(stack, 115, 115) == kOwner);
  const PixelRect before = stack.Find(kPanel)->content;
  stack.SetFocusedApp(1);
  Expect(stack.Find(kPanel)->content == before && !stack.Find(kPanel)->hidden);
}

// The focused app is stored, so a panel window placed afterward, or raised,
// takes it into account.
void TestAPanelWindowPlacedForAnAppThatIsNotFocusedIsHidden() {
  WindowStack stack(800, 600);
  stack.Place(kOtherApp, "y", 100, 80);
  stack.SetFocusedApp(2);
  stack.Place(kOwner, "o", 100, 80);
  const Window *panel = PlacePanel(stack, kPanel);
  Expect(panel != nullptr && panel->hidden);
  stack.Raise(kPanel);
  Expect(stack.Find(kPanel)->hidden);
  stack.SetFocusedApp(1);
  Expect(!stack.Find(kPanel)->hidden);
  // With no focused app, every panel window is hidden.
  stack.SetFocusedApp(std::nullopt);
  Expect(stack.Find(kPanel)->hidden);
}

// An app 2 window, an app 1 window, and a panel window of app 1, shown.
void PlaceTwoAppsAndAPanel(WindowStack &stack) {
  stack.Place(kOtherApp, "y", 100, 80);
  stack.Place(kOwner, "o", 100, 80);
  stack.SetFocusedApp(1);
  PlacePanel(stack, kPanel);
}

void TestHidingTheFocusedWindowMovesTheFocusToTheFocusedAppsTopmostWindow() {
  WindowStack stack(800, 600);
  PlaceTwoAppsAndAPanel(stack);
  Expect(stack.Focused() == kPanel);
  stack.SetFocusedApp(2);
  Expect(stack.Find(kPanel)->hidden);
  Expect(stack.Focused() == kOtherApp);
  // With no focused app there is no window to move the focus to.
  stack.SetFocusedApp(1);
  stack.Focus(kPanel);
  stack.SetFocusedApp(std::nullopt);
  Expect(!stack.Focused().has_value());
}

void TestAPanelWindowPlacedHiddenDoesNotKeepTheFocus() {
  WindowStack stack(800, 600);
  stack.Place(kOtherApp, "y", 100, 80);
  stack.Place(kOwner, "o", 100, 80);
  stack.SetFocusedApp(2);
  stack.Focus(kOtherApp);
  PlacePanel(stack, kPanel);
  Expect(stack.Find(kPanel)->hidden);
  Expect(stack.Focused() == kOtherApp);
}

void TestHidingTheReturnWindowMovesItToo() {
  WindowStack stack(800, 600);
  PlaceTwoAppsAndAPanel(stack);
  stack.PlaceDesktop(kMenu, WindowKind::kMenu, "menu", PixelRect{0, 0, 50, 50});
  Expect(stack.ReturnWindow() == kPanel);
  stack.SetFocusedApp(2);
  Expect(stack.ReturnWindow() == kOtherApp);
  // Closing the menu gives the keyboard back to the window it moved to.
  const auto closed = stack.Remove(kMenu);
  Expect(closed && closed->returned == kOtherApp);
}

void TestARaisedPanelWindowIsAtItsLayersTopAndAPressRaisesIt() {
  WindowStack stack(800, 600);
  stack.Place(kOwner, "o", 100, 80);
  stack.SetFocusedApp(1);
  PlacePanel(stack, kPanel);
  PlacePanel(stack, kPanelTwo);
  Expect(Order(stack) == (Keys{kOwner, kPanel, kPanelTwo}));
  stack.Raise(kPanel);
  Expect(Order(stack) == (Keys{kOwner, kPanelTwo, kPanel}));
  // Raising a normal window moves no panel window.
  stack.Raise(kOwner);
  Expect(Order(stack) == (Keys{kOwner, kPanelTwo, kPanel}));
  stack.Raise(kPanelTwo);
  Expect(Order(stack) == (Keys{kOwner, kPanel, kPanelTwo}));
}

void TestRemovingAWindowAppliesTheFocusedAppToThePanelWindows() {
  WindowStack stack(800, 600);
  stack.Place(kOwner, "o", 100, 80);
  PlacePanel(stack, kPanel);
  Expect(stack.Find(kPanel)->hidden);
  stack.SetFocusedApp(1);
  stack.Remove(kOwner);
  Expect(!stack.Find(kPanel)->hidden && Order(stack) == Keys{kPanel});
}

// ----- R13: the layers

void TestPanelWindowsAreBelowTheBarAndDockAndPopUpsAboveAll() {
  WindowStack stack(800, 600);
  stack.Place(kOwner, "o", 100, 80);
  stack.PlaceDesktop(kBar, WindowKind::kBar, "bar", PixelRect{0, 0, 800, 28});
  stack.SetFocusedApp(1);
  PlacePanel(stack, kPanel);
  Expect(Order(stack) == (Keys{kOwner, kPanel, kBar}));
  stack.Focus(kOwner);
  Expect(
      stack.PlacePopUp(kPopUp, kOwner, PixelRect{10, 40, 100, 100}).outcome ==
      PopUpPlace::kPlaced);
  Expect(Order(stack) == (Keys{kOwner, kPanel, kBar, kPopUp}));
  Expect(stack.MenuShown());
}

// ----- R10: frames and title-bar buttons

void TestOnlyANormalAndAPanelWindowHaveAFrame() {
  Expect(HasFrame(WindowKind::kNormal) && HasFrame(WindowKind::kPanel));
  for (const WindowKind kind : {WindowKind::kBar, WindowKind::kDock,
                                WindowKind::kMenu, WindowKind::kPopUp}) {
    Expect(!HasFrame(kind));
    Expect(IsDesktopLayer(kind));
  }
  Expect(!IsDesktopLayer(WindowKind::kNormal));
  Expect(!IsDesktopLayer(WindowKind::kPanel));
}

void TestAPanelWindowHasAFrameLikeANormalOne() {
  WindowStack stack(800, 600);
  stack.SetFocusedApp(1);
  const Window *panel = PlacePanel(stack, kPanel, PixelRect{100, 100, 0, 0});
  Expect(panel != nullptr &&
         FrameOfWindow(*panel) == FrameOf(PixelRect{100, 100, 50, 50}));
  const std::optional<Hit> title = stack.At(PointF{135, 86});
  Expect(title && title->window == kPanel && title->part == Part::kTitleBar);
}

void TestTheTitleBarButtonsAreCloseAloneByDefault() {
  const TitleBarButtons none;
  Expect(none.HasClose() && !none.HasMinimize() && !none.HasZoom());
  const TitleBarButtons all = TitleBarButtons::FromBits(7);
  Expect(all.HasClose() && all.HasMinimize() && all.HasZoom());
  const TitleBarButtons zoom = TitleBarButtons::FromBits(4);
  Expect(!zoom.HasClose() && !zoom.HasMinimize() && zoom.HasZoom());
  // The bits past zoom are not buttons.
  Expect(!TitleBarButtons::FromBits(0xF8).HasClose());
  Expect(TitleBarButtons::FromBits(2).HasMinimize());
}

void TestWithoutTheCloseButtonThePointIsInTheTitleBar() {
  WindowStack stack(800, 600);
  stack.Place(kOwner, "o", 300, 300, PixelRect{100, 100, 0, 0});
  // The close square sits at (106..126, 76..96).
  const std::optional<Hit> with = stack.At(PointF{116, 86});
  Expect(with && with->part == Part::kCloseButton);
  stack.Find(kOwner)->buttons = TitleBarButtons::FromBits(2);
  const std::optional<Hit> without = stack.At(PointF{116, 86});
  Expect(without && without->part == Part::kTitleBar);
}

// ----- R26: a pop-up is placed for the focused window only

PopUpPlace PlacePop(WindowStack &stack, const WindowKey &key,
                    const WindowKey &owner,
                    PixelRect place = PixelRect{10, 40, 100, 100}) {
  return stack.PlacePopUp(key, owner, place).outcome;
}

void TestAPopUpIsOwnedByTheWindowItNamesWhenThatHasTheFocus() {
  WindowStack stack(800, 600);
  stack.Place(kOwner, "o", 100, 80);
  stack.Place(kOther, "x", 100, 80);
  const auto placed =
      stack.PlacePopUp(kPopUp, kOther, PixelRect{10, 40, 100, 100});
  Expect(placed.outcome == PopUpPlace::kPlaced && placed.window != nullptr);
  Expect(stack.Find(kPopUp)->owner == kOther);
  Expect(stack.MenuShown() && stack.Focused() == kPopUp);
  Expect(stack.ReturnWindow() == kOther);
  const auto closed = stack.Remove(kPopUp);
  Expect(closed && closed->returned == kOther);
  Expect(!stack.MenuShown());
}

void TestAPopUpOfAWindowWithoutTheKeyboardFocusIsClosedAtOnce() {
  WindowStack stack(800, 600);
  stack.Place(kOwner, "o", 100, 80);
  stack.Place(kOther, "x", 100, 80);
  // `kOwner` is shown but is not the focused window.
  Expect(PlacePop(stack, kPopUp, kOwner) == PopUpPlace::kClosed);
  Expect(stack.Find(kPopUp) == nullptr && !stack.MenuShown());
  Expect(stack.Focused() == kOther);
  // A desktop menu holds the focus, so no pop-up is placed.
  stack.PlaceDesktop(kMenu, WindowKind::kMenu, "menu", PixelRect{0, 0, 50, 50});
  Expect(PlacePop(stack, kPopUp, kOther) == PopUpPlace::kClosed);
}

void TestAPopUpOfAnotherAppsWindowOrOfNoWindowIsAFault() {
  WindowStack stack(800, 600);
  stack.Place(kOwner, "o", 100, 80);
  stack.Place(kOtherApp, "y", 100, 80);
  Expect(PlacePop(stack, kPopUp, kOtherApp) == PopUpPlace::kProtocolError);
  Expect(PlacePop(stack, kPopUp, WindowKey{1, 99}) ==
         PopUpPlace::kProtocolError);
  stack.SetFocusedApp(1);
  PlacePanel(stack, kPanel);
  Expect(PlacePop(stack, kPopUp, kPanel) == PopUpPlace::kProtocolError);
}

void TestASecondPopUpOfAnAppIsAFaultUntilTheFirstIsClosed() {
  WindowStack stack(800, 600);
  stack.Place(kOwner, "o", 100, 80);
  Expect(PlacePop(stack, kPopUp, kOwner) == PopUpPlace::kPlaced);
  Expect(PlacePop(stack, kPopUpTwo, kOwner) == PopUpPlace::kProtocolError);
  const auto closed = stack.Remove(kPopUp);
  Expect(closed.has_value());
  stack.Focus(closed.value_or(MenuClosed{}).returned);
  Expect(stack.Focused() == kOwner);
  Expect(PlacePop(stack, kPopUpTwo, kOwner) == PopUpPlace::kPlaced);
  // The core removing it, the worker's close then reaching a window that is
  // gone, is nothing: no fault and no focus change.
  const auto closed_again = stack.Remove(kPopUpTwo);
  stack.Focus(closed_again.value_or(MenuClosed{}).returned);
  Expect(!stack.Remove(kPopUpTwo).has_value());
  Expect(stack.Focused() == kOwner);
}

void TestAPopUpOfNoSizeOrTooBigOrOfAWindowThatIsThereIsAFault() {
  WindowStack stack(800, 600);
  stack.Place(kOwner, "o", 100, 80);
  using solibre::display::scene::kMaxPopUpHeight;
  using solibre::display::scene::kMaxPopUpWidth;
  Expect(PlacePop(stack, kPopUp, kOwner, PixelRect{0, 0, 0, 10}) ==
         PopUpPlace::kProtocolError);
  Expect(PlacePop(stack, kPopUp, kOwner, PixelRect{0, 0, 10, 0}) ==
         PopUpPlace::kProtocolError);
  Expect(PlacePop(stack, kPopUp, kOwner,
                  PixelRect{0, 0, 100, kMaxPopUpHeight + 1}) ==
         PopUpPlace::kProtocolError);
  Expect(PlacePop(stack, kPopUp, kOwner,
                  PixelRect{0, 0, kMaxPopUpWidth + 1, 100}) ==
         PopUpPlace::kProtocolError);
  Expect(PlacePop(stack, kOwner, kOwner) == PopUpPlace::kProtocolError);
  Expect(PlacePop(stack, kPopUp, kOwner,
                  PixelRect{0, 0, kMaxPopUpWidth, kMaxPopUpHeight}) ==
         PopUpPlace::kPlaced);
  Expect(stack.Find(kPopUp)->content.height == kMaxPopUpHeight);
}

void TestAPopUpIsAboveEveryWindowAndTheStackNamesIt() {
  WindowStack stack(800, 600);
  stack.Place(kOwner, "o", 300, 300, PixelRect{100, 100, 0, 0});
  stack.PlaceDesktop(kBar, WindowKind::kBar, "bar", PixelRect{0, 0, 800, 28});
  Expect(!stack.PopUp().has_value());
  Expect(PlacePop(stack, kPopUp, kOwner, PixelRect{110, 110, 100, 100}) ==
         PopUpPlace::kPlaced);
  const std::optional<Hit> hit = stack.At(PointF{120, 120});
  Expect(hit && hit->window == kPopUp && hit->part == Part::kContent);
  Expect(stack.PopUp() == kPopUp);
  stack.Remove(kPopUp);
  Expect(!stack.PopUp().has_value());
  stack.Place(kOtherApp, "y", 100, 80);
  Expect(PlacePop(stack, kPopUpOfAnother, kOtherApp) == PopUpPlace::kPlaced);
  Expect(stack.PopUp() == kPopUpOfAnother);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestADialogIsDirectlyAboveItsOwnerWhateverIsAboveTheOwner();
  TestPressingTheOwnerRaisesItsDialogsWithItNewestTopmost();
  TestRaisingTheDialogRaisesItsOwnerJustBelowIt();
  TestAnOwnerOfAnOwnerKeepsTheWholeChainTogether();
  TestClosingTheDialogLeavesItsOwnerWhereItWas();
  TestRemovingAnOwnerLeavesItsDialogInPlaceAsARoot();
  TestAnIdReusedAfterItsOwnerWentOwnsNothing();
  TestAnOwnerCycleLosesNoWindow();
  TestAWindowOwnedByItselfLosesNoWindowEither();
  TestAnOwnerIsAnExistingShownNormalWindowOfTheSameApp();
  TestARaiseAndAPlaceNeverChangeTheWindowCount();
  TestAPressOverTheOwnerBelowTheDialogHitsTheOwner();
  TestBottomToTopKeepsHiddenWindowsAndVisibleDoesNot();
  TestAPanelWindowIsAboveEveryNormalWindowOfAnyApp();
  TestPanelWindowsOfAnAppThatIsNotFocusedAreHiddenAndComeBackInPlace();
  TestAPanelWindowPlacedForAnAppThatIsNotFocusedIsHidden();
  TestHidingTheFocusedWindowMovesTheFocusToTheFocusedAppsTopmostWindow();
  TestAPanelWindowPlacedHiddenDoesNotKeepTheFocus();
  TestHidingTheReturnWindowMovesItToo();
  TestARaisedPanelWindowIsAtItsLayersTopAndAPressRaisesIt();
  TestRemovingAWindowAppliesTheFocusedAppToThePanelWindows();
  TestPanelWindowsAreBelowTheBarAndDockAndPopUpsAboveAll();
  TestOnlyANormalAndAPanelWindowHaveAFrame();
  TestAPanelWindowHasAFrameLikeANormalOne();
  TestTheTitleBarButtonsAreCloseAloneByDefault();
  TestWithoutTheCloseButtonThePointIsInTheTitleBar();
  TestAPopUpIsOwnedByTheWindowItNamesWhenThatHasTheFocus();
  TestAPopUpOfAWindowWithoutTheKeyboardFocusIsClosedAtOnce();
  TestAPopUpOfAnotherAppsWindowOrOfNoWindowIsAFault();
  TestASecondPopUpOfAnAppIsAFaultUntilTheFirstIsClosed();
  TestAPopUpOfNoSizeOrTooBigOrOfAWindowThatIsThereIsAFault();
  TestAPopUpIsAboveEveryWindowAndTheStackNamesIt();
  return check_status();
}
