/**
 * @file main.c
 * @brief Pix4Life entry point.
 *
 * Overall program flow:
 *
 * 1. Parse command-line arguments into a structured representation (P4L_Cli).
 *    - This includes:
 *      - input paths (files or directories)
 *      - output options (path, prefix, suffix)
 *      - ASCII options
 *      - a linear list of image operations (resize, blur, etc.)
 *
 * 2. For each input:
 *    - If it is a directory, iterate over its files.
 *    - If it is a file, process it directly.
 *
 * 3. For each image:
 *    - Load it into memory as RGBA.
 *    - Apply all requested operations in the exact order specified by the user.
 *    - Either:
 *        - Save the resulting image, or
 *        - Generate ASCII art (optionally printing it to stdout).
 *
 * 4. Ensure all allocated resources are freed before exit.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "p4l_ascii.h"
#include "p4l_cli.h"
#include "p4l_error.h"
#include "p4l_fs.h"
#include "p4l_image.h"
#include "p4l_image_io.h"
#include "p4l_ops_filter.h"
#include "p4l_ops_geometry.h"
#include "p4l_alloc.h"

/**
 * @brief Check whether a path has a supported image extension.
 *
 * This is used to:
 * - Skip non-image files when scanning directories.
 * - Fail early for unsupported inputs.
 *
 * The check is intentionally simple and extension-based.
 */
static int p4l_has_image_ext(const char *path)
{
	const char *dot;

	dot = strrchr(path, '.');
	if (!dot)
		return 0;

	if (strcmp(dot, ".png") == 0 || strcmp(dot, ".jpg") == 0)
		return 1;
	if (strcmp(dot, ".jpeg") == 0 || strcmp(dot, ".bmp") == 0)
		return 1;
	if (strcmp(dot, ".tga") == 0)
		return 1;

	return 0;
}

/**
 * @brief Apply a sequence of image operations to an image.
 *
 * Operations are applied strictly in the order they were specified
 * on the command line. This function does NOT attempt to reorder
 * or optimize operations — order is semantically meaningful.
 *
 * @param img  Image to modify in-place.
 * @param ops  Array of operations.
 * @param nops Number of operations.
 *
 * @return P4L_OK on success, error code otherwise.
 */
static P4L_Error p4l_apply_ops(P4L_Image *img, const P4L_Op *ops, size_t nops)
{
	size_t i;
	P4L_Error err;

	err = P4L_OK;

	for (i = 0; i < nops; i++) {
		const P4L_Op *op;

		op = &ops[i];

		switch (op->kind) {

		case P4L_OP_RESIZE:
			/*
			 * Resize supports two modes:
			 * - Absolute dimensions (width x height)
			 * - Percentage scaling (flag stored in op->c)
			 */
			if (op->c) {
				int new_w;
				int new_h;

				new_w = (img->width * op->a) / 100;
				new_h = (img->height * op->b) / 100;

				/* Prevent zero-sized images. */
				if (new_w < 1)
					new_w = 1;
				if (new_h < 1)
					new_h = 1;

				err = p4l_resize(img, new_w, new_h);
			} else {
				err = p4l_resize(img, op->a, op->b);
			}
			break;

		case P4L_OP_ROTATE:
			err = p4l_rotate(img, op->a);
			break;

		case P4L_OP_CROP:
			err = p4l_crop(img, op->a, op->b, op->c, op->d);
			break;

		case P4L_OP_BLUR:
			err = p4l_gaussian_blur(img, op->a);
			break;

		case P4L_OP_SHARPEN:
			err = p4l_sharpen(img);
			break;

		case P4L_OP_EDGE:
			err = p4l_sobel_edge(img);
			break;

		case P4L_OP_BRIGHTNESS:
			err = p4l_brightness(img, op->a);
			break;

		case P4L_OP_CONTRAST:
			err = p4l_contrast(img, op->a);
			break;

		case P4L_OP_GRAYSCALE:
			err = p4l_grayscale(img);
			break;

		case P4L_OP_SEPIA:
			err = p4l_sepia(img);
			break;

		default:
			err = P4L_ERR_INVALID_ARGS;
			break;
		}

		/* Stop immediately on first failure. */
		if (err != P4L_OK)
			return err;
	}

	return P4L_OK;
}

/**
 * @brief Write a text buffer to a file.
 *
 * Used for ASCII output. This function assumes the entire buffer
 * should be written as-is.
 */
static P4L_Error p4l_write_text_file(const char *path, const char *text)
{
	FILE *f;
	size_t len;

	if (!path || !text)
		return P4L_ERR_INVALID_ARGS;

	f = fopen(path, "wb");
	if (!f)
		return P4L_ERR_IO;

	len = strlen(text);
	if (fwrite(text, 1, len, f) != len) {
		fclose(f);
		return P4L_ERR_IO;
	}

	fclose(f);
	return P4L_OK;
}

