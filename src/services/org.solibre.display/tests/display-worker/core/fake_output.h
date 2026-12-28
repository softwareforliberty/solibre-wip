// A fake worker port for the worker's tests: it keeps what the worker did, in
// order, as lines a case compares, and gives the answers it is told to.
#ifndef TESTS_ORG_SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_FAKE_OUTPUT_H_
#define TESTS_ORG_SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_FAKE_OUTPUT_H_

#include <sys/mman.h>

// jscpd:ignore-start (each test names the headers it uses)
#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>
// jscpd:ignore-end

#include "../../drawing/fixtures.h"
#include "core/app_outbox.h"
#include "core/worker_output.h"
#include "kit/unique_fd.h"
#include "scene/text_rope.h"

// The fake's numbers are the sample's.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace solibre::display::testing {

namespace detail {

/// `resized <window> <width>x<height>`, for either direction's message.
template <typename Message>
[[nodiscard]] std::string Resized(const Message &message) {
  return "resized " + std::to_string(message.window) + " " +
         std::to_string(message.width) + "x" + std::to_string(message.height);
}

}  // namespace detail

class FakeWorkerOutput final : public WorkerOutput {
 public:
  /// Every effect so far, in order: `core hello`, `core window 1 "t" 100x80`,
  /// `buffer 1 for 1`, `core frame 1 buffer 1 [0,0 150x120]`, `app region 4
  /// pressed`, `draw 1 commands 12 area 18000`, `drop 1`, `exit 0` and so on.
  // cppcheck-suppress unusedFunction
  [[nodiscard]] const std::vector<std::string> &Log() const { return log_; }
  void ForgetLog() { log_.clear(); }
  /// How many lines of the log start with the text.
  [[nodiscard]] std::size_t Count(const std::string &start) const {
    std::size_t count = 0;
    for (const std::string &line : log_) {
      count += line.starts_with(start) ? 1 : 0;
    }
    return count;
  }
  /// Where the first line that starts with the text is, or the log's size.
  [[nodiscard]] std::size_t Index(const std::string &start) const {
    std::size_t index = 0;
    while (index < log_.size() && !log_.at(index).starts_with(start)) {
      ++index;
    }
    return index;
  }

  void Say(std::string text) { text_ = std::move(text); }
  void FailMap(std::string problem) { map_problem_ = std::move(problem); }
  void FailTheme(std::string problem) { theme_problem_ = std::move(problem); }
  void FailBuffers(int error) { buffer_error_ = error; }
  void FailPixels(std::string problem) { pixels_problem_ = std::move(problem); }
  /// The next surface the worker maps has these pixels, in place of the
  /// fake's, which a test that draws an image gives from the app's.
  void UsePixels(SurfacePixels pixels) { next_pixels_ = std::move(pixels); }

  /// What runs for each draw: the buffer, its size and what is drawn into it,
  /// before the list is gone. A test that wants the pixels renders it.
  using DrawHook =
      std::function<void(BufferId buffer, int width, int height,
                         const DrawList &list, const Region &region)>;
  void OnDraw(DrawHook hook) { draw_hook_ = std::move(hook); }
  /// The window a buffer was sent for, or 0 when it was sent for none.
  [[nodiscard]] WindowId WindowOf(BufferId buffer) const {
    const auto sent = sent_.find(buffer);
    return sent == sent_.end() ? 0 : sent->second;
  }

  [[nodiscard]] int Maps() const { return maps_; }
  [[nodiscard]] std::uint64_t SeenBytes() const { return seen_bytes_; }
  [[nodiscard]] double Scale() const { return scale_; }
  [[nodiscard]] std::size_t FontsGiven() const { return fonts_; }
  /// How many runs the shaper has been asked to shape.
  [[nodiscard]] std::size_t ShapeRuns() const {
    return fake_shaper_.RunCalls().size();
  }

