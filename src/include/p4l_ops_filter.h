/**
 * @file p4l_ops_filter.h
 * @brief Filters and color adjustments.
 */
#ifndef P4L_OPS_FILTER_H
#define P4L_OPS_FILTER_H

#include "p4l_error.h"
#include "p4l_image.h"

/**
 * @brief Convert to grayscale in-place.
 * @param img Image to modify.
 */
P4L_Error p4l_grayscale(P4L_Image *img);

/**
 * @brief Convert to sepia tone in-place.
 * @param img Image to modify.
 */
P4L_Error p4l_sepia(P4L_Image *img);

/**
 * @brief Adjust brightness by delta.
 * @param img Image to modify.
 * @param delta Range [-255,255] (values outside are clamped).
 */
P4L_Error p4l_brightness(P4L_Image *img, int delta);

/**
 * @brief Adjust contrast by percent.
 * @param img Image to modify.
 * @param percent Range [-100,100] (values outside are clamped).
 */
P4L_Error p4l_contrast(P4L_Image *img, int percent);

/**
 * @brief Apply Gaussian blur with radius.
 * @param img Image to modify.
 * @param radius Radius in pixels (<=0 means no-op).
 */
P4L_Error p4l_gaussian_blur(P4L_Image *img, int radius);

/**
 * @brief Apply a basic sharpen filter (3x3 kernel).
 * @param img Image to modify.
 */
P4L_Error p4l_sharpen(P4L_Image *img);

/**
 * @brief Apply Sobel edge detection.
 * @note Output is grayscale (R=G=B), alpha preserved.
 * @param img Image to modify.
 */
P4L_Error p4l_sobel_edge(P4L_Image *img);

#endif
