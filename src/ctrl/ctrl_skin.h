/* ctrl_skin.h -- the SKIN menu's file switch (header only; CTRL MixBus 2.2.1's, shared by the CTRL plugins that ship two skins).
 *
 * <dir>/Plugin Skins/<name>/ holds each whole skin (tools/skinset.py builds the folder with the platform's make_skinset.py); the files
 * MPC reads when it loads the plugin are the active skin's TUI.json and Q-Links files, copied up into <dir>/Plugin Skins/, and ui.txt
 * names it (mpc-vst-plugins docs/SKIN_VARIANTS.md). MPC reads a skin only when it loads the plugin: a pick shows once the project is
 * reloaded (found on the device, CTRL MixBus 2.2.2). ui.txt is the truth: the menu's value is read from it when the plugin starts and
 * is never saved in projects or presets. dir: the plugin's folder (vst.json MODULE_SUBDIR), "" = unknown (the switch does nothing).
 * Call from set_param / create only, never from process(): it does file I/O. */
#pragma once
#include <stdio.h>
#include <string.h>
#include <strings.h>

static int ctrl_skin_copy(const char *src, const char *dst)
{
    FILE *in = fopen(src, "rb");
    if (!in) return 0;
    FILE *out = fopen(dst, "wb");
    if (!out) { fclose(in); return 0; }
    char b[8192];
    size_t n;
    int ok = 1;
    while ((n = fread(b, 1, sizeof b, in)) > 0) if (fwrite(b, 1, n, out) != n) { ok = 0; break; }
    if (ferror(in)) ok = 0;
    fclose(in);
    if (fclose(out) != 0) ok = 0;
    return ok;
}

/* make skin k (names[k]) the one MPC reads next: each file via a .tmp and rename(), never a half-written one; 1 = done */
static int ctrl_skin_apply(const char *dir, const char *const *names, int count, int k)
{
    static const char *const FILES[] = { "TUI.json", "Q-Links.json", "Q-Links - 8by1.json" };
    char src[700], dst[700], tmp[720];
    int ok = 0;
    if (!dir || !dir[0] || k < 0 || k >= count) return 0;
    for (size_t f = 0; f < sizeof FILES / sizeof FILES[0]; f++) {
        snprintf(src, sizeof src, "%s/Plugin Skins/%s/%s", dir, names[k], FILES[f]);
        snprintf(dst, sizeof dst, "%s/Plugin Skins/%s", dir, FILES[f]);
        snprintf(tmp, sizeof tmp, "%s.tmp", dst);
        FILE *probe = fopen(src, "rb");
        if (!probe) continue;                                          /* that skin has no such file */
        fclose(probe);
        if (ctrl_skin_copy(src, tmp) && rename(tmp, dst) == 0) ok = 1;
        else { remove(tmp); return 0; }
    }
    if (!ok) return 0;
    snprintf(dst, sizeof dst, "%s/Plugin Skins/ui.txt", dir);
    snprintf(tmp, sizeof tmp, "%s.tmp", dst);
    FILE *f = fopen(tmp, "w");
    if (!f) return 0;
    fprintf(f, "%s\n", names[k]);
    if (fclose(f) != 0 || rename(tmp, dst) != 0) { remove(tmp); return 0; }
    return 1;
}

/* the skin ui.txt names (def when there is none, or it names no skin known) */
static int ctrl_skin_read(const char *dir, const char *const *names, int count, int def)
{
    char path[700], line[64] = "";
    if (!dir || !dir[0]) return def;
    snprintf(path, sizeof path, "%s/Plugin Skins/ui.txt", dir);
    FILE *f = fopen(path, "r");
    if (!f) return def;
    if (!fgets(line, sizeof line, f)) line[0] = 0;
    fclose(f);
    line[strcspn(line, "\r\n")] = 0;
    for (int k = 0; k < count; k++) if (!strcasecmp(line, names[k])) return k;
    return def;
}