  /// Every `window` message the core channel took, in order, as sent, which
  /// a test gives to the encoder as the real port does.
  [[nodiscard]] const std::vector<protocol::worker::Window> &SentWindows()
      const {
    return windows_;
  }
  /// Makes the encoder refuse every `window` message from now on, with the
  /// problem, as the real port does; a refused message is not recorded.
  void RefuseWindows(std::string problem) {
    window_refusal_ = std::move(problem);
  }
  /// Makes the encoder refuse every message of a menu set, with the problem.
  void RefuseMenuMessages(std::string problem) {
    menu_refusal_ = std::move(problem);
  }
  /// How many menu messages were refused.
  [[nodiscard]] int MenuRefusals() const { return menu_refusals_; }
  /// The core channel takes this many more menu messages, then is full: -1
  /// for as many as are sent. Every other message is taken.
  void SetCoreRoom(int messages) { core_room_ = messages; }
  std::expected<bool, std::string> ToCore(
      const ToCoreMessage &message) override {
    if (const auto *frame = std::get_if<protocol::worker::Frame>(&message)) {
      last_draw_time_ = frame->draw_time;
    }
    if (std::holds_alternative<protocol::worker::Window>(message) &&
        !window_refusal_.empty()) {
      return std::unexpected(window_refusal_);
    }
    if (IsMenuMessage(message) && !menu_refusal_.empty()) {
      ++menu_refusals_;
      return std::unexpected(menu_refusal_);
    }
    if (const auto *window = std::get_if<protocol::worker::Window>(&message)) {
      windows_.push_back(*window);
    }
    if (IsMenuMessage(message)) {
      if (core_room_ == 0) {
        return false;
      }
      core_room_ = core_room_ > 0 ? core_room_ - 1 : core_room_;
    }
    log_.push_back("core " + Describe(message));
    return true;
  }
  /// The clock, which a draw advances by its cost (microseconds).
  std::int64_t Now() override { return now_; }
  void SetDrawCost(std::int64_t microseconds) { draw_cost_ = microseconds; }
  /// The clock moves on by that many microseconds.
  void Advance(std::int64_t microseconds) { now_ += microseconds; }
  /// The `draw-time` of the last `frame` sent.
  [[nodiscard]] std::uint32_t LastDrawTime() const { return last_draw_time_; }
  /// The app's connection takes this many more messages, then is full: -1
  /// for as many as are sent.
  void SetAppRoom(int messages) { app_room_ = messages; }
  bool ToApp(const protocol::app::FromWorker &message) override {
    if (app_room_ == 0) {
      return false;
    }
    app_room_ = app_room_ > 0 ? app_room_ - 1 : app_room_;
    log_.push_back("app " + Describe(message));
    if (auto copy = CopyOf(message)) {
      to_app_.push_back(*std::move(copy));
    }
    return true;
  }
  /// An `area-edited` sent in its `Out` form: the connection takes it when it
  /// has room, as any message, and it is logged as `app area-edited <window>
  /// <node> serial <serial> [<start>,<end>) "<inline text>"` or `... memfd
  /// <bytes>`. Its descriptor is only borrowed.
  bool ToApp(const protocol::app::AreaEditedOut &message) override {
    if (app_room_ == 0) {
      return false;
    }
    app_room_ = app_room_ > 0 ? app_room_ - 1 : app_room_;
    std::string line = "app area-edited " + std::to_string(message.window) +
                       " " + std::to_string(message.node) + " serial " +
                       std::to_string(message.serial) + " [" +
                       std::to_string(message.start) + "," +
                       std::to_string(message.end) + ") ";
    line += message.text_memfd.bytes == 0
                ? "\"" + message.text + "\""
                : "memfd " + std::to_string(message.text_memfd.bytes);
    log_.push_back(line);
    edited_.push_back(
        {message.text, message.text_memfd.fd, message.text_memfd.bytes});
    // An app joined to the worker is told an inline edit; one that went in
    // sealed memory has no descriptor to hand on.
    if (message.text_memfd.bytes == 0) {
      protocol::app::AreaEdited told;
      told.window = message.window;
      told.node = message.node;
      told.serial = message.serial;
      told.start = message.start;
      told.end = message.end;
      told.text = message.text;
      to_app_.emplace_back(std::move(told));
    }
    return true;
  }
  /// An `area-edited` the connection took: its inline text, the descriptor
  /// it borrowed and the bytes in it.
  struct TakenEdit {
    std::string text;
    int memfd = -1;
    std::uint64_t memfd_bytes = 0;
  };
  [[nodiscard]] const std::vector<TakenEdit> &TakenEdits() const {
    return edited_;
  }
  /// Seals made so far, and the `errno` the next ones fail with (0: none).
  [[nodiscard]] int Seals() const { return seals_; }
  void FailSeals(int error) { seal_error_ = error; }
  std::expected<protocol::app::Memfd, int> SealAreaText(
      const scene::TextRope &text) override {
    ++seals_;
    if (seal_error_ != 0) {
      return std::unexpected(seal_error_);
    }
    protocol::app::Memfd memfd;
    memfd.fd = kit::UniqueFd(::memfd_create("fake", MFD_CLOEXEC));
    memfd.bytes = text.Size();
    return memfd;
  }
  /// The messages the app's connection took since the last call, which a test
  /// that joins an app to the worker hands to it.
  std::vector<protocol::app::FromWorker> TakeToApp() {
    return std::exchange(to_app_, {});
  }
  /// Shapes text with `shaper`, which outlives the output, in place of the
  /// fake's, so that a test can lay out with real fonts.
  void UseShaper(TextShaper &shaper) { shaper_ = &shaper; }
  std::expected<std::string, std::string> MapText(
      protocol::worker::Memfd &&text) override {
    ++maps_;
    seen_bytes_ = protocol::worker::Memfd(std::move(text)).bytes;
    if (!map_problem_.empty()) {
      return std::unexpected(map_problem_);
    }
    return text_;
  }
  std::expected<MappedText, std::string> MapAreaText(
      protocol::app::Memfd &&text) override {
    const protocol::app::Memfd taken(std::move(text));
    if (!area_text_problem_.empty()) {
      return std::unexpected(area_text_problem_);
    }
    if (taken.bytes == 0) {
      return MappedText{};
    }
    const std::string_view bytes(*area_text_);
    return MappedText{area_text_, bytes};
  }
  /// The text the next `MapAreaText`s give, whatever the memfd holds, which
  /// they share and never copy.
  void SayAreaText(std::string text) {
    area_text_ = std::make_shared<const std::string>(std::move(text));
  }
  void SayAreaTextShared(std::shared_ptr<const std::string> text) {
    area_text_ = std::move(text);
  }
  /// The bytes of text the shaper has been asked to shape, by `Shape` and by
  /// `ShapeRun`, since it was last forgotten.
  [[nodiscard]] std::size_t ShapedBytes() const {
    std::size_t bytes = 0;
    for (const auto &call : fake_shaper_.Calls()) {
      bytes += call.second.size();
    }
    for (const auto &call : fake_shaper_.RunCalls()) {
      bytes += call.text.size();
    }
    return bytes;
  }
  void ForgetShaped() { fake_shaper_.ForgetCalls(); }
  /// Makes `MapAreaText` refuse, as a memfd that isn't sealed.
  void RefuseAreaText(std::string problem) {
    area_text_problem_ = std::move(problem);
  }
  std::expected<SurfacePixels, std::string> MapPixels(
      protocol::app::Memfd &&pixels, int width, int height,
      int /*stride*/) override {
    const protocol::app::Memfd taken(std::move(pixels));
    if (!pixels_problem_.empty()) {
      return std::unexpected(pixels_problem_);
    }
    if (next_pixels_) {
      return std::exchange(next_pixels_, nullptr);
    }
    return std::make_shared<const std::vector<std::uint32_t>>(
        static_cast<std::size_t>(width) * static_cast<std::size_t>(height), 7U);
  }
  std::expected<void, std::string> UseTheme(
      const Theme & /*theme*/, double scale,
      std::vector<kit::UniqueFd> &&fonts) override {
    scale_ = scale;
    const std::vector<kit::UniqueFd> taken(std::move(fonts));
    fonts_ = taken.size();
    log_.push_back("theme scale " + std::to_string(scale));
    if (!theme_problem_.empty()) {
      return std::unexpected(theme_problem_);
    }
    return {};
  }
  /// Logged as `app text-theme <variant> <text bytes> <fonts>`, the fonts being
  /// those the last `UseTheme` took.
  bool SendTheme(std::string_view text,
                 protocol::app::ThemeVariant variant) override {
    if (app_room_ == 0) {
      return false;
    }
    log_.push_back(
        "app text-theme " +
        std::string(variant == protocol::app::ThemeVariant::kDark ? "dark"
                                                                  : "light") +
        " " + std::to_string(text.size()) + " " + std::to_string(fonts_));
    return true;
  }
  TextShaper &Shaper() override { return *shaper_; }
  std::expected<BufferId, int> MakeBuffer(int width, int height) override {
    if (buffer_error_ != 0) {
      return std::unexpected(buffer_error_);
    }
    log_.push_back("make " + std::to_string(next_) + " " +
                   std::to_string(width) + "x" + std::to_string(height));
    sizes_[next_] = {width, height};
    return next_++;
  }
  void SendBuffer(BufferId buffer, WindowId window) override {
    log_.push_back("buffer " + std::to_string(buffer) + " for " +
                   std::to_string(window));
    sent_[buffer] = window;
  }
  void DropBuffer(BufferId buffer) override {
    log_.push_back("drop " + std::to_string(buffer));
  }
  void Draw(BufferId buffer, const DrawList &list,
            const Region &region) override {
    now_ += draw_cost_;
    if (draw_hook_) {
      draw_hook_(buffer, sizes_[buffer].first, sizes_[buffer].second, list,
                 region);
    }
    log_.push_back("draw " + std::to_string(buffer) + " commands " +
                   std::to_string(list.size()) + " area " +
                   std::to_string(region.Area()));
  }
  void Exit(int status) override {
    log_.push_back("exit " + std::to_string(status));
  }

