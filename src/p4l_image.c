/**
 * @file p4l_image.c
 * @brief Image memory management.
 *
 * This file owns the low-level image buffer allocation and a few helpers used
 * everywhere else:
 * - create/free/clone
 * - pointer arithmetic for pixel access
 * - small utilities (clamp)
 */
#include "p4l_image.h"

#include <string.h>
#include <stdlib.h>

/**
 * @brief Allocate an RGBA image of given dimensions.
 *
 * On success:
 * - `out` is fully initialized
 * - `out->data` owns a contiguous pixel buffer
 *
 * On failure:
 * - `out` is left in a zeroed, safe-to-free state
 */
P4L_Error p4l_image_create(P4L_Image *out, int w, int h)
{
	size_t size;

	/* Validate parameters early to keep callers simple and consistent. */
	if (!out || w <= 0 || h <= 0)
		return P4L_ERR_INVALID_ARGS;

	/* Always start from a known state to simplify cleanup on failure. */
	memset(out, 0, sizeof(*out));
	out->width = w;
	out->height = h;
	out->channels = 4;

	/* Buffer size is width * height * 4 (RGBA). */
	size = (size_t)w * (size_t)h * (size_t)out->channels;
	out->data = (unsigned char *)malloc(size);
	if (!out->data) {
		/* On OOM, reset the struct so callers don't free garbage. */
		memset(out, 0, sizeof(*out));
		return P4L_ERR_OOM;
	}
	return P4L_OK;
}

/**
 * @brief Free an image and reset its fields.
 *
 * This function is safe to call multiple times on the same image.
 */
void p4l_image_free(P4L_Image *img)
{
	if (!img)
		return;
	/* `free(NULL)` is allowed, but we also reset fields to avoid UAF bugs. */
	free(img->data);
	img->data = NULL;
	img->width = 0;
	img->height = 0;
	img->channels = 0;
}

/**
 * @brief Create a deep copy of an existing image.
 *
 * The output image owns its own buffer and can be modified
 * independently of the source image.
 */
P4L_Error p4l_image_clone(P4L_Image *out, const P4L_Image *in)
{
	P4L_Error err;
	size_t size;

	/* Only RGBA images are supported by our processing pipeline. */
	if (!out || !in || !in->data || in->channels != 4)
		return P4L_ERR_INVALID_ARGS;

	err = p4l_image_create(out, in->width, in->height);
	if (err != P4L_OK)
		return err;
	/* Copy whole buffer. */
	size = (size_t)in->width * (size_t)in->height * 4u;
	memcpy(out->data, in->data, size);
	return P4L_OK;
}

/**
 * @brief Clamp an integer value to the [0, 255] range.
 *
 * This helper is used heavily in filter code and is kept
 * intentionally small and branchy for performance.
 */
unsigned char p4l_u8_clamp_int(int v)
{
	/* Hot path helper used for filters; keep it branchy but tiny. */
	if (v < 0)
		return 0;
	if (v > 255)
		return 255;
	return (unsigned char)v;
}

/**
 * @brief Return a pointer to a mutable pixel at (x, y).
 *
 * Pixel layout:
 *   - Row-major
 *   - RGBA, 4 bytes per pixel
 *
 * Important:
 * ----------
 * - No bounds checking is performed.
 * - Callers must ensure x and y are valid.
 */
unsigned char *p4l_pixel(P4L_Image *img, int x, int y)
{
	/* Row-major layout: index = (y*width + x) * 4. */
	return img->data + ((size_t)y * (size_t)img->width + (size_t)x) * 4u;
}

/**
 * @brief Const-qualified version of p4l_pixel().
 *
 * Used when read-only access is required.
 */
const unsigned char *p4l_pixel_const(const P4L_Image *img, int x, int y)
{
	/* Const variant for read-only access. */
	return img->data + ((size_t)y * (size_t)img->width + (size_t)x) * 4u;
}
