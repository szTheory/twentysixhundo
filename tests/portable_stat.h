#ifndef TWX_PORTABLE_STAT_H
#define TWX_PORTABLE_STAT_H

/* Phase 51 portability guard for the test drivers.
 *
 * The title replay driver and title image admission are compiled on the
 * Windows MSYS2 UCRT64/MinGW lane, whose <sys/stat.h> has no lstat or
 * S_ISLNK. These helpers keep the POSIX admission rule exactly as it was (a
 * symlink is refused and only a real regular file or real directory is
 * admitted) while giving Windows a stat-based branch with the same
 * regular/directory predicates.
 *
 * On POSIX the branch uses lstat plus the symlink refusal. On _WIN32 the
 * branch uses stat with the same regular-file and directory predicates; the
 * symlink test is deliberately absent because symlink admission is a POSIX
 * filesystem concern. This is a test-driver portability guard, not an
 * emulation change (gap-closure decision D-02). */

#include <stdbool.h>
#include <sys/stat.h>

#if defined(_WIN32)

static inline int twx_stat_nofollow(const char *path, struct stat *info)
{
    return stat(path, info);
}

static inline bool twx_stat_is_regular_file(const struct stat *info)
{
    return S_ISREG(info->st_mode) != 0;
}

static inline bool twx_stat_is_directory(const struct stat *info)
{
    return S_ISDIR(info->st_mode) != 0;
}

#else

static inline int twx_stat_nofollow(const char *path, struct stat *info)
{
    return lstat(path, info);
}

static inline bool twx_stat_is_regular_file(const struct stat *info)
{
    return !S_ISLNK(info->st_mode) && S_ISREG(info->st_mode);
}

static inline bool twx_stat_is_directory(const struct stat *info)
{
    return !S_ISLNK(info->st_mode) && S_ISDIR(info->st_mode);
}

#endif

#endif /* TWX_PORTABLE_STAT_H */
