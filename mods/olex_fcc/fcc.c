/*
 * olex_fcc — turn FCC mode on and off from the goggles' menu (More > tinkerglass > Mods >
 * FCC switch), without touching any file of DJI's.
 *
 * Each time the drone links, dji_glasses (libapp_util.so, HdvtManager::configHamFrequency, fw
 * 01.00.1600) looks for the marker file ham_cfg_support on the card and in /factory_data and sends
 * the answer, 1 or 0, to the radio and the drone. This mod answers those two lookups:
 *   On    both are there
 *   Off   neither is there
 *   Auto  the real answer (the default)
 * The marker files themselves are never created, changed or removed. The choice is the file "mode"
 * in the mod's data folder, written by the list in picker.c.
 *
 * DJI's function ORs every lookup into what it found before: once the marker was there, it sends 1
 * until dji_glasses starts anew (read in the disassembly; the log of the test that failed shows 1
 * sent after a lookup answered with no). So while the choice is no, the 1 in its message is
 * made a 0, and so is what it tells the UI. Only a 1 is ever turned into a 0, never the reverse.
 *
 * FCC power exceeds CE limits: use it only where local radio rules allow.
 *
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "tg.h"
#include "tg_status.h"

TG_MOD("olex_fcc");

#define EXPORT __attribute__((visibility("default")))
#define MARK_CARD    "/mnt/media_rw/sdcard0/ham_cfg_support"
#define MARK_FACTORY "/factory_data/ham_cfg_support"
#define MAX_LINES 400              /* logged per session */

/* The message: command set 9, command 0x76 (set parameter), then the parameter's number and its value */
#define SET_VT    0x09
#define CMD_PARAM 0x76
#define PARAM_HAM 0xf001

enum { MODE_AUTO, MODE_OFF, MODE_ON };
static const char *const NAMES[] = { "auto", "off", "on" };

static const tg_host *H;           /* NULL before init: the hooks only pass through */
static atomic_int g_mode = MODE_AUTO;
static atomic_int g_lines;
static char g_status[256];         /* run/olex_fcc/status */

#define SAY(...) do { if (atomic_fetch_add(&g_lines, 1) < MAX_LINES) TG_LOG(H, TG_INFO, __VA_ARGS__); } while (0)

/* ---- the two lookups ---- */

static int real_access(const char *path, int amode) {
    static int (*real)(const char *, int);
    if (!real) real = (int (*)(const char *, int))dlsym(RTLD_NEXT, "access");
    return real(path, amode);
}

static int is_marker(const char *p) {
    return p && (!strcmp(p, MARK_CARD) || !strcmp(p, MARK_FACTORY));
}

/* 1 when answered here (*ret set), 0 to ask the real function */
static int answer(const char *path, int *ret) {
    if (!H || !is_marker(path)) return 0;
    int mode = atomic_load(&g_mode);
    SAY("lookup %s: %s", path, NAMES[mode]);
    if (mode == MODE_AUTO) return 0;
    *ret = mode == MODE_ON ? 0 : -1;
    if (mode == MODE_OFF) errno = ENOENT;
    return 1;
}

EXPORT int access(const char *path, int amode) {
    int r;
    return answer(path, &r) ? r : real_access(path, amode);
}

EXPORT int faccessat(int dirfd, const char *path, int amode, int flags) {
    static int (*real)(int, const char *, int, int);
    int r;
    if (answer(path, &r)) return r;
    if (!real) real = (int (*)(int, const char *, int, int))dlsym(RTLD_NEXT, "faccessat");
    return real(dirfd, path, amode, flags);
}

/* ---- what DJI's function sends ---- */

static int wants_fcc(void) {
    int mode = atomic_load(&g_mode);
    if (mode != MODE_AUTO) return mode == MODE_ON;
    return real_access(MARK_CARD, F_OK) == 0 || real_access(MARK_FACTORY, F_OK) == 0;
}

/* utilSendEventSync(unsigned char host, unsigned char, unsigned char set, unsigned char cmd, void *data,
 * unsigned len, void *ack, unsigned *ack_len, unsigned char, unsigned timeout) */
