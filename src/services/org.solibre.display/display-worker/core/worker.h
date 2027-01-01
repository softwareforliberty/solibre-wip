// The worker as a whole, over its port: the core's handshake, the app's
// scene, what is drawn and sent when, region events, the app's end and a new
// core channel (R21 to R33). Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_WORKER_H_
#define SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_WORKER_H_

#include <cstdint>
#include <expected>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "app_outbox.h"
#include "app_role.h"
#include "app_session.h"
#include "core_session.h"
#include "drawing/theme.h"
#include "menu_list.h"
#include "ping.h"
#include "protocol/app.h"
#include "protocol/worker.h"
#include "scene/text_layout.h"
#include "scene/unicode.h"
#include "scene_tree.h"
#include "settle_pings.h"
#include "submenu_window.h"
#include "window_buffers.h"
#include "window_scene.h"
#include "worker_output.h"

namespace solibre::display {

class Worker {
 public:
  /// A worker over its port to the core and the app, and its port to Unicode
  /// text analysis. Both outlive it.
  Worker(WorkerOutput &output, UnicodeText &text);

  /// A message of the core's current channel. The problem is a protocol
  /// error of the core's, which ends the worker.
  [[nodiscard]] std::expected<void, std::string> OnCore(
      protocol::worker::FromCore message);

  /// Whether to decode an app packet whose first byte is `id` (R23).
  [[nodiscard]] bool Decodes(std::optional<protocol::app::MessageId> id);

  /// A message of the app. The problem is a protocol error of the app's.
  [[nodiscard]] std::expected<void, std::string> OnApp(
      protocol::app::FromApp message);

  /// The app's connection ended (R31).
  void OnAppGone();

  /// The core's channel ended: the worker keeps running (R33).
  void OnChannelLost();

  /// A new core channel was accepted: its handshake starts (R33).
  void OnReconnected();

  /// When the worker next has work with no message to wake it, in the
  /// microseconds of `WorkerOutput::Now()`: the next frame of a window whose
  /// transition or animation moves, and the end of an outstanding ping's 5
  /// seconds, and nothing when nothing does (R46, R48). The time may be past.
  [[nodiscard]] std::optional<std::int64_t> NextDeadline();

  /// The loop's wait ended at its deadline: the frames that are due, and the
  /// app marked not responding if its ping's time has come.
  void OnTime();

  /// Whether the app's connection is full with something kept for it, so the
  /// loop watches it for writing (R34, R42, R48).
  [[nodiscard]] bool WantsAppWritable() const;

  /// The app's connection can take messages: what is kept goes.
  void OnAppWritable();

  /// Whether the first channel's theme is in use, so the loop may go on to
  /// its reconnect socket and the sandbox (R21).
  [[nodiscard]] bool Ready() const { return ready_; }

 private:
  // NOLINTBEGIN(misc-non-private-member-variables-in-classes)
  // A plain record that the worker alone reads.
  /// A window shown to the core: its live model, its two buffers, and
  /// whether a frame is waiting for a buffer to be drawn into.
  struct Shown {
    WindowScene scene;
    WindowBuffers buffers;
    bool dirty = false;
    /// The microseconds the frame waiting took to resolve, which its
    /// `draw-time` counts (R8).
    std::int64_t resolve_cost = 0;
    /// The window's content box in units: its creation size until the core
    /// resizes it (R47).
    int width = 0;
    int height = 0;
  };
  // NOLINTEND(misc-non-private-member-variables-in-classes)

