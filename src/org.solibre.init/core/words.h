/*
 * Words: splitting a buffer into words in place, for the active consoles
 * file. Pure logic.
 */
#ifndef CORE_WORDS_H
#define CORE_WORDS_H

#include <stddef.h>

/**
 * words_split() - Split text in place on spaces, tabs and newlines.
 * @text: The text. Each word's end is overwritten with a NUL.
 * @out: Receives a pointer to each word, in order.
 * @cap: How many words @out holds.
 * @n: Receives the number of words found.
 *
 * Return: 0, or -E2BIG when there are more than @cap words.
 */
int words_split(char *text, const char **out, size_t cap, size_t *n);

#endif /* CORE_WORDS_H */
