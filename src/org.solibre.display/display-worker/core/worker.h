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
#include <string>

#include "app_session.h"
#include "core_session.h"
#include "drawing/theme.h"
#include "layout.h"
#include "protocol/app.h"
#include "protocol/worker.h"
#include "regions.h"
#include "scene_tree.h"
#include "unicode.h"
#include "window_buffers.h"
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

  /// Whether the first channel's theme is in use, so the loop may go on to
  /// its reconnect socket and the sandbox (R21).
  [[nodiscard]] bool Ready() const { return ready_; }

  /// The text port the worker was given, which its text layout reads.
  [[nodiscard]] UnicodeText &Text() const { return *text_; }

 private:
  // NOLINTBEGIN(misc-non-private-member-variables-in-classes)
  // A plain record that the worker alone reads.
  /// A window shown to the core: its two buffers, and whether it has changed
  /// since the last frame sent.
  struct Shown {
    WindowBuffers buffers;
    bool dirty = false;
    /// The committed tree's layout, which is what is drawn.
    Layout layout;
  };
  // NOLINTEND(misc-non-private-member-variables-in-classes)

  std::expected<void, std::string> OnHandshake(
      protocol::worker::FromCore message);
  std::expected<void, std::string> OnReady(protocol::worker::FromCore message);
  std::expected<void, std::string> TakeHandshake(CoreHandshake handshake);
  std::expected<void, std::string> OnScene(protocol::app::FromApp message);
  void Commit();
  void Show(WindowId id, const Window &window);
  /// Whether a new core channel is still in its handshake, when nothing is
  /// sent on it but the handshake's own messages.
  [[nodiscard]] bool Handshaking() const;
  /// The one way to send a message or a buffer on the core channel outside
  /// the handshake: it is dropped while `Handshaking()`, and `Reshow` sends
  /// the held state when the handshake is done.
  void Announce(const ToCoreMessage &message);
  void AnnounceBuffer(BufferId buffer, WindowId window);
  bool MakeBuffers(WindowId id, Shown &shown);
  void DropBuffers(const Shown &shown);
  void Remove(WindowId id);
  void OnPointer(const protocol::worker::Pointer &pointer);
  void OnKey(const protocol::worker::Key &key);
  void OnFocus(const protocol::worker::Focus &focus);
  void OnClose(const protocol::worker::Close &close);
  void ToApp(const protocol::app::FromWorker &message);
  void Reshow(bool rescale);
  void Redraw();
  void Flush();
  bool Draw(WindowId id, Shown &shown);
  void SendSynced();
  void CloseWindow(WindowId id);
  void ExitWhenDone();

  WorkerOutput *output_;
  UnicodeText *text_;
  SceneTrees trees_;
  RegionTracker regions_;
  std::unique_ptr<AppSession> app_;
  std::unique_ptr<CoreSession> core_;
  Theme theme_;
  Variant variant_ = Variant::kLight;
  double scale_ = 1;
  bool ready_ = false;
  bool app_gone_ = false;
  std::map<WindowId, Shown> shown_;
  std::optional<std::uint32_t> sync_;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_WORKER_H_
