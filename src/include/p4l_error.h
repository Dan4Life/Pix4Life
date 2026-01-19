/**
 * @file p4l_error.h
 * @brief Error codes and helpers for Pix4Life.
 *
 * The project uses a small, explicit error enum instead of relying on `errno`.
 * Most functions return `P4L_OK` on success; otherwise one of the `P4L_ERR_*`
 * values.
 */
#ifndef P4L_ERROR_H
#define P4L_ERROR_H

/**
 * @enum P4L_Error
 * @brief Pix4Life error codes returned by most APIs.
 */
typedef enum {
	P4L_OK = 0,
	P4L_ERR_INVALID_ARGS = 2,
	P4L_ERR_IO = 3,
	P4L_ERR_UNSUPPORTED = 4,
	P4L_ERR_OOM = 5,
	P4L_ERR_INTERNAL = 6
} P4L_Error;

/**
 * @brief Convert an error code to a human-readable string.
 * @param err Error code.
 * @return Pointer to a static string (do not free).
 */
const char *p4l_error_str(P4L_Error err);

#endif