 private:
  static std::string Describe(const ToCoreMessage &message) {
    namespace worker = protocol::worker;
    if (std::holds_alternative<worker::Hello>(message)) {
      return "hello";
    }
    if (const auto *synced = std::get_if<worker::Synced>(&message)) {
      return "synced " + std::to_string(synced->serial);
    }
    if (const auto *window = std::get_if<worker::Window>(&message)) {
      return "window " + std::to_string(window->window) + " \"" +
             window->title + "\" " + std::to_string(window->width) + "x" +
             std::to_string(window->height) +
             (window->resizable
                  ? " min " + std::to_string(window->min_width) + "x" +
                        std::to_string(window->min_height) + " resizable"
                  : "") +
             KindAndPlace(*window) + Options(*window);
    }
    if (const auto *resized = std::get_if<worker::Resized>(&message)) {
      return detail::Resized(*resized);
    }
    if (const auto *gone = std::get_if<worker::WindowGone>(&message)) {
      return "window-gone " + std::to_string(gone->window);
    }
    if (const auto *frame = std::get_if<worker::Frame>(&message)) {
      std::string text = "frame " + std::to_string(frame->window) + " buffer " +
                         std::to_string(frame->buffer);
      for (const worker::Rect &rect : frame->damage) {
        text += " [" + std::to_string(rect.x) + "," + std::to_string(rect.y) +
                " " + std::to_string(rect.width) + "x" +
                std::to_string(rect.height) + "]";
      }
      return text;
    }
    if (std::holds_alternative<worker::NotResponding>(message)) {
      return "not-responding";
    }
    if (std::holds_alternative<worker::Responding>(message)) {
      return "responding";
    }
    if (const auto *cursor = std::get_if<worker::Cursor>(&message)) {
      std::string shape = " arrow";
      if (cursor->shape == worker::CursorShape::kText) {
        shape = " text";
      } else if (cursor->shape == worker::CursorShape::kPointer) {
        shape = " pointer";
      }
      return "cursor " + std::to_string(cursor->window) + shape;
    }
    if (std::holds_alternative<worker::MenusBegin>(message)) {
      return "menus-begin";
    }
    if (const auto *menu = std::get_if<worker::Menu>(&message)) {
      return "menu " + std::to_string(menu->menu) + " \"" + menu->title +
             "\" " + std::to_string(menu->items.size()) + " items" +
             DescribeChecks(*menu);
    }
    if (const auto *end = std::get_if<worker::MenusEnd>(&message)) {
      return "menus-end " + std::to_string(end->count) +
             (end->settings ? " settings" : "");
    }
    return DescribeRequest(message);
  }

