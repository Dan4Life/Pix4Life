/**
 * @file p4l_cli.c
 * @brief Command-line argument parsing for Pix4Life.
 *
 * Design goals:
 * -------------
 * - Preserve the exact order of operations as typed by the user.
 * - Support command chaining (resize -> blur -> grayscale, etc.).
 * - Keep parsing strict and predictable.
 * - Avoid global state: parsing produces a self-contained P4L_Cli struct.
 *
 * Command-line model:
 * -------------------
 *   pix4life <inputs...> [options...]
 *
 * Rules:
 *  - Inputs (files or directories) must appear first.
 *  - Options begin at the first argument starting with '-'.
 *  - The token "--" forces the rest to be treated as inputs.
 */

#include "p4l_cli.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "p4l_alloc.h"

/**
 * @brief Overflow-safe realloc for arrays.
 *
 * Prevents size_t overflow when computing n * sz.
 * This is a small replacement for POSIX reallocarray().
 */
static void *p4l_reallocarray(void *p, size_t n, size_t sz)
{
	if (sz && n > ((size_t)-1) / sz)
		return NULL;
	return realloc(p, n * sz);
}

/**
 * @brief Append an input path to the CLI input list.
 *
 * The path is duplicated so the CLI structure owns all memory.
 */
static P4L_Error p4l_push_input(P4L_Cli *cli, const char *path)
{
	char **p;
	size_t n;

	n = cli->input_count + 1u;
	p = (char **)p4l_reallocarray(cli->inputs, n, sizeof(*p));
	if (!p)
		return P4L_ERR_OOM;

	cli->inputs = p;
	cli->inputs[cli->input_count] = p4l_strdup(path);
	if (!cli->inputs[cli->input_count])
		return P4L_ERR_OOM;

	cli->input_count = n;
	return P4L_OK;
}

/**
 * @brief Append an operation to the operation list.
 *
 * Operations are stored in the order encountered so they can be
 * applied later in exactly the same sequence.
 */
static P4L_Error p4l_push_op(P4L_Cli *cli, P4L_Op op)
{
	P4L_Op *p;
	size_t n;

	n = cli->op_count + 1u;
	p = (P4L_Op *)p4l_reallocarray(cli->ops, n, sizeof(*p));
	if (!p)
		return P4L_ERR_OOM;

	cli->ops = p;
	cli->ops[cli->op_count] = op;
	cli->op_count = n;
	return P4L_OK;
}

/**
 * @brief Parse a base-10 integer string.
 *
 * Uses strtol() so invalid input can be detected reliably.
 *
 * @return 1 on success, 0 on failure.
 */
static int p4l_parse_int(const char *s, int *out)
{
	char *end;
	long v;

	if (!s || !*s || !out)
		return 0;

	end = NULL;
	v = strtol(s, &end, 10);

	if (!end || *end != '\0')
		return 0;

	*out = (int)v;
	return 1;
}

/**
 * @brief Parse the --resize argument.
 *
 * Supported formats:
 *   - WxH   (absolute resize)
 *   - P%    (uniform percentage scale)
 */
static int p4l_parse_resize(const char *s, int *w, int *h, int *is_percent)
{
	char *x;
	int a, b;

	*is_percent = 0;

	x = strchr(s, 'x');
	if (!x)
		x = strchr(s, 'X');

	if (x) {
		char left[32], right[32];
		size_t ln;

		ln = (size_t)(x - s);
		if (ln >= sizeof(left))
			return 0;

		memcpy(left, s, ln);
		left[ln] = '\0';
		snprintf(right, sizeof(right), "%s", x + 1);

		if (!p4l_parse_int(left, &a) || !p4l_parse_int(right, &b))
			return 0;

		*w = a;
		*h = b;
		return 1;
	}

	if (s[strlen(s) - 1] == '%') {
		char buf[32];
		size_t n;

		n = strlen(s) - 1;
		if (n >= sizeof(buf))
			return 0;

		memcpy(buf, s, n);
		buf[n] = '\0';

		if (!p4l_parse_int(buf, &a))
			return 0;

		*w = a;
		*h = a;
		*is_percent = 1;
		return 1;
	}

	return 0;
}

/**
 * @brief Parse the --crop argument.
 *
 * Expected format:
 *   X,Y,W,H
 */
