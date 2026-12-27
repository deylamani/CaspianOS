#pragma once
#include <stdint.h>
#define FS_OK            0
#define FS_ERR_NODISK   -1
#define FS_ERR_NOFS     -2
#define FS_ERR_NOTFOUND -3
#define FS_ERR_FULL     -4
#define FS_ERR_SPACE    -5
#define FS_ERR_IO       -6
#define FS_ERR_BADNAME  -7
#define FS_ERR_TOOBIG   -8
#define FS_ERR_EXISTS   -9
#define FS_MIN_FORMAT_SECTORS 64u
#define FS_MAX_FILE     (1u << 20)      /* 1 MiB per file for now */
int  fs_mount(void);                    /* FS_OK, FS_ERR_NODISK or FS_ERR_NOFS (unformatted) */
int  fs_format(void);
int  fs_mounted(void);
int  fs_write(const char *name, const void *data, uint32_t size);   /* create or replace */
int  fs_read(const char *name, void *buf, uint32_t max, uint32_t *size_out);
int  fs_size(const char *name, uint32_t *size_out);
int  fs_delete(const char *name);
int  fs_rename(const char *from, const char *to);
int  fs_nth(int n, const char **name, uint32_t *size);              /* nth file, 0 if it exists */
void fs_stats(uint32_t *files, uint32_t *data_sectors, uint32_t *free_sectors);
const char *fs_strerror(int rc);
