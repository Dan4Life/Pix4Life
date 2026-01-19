/**
 * @file p4l_string.h
 * @brief Simple growable string builder.
 */
#ifndef P4L_STRING_H
#define P4L_STRING_H

#include <stddef.h>

#include "p4l_error.h"

typedef struct {
	char *data;
	size_t len;
	size_t cap;
} P4L_String;

/** @brief Initialize a string builder to empty. */
void p4l_str_init(P4L_String *s);
/** @brief Free builder memory. */
void p4l_str_free(P4L_String *s);
/** @brief Ensure capacity for `needed` bytes including trailing NUL. */
P4L_Error p4l_str_reserve(P4L_String *s, size_t needed);
/** @brief Append raw bytes. */
P4L_Error p4l_str_append(P4L_String *s, const char *bytes, size_t n);
/** @brief Append a NUL-terminated string. */
P4L_Error p4l_str_append_cstr(P4L_String *s, const char *cstr);
/**
 * @brief Append printf-style formatted text.
 * @note Requires `vsnprintf`.
 */
P4L_Error p4l_str_append_fmt(P4L_String *s, const char *fmt, ...);

#endif