static int p4l_parse_crop(const char *s, int *x, int *y, int *w, int *h)
{
	int vals[4];
	int i;
	const char *p;
	char part[32];
	size_t n;

	i = 0;
	p = s;
	n = 0;

	while (*p) {
		if (*p == ',') {
			part[n] = '\0';
			if (i >= 4 || !p4l_parse_int(part, &vals[i++]))
				return 0;
			n = 0;
			p++;
			continue;
		}
		if (n + 1 >= sizeof(part))
			return 0;
		part[n++] = *p++;
	}

	part[n] = '\0';
	if (i != 3 || !p4l_parse_int(part, &vals[i++]))
		return 0;

	*x = vals[0];
	*y = vals[1];
	*w = vals[2];
	*h = vals[3];
	return 1;
}

/**
 * @brief Free all memory owned by a P4L_Cli structure.
 */
void p4l_cli_free(P4L_Cli *cli)
{
	size_t i;

	if (!cli)
		return;

	for (i = 0; i < cli->input_count; i++)
		free(cli->inputs[i]);

	free(cli->inputs);
	free(cli->output);
	free(cli->prefix);
	free(cli->suffix);
	free(cli->ops);

	memset(cli, 0, sizeof(*cli));
}

/**
 * @brief Replace a dynamically owned string option.
 *
 * Used for --output, --prefix, --suffix.
 * If specified multiple times, the last value wins.
 */
static P4L_Error p4l_set_string(char **dst, const char *src)
{
	char *p;

	if (!dst || !src)
		return P4L_ERR_INVALID_ARGS;

	p = p4l_strdup(src);
	if (!p)
		return P4L_ERR_OOM;

	free(*dst);
	*dst = p;
	return P4L_OK;
}

/**
 * @brief Parse command-line arguments into a P4L_Cli structure.
 */
P4L_Error p4l_cli_parse(P4L_Cli *out, int argc, char **argv)
{
	int i;
	int saw_option;
	P4L_Cli cli;
	P4L_Error err;

	if (!out || argc < 1 || !argv)
		return P4L_ERR_INVALID_ARGS;

	memset(&cli, 0, sizeof(cli));
	saw_option = 0;

	for (i = 1; i < argc; i++) {
		const char *a;

		a = argv[i];

		if (strcmp(a, "--") == 0) {
			saw_option = 1;
			i++;
			for (; i < argc; i++) {
				err = p4l_push_input(&cli, argv[i]);
				if (err != P4L_OK)
					goto fail;
			}
			break;
		}

		if (a[0] != '-' && !saw_option) {
			err = p4l_push_input(&cli, a);
			if (err != P4L_OK)
				goto fail;
			continue;
		}

		saw_option = 1;

		if (strcmp(a, "-h") == 0 || strcmp(a, "--help") == 0) {
			err = P4L_ERR_INVALID_ARGS;
			goto fail;
		}

		else if (strcmp(a, "-o") == 0 || strcmp(a, "--output") == 0) {
			if (i + 1 >= argc)
				goto invalid;
			err = p4l_set_string(&cli.output, argv[++i]);
			if (err != P4L_OK)
				goto fail;
		}

		else if (strcmp(a, "--prefix") == 0) {
			if (i + 1 >= argc)
				goto invalid;
			err = p4l_set_string(&cli.prefix, argv[++i]);
			if (err != P4L_OK)
				goto fail;
		}

		else if (strcmp(a, "--suffix") == 0) {
			if (i + 1 >= argc)
				goto invalid;
			err = p4l_set_string(&cli.suffix, argv[++i]);
			if (err != P4L_OK)
				goto fail;
		}

		else if (strcmp(a, "--resize") == 0) {
			P4L_Op op;
			int w, h, is_percent;

			if (i + 1 >= argc ||
			    !p4l_parse_resize(argv[i + 1], &w, &h, &is_percent))
				goto invalid;

			i++;
			memset(&op, 0, sizeof(op));
			op.kind = P4L_OP_RESIZE;
			op.a = w;
			op.b = h;
			op.c = is_percent;

			err = p4l_push_op(&cli, op);
			if (err != P4L_OK)
				goto fail;
		}

		else if (strcmp(a, "--rotate") == 0) {
			P4L_Op op;
			int deg;

			if (i + 1 >= argc || !p4l_parse_int(argv[i + 1], &deg))
				goto invalid;

			i++;
			memset(&op, 0, sizeof(op));
			op.kind = P4L_OP_ROTATE;
			op.a = deg;

			err = p4l_push_op(&cli, op);
			if (err != P4L_OK)
				goto fail;
		}

		else if (strcmp(a, "--crop") == 0) {
			P4L_Op op;
			int x, y, w, h;

			if (i + 1 >= argc ||
			    !p4l_parse_crop(argv[i + 1], &x, &y, &w, &h))
				goto invalid;

			i++;
			memset(&op, 0, sizeof(op));
			op.kind = P4L_OP_CROP;
			op.a = x;
			op.b = y;
			op.c = w;
			op.d = h;

			err = p4l_push_op(&cli, op);
			if (err != P4L_OK)
				goto fail;
		}

		else if (strcmp(a, "--blur") == 0) {
			P4L_Op op;
			int r;

			if (i + 1 >= argc || !p4l_parse_int(argv[i + 1], &r))
				goto invalid;

			i++;
			memset(&op, 0, sizeof(op));
			op.kind = P4L_OP_BLUR;
			op.a = r;

			err = p4l_push_op(&cli, op);
			if (err != P4L_OK)
				goto fail;
		}

		else if (strcmp(a, "--sharpen") == 0) {
			P4L_Op op;

			memset(&op, 0, sizeof(op));
			op.kind = P4L_OP_SHARPEN;

			err = p4l_push_op(&cli, op);
			if (err != P4L_OK)
				goto fail;
		}

		else if (strcmp(a, "--edge") == 0) {
			P4L_Op op;

			memset(&op, 0, sizeof(op));
			op.kind = P4L_OP_EDGE;

			err = p4l_push_op(&cli, op);
			if (err != P4L_OK)
				goto fail;
		}

		else if (strcmp(a, "--brightness") == 0) {
			P4L_Op op;
			int v;

			if (i + 1 >= argc || !p4l_parse_int(argv[i + 1], &v))
				goto invalid;

			i++;
			memset(&op, 0, sizeof(op));
			op.kind = P4L_OP_BRIGHTNESS;
			op.a = v;

			err = p4l_push_op(&cli, op);
			if (err != P4L_OK)
				goto fail;
		}

		else if (strcmp(a, "--contrast") == 0) {
			P4L_Op op;
			int v;

			if (i + 1 >= argc || !p4l_parse_int(argv[i + 1], &v))
				goto invalid;

			i++;
			memset(&op, 0, sizeof(op));
			op.kind = P4L_OP_CONTRAST;
			op.a = v;

			err = p4l_push_op(&cli, op);
			if (err != P4L_OK)
				goto fail;
		}

		else if (strcmp(a, "--grayscale") == 0) {
			P4L_Op op;

			memset(&op, 0, sizeof(op));
			op.kind = P4L_OP_GRAYSCALE;

			err = p4l_push_op(&cli, op);
			if (err != P4L_OK)
				goto fail;
		}

		else if (strcmp(a, "--sepia") == 0) {
			P4L_Op op;

			memset(&op, 0, sizeof(op));
			op.kind = P4L_OP_SEPIA;

			err = p4l_push_op(&cli, op);
			if (err != P4L_OK)
				goto fail;
		}

		else if (strcmp(a, "--ascii") == 0)
			cli.ascii = 1;
		else if (strcmp(a, "--color") == 0)
			cli.ascii_color = 1;
		else if (strcmp(a, "--view") == 0)
			cli.ascii_view = 1;
		else
			goto invalid;
	}

	if (cli.input_count == 0)
		goto invalid;

	*out = cli;
	return P4L_OK;

invalid:
	err = P4L_ERR_INVALID_ARGS;
fail:
	p4l_cli_free(&cli);
	return err;
}

