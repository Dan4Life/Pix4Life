/**
 * @file p4l_image_io.h
 * @brief Image loading/saving.
 */
#ifndef P4L_IMAGE_IO_H
#define P4L_IMAGE_IO_H

#include "p4l_error.h"
#include "p4l_image.h"

/**
 * @brief Load an image from disk into an RGBA buffer.
 * @param out Output image.
 * @param path Input path (PNG/JPG/BMP/TGA supported by stb_image).
 * @return `P4L_OK` on success.
 *
 * Internally forces RGBA (4 channels) for simpler processing.
 * Requires `stb_image.h` under `src/third_party/stb/`.
 */
P4L_Error p4l_image_load(P4L_Image *out, const char *path);

/**
 * @brief Save an image to disk (format inferred from extension).
 * @param img Image to save (must be RGBA).
 * @param path Output path. Supported: `.png`, `.jpg`/`.jpeg`, `.bmp`, `.tga`.
 * @return `P4L_OK` on success.
 */
P4L_Error p4l_image_save(const P4L_Image *img, const char *path);

#endif
