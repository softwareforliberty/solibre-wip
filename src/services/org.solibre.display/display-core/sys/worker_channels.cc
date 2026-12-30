#include "sys/worker_channels.h"

#include <fcntl.h>
#include <sys/socket.h>
#include <unistd.h>

#include <array>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <expected>
#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "core/display_model.h"
#include "core/found_apps.h"
#include "core/pixels.h"
#include "core/process_queue.h"
#include "core/windows.h"
#include "drawing/draw_list.h"
#include "drawing/theme.h"
#include "kit/clock.h"
#include "kit/event_loop.h"
#include "kit/unique_fd.h"
#include "protocol/processes.h"
#include "protocol/worker.h"
#include "shared/sealed.h"
#include "shared/transport.h"
#include "sys/files.h"
#include "sys/output.h"
#include "sys/process_requests.h"

namespace solibre::display {

namespace {

namespace wire = protocol::worker;

// A pixel buffer of a worker, mapped read-only.
class MappedLease final : public PixelLease {
 public:
  MappedLease(Mapping mapping, const PixelSize &size)
      : mapping_(std::move(mapping)), size_(size) {}

  [[nodiscard]] PixelView View() const override {
    // The mapping is page aligned and holds `stride * height` bytes, which
    // `Map` checked, of 32-bit pixels.
    // NOLINTBEGIN(cppcoreguidelines-pro-type-reinterpret-cast)
    const auto *pixels =
        reinterpret_cast<const std::uint32_t *>(mapping_.Data());
    // NOLINTEND(cppcoreguidelines-pro-type-reinterpret-cast)
    const auto stride =
        static_cast<std::size_t>(size_.stride) / sizeof(*pixels);
    return {.pixels = std::span(
                pixels, stride * static_cast<std::size_t>(size_.height)),
            .width = size_.width,
            .height = size_.height,
            .stride = static_cast<int>(stride)};
  }

 private:
  Mapping mapping_;
  PixelSize size_;
};

// Encodes and sends a message; a message that can't be encoded or sent at
// once is dropped (R6), and a channel that is gone shows when it is read.
template <typename Message>
bool SendOn(int fd, const Message &message) {
  const auto packet = wire::Encode(message);
  return packet.has_value() && Send(fd, *packet).has_value();
}

// Whether the connection took the message: it did not only when it was full
// (`EAGAIN`). A message that can't be encoded or sent for another reason is
// dropped as R6 says, and its channel's end shows when it is read.
template <typename Message>
bool Took(int fd, const Message &message) {
  const auto packet = wire::Encode(message);
  if (!packet.has_value()) {
    return true;
  }
  const auto sent = Send(fd, *packet);
  return sent.has_value() || sent.error() != EAGAIN;
}

}  // namespace

std::expected<ThemeParcel, int> MakeThemeParcel(
    std::string_view text, std::uint32_t scale,
    std::vector<kit::UniqueFd> fonts) {
  if (text.size() > kMaxThemeBytes) {
    return std::unexpected(E2BIG);
  }
  if (text.empty() || fonts.empty() || fonts.size() > kMaxFontFiles) {
    return std::unexpected(EINVAL);
  }
  auto sealed = SealText(text);
  if (!sealed) {
    return std::unexpected(sealed.error());
  }
  return ThemeParcel{.text = *std::move(sealed),
                     .bytes = static_cast<std::uint32_t>(text.size()),
                     .scale = scale,
                     .fonts = std::move(fonts)};
}

WorkerChannels::WorkerChannels(ProcessRequests &helper, kit::EventLoop &loop,
                               ThemeParcel parcel, RuntimePlaces places)
    : helper_(&helper),
      loop_(&loop),
      parcel_(std::move(parcel)),
      places_(std::move(places)) {}

void WorkerChannels::Adopt(AppId app, kit::UniqueFd connection) {
  apps_[app] = std::move(connection);
}

std::expected<void, int> WorkerChannels::StartWorker(AppId app,
                                                     WorkerId worker) {
  const auto copy = apps_.find(app);
  if (copy == apps_.end()) {
    return std::unexpected(EBADF);
  }
  std::array<int, 2> pair{};
  if (::socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, pair.data()) !=
      0) {
    return std::unexpected(errno);
  }
  kit::UniqueFd ours(pair[0]);
  kit::UniqueFd theirs(pair[1]);
  // The core never waits on its end (R6).
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  if (::fcntl(ours.Get(), F_SETFL, O_NONBLOCK) != 0) {
    return std::unexpected(errno);
  }
  // The helper gets a copy: the core keeps its own for a restart (R18, R47).
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  kit::UniqueFd app_copy(::fcntl(copy->second.Get(), F_DUPFD_CLOEXEC, 0));
  if (!app_copy.Valid()) {
    return std::unexpected(errno);
  }
  const int fd = ours.Get();
  if (const auto watched = loop_->Watch(
          fd, [this, worker](std::uint32_t) { OnReadable(worker); });
      !watched) {
    return std::unexpected(watched.error());
  }
  channels_[worker] = std::move(ours);
  helper_->StartWorker(StartsWorker{worker}, std::move(app_copy),
                       std::move(theirs));
  return {};
}

std::expected<void, int> WorkerChannels::StartTestClient(
    std::size_t entry, const std::string &title) {
  return helper_->StartTestClient(StartsApp{entry}, title);
}

std::expected<kit::UniqueFd, int> WorkerChannels::MakeConnection(AppId app) {
  std::array<int, 2> pair{};
  if (::socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, pair.data()) !=
      0) {
    return std::unexpected(errno);
  }
  apps_[app] = kit::UniqueFd(pair[0]);
  return kit::UniqueFd(pair[1]);
}