/**
 * @brief Print CLI usage help.
 */
void p4l_cli_print_help(const char *prog)
{
	const char *p;

	p = prog ? prog : "pix4life";

	printf("Usage:\n");
	printf("  %s <input> [more inputs...] [options]\n\n", p);

	printf("Core options:\n");
	printf("  -o, --output PATH       Output file or directory\n");
	printf("  --prefix STR            Output filename prefix (batch)\n");
	printf("  --suffix STR            Output filename suffix (batch, default: _edited)\n\n");

	printf("Operations (applied in order):\n");
	printf("  --resize WxH | P%%      Resize to WxH or percentage\n");
	printf("  --rotate 90|180|270     Rotate clockwise\n");
	printf("  --crop X,Y,W,H          Crop region\n");
	printf("  --blur R                Gaussian blur radius\n");
	printf("  --sharpen               Sharpen filter\n");
	printf("  --edge                  Sobel edge detection\n");
	printf("  --brightness N          Brightness delta [-255..255]\n");
	printf("  --contrast N            Contrast percent [-100..100]\n");
	printf("  --grayscale             Convert to grayscale\n");
	printf("  --sepia                 Convert to sepia\n\n");

	printf("ASCII:\n");
	printf("  --ascii                 Output ASCII art (.txt)\n");
	printf("  --color                 Colorful ASCII (ANSI)\n");
	printf("  --view                  Print ASCII output to terminal\n\n");

	printf("Notes:\n");
	printf("  - Provide multiple inputs before options (e.g. *.png --resize 50%%).\n");
}