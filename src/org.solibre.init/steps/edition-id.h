/*
 * The edition id step, shared by both programs (R22): each reads the edition
 * id from the kernel command line and doesn't trust the other stage.
 */
#ifndef STEPS_EDITION_ID_H
#define STEPS_EDITION_ID_H

#include <stddef.h>

#include "../sys/pid1.h"

/**
 * edition_id_read() - Read the edition id from the kernel command line.
 * @p: The process state, for the boot failure.
 * @id: Receives the edition id.
 * @size: Size of @id in bytes.
 *
 * Any failure is a boot failure with the R22 text, or `cannot read <path>`.
 */
void edition_id_read(const struct pid1 *p, char *id, size_t size);

#endif /* STEPS_EDITION_ID_H */