  std::expected<void, std::string> OnHandshake(
      protocol::worker::FromCore message);
  std::expected<void, std::string> OnReady(protocol::worker::FromCore message);
  /// Handles an input message of the core; false for any other kind.
  bool OnInput(const protocol::worker::FromCore &message);
  /// Handles a message of the core that is the worker's own: the screen, the
  /// theme variant, a sync and a released buffer; false for any other kind.
  bool OnState(const protocol::worker::FromCore &message);
  std::expected<void, std::string> TakeHandshake(CoreHandshake handshake);
  std::expected<void, std::string> HandleApp(protocol::app::FromApp message);
  std::optional<std::expected<void, std::string>> OnOwnMessage(
      const protocol::app::FromApp &message);
  std::expected<void, std::string> OnScene(protocol::app::FromApp message);
  /// A pong goes to the watch when it answers the watch's ping, else to the
  /// settle pings, which send `settled`; any other is the app's mistake.
  std::expected<void, std::string> OnPong(const protocol::app::Pong &pong);
  /// The core's `settle` (steadier-speed-checks R19): a ping to the app,
  /// whose pong is answered with `settled`. Nothing for an app that is gone.
  void OnSettle();
  /// The app's commit: the menus it set are checked, then the scene is drawn.
  std::expected<void, std::string> OnCommit();
  /// Gives the app the core's message when the app is sent it (desktop R28,
  /// R33), and the core the desktop's request that the app's message is, if
  /// it is one. Whether the message was one of these.
  std::expected<bool, std::string> RelayToApp(
      const protocol::worker::FromCore &message);
  std::expected<bool, std::string> RelayToCore(
      const protocol::app::FromApp &message);
  /// The core's `open`: held until the first `environment` is sent, at most
  /// 8, then sent to the app as `picked` is (text-editor R14, R15).
  void OnOpen(const std::string &path);
  /// The event that is ending sent the app its messages: any ping it makes
  /// due goes after them (R48).
  void EndEvent();
  /// Gives a ping the watch made due to the app's outbox, and the watch the
  /// serial of a ping the connection took.
  void SendPing(std::optional<std::uint32_t> serial);
  void Commit();
  /// Shows what a commit made visible: new, changed and gone windows, and the
  /// answers the app waits for.
  void Present(const CommitResult &result);
  /// Sends the core the menus of the app as a whole set, unless a new
  /// channel is in its handshake, which `Reshow` sends it after. Stops at
  /// the first message the channel refuses and tries the whole set again
  /// 16 ms later (desktop R22).
  void SendMenus();
  /// Sends the core `menus-dropped`, trying again 16 ms after a refusal.
  void AskMenusAgain();
  /// Announces the window and makes its buffers; false, with the window
  /// forgotten, when the encoder refused its `window` message.
  bool Show(WindowId id, const Window &window);
  /// A window of no size takes the size of its content, and an anchored menu
  /// is placed below its anchor in the bar: both once, as it is shown
  /// (desktop R35, Menus). The window's place, after it is fitted.
  PixelRect FitAndPlace(WindowId id, const Window &window);
  /// The size of the window's content, laid out in the room a window may have.
  SizeD ContentSize(const Window &window);
  /// Moves an anchored window's place below its anchor, in the bar.
  void PlaceBelowAnchor(const Window &window, PixelRect &place);
  /// When the window next needs drawing, if it does and can.
  static std::optional<std::int64_t> DueTime(const Shown &shown,
                                             std::int64_t now);
  /// Whether the app is connected and has not gone.
  [[nodiscard]] bool AppLive() const { return app_ != nullptr && !app_gone_; }
  /// Tells the app the scale and the screen's size, once both are known
  /// (desktop R42).
  void SendEnvironment();
  /// Sends the joined app the theme and its fonts, which it lays text out
  /// with as the worker draws it (file-tracking R44), after the environment
  /// that holds the scale. Like it, nothing is kept of it.
  void SendTheme();
  /// Tells the app the variant the worker holds, when the app holds the theme
  /// right (system-settings R8): at once, as the environment is sent, or
  /// through the outbox, which keeps the newest. The app then knows it.
  void TellVariant(bool at_once);
  /// Tells the app the variant when it differs from the one the app was last
  /// told or asked for, once the app has its first environment.
  void TellVariantIfNew();
  /// Whether a new core channel is still in its handshake, when nothing is
  /// sent on it but the handshake's own messages.
  [[nodiscard]] bool Handshaking() const;
  /// The one way to send a message or a buffer on the core channel outside
  /// the handshake: it is dropped while `Handshaking()`, and `Reshow` sends
  /// the held state when the handshake is done.
  /// False only when the encoder refused the message.
  bool Announce(const ToCoreMessage &message);
  void AnnounceBuffer(BufferId buffer, WindowId window);
  bool MakeBuffers(WindowId id, Shown &shown);
  void DropBuffers(const Shown &shown);
  void DropAll(const std::vector<BufferId> &buffers);
  /// The size of the window's buffers in device pixels.
  [[nodiscard]] PixelRect DeviceSize(const Shown &shown) const;
  void Remove(WindowId id);
  void OnPointer(const protocol::worker::Pointer &pointer);
  /// Tells the core the cursor shape under the pointer, if it changed.
  void SendCursor(WindowId window, WindowScene &scene);
  /// Tells the app the pointer came onto or left a button that asked (R26).
  void SendHovered(WindowScene &scene);
  /// Tells the app each field whose focus changed (files-app R44).
  void SendFieldFocus(WindowScene &scene);
  void SendTextPointers(WindowScene &scene);
  /// Tells the app the presses on boxes that report them.
  void SendBoxPointers(WindowScene &scene);
  [[nodiscard]] protocol::app::KeepDrags KeepDragsOf(
      const protocol::app::BoxPointer &pointer) const;
  /// Gives each window the focus moves, the focus request and the scrolls of
  /// a commit (files-app R37, R38; controls-state-in-app-part-1 R12).
  void AskScenes(const CommitResult &result);
  /// Tells the app each `box-sized` the scene's last layout made due.
  void SendBoxSizes(WindowScene &scene);
  /// Tells the app each click the scene's events gave a switch or a choice,
  /// as a kept `clicked`; the app holds their state
  /// (controls-state-in-app-part-1 R1, R6, R8).
  void SendFlips(WindowId window, WindowScene &scene);
  /// Sets the widths the scene's dragged dividers took in the trees and tells
  /// the app each as `divided` (toolkit-showcase R9).
  void SendDividers(WindowId window, WindowScene &scene);
  /// Sends the `text-viewport` of each text area whose shown part changed
  /// (file-tracking R45).
  void SendTextViewports(WindowScene &scene);
  /// Writes the edits that one of the window's events made into the trees,
  /// and sends the app the messages it gave.
  void SendSceneEvents(WindowId window, WindowScene &scene);
  void SendGridAnswers(const CommitResult &result);
  void OnKey(const protocol::worker::Key &key);
  void OnScroll(const protocol::worker::Scroll &scroll);
  /// The core resized a window (R47): it is laid out at the new size with
  /// buffers of it, the core told `resized` and then the buffers and a frame,
  /// the app `resized`.
  void OnResize(const protocol::worker::Resize &resize);
  /// The core released a buffer: of a window's slots, or one retired at a
  /// resize, which is closed now.
  void OnRelease(BufferId buffer);
  void OnFocus(const protocol::worker::Focus &focus);
  void OnClose(const protocol::worker::Close &close);
  void ToApp(
      const protocol::app::FromWorker &message,
      protocol::app::KeepDrags drags = protocol::app::KeepDrags::kNewest,
      AppOutbox::RegionKeeping regions = AppOutbox::RegionKeeping::kDropped);
  void Reshow(bool rescale);
  bool ReshowWindow(WindowId id, Shown &shown, bool rescale);
  void ForgetRefused(WindowId id);
  /// Sends a message of our own to the core. A refusal of it is said by the
  /// port and has no other answer, so it is not handled here.
  void SendToCore(const ToCoreMessage &message);
  void Restyle();
  void SetVariant(Variant variant);
  [[nodiscard]] Styling Styled();
  void Flush();
  void Prepare(WindowId id, Shown &shown);
  bool Draw(WindowId id, Shown &shown);
  void SendSynced();
  void CloseWindow(WindowId id);
  void ExitWhenDone();
  /// The begin of a pop-up's list, whose entries follow (R42).
  std::expected<void, std::string> OnBeginPopUp(
      const protocol::app::OpenPopUp &open);
  std::expected<void, std::string> OnPopUpBatch(
      const protocol::app::MenuItems &batch);
  std::expected<void, std::string> OnPopUpEnd(
      const protocol::app::MenuItemsEnd &end);
  /// Opens the pop-up `open` with its whole list.
  std::expected<void, std::string> OnOpenPopUp(
      const protocol::app::OpenPopUp &open,
      std::vector<scene::MenuItemSpec> items);
  std::expected<std::pair<int, int>, std::string> PopUpPlace(
      const protocol::app::OpenPopUp &open);
  std::expected<std::pair<int, int>, std::string> AnchorPlace(
      const Window &owner, const WindowScene &scene, NodeId anchor,
      std::int64_t beside, SizeD size);
  void ClosePopUp(std::optional<std::uint32_t> answer);
  void AnswerMenu(WindowId window, std::uint32_t item);
  void OnMenuRegion(WindowId window, const PopUpMenu &menu,
                    const protocol::app::Region &event);
  void OnMenuKey(const protocol::worker::Key &key);
  /// R43: a scroll over a menu moves its items.
  void OnMenuScroll(PopUpMenu &menu, const protocol::worker::Scroll &scroll);
  /// Takes the scroll steps of the menus that are due.
  void StepMenus();
  /// Builds a menu again when its scroll changed what it shows.
  void RebuildMenuIfStale(WindowId window);
  void AnswerMenuPick();
  /// Opens the submenu of the item `item` of the menu window `window`, in the
  /// window its menu reserved, closing any other submenu (R36).
  void OpenSubmenu(WindowId window, std::uint32_t item);
  /// The pointer moved over a menu window: its row opens or closes the submenu
  /// (R36).
  void HoverMenuRow(const protocol::worker::Pointer &pointer);
  /// Closes the open submenu, if one is.
  void CloseSubmenu();

