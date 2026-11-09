/*
 * Kernel command line: the edition id (R22) and the bare poweroff argument.
 * Pure logic.
 */
#ifndef CORE_CMDLINE_H
#define CORE_CMDLINE_H

#include <stdbool.h>
#include <stddef.h>

enum cmdline_result {
	CMDLINE_OK,
	CMDLINE_NO_EDITION,
	CMDLINE_INVALID,
};

/**
 * cmdline_edition() - Take the edition id from a kernel command line.
 * @cmdline: The command line, words separated by spaces, tabs or newlines.
 * @id: Receives the value of the last solibre.edition= word.
 * @size: Size of @id in bytes.
 *
 * On CMDLINE_INVALID the bad value, cut to fit, is left in @id so the caller
 * can report it.
 *
 * Return: CMDLINE_OK, CMDLINE_NO_EDITION when no word has the key, or
 * CMDLINE_INVALID when the value breaks the edition id rule.
 */
enum cmdline_result cmdline_edition(const char *cmdline, char *id,
				    size_t size);

/**
 * cmdline_edition_id_valid() - Check an edition id.
 * @id: The id.
 *
 * An id is hyphen-separated labels of lowercase letters and digits, at most
 * 64 characters long.
 *
 * Return: true when @id follows the rule.
 */
bool cmdline_edition_id_valid(const char *id);

/**
 * cmdline_args_poweroff() - Look for the bare word poweroff.
 * @argc: Argument count.
 * @argv: Arguments. The program name, argv[0], isn't checked.
 *
 * Return: true when one of argv[1..] is exactly "poweroff".
 */
bool cmdline_args_poweroff(int argc, char **argv);

#endif /* CORE_CMDLINE_H */
