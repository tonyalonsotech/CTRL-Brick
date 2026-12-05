/* LOCAL ONLY (tools/build_vst2_windows.sh): forced into every source of the Windows VST2 build (-include). Windows' rename()
 * fails when the target exists; the engine's skin switch (SKIN menu) replaces files with rename(), as POSIX allows. */
#ifndef CTRL_WIN_COMPAT_H
#define CTRL_WIN_COMPAT_H
#define rename ctrl_win_rename
int ctrl_win_rename(const char *from, const char *to);
#endif
