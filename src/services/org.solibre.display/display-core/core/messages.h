// The core's message texts: the spec's Messages table, each a line that
// starts `display-core: `. The reason (`strerror`) comes from the caller, as
// this layer does no system call.
#ifndef SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_MESSAGES_H_
#define SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_MESSAGES_H_

#include <cstdint>
#include <string>
#include <string_view>

#include "protocol/processes.h"

namespace solibre::display {

/// `display-core: cannot reach the <helper> helper: <reason>`, `helper` being
/// `device` or `process` (R15).
[[nodiscard]] std::string CannotReachHelperMessage(std::string_view helper,
                                                   std::string_view reason);

/// `display-core: lost the <helper> helper` (R16)
[[nodiscard]] std::string LostHelperMessage(std::string_view helper);

/// `display-core: <helper> helper: <problem>` (R16)
[[nodiscard]] std::string HelperProblemMessage(std::string_view helper,
                                               std::string_view problem);

/// `display-core: no screen found`
[[nodiscard]] std::string NoScreenMessage();

/// `display-core: cannot set the mode: <reason>`
[[nodiscard]] std::string CannotSetModeMessage(std::string_view reason);

/// `display-core: <file>: <problem>`, for an invalid theme (the problem a
/// `ThemeError` holds) or an invalid settings file.
[[nodiscard]] std::string FileProblemMessage(std::string_view file,
                                             std::string_view problem);

/// `display-core: <file>: <reason>` for a file that could not be read, `too
/// large` when `error` is `EFBIG` (a theme over 64 KiB, R59).
[[nodiscard]] std::string FileReadMessage(std::string_view file, int error,
                                          std::string_view reason);

/// `display-core: font <token>: <path>: <reason>`
[[nodiscard]] std::string FontMessage(std::string_view token,
                                      std::string_view path,
                                      std::string_view reason);

/// `display-core: cannot compile the keymap; using the default`
[[nodiscard]] std::string KeymapFallbackMessage();

/// `display-core: worker <pid>: <problem>`, for a protocol error (R35).
[[nodiscard]] std::string WorkerProblemMessage(std::int32_t pid,
                                               std::string_view problem);

/// `display-core: worker <pid> is not responding` (R45).
[[nodiscard]] std::string WorkerNotRespondingMessage(std::int32_t pid);

/// `display-core: app of worker <pid> is not responding` (toolkit-demo R48),
/// when the worker says its app has not answered a ping in 5 seconds.
[[nodiscard]] std::string AppNotRespondingMessage(std::int32_t pid);

/// `display-core: app of worker <pid> is responding`, when the mark goes.
[[nodiscard]] std::string AppRespondingMessage(std::int32_t pid);

/// `display-core: worker <pid> missed its frame deadlines; restarting it`
/// (R45).
[[nodiscard]] std::string WorkerMissedDeadlinesMessage(std::int32_t pid);

/// `display-core: worker <pid> ended: exited <status>`, `killed by signal
/// <n>` (R47) or `gone` (R20).
[[nodiscard]] std::string WorkerEndedMessage(std::int32_t pid,
                                             protocol::processes::EndedHow how,
                                             std::int32_t value);

/// `display-core: worker for app <pid> keeps failing` (R47).
[[nodiscard]] std::string KeepsFailingMessage(std::int32_t peer_pid);

/// `display-core: cannot keep the variant: `, which the library's message
/// follows (system-settings R33).
[[nodiscard]] std::string CannotKeepVariantLead();

/// `display-core: cannot keep the variant: <the library's message>`
/// (system-settings R33).
[[nodiscard]] std::string CannotKeepVariantMessage(std::string_view message);

/// `display-core: cannot start a worker: <reason>` (R18).
[[nodiscard]] std::string CannotStartWorkerMessage(std::string_view reason);

/// `display-core: cannot start the test client "<title>": <reason>` (R20).
[[nodiscard]] std::string CannotStartTestClientMessage(std::string_view title,
                                                       std::string_view reason);

/// `display-core: <file>: unknown app <id>`, for an `app` of the startup file
/// that names no found app (desktop Startup file).
[[nodiscard]] std::string UnknownStartupAppMessage(std::string_view file,
                                                   std::string_view id);

/// `display-core: cannot start <app id>: <reason>`, and for the desktop
/// `display-core: cannot start the desktop: <reason>` (desktop R13).
[[nodiscard]] std::string CannotStartFoundAppMessage(std::string_view id,
                                                     std::string_view reason);
[[nodiscard]] std::string CannotStartDesktopMessage(std::string_view reason);

/// `display-core: no app opens <path>` (text-editor R14), the path's control
/// and C1 bytes escaped as `\xNN`.
[[nodiscard]] std::string NoAppOpensMessage(std::string_view path);

/// The text with each byte below 0x20, 0x7f and each C1 control as `\xNN`,
/// so that no line of the log holds what a terminal takes for commands.
[[nodiscard]] std::string EscapedText(std::string_view text);

/// `display-core: the desktop keeps failing` (desktop R33).
[[nodiscard]] std::string DesktopKeepsFailingMessage();

/// `display-core: <what failed>: <reason>`, for any other fatal error.
[[nodiscard]] std::string FatalMessage(std::string_view what,
                                       std::string_view reason);

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_MESSAGES_H_
