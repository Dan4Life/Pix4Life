/**
 * @file p4l_ascii.h
 * @brief ASCII art conversion.
 */
#ifndef P4L_ASCII_H
#define P4L_ASCII_H

#include "p4l_error.h"
#include "p4l_image.h"

typedef struct {
	/** 0 = monochrome, 1 = colored (ANSI escapes). */
	int color;
	/** 1 = print to stdout (the CLI uses this for `--view`). */
	int view;
	/** Maximum output columns; 0 uses an internal default. */
	int max_cols;
} P4L_AsciiOptions;

/**
 * @brief Convert an image to ASCII art text.
 * @param out_text Output heap-allocated NUL-terminated string (caller frees).
 * @param img Input image.
 * @param opt Options (may be NULL for defaults).
 * @return `P4L_OK` on success.
 *
 * If `opt->color` is set, ANSI escape codes are included in the output.
 */
P4L_Error p4l_image_to_ascii(char **out_text, const P4L_Image *img,
			     const P4L_AsciiOptions *opt);

/**
 * @brief Check environment for likely 24-bit color support.
 * @return Non-zero if `COLORTERM` hints `truecolor`/`24bit`.
 */
int p4l_term_supports_truecolor(void);

#endif
