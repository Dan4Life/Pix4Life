/**
 * @file p4l_string.c
 * @brief Dynamic string builder implementation.
 *
 * This module implements a minimal, growable string type used
 * primarily for ASCII art generation and formatted output.
 *
 * Design invariants:
 * ------------------
 * - When `data` is non-NULL, it is always NUL-terminated.
 * - `len` counts bytes excluding the terminating NUL.
 * - `cap` is the allocated buffer size in bytes.
 *
 * These invariants allow `s->data` to be safely passed to
 * standard C library functions at all times.
 */

#include "p4l_string.h"

#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <stdarg.h>

/**
 * @brief Initialize a string builder.
 *
 * A NULL buffer represents an empty string.
 * No allocation is performed until the first append.
 */
void p4l_str_init(P4L_String *s)
{
	if (!s)
		return;

	s->data = NULL;
	s->len = 0;
	s->cap = 0;
}

/**
 * @brief Free all memory owned by a string builder.
 *
 * Safe to call multiple times.
 */
void p4l_str_free(P4L_String *s)
{
	if (!s)
		return;

	free(s->data);
	s->data = NULL;
	s->len = 0;
	s->cap = 0;
}

/**
 * @brief Ensure capacity for at least `needed` bytes.
 *
 * Uses exponential growth to keep amortized append cost O(1).
 */
P4L_Error p4l_str_reserve(P4L_String *s, size_t needed)
{
	size_t new_cap;
	char *p;

	if (!s)
		return P4L_ERR_INVALID_ARGS;

	if (needed <= s->cap)
		return P4L_OK;

	/*
	 * Start with a small default capacity and grow exponentially.
	 * This avoids frequent reallocations for repeated appends.
	 */
	new_cap = s->cap ? s->cap : 64u;
	while (new_cap < needed)
		new_cap *= 2u;

	p = (char *)realloc(s->data, new_cap);
	if (!p)
		return P4L_ERR_OOM;

	s->data = p;
	s->cap = new_cap;
	return P4L_OK;
}

/**
 * @brief Append raw bytes to the string.
 *
 * The string remains NUL-terminated after the operation.
 */
P4L_Error p4l_str_append(P4L_String *s, const char *bytes, size_t n)
{
	P4L_Error err;

	if (!s || (!bytes && n))
		return P4L_ERR_INVALID_ARGS;

	/*
	 * Reserve space for new data plus the trailing NUL.
	 */
	err = p4l_str_reserve(s, s->len + n + 1u);
	if (err != P4L_OK)
		return err;

	if (n)
		memcpy(s->data + s->len, bytes, n);

	s->len += n;
	s->data[s->len] = '\0';
	return P4L_OK;
}

/**
 * @brief Append a NUL-terminated C string.
 */
P4L_Error p4l_str_append_cstr(P4L_String *s, const char *cstr)
{
	if (!cstr)
		return P4L_ERR_INVALID_ARGS;

	return p4l_str_append(s, cstr, strlen(cstr));
}

/**
 * @brief Append formatted text (printf-style).
 *
 * Implementation uses a two-pass approach:
 * 1) Measure formatted output length.
 * 2) Reserve space and write the result.
 *
 * This avoids fixed-size buffers and truncation.
 */
P4L_Error p4l_str_append_fmt(P4L_String *s, const char *fmt, ...)
{
	va_list ap;
	va_list ap2;
	int needed;
	P4L_Error err;

	if (!s || !fmt)
		return P4L_ERR_INVALID_ARGS;

	/*
	 * First pass: compute required length.
	 */
	va_start(ap, fmt);
	va_copy(ap2, ap);
	needed = vsnprintf(NULL, 0, fmt, ap);
	va_end(ap);

	if (needed < 0) {
		va_end(ap2);
		return P4L_ERR_INTERNAL;
	}

	err = p4l_str_reserve(s, s->len + (size_t)needed + 1u);
	if (err != P4L_OK) {
		va_end(ap2);
		return err;
	}

	/*
	 * Second pass: write formatted output.
	 */
	vsnprintf(s->data + s->len,
		  s->cap - s->len,
		  fmt,
		  ap2);
	va_end(ap2);

	s->len += (size_t)needed;
	return P4L_OK;
}