/**
 * @file p4l_ops_filter.c
 * @brief Filters and color adjustments.
 *
 * This module implements image processing operations that modify
 * pixel values but preserve image dimensions:
 *
 * - Per-pixel color adjustments (brightness, contrast)
 * - Color space transforms (grayscale, sepia)
 * - Convolution-based filters (Gaussian blur, sharpen)
 * - Sobel edge detection
 *
 * Design notes:
 * -------------
 * - All operations assume RGBA images (4 channels).
 * - Alpha is preserved unchanged unless explicitly stated.
 * - Border handling uses clamped sampling (edge pixels are repeated).
 * - Expensive operations allocate a temporary output image and swap.
 */

#include "p4l_ops_filter.h"

#include <math.h>
#include <string.h>
#include <stdlib.h>

/**
 * @brief Apply a square convolution kernel to an image.
 *
 * This is a shared helper used by Gaussian blur and sharpen.
 *
 * Border handling:
 * ----------------
 * Coordinates outside the image are clamped to the nearest valid
 * pixel. This avoids edge artifacts and keeps output size unchanged.
 *
 * Alpha handling:
 * ---------------
 * Alpha is copied verbatim from the input image.
 */
static P4L_Error p4l_apply_kernel(const P4L_Image *in, P4L_Image *out,
				 const float *k, int ks)
{
	int x, y, i, j;
	int half;

	if (!in || !out || !k || ks <= 0 || (ks % 2) == 0)
		return P4L_ERR_INVALID_ARGS;
	if (in->channels != 4 || out->channels != 4)
		return P4L_ERR_INVALID_ARGS;
	if (in->width != out->width || in->height != out->height)
		return P4L_ERR_INVALID_ARGS;

	half = ks / 2;

	for (y = 0; y < in->height; y++) {
		for (x = 0; x < in->width; x++) {
			float acc[3] = {0.f, 0.f, 0.f};

			/* Convolve kernel centered at (x, y). */
			for (j = -half; j <= half; j++) {
				int yy = y + j;
				if (yy < 0)
					yy = 0;
				if (yy >= in->height)
					yy = in->height - 1;

				for (i = -half; i <= half; i++) {
					int xx = x + i;
					float w;
					const unsigned char *p;

					if (xx < 0)
						xx = 0;
					if (xx >= in->width)
						xx = in->width - 1;

					w = k[(j + half) * ks + (i + half)];
					p = p4l_pixel_const(in, xx, yy);

					acc[0] += w * (float)p[0];
					acc[1] += w * (float)p[1];
					acc[2] += w * (float)p[2];
				}
			}

			p4l_pixel(out, x, y)[0] =
				p4l_u8_clamp_int((int)(acc[0] + 0.5f));
			p4l_pixel(out, x, y)[1] =
				p4l_u8_clamp_int((int)(acc[1] + 0.5f));
			p4l_pixel(out, x, y)[2] =
				p4l_u8_clamp_int((int)(acc[2] + 0.5f));

			/* Preserve original alpha channel. */
			p4l_pixel(out, x, y)[3] =
				p4l_pixel_const(in, x, y)[3];
		}
	}

	return P4L_OK;
}

/**
 * @brief Convert image to grayscale using perceived luminance.
 *
 * Formula:
 *   Y = 0.299R + 0.587G + 0.114B
 */
P4L_Error p4l_grayscale(P4L_Image *img)
{
	int x, y;

	if (!img || !img->data || img->channels != 4)
		return P4L_ERR_INVALID_ARGS;

	for (y = 0; y < img->height; y++) {
		for (x = 0; x < img->width; x++) {
			unsigned char *p = p4l_pixel(img, x, y);
			int gray = (int)(0.299f * p[0] +
					 0.587f * p[1] +
					 0.114f * p[2] + 0.5f);
			p[0] = p[1] = p[2] = p4l_u8_clamp_int(gray);
		}
	}

	return P4L_OK;
}

/**
 * @brief Apply a sepia tone effect.
 *
 * Uses a standard linear transform commonly found in image editors.
 */
P4L_Error p4l_sepia(P4L_Image *img)
{
	int x, y;

	if (!img || !img->data || img->channels != 4)
		return P4L_ERR_INVALID_ARGS;

	for (y = 0; y < img->height; y++) {
		for (x = 0; x < img->width; x++) {
			unsigned char *p = p4l_pixel(img, x, y);
			int r = p[0], g = p[1], b = p[2];

			int tr = (int)(0.393f * r + 0.769f * g + 0.189f * b + 0.5f);
			int tg = (int)(0.349f * r + 0.686f * g + 0.168f * b + 0.5f);
			int tb = (int)(0.272f * r + 0.534f * g + 0.131f * b + 0.5f);

			p[0] = p4l_u8_clamp_int(tr);
			p[1] = p4l_u8_clamp_int(tg);
			p[2] = p4l_u8_clamp_int(tb);
		}
	}

	return P4L_OK;
}

/**
 * @brief Adjust brightness by adding a signed delta.
 */
P4L_Error p4l_brightness(P4L_Image *img, int delta)
{
	int x, y, c;

	if (!img || !img->data || img->channels != 4)
		return P4L_ERR_INVALID_ARGS;

	if (delta < -255)
		delta = -255;
	if (delta > 255)
		delta = 255;

	for (y = 0; y < img->height; y++) {
		for (x = 0; x < img->width; x++) {
			unsigned char *p = p4l_pixel(img, x, y);
			for (c = 0; c < 3; c++)
				p[c] = p4l_u8_clamp_int((int)p[c] + delta);
		}
	}

	return P4L_OK;
}

