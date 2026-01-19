/**
 * @file p4l_cli.h
 * @brief Command line parsing.
 */
#ifndef P4L_CLI_H
#define P4L_CLI_H

#include <stddef.h>

#include "p4l_error.h"

typedef enum {
	/** Resize to absolute WxH or percentage. */
	P4L_OP_RESIZE,
	/** Rotate 90/180/270 clockwise. */
	P4L_OP_ROTATE,
	/** Crop to X,Y,W,H. */
	P4L_OP_CROP,
	/** Gaussian blur with radius. */
	P4L_OP_BLUR,
	/** Sharpen (fixed 3x3 kernel). */
	P4L_OP_SHARPEN,
	/** Sobel edge detection. */
	P4L_OP_EDGE,
	/** Brightness delta. */
	P4L_OP_BRIGHTNESS,
	/** Contrast percent. */
	P4L_OP_CONTRAST,
	/** Grayscale conversion. */
	P4L_OP_GRAYSCALE,
	/** Sepia conversion. */
	P4L_OP_SEPIA
} P4L_OpKind;

/**
 * @struct P4L_Op
 * @brief One operation in the command chain.
 *
 * Parameters are stored in `a..d` to keep parsing lightweight. Meaning depends
 * on `kind`:
 * - RESIZE: a=width, b=height, c=1 if percentage mode
 * - ROTATE: a=degrees
 * - CROP: a=x, b=y, c=w, d=h
 * - BLUR: a=radius
 * - BRIGHTNESS: a=delta
 * - CONTRAST: a=percent
 */
typedef struct {
	P4L_OpKind kind;
	int a, b, c, d;
} P4L_Op;

/**
 * @struct P4L_Cli
 * @brief Parsed command line arguments.
 *
 * This is the "intermediate representation" between argv parsing and actual
 * processing in `main.c`. It owns all allocated strings/arrays inside it.
 */
typedef struct {
	char **inputs;
	size_t input_count;

	char *output;
	char *prefix;
	char *suffix;

	int ascii;
	int ascii_color;
	int ascii_view;

	P4L_Op *ops;
	size_t op_count;
} P4L_Cli;

/**
 * @brief Free all memory owned by a parsed CLI structure.
 * @param cli CLI structure (safe to pass NULL).
 */
void p4l_cli_free(P4L_Cli *cli);

/**
 * @brief Parse CLI args into a structured form.
 * @param out Output struct.
 * @param argc Argument count.
 * @param argv Argument vector.
 * @return `P4L_OK` on success, `P4L_ERR_INVALID_ARGS` on parse errors.
 *
 * Inputs are expected before options (e.g. `pix4life *.png --resize 50%`).
 */
P4L_Error p4l_cli_parse(P4L_Cli *out, int argc, char **argv);

/**
 * @brief Print a concise help message.
 * @param prog Program name (`argv[0]`).
 */
void p4l_cli_print_help(const char *prog);

#endif
