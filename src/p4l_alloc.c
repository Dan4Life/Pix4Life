/**
 * @file p4l_alloc.c
 * @brief Allocation helpers.
 *
 * `strdup` is POSIX (not ISO C), so we provide a tiny replacement to keep
 * the code portable under `-std=c11 -pedantic`.
 */
#include "p4l_alloc.h"

#include <stdlib.h>
#include <string.h>

char *p4l_strdup(const char *s)
{
	size_t n;
	char *p;

	/* Mirror POSIX `strdup` behavior: NULL in -> NULL out. */
	if (!s)
		return NULL;
	n = strlen(s);
	p = (char *)malloc(n + 1u);
	if (!p)
		return NULL;
	/* Copy including the trailing '\0'. */
	memcpy(p, s, n + 1u);
	return p;
}