/**
 * @brief Adjust contrast by a percentage in [-100, 100].
 *
 * Uses a standard contrast scaling formula centered around 128.
 */
P4L_Error p4l_contrast(P4L_Image *img, int percent)
{
	int x, y, c;
	float factor;

	if (!img || !img->data || img->channels != 4)
		return P4L_ERR_INVALID_ARGS;

	if (percent < -100)
		percent = -100;
	if (percent > 100)
		percent = 100;

	factor = (259.0f * ((float)percent * 2.55f + 255.0f)) /
		 (255.0f * (259.0f - (float)percent * 2.55f));

	for (y = 0; y < img->height; y++) {
		for (x = 0; x < img->width; x++) {
			unsigned char *p = p4l_pixel(img, x, y);
			for (c = 0; c < 3; c++) {
				int v = (int)(factor *
					      ((float)p[c] - 128.0f) +
					      128.0f + 0.5f);
				p[c] = p4l_u8_clamp_int(v);
			}
		}
	}

	return P4L_OK;
}

/**
 * @brief Apply Gaussian blur with a configurable radius.
 *
 * The kernel size is (2*radius + 1) and normalized to sum to 1.
 */
P4L_Error p4l_gaussian_blur(P4L_Image *img, int radius)
{
	int size, i, j;
	float sigma, sum;
	float *k;
	P4L_Image out;
	P4L_Error err;

	if (!img || !img->data || img->channels != 4)
		return P4L_ERR_INVALID_ARGS;

	if (radius <= 0)
		return P4L_OK;

	size = radius * 2 + 1;
	k = (float *)malloc((size_t)size * (size_t)size * sizeof(*k));
	if (!k)
		return P4L_ERR_OOM;

	sigma = radius / 2.0f;
	if (sigma < 0.5f)
		sigma = 0.5f;

	sum = 0.0f;
	for (j = -radius; j <= radius; j++) {
		for (i = -radius; i <= radius; i++) {
			float v = expf(-(i * i + j * j) /
				       (2.0f * sigma * sigma));
			k[(j + radius) * size + (i + radius)] = v;
			sum += v;
		}
	}

	for (i = 0; i < size * size; i++)
		k[i] /= sum;

	err = p4l_image_create(&out, img->width, img->height);
	if (err != P4L_OK) {
		free(k);
		return err;
	}

	err = p4l_apply_kernel(img, &out, k, size);
	free(k);

	if (err != P4L_OK) {
		p4l_image_free(&out);
		return err;
	}

	p4l_image_free(img);
	*img = out;
	return P4L_OK;
}

/**
 * @brief Apply a sharpening filter.
 */
P4L_Error p4l_sharpen(P4L_Image *img)
{
	static const float k[9] = {
		0, -1,  0,
	       -1,  5, -1,
		0, -1,  0
	};

	P4L_Image out;
	P4L_Error err;

	if (!img || !img->data || img->channels != 4)
		return P4L_ERR_INVALID_ARGS;

	err = p4l_image_create(&out, img->width, img->height);
	if (err != P4L_OK)
		return err;

	err = p4l_apply_kernel(img, &out, k, 3);
	if (err != P4L_OK) {
		p4l_image_free(&out);
		return err;
	}

	p4l_image_free(img);
	*img = out;
	return P4L_OK;
}

/**
 * @brief Perform Sobel edge detection.
 *
 * Produces a grayscale edge magnitude image.
 */
P4L_Error p4l_sobel_edge(P4L_Image *img)
{
	static const int gx[9] = {
		-1, 0, 1,
		-2, 0, 2,
		-1, 0, 1
	};

	static const int gy[9] = {
		 1,  2,  1,
		 0,  0,  0,
		-1, -2, -1
	};

	P4L_Image out;
	P4L_Error err;
	int x, y, i, j;

	if (!img || !img->data || img->channels != 4)
		return P4L_ERR_INVALID_ARGS;

	err = p4l_image_create(&out, img->width, img->height);
	if (err != P4L_OK)
		return err;

	for (y = 0; y < img->height; y++) {
		for (x = 0; x < img->width; x++) {
			int sx = 0, sy = 0;

			for (j = -1; j <= 1; j++) {
				int yy = y + j;
				if (yy < 0)
					yy = 0;
				if (yy >= img->height)
					yy = img->height - 1;

				for (i = -1; i <= 1; i++) {
					int xx = x + i;
					int idx = (j + 1) * 3 + (i + 1);
					const unsigned char *p;
					int gray;

					if (xx < 0)
						xx = 0;
					if (xx >= img->width)
						xx = img->width - 1;

					p = p4l_pixel_const(img, xx, yy);
					gray = (int)(0.299f * p[0] +
						     0.587f * p[1] +
						     0.114f * p[2] + 0.5f);

					sx += gx[idx] * gray;
					sy += gy[idx] * gray;
				}
			}

			{
				float mag = sqrtf((float)(sx * sx + sy * sy));
				int v = (int)(mag + 0.5f);
				unsigned char u = p4l_u8_clamp_int(v);
				unsigned char *d = p4l_pixel(&out, x, y);

				d[0] = d[1] = d[2] = u;
				d[3] = p4l_pixel_const(img, x, y)[3];
			}
		}
	}

	p4l_image_free(img);
	*img = out;
	return P4L_OK;
}