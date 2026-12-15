/*
 * The FCC list: a small popup over the live UI. The joystick chooses, a press takes the choice,
 * says so for a moment and closes; left or the back button closes without a change. The choice goes to the file "mode" in the
 * mod's data folder, where fcc.c sees it.
 *
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "tg_ui.h"
#include "tgc.h"

#define W 760
#define HH 520
#define X ((TG_UI_W - W) / 2)
#define Y ((TG_UI_H - HH) / 2)
#define ROW_H 104

static const struct { const char *value, *label, *detail; } OPT[] = {
    { "On",   "FCC on",  "Full power, all channels" },
    { "Off",  "FCC off", "The country's own limits (CE)" },
    { "Auto", "Auto",    "As the marker file says" },
};
#define N ((int)(sizeof OPT / sizeof OPT[0]))

static void draw(tg_ui *ui, int sel, int current, const char *note) {
    tg_ui_rect(ui, X, Y, W, HH, 28, 0xff0b1315u);
    tg_ui_outline(ui, X, Y, W, HH, 28, 2, 0xff1e3f3du);
    tg_ui_text(ui, TG_FONT_STRONG, X + 36, Y + 26, "FCC switch", 0xff5fd4c4u);
    for (int i = 0; i < N; i++) {
        int y = Y + 96 + i * (ROW_H + 12);
        tg_ui_rect(ui, X + 24, y, W - 48, ROW_H, 18, i == sel ? 0xff1a2f33u : 0xff122226u);
        if (i == sel) tg_ui_outline(ui, X + 24, y, W - 48, ROW_H, 18, 3, 0xff5fd4c4u);
        tg_ui_text(ui, TG_FONT_STRONG, X + 52, y + 8, OPT[i].label, i == current ? 0xff5fd4c4u : 0xffe8f1f1u);
        tg_ui_text(ui, TG_FONT_SMALL, X + 52, y + 62, OPT[i].detail, 0xffa3b5b7u);
        if (i == current) tg_ui_rect(ui, X + W - 84, y + ROW_H / 2 - 10, 20, 20, 10, 0xff5fd4c4u);
    }
    tg_ui_text(ui, TG_FONT_SMALL, X + 36, Y + HH - 62, note ? note : "OK  choose and close   ·   BACK  close", note ? 0xffff6b6bu : 0xffa3b5b7u);
    tg_ui_present(ui);
}

/* What was chosen and what is left to do; closes by itself, or on any button */
static void done(tg_ui *ui, int i) {
    tg_ui_rect(ui, X, Y, W, HH, 28, 0xff0b1315u);
    tg_ui_outline(ui, X, Y, W, HH, 28, 2, 0xff5fd4c4u);
    tg_ui_text(ui, TG_FONT_TITLE, X + 52, Y + 130, OPT[i].label, 0xff5fd4c4u);
    tg_ui_text(ui, TG_FONT_STRONG, X + 52, Y + 240, "Saved", 0xffe8f1f1u);
    tg_ui_text(ui, TG_FONT_SMALL, X + 52, Y + 310, "If the drone is on, turn it off and on again", 0xffa3b5b7u);
    tg_ui_present(ui);
    tg_ui_key(ui, 3500);
}

int main(void) {
    const char *dir = getenv("TG_DATA_DIR");
    char path[TGC_PATH_MAX], b[16] = "";
    if (!dir || !*dir) return 1;
    snprintf(path, sizeof path, "%s/mode", dir);
    if (tgc_read(path, b, sizeof b) <= 0 && tgc_cfg_get("olex_fcc", "mode", b, sizeof b) < 0) b[0] = 0;
    b[strcspn(b, "\r\n")] = 0;
    int current = N - 1;
    for (int i = 0; i < N; i++) if (!strcmp(b, OPT[i].value)) current = i;

    tg_ui *ui = tg_ui_open_popup_at("olex_fcc", X, Y, W, HH);
    if (!ui) return 1;
    tg_ui_key_sounds(ui);
    const char *note = NULL;
    for (int sel = current;;) {
        draw(ui, sel, current, note);
        int k = tg_ui_key(ui, -1);
        if (k == TG_UI_UP) sel = (sel + N - 1) % N;
        else if (k == TG_UI_DOWN) sel = (sel + 1) % N;
        else if (k == TG_UI_BACK || k == TG_UI_LEFT || k == TG_UI_EXIT) break;
        else if (k == TG_UI_OK) {
            if (sel == current && *b) break;
            tgc_mkdirs(dir, 0755);
            if (tgc_write_str(path, OPT[sel].value) == 0) { done(ui, sel); break; }
            tgc_log('E', "olex_fcc", "cannot write %s: %s", path, strerror(errno));
            note = "Not saved";
        }
    }
    tg_ui_close(ui);
    return 0;
}
