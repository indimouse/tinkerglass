/*
 * olex_hamtrace — diagnostic only. Logs every file lookup of dji_glasses whose path contains
 * "ham" (any case), and every folder it lists on storage, so we can see whether the stock UI
 * is what checks for the FCC marker file (ham_cfg_support). It changes nothing: each call goes
 * on to the real function with the same arguments and its result is returned as is.
 *
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
#define _GNU_SOURCE
#include <dirent.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#include "tg.h"

TG_MOD("olex_hamtrace");

#define MAX_LINES 300              /* per session: keep the shared log readable */

static const tg_host *H;           /* NULL in children of dji_glasses: they only pass through */
static atomic_int g_lines;

static int has_ham(const char *p) {
    for (; p && *p; p++)
        if ((p[0] | 32) == 'h' && (p[1] | 32) == 'a' && (p[2] | 32) == 'm') return 1;
    return 0;
}

static int is_storage(const char *p) {
    return p && (strstr(p, "sdcard") || strstr(p, "media_rw") || strstr(p, "/storage"));
}

static void note(const char *fn, const char *path, int ret) {
    if (!H || !path) return;
    if (atomic_fetch_add(&g_lines, 1) >= MAX_LINES) return;
    TG_LOG(H, TG_INFO, "%s(%s) = %d", fn, path, ret);
}

#define REAL(type, name, ...) \
    static type (*real)(__VA_ARGS__); \
    if (!real) real = (type (*)(__VA_ARGS__))dlsym(RTLD_NEXT, name)

#define EXPORT __attribute__((visibility("default")))

EXPORT int open(const char *path, int flags, ...) {
    va_list ap; va_start(ap, flags);
    int mode = (flags & O_CREAT) ? va_arg(ap, int) : 0;
    va_end(ap);
    REAL(int, "open", const char *, int, ...);
    int r = real(path, flags, mode);
    if (has_ham(path)) note("open", path, r);
    return r;
}

EXPORT int __open_2(const char *path, int flags) {
    REAL(int, "__open_2", const char *, int);
    int r = real(path, flags);
    if (has_ham(path)) note("open", path, r);
    return r;
}

EXPORT int openat(int dirfd, const char *path, int flags, ...) {
    va_list ap; va_start(ap, flags);
    int mode = (flags & O_CREAT) ? va_arg(ap, int) : 0;
    va_end(ap);
    REAL(int, "openat", int, const char *, int, ...);
    int r = real(dirfd, path, flags, mode);
    if (has_ham(path)) note("openat", path, r);
    return r;
}

EXPORT int __openat_2(int dirfd, const char *path, int flags) {
    REAL(int, "__openat_2", int, const char *, int);
    int r = real(dirfd, path, flags);
    if (has_ham(path)) note("openat", path, r);
    return r;
}

EXPORT FILE *fopen(const char *path, const char *mode) {
    REAL(FILE *, "fopen", const char *, const char *);
    FILE *f = real(path, mode);
    if (has_ham(path)) note("fopen", path, f ? 0 : -1);
    return f;
}

EXPORT int access(const char *path, int mode) {
    REAL(int, "access", const char *, int);
    int r = real(path, mode);
    if (has_ham(path)) note("access", path, r);
    return r;
}

EXPORT int faccessat(int dirfd, const char *path, int mode, int flags) {
    REAL(int, "faccessat", int, const char *, int, int);
    int r = real(dirfd, path, mode, flags);
    if (has_ham(path)) note("faccessat", path, r);
    return r;
}

EXPORT int stat(const char *path, struct stat *st) {
    REAL(int, "stat", const char *, struct stat *);
    int r = real(path, st);
    if (has_ham(path)) note("stat", path, r);
    return r;
}

EXPORT int lstat(const char *path, struct stat *st) {
    REAL(int, "lstat", const char *, struct stat *);
    int r = real(path, st);
    if (has_ham(path)) note("lstat", path, r);
    return r;
}

EXPORT int fstatat(int dirfd, const char *path, struct stat *st, int flags) {
    REAL(int, "fstatat", int, const char *, struct stat *, int);
    int r = real(dirfd, path, st, flags);
    if (has_ham(path)) note("fstatat", path, r);
    return r;
}

/* A name built at run time may still be found by listing the card's root and comparing. */
EXPORT DIR *opendir(const char *path) {
    REAL(DIR *, "opendir", const char *);
    DIR *d = real(path);
    if (is_storage(path) || has_ham(path)) note("opendir", path, d ? 0 : -1);
    return d;
}

EXPORT int tg_mod_init(const tg_host *host) {
    H = host;
    TG_LOG(H, TG_INFO, "watching lookups of *ham* and storage folder listings (diagnostic, changes nothing)");
    return 0;
}
