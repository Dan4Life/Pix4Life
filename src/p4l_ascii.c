/**
 * @file p4l_ascii.c
 * @brief ASCII art conversion from RGBA images.
 *
 * High-level idea:
 * ---------------
 * Converting an image to ASCII art is done in several well-defined stages:
 *
 * 1) Scale the image down to a width suitable for terminal display.
 * 2) Convert each pixel to perceived luminance (grayscale).
 * 3) Map luminance to a character from a predefined ramp
 *    (light pixels -> light characters, dark pixels -> dense characters).
 * 4) Emit ANSI escape codes so each character cell is colored
 *    to match the original pixel (background coloring for brightness).
 *
 * The output is a dynamically built string which can be:
 *  - printed directly to stdout
 *  - saved to a .txt file
 */

#include "p4l_ascii.h"

#include <stdlib.h>
#include <string.h>

#include "p4l_string.h"
#include "p4l_ops_geometry.h"

/*
 * Character ramp ordered from visually "light" to "dark".
 * Brighter pixels map to sparse characters,
 * darker pixels map to dense characters.
 */
static const char *p4l_ramp =
	" .'`^\",:;Il!i~+_-?][}{1)(|\\\\/*tfjrxnuvczXYUJCLQ0OZmwqpdbkhao*#MW&8%B@$";

/**
 * @brief Detect whether the terminal supports 24-bit truecolor.
 *
 * Many modern terminals advertise this capability via:
 *   COLORTERM=truecolor
 *   COLORTERM=24bit
 */
int p4l_term_supports_truecolor(void)
{
	const char *ct;

	ct = getenv("COLORTERM");
	if (!ct)
		return 0;

	return strstr(ct, "truecolor") || strstr(ct, "24bit");
}

/**
 * @brief Convert RGB color to the closest ANSI 256-color index.
 *
 * ANSI 256-color palette consists of:
 *  - a 6x6x6 RGB color cube (indices 16..231)
 *  - a grayscale ramp (indices 232..255)
 *
 * We compute both candidates and choose whichever is closer
 * to perceived luminance.
 */
static int p4l_rgb_to_ansi256(int r, int g, int b)
{
	int r6, g6, b6;
	int color_index;

	int gray;
	int gray_index;

	int ir, ig, ib;

	r6 = (r * 5 + 127) / 255;
	g6 = (g * 5 + 127) / 255;
	b6 = (b * 5 + 127) / 255;
	color_index = 16 + 36 * r6 + 6 * g6 + b6;

	gray = (int)(0.299f * r + 0.587f * g + 0.114f * b + 0.5f);
	gray_index = 232 + (gray * 23 + 127) / 255;

	ir = r6 * 51;
	ig = g6 * 51;
	ib = b6 * 51;

	if (abs(gray - 128) < abs(((ir + ig + ib) / 3) - 128))
		return gray_index;

	return color_index;
}

/**
 * @brief Convert an RGBA image to ASCII art.
 *
 * Uses background coloring (ANSI 48) instead of foreground coloring
 * to fill the entire terminal cell and significantly improve brightness.
 */
P4L_Error p4l_image_to_ascii(char **out_text, const P4L_Image *img,
			     const P4L_AsciiOptions *opt)
{
	P4L_Image scaled;
	P4L_AsciiOptions o;
	P4L_String s;

	int cols, rows;
	int x, y;
	int ramp_len;
	int use_truecolor;
	P4L_Error err;

	if (!out_text || !img || !img->data || img->channels != 4)
		return P4L_ERR_INVALID_ARGS;

	*out_text = NULL;
	memset(&scaled, 0, sizeof(scaled));

	o.color = opt ? opt->color : 0;
	o.view = opt ? opt->view : 0;
	o.max_cols = opt ? opt->max_cols : 0;

	cols = o.max_cols > 0 ? o.max_cols : 120;
	if (cols > img->width)
		cols = img->width;
	if (cols < 10)
		cols = 10;

	rows = (int)((float)img->height *
		     ((float)cols / (float)img->width) *
		     0.5f + 0.5f);
	if (rows < 1)
		rows = 1;

	err = p4l_image_clone(&scaled, img);
	if (err != P4L_OK)
		return err;

	err = p4l_resize(&scaled, cols, rows);
	if (err != P4L_OK) {
		p4l_image_free(&scaled);
		return err;
	}

	p4l_str_init(&s);
	ramp_len = (int)strlen(p4l_ramp);
	use_truecolor = o.color && p4l_term_supports_truecolor();

	for (y = 0; y < scaled.height; y++) {
		for (x = 0; x < scaled.width; x++) {
			const unsigned char *p;
			int r, g, b;
			int gray;
			int idx;
			char ch;

			p = p4l_pixel_const(&scaled, x, y);
			r = p[0];
			g = p[1];
			b = p[2];

			gray = (int)(0.299f * r + 0.587f * g + 0.114f * b + 0.5f);
			idx = (gray * (ramp_len - 1) + 127) / 255;
			ch = p4l_ramp[idx];

			if (!o.color) {
				err = p4l_str_append(&s, &ch, 1);
			} else if (use_truecolor) {
				err = p4l_str_append_fmt(&s,
					"\x1b[48;2;%d;%d;%dm%c", r, g, b, ch);
			} else {
				int a256 = p4l_rgb_to_ansi256(r, g, b);
				err = p4l_str_append_fmt(&s,
					"\x1b[48;5;%dm%c", a256, ch);
			}

			if (err != P4L_OK) {
				p4l_image_free(&scaled);
				p4l_str_free(&s);
				return err;
			}
		}

		if (o.color)
			err = p4l_str_append_cstr(&s, "\x1b[0m\n");
		else
			err = p4l_str_append_cstr(&s, "\n");

		if (err != P4L_OK) {
			p4l_image_free(&scaled);
			p4l_str_free(&s);
			return err;
		}
	}

	p4l_image_free(&scaled);
	*out_text = s.data;
	return P4L_OK;
}
