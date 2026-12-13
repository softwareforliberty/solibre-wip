/*
 * The built-in user's folders (desktop R3): the home folder and the six under
 * it, made or corrected once per boot before the display's helpers first
 * start. It reaches Linux only through sys/.
 */
#ifndef STEPS_USER_H
#define STEPS_USER_H

#include "../sys/pid1.h"

/**
 * user_step_make_folders() - Make the built-in user's folders match their table.
 * @p: The process state.
 * @edition: The edition id, which it doesn't use.
 *
 * Creates each folder that is missing and gives each its owner, group and
 * mode, leaving their contents alone. A failure prints one line and the rest
 * go on.
 */
void user_step_make_folders(const struct pid1 *p, const char *edition);

#endif /* STEPS_USER_H */