  // The desktop's requests, and a window's new title, which end the messages
  // to the core.
  static std::string DescribeRequest(const ToCoreMessage &message) {
    namespace worker = protocol::worker;
    if (const auto *activate = std::get_if<worker::Activate>(&message)) {
      return "activate " + std::to_string(activate->app);
    }
    if (const auto *quit = std::get_if<worker::QuitApp>(&message)) {
      return "quit-app " + std::to_string(quit->app);
    }
    if (const auto *settings = std::get_if<worker::OpenSettings>(&message)) {
      return "open-settings " + std::to_string(settings->app);
    }
    if (const auto *pick = std::get_if<worker::Pick>(&message)) {
      return "pick " + std::to_string(pick->app) + " " +
             std::to_string(pick->item);
    }
    if (const auto *raise = std::get_if<worker::RaiseWindow>(&message)) {
      return "raise-window " + std::to_string(raise->window);
    }
    if (const auto *opened = std::get_if<worker::OpenDocument>(&message)) {
      return "open-document " + opened->path;
    }
    if (const auto *variant = std::get_if<worker::SetVariant>(&message)) {
      return std::string("set-variant ") +
             (variant->variant == worker::ThemeVariant::kDark ? "dark"
                                                              : "light");
    }
    if (const auto *about = std::get_if<worker::OpenAbout>(&message)) {
      return "open-about " + std::to_string(about->app);
    }
    if (const auto *titled = std::get_if<worker::WindowTitle>(&message)) {
      return "window-title " + std::to_string(titled->window) + " \"" +
             titled->title + "\"";
    }
    return "app-gone";
  }

