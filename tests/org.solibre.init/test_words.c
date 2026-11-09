/* Covers: filesystem-hierarchy R21, R32 */
#include <errno.h>

#include "check.h"
#include "../../src/org.solibre.init/core/words.h"

static void splits_on_spaces_tabs_and_newlines(void)
{
	char text[] = "tty0 \tttyS0\n";
	const char *words[4];
	size_t n = 0;

	CHECK(words_split(text, words, 4, &n) == 0);
	CHECK(n == 2);
	CHECK_STR(words[0], "tty0");
	CHECK_STR(words[1], "ttyS0");
}

static void finds_no_words_in_blank_text(void)
{
	char text[] = " \n";
	const char *words[2];
	size_t n = 9;

	CHECK(words_split(text, words, 2, &n) == 0);
	CHECK(n == 0);
}

static void accepts_exactly_the_capacity(void)
{
	char text[] = "a b";
	const char *words[2];
	size_t n = 0;

	CHECK(words_split(text, words, 2, &n) == 0);
	CHECK(n == 2);
}

static void rejects_more_words_than_the_capacity(void)
{
	char text[] = "a b c";
	const char *words[2];
	size_t n = 0;

	CHECK(words_split(text, words, 2, &n) == -E2BIG);
}

int main(void)
{
	splits_on_spaces_tabs_and_newlines();
	finds_no_words_in_blank_text();
	accepts_exactly_the_capacity();
	rejects_more_words_than_the_capacity();
	return check_status();
}
