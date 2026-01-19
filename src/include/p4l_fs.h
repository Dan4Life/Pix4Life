/**
 * @file p4l_fs.h
 * @brief Minimal filesystem helpers for batch processing.
 */
#ifndef P4L_FS_H
#define P4L_FS_H

#include <stddef.h>

#include "p4l_error.h"

/**
 * @brief Check whether `path` exists and is a directory.
 * @param path Filesystem path.
 * @return Non-zero if directory, 0 otherwise.
 */
int p4l_is_dir(const char *path);

/**
 * @brief Check whether `path` exists (file or directory).
 * @param path Filesystem path.
 * @return Non-zero if exists, 0 otherwise.
 */
int p4l_path_exists(const char *path);

/**
 * @brief Create a directory path (like `mkdir -p`).
 * @param path Directory path.
 * @return `P4L_OK` on success.
 */
P4L_Error p4l_mkdirs(const char *path);

/**
 * List files in a directory (non-recursive).
 * Returns an allocated array of allocated strings; caller frees.
 */
P4L_Error p4l_list_dir(char ***out_paths, size_t *out_count, const char *dir_path);

/**
 * @brief Join two path segments into an allocated string.
 * @param out Output allocated path.
 * @param a First segment.
 * @param b Second segment.
 * @return `P4L_OK` on success.
 */
P4L_Error p4l_path_join(char **out, const char *a, const char *b);

/**
 * @brief Return the basename component of a path.
 * @param path Filesystem path.
 * @return Pointer into `path` (or empty string if NULL).
 */
const char *p4l_basename(const char *path);

/**
 * @brief Return a filename stem (basename without last extension).
 * @param out Output allocated string.
 * @param filename Input path/filename.
 * @return `P4L_OK` on success.
 */
P4L_Error p4l_stem(char **out, const char *filename);

/**
 * @brief Make a unique output path for non-destructive writes.
 *
 * If the generated name already exists, appends `_1`, `_2`, ... until free.
 *
 * @param out_path Output allocated path.
 * @param in_path Original input path (used to derive stem).
 * @param out_base Optional output dir (or file path for single-file mode).
 * @param prefix Optional filename prefix.
 * @param suffix Optional filename suffix (default `_edited`).
 * @param ext Extension including dot (e.g. `.png` / `.txt`).
 * @return `P4L_OK` on success.
 */
P4L_Error p4l_make_output_path(char **out_path, const char *in_path,
			       const char *out_base, const char *prefix,
			       const char *suffix, const char *ext);

#endif