std::expected<void, int> WorkerChannels::StartBundle(AppId app,
                                                     std::size_t index,
                                                     const FoundApp &found) {
  auto theirs = MakeConnection(app);
  if (!theirs) {
    return std::unexpected(theirs.error());
  }
  const auto sent =
      helper_->StartBundle(StartsBundle{index},
                           found.root == BundleRoot::kEdition
                               ? protocol::processes::BundleRoot::kEdition
                               : protocol::processes::BundleRoot::kMachine,
                           found.folder, found.entry, *std::move(theirs));
  if (!sent) {
    apps_.erase(app);
  }
  return sent;
}

std::expected<void, int> WorkerChannels::StartDesktop(AppId app) {
  auto theirs = MakeConnection(app);
  if (!theirs) {
    return std::unexpected(theirs.error());
  }
  helper_->StartDesktop(StartsDesktop{}, *std::move(theirs));
  return {};
}

bool WorkerChannels::WriteAppsRecord(const std::string &text) {
  const auto folder = OpenFolder(places_.record_folder);
  return folder.has_value() &&
         ReplaceFile(folder->Get(), places_.apps_file, text).has_value();
}

void WorkerChannels::CloseChannel(WorkerId worker) {
  const auto found = channels_.find(worker);
  if (found == channels_.end()) {
    return;
  }
  loop_->Unwatch(found->second.Get());
  channels_.erase(found);
}

void WorkerChannels::OnReadable(WorkerId id) {
  const auto found = channels_.find(id);
  if (found == channels_.end() || events_ == nullptr) {
    return;
  }
  Serve(id, found->second.Get());
  events_->OnBatchEnd(id);
  if (after_) {
    after_();
  }
}

void WorkerChannels::Serve(WorkerId id, int fd) {
  for (int taken = 0; taken < kBatch; ++taken) {
    auto received = Receive(fd, wire::kMaxSize);
    if (!received && received.error() == EINTR) {
      continue;
    }
    if (!received && received.error() == EAGAIN) {
      return;
    }
    std::optional<Incoming> packet;
    if (received) {
      packet = *std::move(received);
    }
    if (!packet) {
      CloseChannel(id);
      events_->OnChannelClosed(id);
      return;
    }
    auto message = wire::DecodeFromWorker(*std::move(packet));
    if (!message) {
      CloseChannel(id);
      events_->OnProtocolError(id, message.error().problem);
      return;
    }
    events_->OnWorker(id, *std::move(message),
                      static_cast<std::int64_t>(kit::NowMs()));
    // The model may have closed the channel, and `fd` with it: a descriptor
    // number it freed could be another file's by the next read.
    if (!channels_.contains(id)) {
      return;
    }
  }
}

bool WorkerChannels::Send(WorkerId worker, const CoreMessage &message) {
  const auto found = channels_.find(worker);
  // A worker with no channel takes nothing, so what is for it is kept (desktop
  // R28).
  if (found == channels_.end()) {
    return false;
  }
  return std::visit(
      [fd = found->second.Get()](const auto &sent) { return Took(fd, sent); },
      message);
}

void WorkerChannels::SendTheme(WorkerId worker, wire::ThemeVariant variant) {
  const auto found = channels_.find(worker);
  if (found == channels_.end()) {
    return;
  }
  const int fd = found->second.Get();
  const wire::ThemeOut theme{
      .text = {.fd = parcel_.text.Get(), .bytes = parcel_.bytes},
      .variant = variant,
      .scale = parcel_.scale,
      .fonts = static_cast<std::uint8_t>(parcel_.fonts.size())};
  if (!SendOn(fd, theme)) {
    return;
  }
  for (const kit::UniqueFd &font : parcel_.fonts) {
    if (!SendOn(fd, wire::FontOut{font.Get()})) {
      return;
    }
  }
}

void WorkerChannels::Request(ProcessPurpose purpose,
                             const protocol::processes::Signal &signal) {
  // A helper that can't be written to is lost, which the loop finds out when
  // it reads the helper's socket.
  helper_->Signal(purpose, signal);
}

void WorkerChannels::RemoveReconnectSocket(std::int32_t pid) {
  const std::filesystem::path path =
      std::filesystem::path(places_.workers_folder) / std::to_string(pid);
  // One that isn't there is as removed as one that was.
  static_cast<void>(::unlink(path.c_str()));
}

void WorkerChannels::Print(const std::string &line) { PrintError(line); }

bool WorkerChannels::WriteRecord(const std::string &text) {
  const auto folder = OpenFolder(places_.record_folder);
  return folder.has_value() &&
         ReplaceFile(folder->Get(), places_.record_file, text).has_value();
}

std::string WorkerChannels::Reason(int error) const {
  // The core has one thread, so strerror's buffer is not shared.
  // NOLINTNEXTLINE(concurrency-mt-unsafe)
  return std::strerror(error);
}

std::expected<std::unique_ptr<PixelLease>, std::string> WorkerChannels::Map(
    wire::Memfd &&buffer, const PixelSize &size) {
  // The mapping outlives the descriptor.
  const wire::Memfd taken = std::move(buffer);
  const auto bytes = static_cast<std::size_t>(size.stride) *
                     static_cast<std::size_t>(size.height);
  auto mapping = MapSealed(taken.fd.Get(), bytes, Protection::kRead, kNoSeals);
  if (!mapping) {
    return std::unexpected(mapping.error());
  }
  return std::unique_ptr<PixelLease>(
      std::make_unique<MappedLease>(*std::move(mapping), size));
}

}  // namespace solibre::display
