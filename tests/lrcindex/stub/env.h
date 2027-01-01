/* GPL-2.0-or-later: what lrc_index.c needs of the firmware */
#ifndef ENV_H
#define ENV_H
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#define HZ 100
#define SHAREDBSS_ATTR
#define UPDATE_TRACE(...) ((void)0)
#define ui_log(a, ...) ((void)sizeof(printf(__VA_ARGS__)))
#define yield() ((void)0)
#define commit_dcache() ((void)0)
static const long current_tick = 0;
struct dirent { char d_name[260]; };
typedef struct { int i; } DIR;
DIR *opendir(const char *p);
struct dirent *readdir(DIR *d);
int closedir(DIR *d);
#endif
