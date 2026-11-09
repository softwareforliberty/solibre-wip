/*
 * Mount table: one line of /virtual/processes/self/mounts (R30). Pure logic.
 */
#ifndef CORE_MOUNTTAB_H
#define CORE_MOUNTTAB_H

#include <stdbool.h>

#define MOUNTTAB_POINT_BYTES 256
#define MOUNTTAB_TYPE_BYTES 32

/**
 * struct mount_entry - One mount of the table.
 * @point: The mount point, with escapes decoded.
 * @type: The filesystem type.
 * @read_only: Whether the first option is "ro".
 */
struct mount_entry {
	char point[MOUNTTAB_POINT_BYTES];
	char type[MOUNTTAB_TYPE_BYTES];
	bool read_only;
};

/**
 * mounttab_parse() - Parse one line of the mount table.
 * @line: The line, with or without its newline. It is modified.
 * @e: Receives the mount point, with \040-style escapes decoded, the
 *     filesystem type, and whether the first option is "ro".
 *
 * Return: 0, or -EINVAL when the line has fewer than four fields or the
 * mount point or type doesn't fit @e.
 */
int mounttab_parse(char *line, struct mount_entry *e);

#endif /* CORE_MOUNTTAB_H */
