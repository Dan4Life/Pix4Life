/**
 * @file p4l_image_io.c
 * @brief Image loading and saving using stb libraries.
 *
 * This module is responsible solely for converting between
 * on-disk image formats and the internal P4L_Image structure.
 *
 * Design decisions:
 * -----------------
 * - stb_image / stb_image_write are used for portability and simplicity.
 * - Images are always loaded as RGBA (4 channels).
 * - Alpha is preserved internally even if the output format drops it.
 * - This file is the ONLY translation unit that defines stb implementations.
 */

#include "p4l_image_io.h"

#include <string.h>
#include <stdlib.h>

/*
 * stb is header-only, but requires exactly one translation unit
 * to define the implementation symbols.
 */
#define STB_IMAGE_IMPLEMENTATION
#include "third_party/stb/stb_image.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "third_party/stb/stb_image_write.h"

/**
 * @brief Check whether a path ends with a given extension.
 *
 * This is a simple, case-sensitive suffix match.
 * The CLI enforces conventional lowercase extensions.
 */
static int p4l_has_ext(const char *path, const char *ext)
{
	size_t lp, le;

	if (!path || !ext)
		return 0;

	lp = strlen(path);
	le = strlen(ext);

	if (lp < le)
		return 0;

	return strcmp(path + (lp - le), ext) == 0;
}

/**
 * @brief Load an image file into a P4L_Image structure.
 *
 * Behavior:
 * ---------
 * - Forces the image into RGBA format (4 channels).
 * - Copies pixel data into Pix4Life-owned memory.
 * - Frees stb's internal buffer immediately.
 *
 * Ownership:
 * ----------
 * - On success, `out` owns the pixel buffer.
 * - On failure, `out` remains uninitialized.
 */
P4L_Error p4l_image_load(P4L_Image *out, const char *path)
{
	int w, h, n;
	unsigned char *raw;
	P4L_Error err;
	size_t size;

	if (!out || !path)
		return P4L_ERR_INVALID_ARGS;

	/*
	 * Force stb to return RGBA regardless of source format.
	 * This simplifies all downstream processing.
	 */
	raw = stbi_load(path, &w, &h, &n, 4);
	if (!raw)
		return P4L_ERR_IO;

	/*
	 * Allocate Pix4Life-managed image storage.
	 * This ensures consistent ownership semantics.
	 */
	err = p4l_image_create(out, w, h);
	if (err != P4L_OK) {
		stbi_image_free(raw);
		return err;
	}

	/*
	 * Copy pixel data from stb buffer into our own buffer.
	 * stb memory is freed immediately after.
	 */
	size = (size_t)w * (size_t)h * 4u;
	memcpy(out->data, raw, size);

	stbi_image_free(raw);
	return P4L_OK;
}

/**
 * @brief Save a P4L_Image to disk.
 *
 * Output format is selected based on file extension.
 *
 * Notes:
 * ------
 * - PNG preserves alpha.
 * - JPEG does not support alpha; stb silently drops it.
 * - Unsupported extensions result in an explicit error.
 */
P4L_Error p4l_image_save(const P4L_Image *img, const char *path)
{
	int ok;

	if (!img || !img->data || img->channels != 4 || !path)
		return P4L_ERR_INVALID_ARGS;

	/*
	 * Select writer based on extension.
	 * This avoids implicit format guessing.
	 */
	if (p4l_has_ext(path, ".png")) {
		ok = stbi_write_png(path,
				    img->width,
				    img->height,
				    4,
				    img->data,
				    img->width * 4);
	}

	else if (p4l_has_ext(path, ".jpg") || p4l_has_ext(path, ".jpeg")) {
		ok = stbi_write_jpg(path,
				    img->width,
				    img->height,
				    4,
				    img->data,
				    95);
	}

	else if (p4l_has_ext(path, ".bmp")) {
		ok = stbi_write_bmp(path,
				    img->width,
				    img->height,
				    4,
				    img->data);
	}

	else if (p4l_has_ext(path, ".tga")) {
		ok = stbi_write_tga(path,
				    img->width,
				    img->height,
				    4,
				    img->data);
	}

	else {
		return P4L_ERR_UNSUPPORTED;
	}

	return ok ? P4L_OK : P4L_ERR_IO;
}