  // ` checks 0:on 1:off` for the checkable items of a menu, by place, and
  // nothing for a menu with none.
  static std::string DescribeChecks(const protocol::worker::Menu &menu) {
    std::string checks;
    for (std::size_t place = 0; place < menu.items.size(); ++place) {
      const auto &item = menu.items.at(place);
      if (item.checkable) {
        checks += (checks.empty() ? " checks " : " ") + std::to_string(place) +
                  (item.checked ? ":on" : ":off");
      }
    }
    return checks;
  }

  static bool IsMenuMessage(const ToCoreMessage &message) {
    namespace worker = protocol::worker;
    return std::holds_alternative<worker::MenusBegin>(message) ||
           std::holds_alternative<worker::Menu>(message) ||
           std::holds_alternative<worker::MenusEnd>(message);
  }

  // ` bar at 0,0` for a window of the desktop's kinds, and nothing for a
  // normal one.
  static std::string KindAndPlace(const protocol::worker::Window &window) {
    static const std::array<const char *, 6> kKinds = {
        "normal", "bar", "dock", "menu", "panel", "pop-up"};
    if (window.kind == protocol::worker::WindowKind::kNormal) {
      return "";
    }
    return std::string(" ") + kKinds.at(static_cast<std::size_t>(window.kind)) +
           " at " + std::to_string(window.x) + "," + std::to_string(window.y);
  }

  // ` buttons 3` when a window's title-bar buttons are not the close button
  // alone, and ` owner 1` when it has an owner.
  static std::string Options(const protocol::worker::Window &window) {
    return (window.buttons == 1
                ? ""
                : " buttons " + std::to_string(window.buttons)) +
           (window.owner == 0 ? "" : " owner " + std::to_string(window.owner));
  }

  // ` mods 2` for the held modifiers, and nothing for none.
  static std::string Modifiers(std::uint8_t held) {
    return held == 0 ? "" : " mods " + std::to_string(held);
  }

