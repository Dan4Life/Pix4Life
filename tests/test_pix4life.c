/**
 * @file test_pix4life.c
 * @brief Pix4Life unit + integration tests (K&R style).
 *
 * Goals:
 * - At least 1 test per feature (as required by the assignment).
 * - Deterministic tests (no randomness).
 * - Cover both library-level correctness and CLI behavior.
 *
 * What we test:
 * -------------
 * Unit tests (direct function calls):
 * - Geometry: resize/crop/rotate (correctness + invalid args)
 * - Filters: brightness/contrast/grayscale/sepia/blur/sharpen/edge invariants
 * - ASCII: output properties (newlines, ANSI escapes, max_cols)
 * - FS naming: default suffix + indexing + prefix/suffix override
 * - CLI parsing: inputs-first rule, op ordering, invalid cases
 * - Image I/O: save/load roundtrip, unsupported extension, missing file
 *
 * Integration tests (exec ./pix4life):
 * - --ascii --view prints to stdout
 * - --ascii --view -o file writes file AND prints
 * - resize percentage mode works
 * - batch directory processing (dir input) works and skips non-images
 * - default suffix and index increment works in real runs
 * - operation order matters via different output files
 *
 * Run:
 *   make test
 *   make memcheck
 */

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <errno.h>

#include "p4l_error.h"
#include "p4l_ascii.h"
#include "p4l_fs.h"
#include "p4l_image.h"
#include "p4l_image_io.h"
#include "p4l_ops_filter.h"
#include "p4l_ops_geometry.h"
#include "p4l_cli.h"

static int g_failed;
static int g_checks;

/* ----------------------------- Test harness ----------------------------- */

static void fail_at(const char *test, const char *msg, const char *file, int line)
{
	fprintf(stderr, "FAIL: %s: %s (%s:%d)\n", test, msg, file, line);
	g_failed = 1;
}

#define TEST_BEGIN(name) \
	static void name(void) { \
		const char *T = #name;

#define TEST_END() \
		(void)T; \
	}

