/**
 * @file p4l_ops_geometry.c
 * @brief Geometric image operations.
 *
 * This module implements operations that change the spatial layout
 * of an image:
 *
 * - Resize using bilinear interpolation
 * - Crop using row-wise memory copies
 * - Rotate by fixed right angles (90, 180, 270 degrees)
 *
 * Design notes:
 * -------------
 * - All operations assume RGBA images (4 channels).
 * - Operations allocate a new image and swap ownership.
 * - Border sampling uses clamping to avoid artifacts.
 */

#include "p4l_ops_geometry.h"

#include <string.h>
#include <stdlib.h>

/**
 * @brief Linear interpolation helper.
 *
 * Computes:
 *   a + (b - a) * t
 */
static float p4l_lerp(float a, float b, float t)
{
	return a + (b - a) * t;
}

/**
 * @brief Sample a single channel with clamped coordinates.
 *
 * Coordinates outside the image are clamped to the nearest
 * valid pixel. This behaves like "extend" edge mode and
 * avoids special cases in resize loops.
 */
static unsigned char p4l_sample_channel(const P4L_Image *img,
					int x, int y, int c)
{
	if (x < 0)
		x = 0;
	if (y < 0)
		y = 0;
	if (x >= img->width)
		x = img->width - 1;
	if (y >= img->height)
		y = img->height - 1;

	return p4l_pixel_const(img, x, y)[c];
}

/**
 * @brief Resize image using bilinear interpolation.
 *
 * Mapping strategy:
 * -----------------
 * Each destination pixel center is mapped back into source
 * coordinate space, then interpolated from the four nearest
 * source pixels.
 */
P4L_Error p4l_resize(P4L_Image *img, int new_w, int new_h)
{
	P4L_Image out;
	int x, y, c;
	float sx, sy;

	if (!img || !img->data || new_w <= 0 || new_h <= 0)
		return P4L_ERR_INVALID_ARGS;

	if (new_w == img->width && new_h == img->height)
		return P4L_OK;

	if (p4l_image_create(&out, new_w, new_h) != P4L_OK)
		return P4L_ERR_OOM;

	/*
	 * Scale factors from destination to source space.
	 */
	sx = (float)img->width / (float)new_w;
	sy = (float)img->height / (float)new_h;

	for (y = 0; y < new_h; y++) {
		for (x = 0; x < new_w; x++) {
			/*
			 * Map destination pixel center into source space.
			 */
			float gx = ((float)x + 0.5f) * sx - 0.5f;
			float gy = ((float)y + 0.5f) * sy - 0.5f;

			int x0 = (int)gx;
			int y0 = (int)gy;
			int x1 = x0 + 1;
			int y1 = y0 + 1;

			float tx = gx - (float)x0;
			float ty = gy - (float)y0;

			for (c = 0; c < 4; c++) {
				float a = (float)p4l_sample_channel(img, x0, y0, c);
				float b = (float)p4l_sample_channel(img, x1, y0, c);
				float d = (float)p4l_sample_channel(img, x0, y1, c);
				float e = (float)p4l_sample_channel(img, x1, y1, c);

				float v0 = p4l_lerp(a, b, tx);
				float v1 = p4l_lerp(d, e, tx);
				float v  = p4l_lerp(v0, v1, ty);

				p4l_pixel(&out, x, y)[c] =
					p4l_u8_clamp_int((int)(v + 0.5f));
			}
		}
	}

	p4l_image_free(img);
	*img = out;
	return P4L_OK;
}

/**
 * @brief Crop a rectangular region from the image.
 *
 * The crop region must be fully contained within the source image.
 * Rows are copied wholesale for speed.
 */
P4L_Error p4l_crop(P4L_Image *img, int x, int y, int w, int h)
{
	P4L_Image out;
	int row;
	size_t row_bytes;

	if (!img || !img->data || w <= 0 || h <= 0)
		return P4L_ERR_INVALID_ARGS;

	if (x < 0 || y < 0 ||
	    x + w > img->width || y + h > img->height)
		return P4L_ERR_INVALID_ARGS;

	if (p4l_image_create(&out, w, h) != P4L_OK)
		return P4L_ERR_OOM;

	row_bytes = (size_t)w * 4u;

	for (row = 0; row < h; row++) {
		const unsigned char *src = p4l_pixel_const(img, x, y + row);
		unsigned char *dst = p4l_pixel(&out, 0, row);
		memcpy(dst, src, row_bytes);
	}

	p4l_image_free(img);
	*img = out;
	return P4L_OK;
}

/**
 * @brief Rotate image clockwise by 90, 180, or 270 degrees.
 *
 * Rotation is implemented as coordinate remapping into
 * a newly allocated image buffer.
 */
P4L_Error p4l_rotate(P4L_Image *img, int degrees)
{
	P4L_Image out;
	int x, y;

	if (!img || !img->data)
		return P4L_ERR_INVALID_ARGS;

	if (degrees != 90 && degrees != 180 && degrees != 270)
		return P4L_ERR_INVALID_ARGS;

	if (degrees == 180) {
		if (p4l_image_create(&out, img->width, img->height) != P4L_OK)
			return P4L_ERR_OOM;

		for (y = 0; y < img->height; y++) {
			for (x = 0; x < img->width; x++) {
				unsigned char *dst =
					p4l_pixel(&out,
						  img->width - 1 - x,
						  img->height - 1 - y);
				const unsigned char *src =
					p4l_pixel_const(img, x, y);
				memcpy(dst, src, 4u);
			}
		}
	}

	else if (degrees == 90) {
		if (p4l_image_create(&out, img->height, img->width) != P4L_OK)
			return P4L_ERR_OOM;

		for (y = 0; y < img->height; y++) {
			for (x = 0; x < img->width; x++) {
				unsigned char *dst =
					p4l_pixel(&out,
						  img->height - 1 - y,
						  x);
				const unsigned char *src =
					p4l_pixel_const(img, x, y);
				memcpy(dst, src, 4u);
			}
		}
	}

	else { /* degrees == 270 */
		if (p4l_image_create(&out, img->height, img->width) != P4L_OK)
			return P4L_ERR_OOM;

		for (y = 0; y < img->height; y++) {
			for (x = 0; x < img->width; x++) {
				unsigned char *dst =
					p4l_pixel(&out,
						  y,
						  img->width - 1 - x);
				const unsigned char *src =
					p4l_pixel_const(img, x, y);
				memcpy(dst, src, 4u);
			}
		}
	}

	p4l_image_free(img);
	*img = out;
	return P4L_OK;
}