  // A text area's answers and the environment, when the message is one.
  static std::optional<std::string> DescribeArea(
      const protocol::app::FromWorker &message) {
    namespace app = protocol::app;
    if (const auto *set = std::get_if<app::AreaSet>(&message)) {
      return "area-set " + std::to_string(set->window) + " " +
             std::to_string(set->node) + " serial " +
             std::to_string(set->serial);
    }
    if (const auto *viewport = std::get_if<app::TextViewport>(&message)) {
      return "text-viewport " + std::to_string(viewport->window) + " " +
             std::to_string(viewport->node) + " " +
             std::to_string(viewport->width) + "x" +
             std::to_string(viewport->height) + " top " +
             std::to_string(viewport->top_paragraph) + "+" +
             std::to_string(viewport->top_y) + " serial " +
             std::to_string(viewport->serial);
    }
    if (const auto *refused = std::get_if<app::AreaRefused>(&message)) {
      return "area-refused " + std::to_string(refused->window) + " " +
             std::to_string(refused->node) +
             (refused->reason == app::AreaRefusal::kStale ? " stale"
                                                          : " memory") +
             " serial " + std::to_string(refused->serial);
    }
    if (const auto *set = std::get_if<app::CellsSet>(&message)) {
      return "cells-set " + std::to_string(set->window) + " " +
             std::to_string(set->node);
    }
    if (const auto *refused = std::get_if<app::CellsRefused>(&message)) {
      return "cells-refused " + std::to_string(refused->window) + " " +
             std::to_string(refused->node);
    }
    if (const auto *event = std::get_if<app::GridEvent>(&message)) {
      return "grid-event " + std::to_string(event->window) + " " +
             std::to_string(event->node) + " serial " +
             std::to_string(event->serial) + " kind " +
             std::to_string(static_cast<int>(event->kind)) + " " +
             std::to_string(event->row) + "," + std::to_string(event->column) +
             (event->in_bar ? " bar" : "") +
             (event->after_input ? " after" : "") + " " + event->text;
    }
    if (const auto *environment = std::get_if<app::Environment>(&message)) {
      return "environment " + std::to_string(environment->scale) + " " +
             std::to_string(environment->width) + "x" +
             std::to_string(environment->height) +
             (environment->desktop ? " desktop" : "") +
             (environment->bundle.empty() ? "" : " " + environment->bundle) +
             (environment->opening ? " opening" : "") +
             (environment->theme ? " theme" : "") +
             (environment->about.name.empty()
                  ? ""
                  : " about " + environment->about.name);
    }
    return std::nullopt;
  }

  // A switch's flip and the variant, when the message is one.
  static std::optional<std::string> DescribeSwitching(
      const protocol::app::FromWorker &message) {
    namespace app = protocol::app;
    if (const auto *focus = std::get_if<app::FieldFocus>(&message)) {
      return "field-focus " + std::to_string(focus->window) + " " +
             std::to_string(focus->node) + (focus->focused ? " on" : " off");
    }
    if (const auto *text_focus = std::get_if<app::TextFocus>(&message)) {
      return "text-focus " + std::to_string(text_focus->window) + " " +
             std::to_string(text_focus->node) +
             (text_focus->focused ? " on" : " off");
    }
    if (const auto *pointer = std::get_if<app::TextPointer>(&message)) {
      static constexpr std::array<const char *, 3> kKinds{" press", " drag",
                                                          " release"};
      return "text-pointer " + std::to_string(pointer->window) + " " +
             std::to_string(pointer->node) +
             kKinds.at(static_cast<std::size_t>(pointer->kind)) + " x " +
             std::to_string(pointer->x);
    }
    if (const auto *flipped = std::get_if<app::Flipped>(&message)) {
      return "flipped " + std::to_string(flipped->window) + " " +
             std::to_string(flipped->node) + " serial " +
             std::to_string(flipped->serial) + (flipped->on ? " on" : " off");
    }
    if (const auto *chosen = std::get_if<app::Chosen>(&message)) {
      static constexpr std::array<const char *, 3> kStates{" off", " on",
                                                           " mixed"};
      return "chosen " + std::to_string(chosen->window) + " " +
             std::to_string(chosen->node) + " serial " +
             std::to_string(chosen->serial) +
             kStates.at(static_cast<std::size_t>(chosen->state));
    }
    if (const auto *divided = std::get_if<app::Divided>(&message)) {
      return "divided " + std::to_string(divided->window) + " " +
             std::to_string(divided->node) + " serial " +
             std::to_string(divided->serial) + " width " +
             std::to_string(divided->width);
    }
    if (const auto *sized = std::get_if<app::BoxSized>(&message)) {
      return "box-sized " + std::to_string(sized->window) + " " +
             std::to_string(sized->node) + " " + std::to_string(sized->width) +
             "x" + std::to_string(sized->height);
    }
    if (const auto *variant = std::get_if<app::Variant>(&message)) {
      return std::string("variant ") +
             (variant->variant == app::ThemeVariant::kDark ? "dark" : "light");
    }
    return std::nullopt;
  }