EXPORT int _Z17utilSendEventSynchhhhPvjS_Pjhj(uint8_t host, uint8_t index, uint8_t set, uint8_t cmd, void *data, uint32_t len,
                                             void *ack, uint32_t *ack_len, uint8_t tries, uint32_t timeout) {
    static int (*real)(uint8_t, uint8_t, uint8_t, uint8_t, void *, uint32_t, void *, uint32_t *, uint8_t, uint32_t);
    if (!real) *(void **)&real = dlsym(RTLD_NEXT, "_Z17utilSendEventSynchhhhPvjS_Pjhj");
    if (!real) return -1;
    int ham = -1;
    uint16_t param;
    if (H && set == SET_VT && cmd == CMD_PARAM && data && len >= 3 && (memcpy(&param, data, 2), param == PARAM_HAM)) {
        uint8_t *value = (uint8_t *)data + 2;
        ham = *value;
        if (ham == 1 && !wants_fcc()) *value = 0;
        SAY("to %d: FCC %d%s", host, *value, *value != ham ? " (the stock UI still had 1)" : "");
    }
    int r = real(host, index, set, cmd, data, len, ack, ack_len, tries, timeout);
    if (ham >= 0) SAY("to %d: result %d, answer %d", host, r, ack ? *(uint8_t *)ack : -1);
    return r;
}

/* what the UI shows of it */
EXPORT int DeviceVTAbilityHAMEnabled_Push(int on) {
    static int (*real)(int);
    if (!real) *(void **)&real = dlsym(RTLD_NEXT, "DeviceVTAbilityHAMEnabled_Push");
    return real ? real(on && H && !wants_fcc() ? 0 : on) : 0;
}

/* ---- the choice ---- */

static int mode_load(void) {
    char p[256], b[16] = "";
    if (H->path(TG_PATH_KIND_DATA, NULL, p, sizeof p - 8) > 0) {
        strcat(p, "/mode");
        int fd = open(p, O_RDONLY | O_CLOEXEC);
        ssize_t n = fd >= 0 ? read(fd, b, sizeof b - 1) : 0;
        if (fd >= 0) close(fd);
        b[n > 0 ? n : 0] = 0;
        b[strcspn(b, "\r\n")] = 0;
    }
    if (!*b && H->cfg_get(NULL, "mode", b, sizeof b) <= 0) return MODE_AUTO;    /* the setting of 0.3.0 */
    return !strcmp(b, "On") ? MODE_ON : !strcmp(b, "Off") ? MODE_OFF : MODE_AUTO;
}

static void status_write(void) {
    int mode = atomic_load(&g_mode);
    char text[384];
    int n = tg_status_self(text, sizeof text);
    if (!*g_status || n < 0 || (size_t)n >= sizeof text) return;
    snprintf(text + n, sizeof text - n, "tone=%s\nvalue=FCC %s\ndetail=%s\n",
             mode == MODE_ON ? "green" : mode == MODE_OFF ? "grey" : "blue", NAMES[mode],
             mode == MODE_AUTO ? "Follows the marker file" : "Applies when the drone reconnects");
    if (tg_status_store(g_status, text) < 0) TG_LOG(H, TG_WARN, "cannot write %s", g_status);
}

/* on the loader's watcher thread */
EXPORT void tg_mod_changed(int what) {
    (void)what;
    int mode = mode_load();
    if (atomic_exchange(&g_mode, mode) == mode) return;
    TG_LOG(H, TG_INFO, "switched to %s", NAMES[mode]);
    status_write();
}

EXPORT int tg_mod_init(const tg_host *host) {
    char dir[200];
    H = host;
    if (H->path(TG_PATH_KIND_RUN, NULL, dir, sizeof dir) > 0)
        snprintf(g_status, sizeof g_status, "%s/" TG_HOME_STATUS, dir);
    atomic_store(&g_mode, mode_load());
    status_write();
    if (!dlsym(RTLD_NEXT, "_Z17utilSendEventSynchhhhPvjS_Pjhj"))
        TG_LOG(H, TG_WARN, "DJI's send function is not there: Off after On needs a goggles restart");
    TG_LOG(H, TG_INFO, "ready, FCC %s", NAMES[atomic_load(&g_mode)]);
    return 0;
}