/**
 * @brief Process a single input image file.
 *
 * This function:
 * - Loads the image.
 * - Applies all requested operations.
 * - Handles ASCII or image output.
 * - Frees all allocated resources.
 */
static P4L_Error p4l_process_one(const char *in_path, const P4L_Cli *cli)
{
	P4L_Image img;
	P4L_Error err;
	char *out_path;

	out_path = NULL;
	memset(&img, 0, sizeof(img));

	/* Skip unsupported files early. */
	if (!p4l_has_image_ext(in_path))
		return P4L_ERR_UNSUPPORTED;

	err = p4l_image_load(&img, in_path);
	if (err != P4L_OK)
		return err;

	err = p4l_apply_ops(&img, cli->ops, cli->op_count);
	if (err != P4L_OK) {
		p4l_image_free(&img);
		return err;
	}

	/*
	 * ASCII output path:
	 * - ASCII is generated from the final image state.
	 * - --view may print to stdout.
	 * - Saving depends on output arguments.
	 */
	if (cli->ascii) {
		char *text;
		P4L_AsciiOptions opt;
		const char *ext;

		text = NULL;
		ext = ".txt";

		memset(&opt, 0, sizeof(opt));
		opt.color = cli->ascii_color;
		opt.view = cli->ascii_view;

		err = p4l_image_to_ascii(&text, &img, &opt);
		if (err != P4L_OK) {
			p4l_image_free(&img);
			return err;
		}

		if (opt.view)
			fputs(text, stdout);

		if (cli->output && cli->input_count == 1 && !p4l_is_dir(cli->output)) {
			out_path = p4l_strdup(cli->output);
			if (!out_path)
				err = P4L_ERR_OOM;
		} else {
			err = p4l_make_output_path(&out_path, in_path, cli->output,
						   cli->prefix, cli->suffix, ext);
		}

		if (err == P4L_OK)
			err = p4l_write_text_file(out_path, text);

		free(text);
		free(out_path);
		p4l_image_free(&img);
		return err;
	}

	/*
	 * Image output path:
	 * - Single input + file output → exact path
	 * - Otherwise → auto-generated name
	 */
	if (cli->output && cli->input_count == 1 && !p4l_is_dir(cli->output)) {
		out_path = p4l_strdup(cli->output);
		if (!out_path) {
			p4l_image_free(&img);
			return P4L_ERR_OOM;
		}
	} else {
		const char *ext;

		ext = strrchr(in_path, '.');
		err = p4l_make_output_path(&out_path, in_path, cli->output,
					   cli->prefix, cli->suffix,
					   ext ? ext : ".png");
		if (err != P4L_OK) {
			p4l_image_free(&img);
			return err;
		}
	}

	/* Ensure output directory exists if needed. */
	if (cli->output && p4l_is_dir(cli->output))
		(void)p4l_mkdirs(cli->output);

	err = p4l_image_save(&img, out_path);

	free(out_path);
	p4l_image_free(&img);
	return err;
}

/**
 * @brief Process all inputs specified on the command line.
 *
 * Inputs may be:
 * - Files
 * - Directories (expanded into files)
 */
static P4L_Error p4l_process_inputs(const P4L_Cli *cli)
{
	size_t i;
	P4L_Error err;

	for (i = 0; i < cli->input_count; i++) {
		const char *in;

		in = cli->inputs[i];

		if (p4l_is_dir(in)) {
			char **paths;
			size_t count;
			size_t j;

			paths = NULL;
			count = 0;

			err = p4l_list_dir(&paths, &count, in);
			if (err != P4L_OK)
				return err;

			for (j = 0; j < count; j++) {
				if (!p4l_has_image_ext(paths[j])) {
					free(paths[j]);
					continue;
				}

				err = p4l_process_one(paths[j], cli);
				free(paths[j]);

				if (err != P4L_OK) {
					free(paths);
					return err;
				}
			}

			free(paths);
		} else {
			err = p4l_process_one(in, cli);
			if (err != P4L_OK)
				return err;
		}
	}

	return P4L_OK;
}

/**
 * @brief Program entry point.
 */
int main(int argc, char **argv)
{
	P4L_Cli cli;
	P4L_Error err;

	memset(&cli, 0, sizeof(cli));

	err = p4l_cli_parse(&cli, argc, argv);
	if (err != P4L_OK) {
		p4l_cli_print_help(argv[0]);
		p4l_cli_free(&cli);
		return (int)P4L_ERR_INVALID_ARGS;
	}

	err = p4l_process_inputs(&cli);
	if (err != P4L_OK) {
		fprintf(stderr, "pix4life: %s\n", p4l_error_str(err));
		p4l_cli_free(&cli);
		return (int)err;
	}

	p4l_cli_free(&cli);
	return 0;
}