  static std::string Describe(const protocol::app::FromWorker &message) {
    namespace app = protocol::app;
    if (std::holds_alternative<app::Hello>(message)) {
      return "hello";
    }
    if (const auto *session = std::get_if<app::Session>(&message)) {
      return "session " + std::to_string(session->session);
    }
    if (const auto *region = std::get_if<app::Region>(&message)) {
      static const std::array<const char *, 3> kKinds = {"pressed", "released",
                                                         "clicked"};
      return "region " + std::to_string(region->region) + " " +
             kKinds.at(static_cast<std::size_t>(region->kind)) +
             Modifiers(region->modifiers);
    }
    if (const auto *key = std::get_if<app::Key>(&message)) {
      return "key " + std::to_string(key->window) + " " + key->text +
             (key->pressed ? " down" : " up") + (key->repeat ? " repeat" : "") +
             Modifiers(key->modifiers) +
             (key->focus >= 0 ? " focus " + std::to_string(key->focus) : "");
    }
    if (const auto *focus = std::get_if<app::Focus>(&message)) {
      return std::string("focus ") + (focus->focused ? "in" : "out");
    }
    if (const auto *edited = std::get_if<app::Edited>(&message)) {
      return "edited " + std::to_string(edited->window) + " " +
             std::to_string(edited->node) + " serial " +
             std::to_string(edited->serial) + " " + edited->text;
    }
    if (auto area = DescribeArea(message)) {
      return *area;
    }
    if (auto switching = DescribeSwitching(message)) {
      return *switching;
    }
    if (const auto *submitted = std::get_if<app::Submitted>(&message)) {
      return "submitted " + std::to_string(submitted->window) + " " +
             std::to_string(submitted->node);
    }
    if (const auto *wanted = std::get_if<app::RowsWanted>(&message)) {
      return "rows-wanted " + std::to_string(wanted->window) + " " +
             std::to_string(wanted->node) + " " +
             std::to_string(wanted->first) + "-" + std::to_string(wanted->last);
    }
    if (const auto *resized = std::get_if<app::Resized>(&message)) {
      return detail::Resized(*resized);
    }
    if (const auto *ping = std::get_if<app::Ping>(&message)) {
      return "ping " + std::to_string(ping->serial);
    }
    if (const auto *hovered = std::get_if<app::Hovered>(&message)) {
      return "hovered " + std::to_string(hovered->window) + " " +
             std::to_string(hovered->node) + (hovered->inside ? " in" : " out");
    }
    return DescribeDesktop(message);
  }

  // The messages to the app that a desktop and an outbox's kept messages
  // are made of, and `close`.
  static std::string DescribeDesktop(const protocol::app::FromWorker &message) {
    namespace app = protocol::app;
    if (const auto *open = std::get_if<app::Open>(&message)) {
      return "open " + open->path;
    }
    if (const auto *picked = std::get_if<app::Picked>(&message)) {
      return "picked " + std::to_string(picked->item);
    }
    if (std::holds_alternative<app::Settings>(message)) {
      return "settings";
    }
    if (std::holds_alternative<app::Quit>(message)) {
      return "quit";
    }
    if (std::holds_alternative<app::Reopen>(message)) {
      return "reopen";
    }
    if (const auto *found = std::get_if<app::FoundApp>(&message)) {
      return "found-app " + std::to_string(found->app) + " of " +
             std::to_string(found->count) + " " + found->id;
    }
    if (const auto *state = std::get_if<app::AppState>(&message)) {
      static const std::array<const char *, 4> kStates = {
          "stopped", "starting", "running", "not-responding"};
      return "app-state " + std::to_string(state->app) + " " +
             kStates.at(static_cast<std::size_t>(state->state)) + " " +
             std::to_string(state->windows);
    }
    if (const auto *focused = std::get_if<app::FocusedApp>(&message)) {
      return "focused-app " + std::to_string(focused->app) +
             (focused->settings ? " settings" : "");
    }
    if (const auto *menu = std::get_if<app::FocusedMenu>(&message)) {
      return "focused-menu " + std::to_string(menu->menu) + " " + menu->title;
    }
    if (std::holds_alternative<app::FocusedMenusEnd>(message)) {
      return "focused-menus-end";
    }
    if (std::holds_alternative<app::Dismiss>(message)) {
      return "dismiss";
    }
    return DescribeKept(message);
  }

