/**
 * @file p4l_alloc.h
 * @brief Allocation helpers (portable replacements for POSIX functions).
 */
#ifndef P4L_ALLOC_H
#define P4L_ALLOC_H

#include "p4l_error.h"

/**
 * @brief Duplicate a C string.
 * @param s Input NUL-terminated string.
 * @return Newly allocated copy, or NULL on OOM / NULL input.
 */
char *p4l_strdup(const char *s);

#endif