  /// A menu window's open submenu: the menu, its item and the window it is in.
  struct OpenSubmenuOf {
    WindowId menu = 0;
    std::uint32_t item = 0;
    WindowId window = 0;
  };

  void ShowSubmenu(const OpenSubmenuOf &open, const SubmenuBox &box,
                   double top);
  /// Whether the submenu of the item `item` of `window` is open.
  [[nodiscard]] bool SubmenuIsOpen(WindowId window, std::uint32_t item) const {
    return submenu_ && submenu_->menu == window && submenu_->item == item;
  }

  WorkerOutput *output_;
  UnicodeText *text_;
  AppOutbox outbox_;
  PingWatch pings_;
  SettlePings settles_;
  AppRole role_;
  SceneTrees trees_;
  std::unique_ptr<AppSession> app_;
  std::unique_ptr<CoreSession> core_;
  Theme theme_;
  /// The text of `theme_`, as the core sent it.
  std::string theme_text_;
  Variant variant_ = Variant::kLight;
  /// The variant the app was last told or asked for, once it has been told
  /// the first (system-settings R8).
  std::optional<Variant> app_variant_;
  double scale_ = 1;
  bool ready_ = false;
  bool app_gone_ = false;
  /// Whether the core's `start` said an `open` waits for it, whether the
  /// first `environment` has been sent, and the `open`s that came before it.
  bool opening_ = false;
  bool environment_sent_ = false;
  std::vector<std::string> held_opens_;
  /// The bundle folder that started the app, and the screen's size in
  /// units; 0 until the core has said (desktop R42).
  std::string bundle_;
  /// The app's About values, from the core's `start` (toolkit-parts R31).
  protocol::app::AboutValues about_;
  int screen_width_ = 0;
  int screen_height_ = 0;
  /// The text layouter of the current theme, shared by the windows; none
  /// until the first theme.
  std::unique_ptr<TextLayouter> layouter_;
  std::map<WindowId, Shown> shown_;
  /// The windows that have the keyboard focus, as the core last said (R26).
  std::set<WindowId> focused_;
  /// The app's pop-up menu that is open, if one is (R25).
  std::optional<WindowId> pop_up_;
  /// The pop-up whose list is gathering, and the list (R42).
  std::optional<protocol::app::OpenPopUp> popping_;
  MenuList popping_items_;
  /// The pick of a menu window that its scene's events came to, answered when
  /// they have all been taken, since the answer may close the window.
  std::optional<std::pair<WindowId, std::uint32_t>> menu_pick_;
  /// The submenu item a click on a menu window's scene asked to open, which is
  /// opened with the pick, and the submenu that is open.
  std::optional<std::pair<WindowId, std::uint32_t>> submenu_asked_;
  std::optional<OpenSubmenuOf> submenu_;
  /// When a refused menu set is due again, in the microseconds of
  /// `WorkerOutput::Now()`.
  std::optional<std::int64_t> menus_due_;
  /// When a refused `menus-dropped` is due again, in the same time.
  std::optional<std::int64_t> ask_due_;
  std::optional<std::uint32_t> sync_;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_WORKER_H_