  // The messages the toolkit-parts add: About, a joined field's undo and its
  // steps, and a pop-up's answer; and `close`.
  static std::string DescribeKept(const protocol::app::FromWorker &message) {
    namespace app = protocol::app;
    if (std::holds_alternative<app::About>(message)) {
      return "about";
    }
    if (const auto *asked = std::get_if<app::UndoAsked>(&message)) {
      return "undo-asked " + std::to_string(asked->window) +
             (asked->redo ? " redo" : " undo");
    }
    if (const auto *step = std::get_if<app::TextStep>(&message)) {
      static const std::array<const char *, 6> kChanges = {
          "added", "merged", "undone", "redone", "stale", "cleared"};
      return "text-step " + std::to_string(step->window) + " " +
             std::to_string(step->node) + " " + std::to_string(step->serial) +
             " " + kChanges.at(static_cast<std::size_t>(step->change));
    }
    if (const auto *answer = std::get_if<app::PopUpAnswer>(&message)) {
      return "pop-up-answer " + std::to_string(answer->pop_up) + " " +
             std::to_string(answer->item);
    }
    if (const auto *caret = std::get_if<app::AreaCaret>(&message)) {
      return "area-caret " + std::to_string(caret->window) + " " +
             std::to_string(caret->node) + " " + std::to_string(caret->line) +
             ":" + std::to_string(caret->column) + " sel " +
             std::to_string(caret->selected) + " of " +
             std::to_string(caret->lines);
    }
    if (const auto *pointer = std::get_if<app::GridPointer>(&message)) {
      return "grid-pointer " + std::to_string(pointer->window) + " " +
             std::to_string(pointer->node) + " " +
             std::to_string(pointer->row) + ":" +
             std::to_string(pointer->column) +
             (pointer->header ? " header " : " cell ") +
             std::to_string(pointer->count);
    }
    return "close " + std::to_string(std::get<app::Close>(message).window);
  }

  std::vector<std::string> log_;
  std::vector<protocol::worker::Window> windows_;
  std::string window_refusal_;
  std::string menu_refusal_;
  int menu_refusals_ = 0;
  std::string text_ = SampleThemeText();
  std::shared_ptr<const std::string> area_text_ =
      std::make_shared<const std::string>();
  std::string area_text_problem_;
  std::vector<TakenEdit> edited_;
  int seals_ = 0;
  int seal_error_ = 0;
  std::string map_problem_;
  std::string theme_problem_;
  std::string pixels_problem_;
  SurfacePixels next_pixels_;
  int buffer_error_ = 0;
  DrawHook draw_hook_;
  std::map<BufferId, std::pair<int, int>> sizes_;
  std::map<BufferId, WindowId> sent_;
  int app_room_ = -1;
  int core_room_ = -1;
  int maps_ = 0;
  std::uint64_t seen_bytes_ = 0;
  double scale_ = 0;
  std::size_t fonts_ = 0;
  BufferId next_ = 1;
  std::int64_t now_ = 1000;
  std::int64_t draw_cost_ = 0;
  std::uint32_t last_draw_time_ = 0;
  std::vector<protocol::app::FromWorker> to_app_;
  FakeShaper fake_shaper_;
  TextShaper *shaper_ = &fake_shaper_;
};

}  // namespace solibre::display::testing
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

#endif  // TESTS_ORG_SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_FAKE_OUTPUT_H_
