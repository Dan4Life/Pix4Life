/**
 * @file p4l_image.h
 * @brief In-memory image representation and utilities.
 */
#ifndef P4L_IMAGE_H
#define P4L_IMAGE_H

#include <stddef.h>

#include "p4l_error.h"

/**
 * @struct P4L_Image
 * @brief 8-bit per channel RGBA image stored row-major.
 *
 * Invariant: `channels` is always 4 for images handled by Pix4Life.
 * Pixel layout: R, G, B, A (8-bit each).
 */
typedef struct {
	int width;
	int height;
	int channels; /* always 4 for RGBA */
	unsigned char *data;
} P4L_Image;

/**
 * @brief Allocate an RGBA image of size (w,h). Data is uninitialized.
 * @param out Output image.
 * @param w Width in pixels (>0).
 * @param h Height in pixels (>0).
 * @return `P4L_OK` on success.
 */
P4L_Error p4l_image_create(P4L_Image *out, int w, int h);

/**
 * @brief Free image data and reset fields to 0/NULL.
 * @param img Image to free (safe to pass NULL).
 */
void p4l_image_free(P4L_Image *img);

/**
 * @brief Deep copy an image.
 * @param out Output image.
 * @param in Input image.
 * @return `P4L_OK` on success.
 */
P4L_Error p4l_image_clone(P4L_Image *out, const P4L_Image *in);

/**
 * @brief Clamp an integer to an 8-bit channel value.
 * @param v Any integer.
 * @return Value clamped to [0,255].
 */
unsigned char p4l_u8_clamp_int(int v);

/**
 * @brief Get a mutable pointer to the RGBA pixel at (x,y).
 * @note Caller must ensure (x,y) is in-bounds.
 */
unsigned char *p4l_pixel(P4L_Image *img, int x, int y);

/**
 * @brief Get a const pointer to the RGBA pixel at (x,y).
 * @note Caller must ensure (x,y) is in-bounds.
 */
const unsigned char *p4l_pixel_const(const P4L_Image *img, int x, int y);

#endif
