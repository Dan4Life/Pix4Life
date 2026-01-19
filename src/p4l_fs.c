/**
 * @file p4l_fs.c
 * @brief Filesystem helpers for Pix4Life.
 *
 * This module provides small, focused filesystem utilities required
 * for batch image processing:
 *
 * - Detecting whether a path refers to a directory
 * - Checking path existence
 * - Creating directories recursively
 * - Listing directory contents (non-recursive)
 * - Building safe output paths that avoid overwriting files
 *
 * Design philosophy:
 * ------------------
 * - Keep behavior predictable and conservative
 * - Avoid recursion in directory traversal
 * - Fail early on invalid input
 * - Make ownership of allocated memory explicit
 */

#include "p4l_fs.h"

#include <sys/stat.h>
#include <dirent.h>
#include <errno.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>

#include "p4l_alloc.h"

/**
 * @brief Check whether a path refers to a directory.
 *
 * Uses stat() instead of opendir() because:
 * - stat() is cheaper
 * - it works even without read permissions
 *
 * @return 1 if path exists and is a directory, 0 otherwise.
 */
int p4l_is_dir(const char *path)
{
	struct stat st;

	if (!path)
		return 0;

	if (stat(path, &st) != 0)
		return 0;

	return S_ISDIR(st.st_mode);
}

/**
 * @brief Check whether a path exists (file or directory).
 *
 * Used mainly for detecting output name collisions.
 */
int p4l_path_exists(const char *path)
{
	struct stat st;

	if (!path)
		return 0;

	return stat(path, &st) == 0;
}

/**
 * @brief Create a single directory.
 *
 * If the directory already exists, the function succeeds.
 */
static P4L_Error p4l_mkdir_one(const char *path)
{
	if (mkdir(path, 0775) == 0)
		return P4L_OK;

	if (errno == EEXIST)
		return P4L_OK;

	return P4L_ERR_IO;
}

/**
 * @brief Create a directory and all missing parent directories.
 *
 * Example:
 *   p4l_mkdirs("out/images/processed")
 *
 * This function walks the path left-to-right, creating each prefix.
 */
P4L_Error p4l_mkdirs(const char *path)
{
	char *copy;
	size_t i, n;
	P4L_Error err;

	if (!path || !*path)
		return P4L_ERR_INVALID_ARGS;

	/*
	 * We operate on a writable copy so we can temporarily insert
	 * NUL terminators at path separators.
	 */
	copy = p4l_strdup(path);
	if (!copy)
		return P4L_ERR_OOM;

	n = strlen(copy);
	for (i = 1; i < n; i++) {
		if (copy[i] == '/') {
			copy[i] = '\0';
			err = p4l_mkdir_one(copy);
			if (err != P4L_OK) {
				free(copy);
				return err;
			}
			copy[i] = '/';
		}
	}

	err = p4l_mkdir_one(copy);
	free(copy);
	return err;
}

/**
 * @brief List files in a directory (non-recursive).
 *
 * - Skips "." and ".."
 * - Skips subdirectories
 * - Returns heap-allocated array of heap-allocated strings
 *
 * Ownership:
 * ----------
 * - Caller owns *out_paths and each string inside it
 * - Caller must free everything
 */
P4L_Error p4l_list_dir(char ***out_paths, size_t *out_count,
		       const char *dir_path)
{
	DIR *d;
	struct dirent *ent;
	char **items;
	size_t count, cap;
	P4L_Error err;

	if (!out_paths || !out_count || !dir_path)
		return P4L_ERR_INVALID_ARGS;

	*out_paths = NULL;
	*out_count = 0;

	d = opendir(dir_path);
	if (!d)
		return P4L_ERR_IO;

	items = NULL;
	count = 0;
	cap = 0;

	while ((ent = readdir(d)) != NULL) {
		char *full;

		if (strcmp(ent->d_name, ".") == 0 ||
		    strcmp(ent->d_name, "..") == 0)
			continue;

		full = NULL;
		err = p4l_path_join(&full, dir_path, ent->d_name);
		if (err != P4L_OK) {
			closedir(d);
			goto fail;
		}

		/* Batch mode is non-recursive. */
		if (p4l_is_dir(full)) {
			free(full);
			continue;
		}

		if (count == cap) {
			size_t new_cap;
			char **p;

			new_cap = cap ? cap * 2u : 32u;
			p = (char **)realloc(items, new_cap * sizeof(*items));
			if (!p) {
				free(full);
				closedir(d);
				err = P4L_ERR_OOM;
				goto fail;
			}
			items = p;
			cap = new_cap;
		}

		items[count++] = full;
	}

	closedir(d);
	*out_paths = items;
	*out_count = count;
	return P4L_OK;

fail:
	if (items) {
		size_t i;
		for (i = 0; i < count; i++)
			free(items[i]);
	}
	free(items);
	return err;
}

