/* LOCAL ONLY: rename() with POSIX's replace-if-there behaviour, for the Windows VST2 build (see win_compat.h) */
#include <windows.h>
#undef rename
int ctrl_win_rename(const char *from, const char *to) {
    return MoveFileExA(from, to, MOVEFILE_REPLACE_EXISTING | MOVEFILE_COPY_ALLOWED) ? 0 : -1;
}
