/* GPL-2.0-or-later */
#include <stdio.h>
#include <string.h>
#include "../../apps/ipodui/lrc_index.c"

static int files, opened, closed, stops;
static DIR dir;
static struct dirent ent;

DIR *opendir(const char *p)
{
    if (strcmp(p, "/Lyrics") || files < 0)
        return NULL;
    opened++;
    dir.i = 0;
    return &dir;
}

/* each song's file, its "._" one, and a text file at the end */
struct dirent *readdir(DIR *d)
{
    int i = d->i++;

    if (i > 2 * files)
        return NULL;
    if (i == 2 * files)
        strcpy(ent.d_name, "Notes.txt");
    else
        snprintf(ent.d_name, sizeof(ent.d_name), "%sArtist %d - Пісня %d.%s",
                 i & 1 ? "" : "._", i / 2, i / 2, i % 3 ? "lrc" : "LRC");
    return &ent;
}

int closedir(DIR *d) { (void)d; closed++; return 0; }
static bool never(void) { return false; }
static bool at_once(void) { stops++; return true; }

static int bad;
#define CHECK(c) do { if (!(c)) { bad = 1; \
    printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

int main(void)
{
    files = 1404;
    CHECK(lrc_index_has("Artist 1 - Пісня 1.lrc") == LRC_LATER);
    lrc_index_service(at_once);
    CHECK(stops == 1 && !lrc_index_ready());
    lrc_index_service(never);
    CHECK(lrc_index_ready() && lrc_n == 1404 && opened == closed);
    for (int i = 0; i < files; i++)
    {
        char n[80];

        snprintf(n, sizeof(n), "ARTIST %d - Пісня %d.lrc", i, i);
        CHECK(lrc_index_has(n) == LRC_YES);
    }
    CHECK(lrc_index_has("Artist 1404 - Пісня 1404.lrc") == LRC_NO);
    CHECK(lrc_index_has("._Artist 1 - Пісня 1.lrc") == LRC_NO);
    CHECK(lrc_index_has("Notes.txt") == LRC_NO);
    opened = 0;
    lrc_index_service(never);
    CHECK(opened == 0);                 /* read once */
    lrc_index_stale();
    files = -1;                         /* no folder */
    lrc_index_service(never);
    CHECK(lrc_index_ready()
          && lrc_index_has("Artist 1 - Пісня 1.lrc") == LRC_NO);
    lrc_index_stale();
    files = LRC_MAX + 1;
    lrc_index_service(never);
    CHECK(lrc_index_has("Artist 7 - Пісня 7.lrc") == LRC_YES);
    CHECK(lrc_index_has("Nobody.lrc") == LRC_LOOK);
    puts(bad ? "lrcindex: FAILED" : "lrcindex: all passed");
    return bad;
}