/**
 * @brief Join two path components.
 *
 * Ensures exactly one '/' between components.
 */
P4L_Error p4l_path_join(char **out, const char *a, const char *b)
{
	size_t la, lb;
	char *p;
	int need_sep;

	if (!out || !a || !b)
		return P4L_ERR_INVALID_ARGS;

	*out = NULL;

	la = strlen(a);
	lb = strlen(b);
	need_sep = la && a[la - 1] != '/';

	p = (char *)malloc(la + (need_sep ? 1u : 0u) + lb + 1u);
	if (!p)
		return P4L_ERR_OOM;

	memcpy(p, a, la);
	if (need_sep)
		p[la++] = '/';
	memcpy(p + la, b, lb);
	p[la + lb] = '\0';

	*out = p;
	return P4L_OK;
}

/**
 * @brief Return the last path component.
 *
 * This function does NOT allocate memory.
 */
const char *p4l_basename(const char *path)
{
	const char *s;

	if (!path)
		return "";

	s = strrchr(path, '/');
	return s ? s + 1 : path;
}

/**
 * @brief Extract filename stem (basename without extension).
 *
 * Allocates a new string.
 */
P4L_Error p4l_stem(char **out, const char *filename)
{
	const char *base;
	const char *dot;
	size_t n;
	char *p;

	if (!out || !filename)
		return P4L_ERR_INVALID_ARGS;

	*out = NULL;

	base = p4l_basename(filename);
	dot = strrchr(base, '.');

	if (!dot || dot == base)
		n = strlen(base);
	else
		n = (size_t)(dot - base);

	p = (char *)malloc(n + 1u);
	if (!p)
		return P4L_ERR_OOM;

	memcpy(p, base, n);
	p[n] = '\0';
	*out = p;
	return P4L_OK;
}

/**
 * @brief Guess file extension from path.
 *
 * Used when output extension is not explicitly specified.
 */
static const char *p4l_guess_ext(const char *path, const char *fallback)
{
	const char *dot;

	if (!path)
		return fallback;

	dot = strrchr(path, '.');
	if (!dot || dot == path)
		return fallback;

	return dot;
}

/**
 * @brief Generate a unique output file path.
 *
 * Rules:
 * - Preserve original filename stem
 * - Apply prefix/suffix
 * - Append _1, _2, ... if file already exists
 * - Never overwrite existing files
 */
P4L_Error p4l_make_output_path(char **out_path, const char *in_path,
			       const char *out_base, const char *prefix,
			       const char *suffix, const char *ext)
{
	char *stem;
	char *dir_or_file;
	char *dir;
	const char *base_ext;
	const char *suf;
	const char *pre;
	char *candidate;
	int index;
	P4L_Error err;

	if (!out_path || !in_path)
		return P4L_ERR_INVALID_ARGS;

	*out_path = NULL;
	stem = NULL;
	dir_or_file = NULL;
	dir = NULL;
	candidate = NULL;
	index = 0;

	suf = suffix ? suffix : "_edited";
	pre = prefix ? prefix : "";
	base_ext = ext ? ext : p4l_guess_ext(in_path, ".png");

	err = p4l_stem(&stem, in_path);
	if (err != P4L_OK)
		return err;

	if (out_base && *out_base) {
		dir_or_file = p4l_strdup(out_base);
		if (!dir_or_file)
			goto oom;
	} else {
		const char *slash;

		slash = strrchr(in_path, '/');
		if (slash) {
			size_t n;

			n = (size_t)(slash - in_path);
			dir = (char *)malloc(n + 1u);
			if (!dir)
				goto oom;

			memcpy(dir, in_path, n);
			dir[n] = '\0';
			dir_or_file = dir;
			dir = NULL;
		} else {
			dir_or_file = p4l_strdup(".");
			if (!dir_or_file)
				goto oom;
		}
	}

	for (;;) {
		char name[1024];

		if (index == 0)
			snprintf(name, sizeof(name), "%s%s%s%s",
				 pre, stem, suf, base_ext);
		else
			snprintf(name, sizeof(name), "%s%s%s_%d%s",
				 pre, stem, suf, index, base_ext);

		free(candidate);
		candidate = NULL;

		if (p4l_is_dir(dir_or_file)) {
			err = p4l_path_join(&candidate, dir_or_file, name);
			if (err != P4L_OK)
				break;
		} else {
			candidate = p4l_strdup(dir_or_file);
			if (!candidate)
				goto oom;
		}

		if (!p4l_path_exists(candidate))
			break;

		index++;
	}

	free(stem);
	free(dir_or_file);

	if (err != P4L_OK) {
		free(candidate);
		return err;
	}

	*out_path = candidate;
	return P4L_OK;

oom:
	free(stem);
	free(dir_or_file);
	free(candidate);
	return P4L_ERR_OOM;
}