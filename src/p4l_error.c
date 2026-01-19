/**
 * @file p4l_error.c
 * @brief Error string helpers.
 *
 * This maps `P4L_Error` values to short, user-facing messages.
 * The strings are intentionally concise because they are printed by the CLI.
 */
#include "p4l_error.h"

const char *p4l_error_str(P4L_Error err)
{
	switch (err) {
	case P4L_OK:
		return "ok";
	case P4L_ERR_INVALID_ARGS:
		return "invalid arguments";
	case P4L_ERR_IO:
		return "i/o error";
	case P4L_ERR_UNSUPPORTED:
		return "unsupported operation";
	case P4L_ERR_OOM:
		return "out of memory";
	case P4L_ERR_INTERNAL:
	default:
		return "internal error";
	}
}
