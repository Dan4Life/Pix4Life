/**
 * @file p4l_ops_geometry.h
 * @brief Geometric transformations.
 */
#ifndef P4L_OPS_GEOMETRY_H
#define P4L_OPS_GEOMETRY_H

#include "p4l_error.h"
#include "p4l_image.h"

/**
 * @brief Resize using bilinear interpolation to absolute size.
 * @param img Image to resize (modified in-place).
 * @param new_w New width (>0).
 * @param new_h New height (>0).
 * @return `P4L_OK` on success.
 */
P4L_Error p4l_resize(P4L_Image *img, int new_w, int new_h);

/**
 * @brief Crop to rectangle (x,y,w,h).
 * @param img Image to crop (modified in-place).
 * @param x Left coordinate (>=0).
 * @param y Top coordinate (>=0).
 * @param w Crop width (>0).
 * @param h Crop height (>0).
 * @return `P4L_OK` on success.
 */
P4L_Error p4l_crop(P4L_Image *img, int x, int y, int w, int h);

/**
 * @brief Rotate by 90/180/270 degrees clockwise.
 * @param img Image to rotate (modified in-place).
 * @param degrees Must be 90, 180, or 270.
 * @return `P4L_OK` on success.
 */
P4L_Error p4l_rotate(P4L_Image *img, int degrees);

#endif