#define EXPECT_TRUE(expr) \
	do { \
		g_checks++; \
		if (!(expr)) \
			fail_at(T, #expr, __FILE__, __LINE__); \
	} while (0)

#define EXPECT_FALSE(expr) EXPECT_TRUE(!(expr))

#define EXPECT_EQ_INT(got, want) \
	do { \
		int _g = (int)(got); \
		int _w = (int)(want); \
		g_checks++; \
		if (_g != _w) { \
			char buf[256]; \
			snprintf(buf, sizeof(buf), "%s == %s (got=%d want=%d)", \
			         #got, #want, _g, _w); \
			fail_at(T, buf, __FILE__, __LINE__); \
		} \
	} while (0)

#define EXPECT_OK(rc) EXPECT_EQ_INT((rc), P4L_OK)
#define EXPECT_NOT_OK(rc) EXPECT_TRUE((rc) != P4L_OK)

/* ------------------------------ Helpers --------------------------------- */

static P4L_Image make_test2x2(void)
{
	P4L_Image img;

	(void)p4l_image_create(&img, 2, 2);

	memcpy(p4l_pixel(&img, 0, 0), (unsigned char[]){255, 0, 0, 255}, 4);
	memcpy(p4l_pixel(&img, 1, 0), (unsigned char[]){0, 255, 0, 255}, 4);
	memcpy(p4l_pixel(&img, 0, 1), (unsigned char[]){0, 0, 255, 255}, 4);
	memcpy(p4l_pixel(&img, 1, 1), (unsigned char[]){255, 255, 255, 255}, 4);

	return img;
}

static void expect_pixel_rgba(const char *T, P4L_Image *img, int x, int y,
			      unsigned char r, unsigned char g,
			      unsigned char b, unsigned char a)
{
	unsigned char *p = p4l_pixel(img, x, y);

	g_checks++;
	if (p[0] != r)
		fail_at(T, "pixel.r mismatch", __FILE__, __LINE__);
	g_checks++;
	if (p[1] != g)
		fail_at(T, "pixel.g mismatch", __FILE__, __LINE__);
	g_checks++;
	if (p[2] != b)
		fail_at(T, "pixel.b mismatch", __FILE__, __LINE__);
	g_checks++;
	if (p[3] != a)
		fail_at(T, "pixel.a mismatch", __FILE__, __LINE__);
}

static int image_equal(P4L_Image *a, P4L_Image *b)
{
	size_t n;

	if (a->width != b->width || a->height != b->height || a->channels != b->channels)
		return 0;
	n = (size_t)a->width * (size_t)a->height * 4u;
	return memcmp(a->data, b->data, n) == 0;
}

static void image_clone(P4L_Image *dst, P4L_Image *src)
{
	size_t n;

	(void)p4l_image_create(dst, src->width, src->height);
	n = (size_t)src->width * (size_t)src->height * 4u;
	memcpy(dst->data, src->data, n);
}

static void touch_file(const char *path)
{
	FILE *f = fopen(path, "wb");
	if (f)
		fclose(f);
}

/*
 * Read an entire file into memory.
 * Caller owns returned buffer (free()).
 */
static char *read_all(const char *path, size_t *out_n)
{
	FILE *f;
	long n;
	char *buf;

	if (out_n)
		*out_n = 0;

	f = fopen(path, "rb");
	if (!f)
		return NULL;

	if (fseek(f, 0, SEEK_END) != 0) {
		fclose(f);
		return NULL;
	}
	n = ftell(f);
	if (n < 0) {
		fclose(f);
		return NULL;
	}
	if (fseek(f, 0, SEEK_SET) != 0) {
		fclose(f);
		return NULL;
	}

	buf = (char *)malloc((size_t)n + 1u);
	if (!buf) {
		fclose(f);
		return NULL;
	}

	if ((size_t)fread(buf, 1, (size_t)n, f) != (size_t)n) {
		fclose(f);
		free(buf);
		return NULL;
	}
	fclose(f);

	buf[n] = '\0';
	if (out_n)
		*out_n = (size_t)n;
	return buf;
}

/*
 * Remove file if exists (ignore errors).
 */
static void rm_quiet(const char *path)
{
	if (path)
		(void)remove(path);
}

/*
 * Build a path "dir/name" into heap memory.
 */
static char *join2(const char *a, const char *b)
{
	char *p = NULL;
	if (p4l_path_join(&p, a, b) != P4L_OK)
		return NULL;
	return p;
}

/*
 * Execute command in shell. Return 1 if exit status is 0, else 0.
 * This is used for integration tests of the real CLI.
 */
static int cmd_ok(const char *cmd)
{
	int rc = system(cmd);
	return rc == 0;
}

/* ------------------------------- Unit tests ------------------------------ */

TEST_BEGIN(test_geometry_rotate_mapping_2x2)
	P4L_Image img = make_test2x2();

	EXPECT_OK(p4l_rotate(&img, 90));
	EXPECT_EQ_INT(img.width, 2);
	EXPECT_EQ_INT(img.height, 2);

	expect_pixel_rgba(T, &img, 0, 0, 0, 0, 255, 255);
	expect_pixel_rgba(T, &img, 1, 0, 255, 0, 0, 255);
	expect_pixel_rgba(T, &img, 0, 1, 255, 255, 255, 255);
	expect_pixel_rgba(T, &img, 1, 1, 0, 255, 0, 255);

	p4l_image_free(&img);
TEST_END()

TEST_BEGIN(test_geometry_rotate_roundtrip)
	P4L_Image a = make_test2x2();
	P4L_Image b;

	image_clone(&b, &a);

	EXPECT_OK(p4l_rotate(&b, 90));
	EXPECT_OK(p4l_rotate(&b, 90));
	EXPECT_OK(p4l_rotate(&b, 90));
	EXPECT_OK(p4l_rotate(&b, 90));

	EXPECT_TRUE(image_equal(&a, &b));

	p4l_image_free(&a);
	p4l_image_free(&b);
TEST_END()

TEST_BEGIN(test_geometry_invalid_args)
	P4L_Image img = make_test2x2();

	EXPECT_NOT_OK(p4l_rotate(&img, 45));
	EXPECT_NOT_OK(p4l_rotate(&img, -90));

	EXPECT_NOT_OK(p4l_crop(&img, 0, 0, 0, 1));
	EXPECT_NOT_OK(p4l_crop(&img, 0, 0, 1, 0));
	EXPECT_NOT_OK(p4l_crop(&img, -1, 0, 1, 1));
	EXPECT_NOT_OK(p4l_crop(&img, 0, -1, 1, 1));
	EXPECT_NOT_OK(p4l_crop(&img, 999, 999, 1, 1));

	EXPECT_NOT_OK(p4l_resize(&img, 0, 1));
	EXPECT_NOT_OK(p4l_resize(&img, 1, 0));
	EXPECT_NOT_OK(p4l_resize(&img, -1, 1));
	EXPECT_NOT_OK(p4l_resize(&img, 1, -1));

	p4l_image_free(&img);
TEST_END()

TEST_BEGIN(test_geometry_crop_resize_sanity)
	P4L_Image img = make_test2x2();

	EXPECT_OK(p4l_crop(&img, 0, 0, 1, 1));
	EXPECT_EQ_INT(img.width, 1);
	EXPECT_EQ_INT(img.height, 1);
	expect_pixel_rgba(T, &img, 0, 0, 255, 0, 0, 255);

	EXPECT_OK(p4l_resize(&img, 4, 4));
	EXPECT_EQ_INT(img.width, 4);
	EXPECT_EQ_INT(img.height, 4);
	EXPECT_EQ_INT(p4l_pixel(&img, 0, 0)[3], 255);
	EXPECT_EQ_INT(p4l_pixel(&img, 3, 3)[3], 255);

	p4l_image_free(&img);
TEST_END()

TEST_BEGIN(test_filters_brightness_contrast_clamp_alpha)
	P4L_Image img = make_test2x2();

	EXPECT_OK(p4l_brightness(&img, 999));
	EXPECT_EQ_INT(p4l_pixel(&img, 0, 0)[0], 255);
	EXPECT_EQ_INT(p4l_pixel(&img, 0, 0)[3], 255);

	EXPECT_OK(p4l_brightness(&img, -999));
	EXPECT_EQ_INT(p4l_pixel(&img, 0, 0)[0], 0);
	EXPECT_EQ_INT(p4l_pixel(&img, 0, 0)[3], 255);

	EXPECT_OK(p4l_contrast(&img, 999));
	EXPECT_EQ_INT(p4l_pixel(&img, 0, 0)[3], 255);
	EXPECT_OK(p4l_contrast(&img, -999));
	EXPECT_EQ_INT(p4l_pixel(&img, 0, 0)[3], 255);

	p4l_image_free(&img);
TEST_END()

TEST_BEGIN(test_filters_grayscale_idempotent)
	P4L_Image img = make_test2x2();
	P4L_Image snap;

	EXPECT_OK(p4l_grayscale(&img));
	EXPECT_EQ_INT(p4l_pixel(&img, 0, 0)[0], p4l_pixel(&img, 0, 0)[1]);
	EXPECT_EQ_INT(p4l_pixel(&img, 0, 0)[1], p4l_pixel(&img, 0, 0)[2]);
	EXPECT_EQ_INT(p4l_pixel(&img, 0, 0)[3], 255);

	image_clone(&snap, &img);

	EXPECT_OK(p4l_grayscale(&img));
	EXPECT_TRUE(image_equal(&img, &snap));

	p4l_image_free(&snap);
	p4l_image_free(&img);
TEST_END()

TEST_BEGIN(test_filters_sepia_sanity_alpha)
	P4L_Image img = make_test2x2();

	EXPECT_OK(p4l_sepia(&img));
	EXPECT_EQ_INT(p4l_pixel(&img, 1, 1)[3], 255);
	EXPECT_TRUE(p4l_pixel(&img, 1, 1)[0] >= p4l_pixel(&img, 1, 1)[2]);

	p4l_image_free(&img);
TEST_END()

TEST_BEGIN(test_filters_kernel_ops_invariants)
	P4L_Image img = make_test2x2();

	EXPECT_OK(p4l_gaussian_blur(&img, 0));
	EXPECT_OK(p4l_gaussian_blur(&img, 1));
	EXPECT_OK(p4l_sharpen(&img));
	EXPECT_OK(p4l_sobel_edge(&img));

	EXPECT_EQ_INT(img.width, 2);
	EXPECT_EQ_INT(img.height, 2);
	EXPECT_EQ_INT(p4l_pixel(&img, 0, 0)[3], 255);
	EXPECT_EQ_INT(p4l_pixel(&img, 1, 1)[3], 255);

	p4l_image_free(&img);
TEST_END()

TEST_BEGIN(test_ascii_outputs_properties)
	P4L_Image img = make_test2x2();
	P4L_AsciiOptions opt;
	char *text;
	const char *s;
	int col;

	memset(&opt, 0, sizeof(opt));
	opt.max_cols = 10;

	text = NULL;
	opt.color = 0;
	EXPECT_OK(p4l_image_to_ascii(&text, &img, &opt));
	EXPECT_TRUE(text != NULL);
	EXPECT_TRUE(strchr(text, '\n') != NULL);

	s = text;
	col = 0;
	while (*s) {
		if (*s == '\n') {
			EXPECT_TRUE(col <= opt.max_cols);
			col = 0;
		} else {
			col++;
		}
		s++;
	}
	free(text);

	text = NULL;
	opt.color = 1;
	EXPECT_OK(p4l_image_to_ascii(&text, &img, &opt));
	EXPECT_TRUE(text != NULL);
	EXPECT_TRUE(strstr(text, "\x1b[") != NULL);
	free(text);

	p4l_image_free(&img);
TEST_END()

TEST_BEGIN(test_chaining_order_matters_unit)
	P4L_Image a = make_test2x2();
	P4L_Image b;

	image_clone(&b, &a);

	EXPECT_OK(p4l_brightness(&a, 40));
	EXPECT_OK(p4l_grayscale(&a));

	EXPECT_OK(p4l_grayscale(&b));
	EXPECT_OK(p4l_brightness(&b, 40));

	EXPECT_FALSE(image_equal(&a, &b));

	p4l_image_free(&a);
	p4l_image_free(&b);
TEST_END()

TEST_BEGIN(test_output_naming_unit)
	const char *dir = "tests/tmp_out_unit";
	char *out, *p0, *p1;

	(void)p4l_mkdirs("tests");
	(void)p4l_mkdirs(dir);

	p0 = join2(dir, "img_edited.png");
	p1 = join2(dir, "img_edited_1.png");

	EXPECT_TRUE(p0 != NULL);
	EXPECT_TRUE(p1 != NULL);

	touch_file(p0);
	touch_file(p1);

	out = NULL;
	EXPECT_OK(p4l_make_output_path(&out, "img.png", dir, NULL, NULL, ".png"));
	EXPECT_TRUE(out != NULL);
	EXPECT_TRUE(strstr(out, "_edited_2.png") != NULL);
	free(out);

	out = NULL;
	EXPECT_OK(p4l_make_output_path(&out, "img.png", dir, "pre_", "_suf", ".png"));
	EXPECT_TRUE(out != NULL);
	EXPECT_TRUE(strstr(out, "pre_img_suf.png") != NULL);
	free(out);

	rm_quiet(p0);
	rm_quiet(p1);

	free(p0);
	free(p1);
TEST_END()

/* ------------------------------ CLI unit tests --------------------------- */

TEST_BEGIN(test_cli_parse_valid_and_order)
	/*
	 * Verify:
	 * - Inputs must come before options (the parser enforces this rule).
	 * - Operations are stored in the exact order provided.
	 */
	char *argv[] = {
		(char *)"pix4life",
		(char *)"a.png",
		(char *)"b.png",
		(char *)"--resize", (char *)"50%",
		(char *)"--grayscale",
		(char *)"--brightness", (char *)"10",
		(char *)"--rotate", (char *)"90",
		(char *)"-o", (char *)"outdir",
		NULL
	};
	int argc = 12;
	P4L_Cli cli;
	P4L_Error err;

	memset(&cli, 0, sizeof(cli));
	err = p4l_cli_parse(&cli, argc, argv);
	EXPECT_OK(err);

	EXPECT_EQ_INT((int)cli.input_count, 2);
	EXPECT_TRUE(strcmp(cli.inputs[0], "a.png") == 0);
	EXPECT_TRUE(strcmp(cli.inputs[1], "b.png") == 0);
	EXPECT_TRUE(cli.output != NULL && strcmp(cli.output, "outdir") == 0);

	EXPECT_EQ_INT((int)cli.op_count, 4);
	EXPECT_EQ_INT(cli.ops[0].kind, P4L_OP_RESIZE);
	EXPECT_EQ_INT(cli.ops[0].c, 1);
	EXPECT_EQ_INT(cli.ops[0].a, 50);
	EXPECT_EQ_INT(cli.ops[1].kind, P4L_OP_GRAYSCALE);
	EXPECT_EQ_INT(cli.ops[2].kind, P4L_OP_BRIGHTNESS);
	EXPECT_EQ_INT(cli.ops[2].a, 10);
	EXPECT_EQ_INT(cli.ops[3].kind, P4L_OP_ROTATE);
	EXPECT_EQ_INT(cli.ops[3].a, 90);

	p4l_cli_free(&cli);
TEST_END()

TEST_BEGIN(test_cli_parse_invalid_cases)
	/*
	 * Missing args, unknown flags, and no inputs should fail.
	 */
	{
		char *argv[] = {(char *)"pix4life", NULL};
		P4L_Cli cli;
		memset(&cli, 0, sizeof(cli));
		EXPECT_NOT_OK(p4l_cli_parse(&cli, 1, argv));
		p4l_cli_free(&cli);
	}
	{
		char *argv[] = {(char *)"pix4life", (char *)"a.png", (char *)"--resize", NULL};
		P4L_Cli cli;
		memset(&cli, 0, sizeof(cli));
		EXPECT_NOT_OK(p4l_cli_parse(&cli, 3, argv));
		p4l_cli_free(&cli);
	}
	{
		char *argv[] = {(char *)"pix4life", (char *)"a.png", (char *)"--nope", NULL};
		P4L_Cli cli;
		memset(&cli, 0, sizeof(cli));
		EXPECT_NOT_OK(p4l_cli_parse(&cli, 3, argv));
		p4l_cli_free(&cli);
	}
TEST_END()

/* ------------------------------ Image I/O unit tests --------------------- */

TEST_BEGIN(test_image_io_roundtrip_and_errors)
	/*
	 * Save a known RGBA image to PNG, load it back, and compare dimensions.
	 * (Byte-perfect equality is not guaranteed across formats, but PNG should
	 * preserve RGBA exactly with stb.)
	 */
	const char *dir = "tests/tmp_io";
	char *png_path;
	P4L_Image a, b;
	P4L_Error err;

	(void)p4l_mkdirs("tests");
	(void)p4l_mkdirs(dir);

	png_path = join2(dir, "rt.png");
	EXPECT_TRUE(png_path != NULL);

	a = make_test2x2();
	memset(&b, 0, sizeof(b));

	EXPECT_OK(p4l_image_save(&a, png_path));
	EXPECT_OK(p4l_image_load(&b, png_path));

	EXPECT_EQ_INT(b.width, 2);
	EXPECT_EQ_INT(b.height, 2);
	EXPECT_EQ_INT(b.channels, 4);

	EXPECT_TRUE(image_equal(&a, &b));

	p4l_image_free(&a);
	p4l_image_free(&b);

	/*
	 * Unsupported extension must fail.
	 */
	a = make_test2x2();
	err = p4l_image_save(&a, "tests/tmp_io/out.weird");
	EXPECT_EQ_INT(err, P4L_ERR_UNSUPPORTED);
	p4l_image_free(&a);

	/*
	 * Missing file must fail with IO.
	 */
	memset(&b, 0, sizeof(b));
	err = p4l_image_load(&b, "tests/tmp_io/does_not_exist.png");
	EXPECT_EQ_INT(err, P4L_ERR_IO);

	rm_quiet(png_path);
	free(png_path);
TEST_END()

/* -------------------------- Integration (real CLI) tests ----------------- */

TEST_BEGIN(test_cli_ascii_view_and_output_file)
	/*
	 * This tests the real binary behavior:
	 * - --ascii --view prints to stdout
	 * - With -o file.txt, it also writes the file
	 *
	 * We generate a small PNG input using the library (deterministic),
	 * then run ./pix4life with shell redirection to capture stdout.
	 */
	const char *dir = "tests/tmp_cli_ascii";
	char *in_png, *out_txt, *cap_txt;
	P4L_Image img;
	char cmd[2048];
	char *captured;
	size_t n;

	(void)p4l_mkdirs("tests");
	(void)p4l_mkdirs(dir);

	in_png = join2(dir, "in.png");
	out_txt = join2(dir, "out.txt");
	cap_txt = join2(dir, "cap.txt");

	EXPECT_TRUE(in_png && out_txt && cap_txt);

	img = make_test2x2();
	EXPECT_OK(p4l_image_save(&img, in_png));
	p4l_image_free(&img);

	rm_quiet(out_txt);
	rm_quiet(cap_txt);

	snprintf(cmd, sizeof(cmd),
	         "./pix4life %s --ascii --view -o %s > %s",
	         in_png, out_txt, cap_txt);
	EXPECT_TRUE(cmd_ok(cmd));

	EXPECT_TRUE(p4l_path_exists(out_txt));
	captured = read_all(cap_txt, &n);
	EXPECT_TRUE(captured != NULL);
	EXPECT_TRUE(strchr(captured, '\n') != NULL);
	free(captured);

	rm_quiet(in_png);
	rm_quiet(out_txt);
	rm_quiet(cap_txt);

	free(in_png);
	free(out_txt);
	free(cap_txt);
TEST_END()

TEST_BEGIN(test_cli_resize_percent_and_output_naming_real)
	/*
	 * Real CLI test:
	 * - Resize with percent mode works
	 * - Default suffix _edited is used
	 * - If output exists, next run creates _edited_1, etc.
	 */
	const char *dir = "tests/tmp_cli_naming";
	char *in_png;
	char *out0;
	char *out1;
	char cmd[2048];
	P4L_Image img;

	(void)p4l_mkdirs("tests");
	(void)p4l_mkdirs(dir);

	in_png = join2(dir, "img.png");
	out0 = join2(dir, "img_edited.png");
	out1 = join2(dir, "img_edited_1.png");

	EXPECT_TRUE(in_png && out0 && out1);

	img = make_test2x2();
	EXPECT_OK(p4l_image_save(&img, in_png));
	p4l_image_free(&img);

	rm_quiet(out0);
	rm_quiet(out1);

	snprintf(cmd, sizeof(cmd),
	         "./pix4life %s --resize 50%% -o %s",
	         in_png, dir);
	EXPECT_TRUE(cmd_ok(cmd));
	EXPECT_TRUE(p4l_path_exists(out0));

	snprintf(cmd, sizeof(cmd),
	         "./pix4life %s --resize 50%% -o %s",
	         in_png, dir);
	EXPECT_TRUE(cmd_ok(cmd));
	EXPECT_TRUE(p4l_path_exists(out1));

	rm_quiet(in_png);
	rm_quiet(out0);
	rm_quiet(out1);

	free(in_png);
	free(out0);
	free(out1);
TEST_END()

TEST_BEGIN(test_cli_batch_directory_processing)
	/*
	 * Real CLI test:
	 * - Provide a directory input containing multiple images and a non-image
	 * - Program must process only images (non-recursive)
	 * - Outputs written into output directory
	 */
	const char *in_dir = "tests/tmp_batch/in";
	const char *out_dir = "tests/tmp_batch/out";
	char *img1, *img2, *txt, *out1, *out2;
	char cmd[2048];
	P4L_Image img;

	(void)p4l_mkdirs("tests");
	(void)p4l_mkdirs("tests/tmp_batch");
	(void)p4l_mkdirs(in_dir);
	(void)p4l_mkdirs(out_dir);

	img1 = join2(in_dir, "a.png");
	img2 = join2(in_dir, "b.png");
	txt  = join2(in_dir, "note.txt");
	out1 = join2(out_dir, "a_edited.png");
	out2 = join2(out_dir, "b_edited.png");

	EXPECT_TRUE(img1 && img2 && txt && out1 && out2);

	img = make_test2x2();
	EXPECT_OK(p4l_image_save(&img, img1));
	EXPECT_OK(p4l_image_save(&img, img2));
	p4l_image_free(&img);

	touch_file(txt);

	rm_quiet(out1);
	rm_quiet(out2);

	snprintf(cmd, sizeof(cmd),
	         "./pix4life %s -o %s --grayscale",
	         in_dir, out_dir);
	EXPECT_TRUE(cmd_ok(cmd));

	EXPECT_TRUE(p4l_path_exists(out1));
	EXPECT_TRUE(p4l_path_exists(out2));

	rm_quiet(img1);
	rm_quiet(img2);
	rm_quiet(txt);
	rm_quiet(out1);
	rm_quiet(out2);

	free(img1);
	free(img2);
	free(txt);
	free(out1);
	free(out2);
TEST_END()

TEST_BEGIN(test_cli_chaining_order_matters_real)
	/*
	 * Real CLI test:
	 * Use same input image, produce two outputs with different op orders,
	 * then load both outputs and confirm they differ.
	 */
	const char *dir = "tests/tmp_chain";
	char *in_png, *a_png, *b_png;
	char cmd[2048];
	P4L_Image img, A, B;

	(void)p4l_mkdirs("tests");
	(void)p4l_mkdirs(dir);

	in_png = join2(dir, "in.png");
	a_png  = join2(dir, "a.png");
	b_png  = join2(dir, "b.png");

	EXPECT_TRUE(in_png && a_png && b_png);

	img = make_test2x2();
	EXPECT_OK(p4l_image_save(&img, in_png));
	p4l_image_free(&img);

	rm_quiet(a_png);
	rm_quiet(b_png);

	snprintf(cmd, sizeof(cmd),
	         "./pix4life %s -o %s --brightness 40 --grayscale",
	         in_png, a_png);
	EXPECT_TRUE(cmd_ok(cmd));

	snprintf(cmd, sizeof(cmd),
	         "./pix4life %s -o %s --grayscale --brightness 40",
	         in_png, b_png);
	EXPECT_TRUE(cmd_ok(cmd));

	memset(&A, 0, sizeof(A));
	memset(&B, 0, sizeof(B));
	EXPECT_OK(p4l_image_load(&A, a_png));
	EXPECT_OK(p4l_image_load(&B, b_png));

	EXPECT_FALSE(image_equal(&A, &B));

	p4l_image_free(&A);
	p4l_image_free(&B);

	rm_quiet(in_png);
	rm_quiet(a_png);
	rm_quiet(b_png);

	free(in_png);
	free(a_png);
	free(b_png);
TEST_END()

/* ------------------------------- Runner --------------------------------- */

static void run_test(void (*fn)(void), const char *name)
{
	int before_failed = g_failed;
	int before_checks = g_checks;

	fn();

	if (g_failed != before_failed)
		fprintf(stderr, "=> %s FAILED (%d checks)\n", name, g_checks - before_checks);
	else
		printf("=> %s OK (%d checks)\n", name, g_checks - before_checks);
}

int main(void)
{
	run_test(test_geometry_rotate_mapping_2x2, "test_geometry_rotate_mapping_2x2");
	run_test(test_geometry_rotate_roundtrip, "test_geometry_rotate_roundtrip");
	run_test(test_geometry_invalid_args, "test_geometry_invalid_args");
	run_test(test_geometry_crop_resize_sanity, "test_geometry_crop_resize_sanity");

	run_test(test_filters_brightness_contrast_clamp_alpha, "test_filters_brightness_contrast_clamp_alpha");
	run_test(test_filters_grayscale_idempotent, "test_filters_grayscale_idempotent");
	run_test(test_filters_sepia_sanity_alpha, "test_filters_sepia_sanity_alpha");
	run_test(test_filters_kernel_ops_invariants, "test_filters_kernel_ops_invariants");

	run_test(test_ascii_outputs_properties, "test_ascii_outputs_properties");

	run_test(test_chaining_order_matters_unit, "test_chaining_order_matters_unit");
	run_test(test_output_naming_unit, "test_output_naming_unit");

	run_test(test_cli_parse_valid_and_order, "test_cli_parse_valid_and_order");
	run_test(test_cli_parse_invalid_cases, "test_cli_parse_invalid_cases");

	run_test(test_image_io_roundtrip_and_errors, "test_image_io_roundtrip_and_errors");

	run_test(test_cli_ascii_view_and_output_file, "test_cli_ascii_view_and_output_file");
	run_test(test_cli_resize_percent_and_output_naming_real, "test_cli_resize_percent_and_output_naming_real");
	run_test(test_cli_batch_directory_processing, "test_cli_batch_directory_processing");
	run_test(test_cli_chaining_order_matters_real, "test_cli_chaining_order_matters_real");

	if (g_failed) {
		fprintf(stderr, "Some tests failed. Total checks: %d\n", g_checks);
		return 1;
	}

	printf("All tests passed. Total checks: %d\n", g_checks);
	return 0;
}