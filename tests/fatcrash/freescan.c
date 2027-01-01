/***************************************************************************
 *              __________                   __    __________
 *   Open       \______   \_______    ____  |  | __\______   \  ____  ___  ___
 *   Source      |     ___/\_  __ \  /  _ \ |  |/ / |    |  _/ /  _ \ \  \/  /
 *   Player      |    |     |  | \/ (  <_> )|    <  |    |   \(  <_> ) >    <
 *   Firmware    |____|     |__|     \____/ |__|_ \ |______  / \____/ /__/\_ \
 *                                               \/        \/               \/
 *
 * Custom firmware for the iPod Video, 5th generation (5G and 5.5G).
 * Not affiliated with or endorsed by Apple Inc.
 *
 * Copyright (C) 2026 prokopto-dev
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This software is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY
 * KIND, either express or implied.
 *
 ****************************************************************************/

/* tests/fatcrash/freescan.c: the search for a free cluster on a disk whose
 * next-free hint points at a long stretch of used clusters (what a computer
 * leaves in FSInfo).  Counts the storage commands, and checks that the
 * cluster found is free in the disk cache's view and not only on the disk:
 * a cluster freed or taken in the cache but not written yet, a full disk, a
 * failing run read, and random tables against a plain search.  Then seeks in
 * long files in many pieces: few reads, and always the right place.  fat.c is
 * included, so its own functions are called.  "freescan: PASS" / "FAIL";
 * built with FAT_NO_RUN_SEARCH it must fail (run.sh's control).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "fat.c"

#define CLUSTERS 1000000ul              /* FAT: 7813 sectors */
#define FATSZ    ((CLUSTERS + 2 + 127) / 128)
#define RSVD     32
static uint32_t *fat;                   /* the disk's copy */
static long cmds, fail_big;
static int bad;
#define CHAIN_MIN_READS 32              /* a walk fat_seek() does plainly */

int storage_flush(void) { return 0; }
int storage_read_sectors(unsigned long start, int count, void *buf)
{
    cmds++;
    if (count > 1 && fail_big)
        return -1;
    for (int i = 0; i < count; i++, start++)
    {
        void *to = (char *)buf + i * 512;
        if (start >= RSVD && start < RSVD + FATSZ)
            memcpy(to, fat + (start - RSVD) * 128, 512);
        else
            memset(to, 0, 512);
    }
    return 0;
}
int storage_write_sectors(unsigned long start, int count, const void *buf)
{
    for (int i = 0; i < count; i++, start++)
        if (start >= RSVD && start < RSVD + FATSZ)
            memcpy(fat + (start - RSVD) * 128, (char *)buf + i * 512, 512);
    return 0;
}

/* what the rest of fat.c links against; none of it runs here */
void panicf(const char *fmt, ...) { puts(fmt); exit(3); }
unsigned char *utf8encode(unsigned long ucs, unsigned char *utf8)
{ *utf8++ = (unsigned char)ucs; return utf8; }
const unsigned char *utf8decode(const unsigned char *utf8, ucschar_t *ucs)
{ *ucs = *utf8; return utf8 + 1; }
unsigned long utf16len_utf8(const unsigned char *utf8)
{ return strlen((const char *)utf8); }
struct tm *get_time(void) { static struct tm t; return &t; }
void dostime_localtime(time_t t, uint16_t *d, uint16_t *tm)
{ (void)t; *d = *tm = 0; }

static struct bpb *b;

static void setup(unsigned long used_to, unsigned long hint)
{
    cache_discard(IF_MV(b));
    memset(b, 0, sizeof(*b));
    b->bpb_bytspersec = 512;
    b->bpb_secperclus = 8;
    b->fatsize = b->bpb_fatsz32 = FATSZ;
    b->bpb_numfats = 1;
    b->fatrgnstart = RSVD;
    b->fatrgnend = RSVD + FATSZ;
    b->firstdatasector = RSVD + FATSZ;
    b->dataclusters = CLUSTERS;
    b->totalsectors = RSVD + FATSZ + CLUSTERS * 8;
    b->bpb_fsinfo = 1;
    b->mounted = true;
    b->fsinfo.nextfree = hint;
    b->fsinfo.freecount = 1000;
    memset(fat, 0, FATSZ * 512);
    for (unsigned long c = 0; c < used_to; c++)
        fat[c] = 0x0fffffff;
    cmds = 0;
    fail_big = 0;
}

static void check(const char *what, unsigned long got, unsigned long want,
                  long most)
{
    bool ok = got == want && cmds <= most;
    printf("%s: cluster %lu (want %lu), %ld reads (at most %ld) %s\n", what,
           got, want, cmds, most, ok ? "ok" : "FAIL");
    bad += !ok;
}

static unsigned long find(unsigned long from)
{
    dc_lock_cache();
    unsigned long c = find_free_cluster32(b, from);
    dc_unlock_cache();
    return c;
}

/* Seeks in files written in many pieces: every step of the chain is in
 * another FAT sector.  The place found is checked against the chain as it
 * was made, and the storage commands are counted. */
#define PIECES 3000
static long at[2][PIECES + 2];

static long seek_to(struct fat_filestr *fs, unsigned long num)
{
    return fat_seek(fs, num * b->bpb_secperclus + 1) == 0 ? fs->lastcluster
                                                          : -1;
}

static void chain_make(int f, long n)
{
    for (long i = 0; i < n; i++)
        fat[at[f][i]] = i + 1 < n ? (uint32_t)at[f][i + 1] : 0x0fffffff;
}

static void chain_seeks(void)
{
    struct fat_file file[2];
    struct fat_filestr fs[2];
    long most = 0, wrong = 0;

    setup(2, 2);
    memset(file, 0, sizeof(file));
    for (int f = 0; f < 2; f++)
    {
        for (long i = 0; i < PIECES + 2; i++)
            at[f][i] = 200 + f * 7 + ((i * 1009) % 7000) * 128;
        chain_make(f, PIECES);
        file[f].firstcluster = at[f][0];
        memset(&fs[f], 0, sizeof(fs[f]));
        fs[f].fatfilep = &file[f];
    }
    cmds = 0;
    bool ok = seek_to(&fs[0], PIECES - 1) == at[0][PIECES - 1]
              && seek_to(&fs[1], PIECES - 1) == at[1][PIECES - 1];
    printf("first seeks: %ld reads\n", cmds);
    for (int t = 0; t < 4000; t++)
    {
        int f = rand() & 1;
        long n = rand() % PIECES;

        if (rand() & 1)
            fs[f].clusternum = 0, fs[f].lastcluster = 0;    /* an open */
        cmds = 0;
        wrong += seek_to(&fs[f], n) != at[f][n];
        most = MAX(most, cmds);
    }
    ok = ok && !wrong && most <= 2 * CHAIN_MIN_READS;
    printf("seeks: %ld wrong, %ld reads at most %s\n", wrong, most,
           ok ? "ok" : "FAIL");
    bad += !ok;

    /* past the end, then the file grows by two pieces */
    ok = fat_seek(&fs[0], PIECES * 8 + 1) == FAT_SEEK_EOF;
    update_fat_entry32(b, at[0][PIECES], 0x0fffffff);
    update_fat_entry32(b, at[0][PIECES - 1], at[0][PIECES]);
    ok = ok && seek_to(&fs[0], PIECES) == at[0][PIECES];

    /* cut in the middle, then other pieces added: the old ones are gone */
    ok = ok && seek_to(&fs[0], 999) == at[0][999]
         && fat_truncate(&fs[0]) > 0
         && fat_seek(&fs[0], 1000 * 8 + 1) == FAT_SEEK_EOF;
    for (long i = 1000; i < 1100; i++)
    {
        long c = 200 + 31 + i * 128;

        update_fat_entry32(b, c, 0x0fffffff);
        update_fat_entry32(b, at[0][i - 1], c);
        at[0][i] = c;
    }
    for (long i = 1099; i > 900; i--)
    {
        memset(&fs[0], 0, sizeof(fs[0]));
        fs[0].fatfilep = &file[0];
        ok = ok && seek_to(&fs[0], i) == at[0][i];
    }
    ok = ok && seek_to(&fs[1], 2500) == at[1][2500];

    /* removed, and another file on the same first cluster */
    free_cluster_chain(b, at[0][0]);
    for (long i = 1; i < 500; i++)
        at[0][i] = 200 + 57 + i * 128;
    for (long i = 0; i < 500; i++)
        update_fat_entry32(b, at[0][i], i < 499 ? at[0][i + 1] : 0x0fffffff);
    memset(&fs[0], 0, sizeof(fs[0]));
    fs[0].fatfilep = &file[0];
    ok = ok && seek_to(&fs[0], 480) == at[0][480];
    printf("grown, cut, removed: %s\n", ok ? "ok" : "FAIL");
    bad += !ok;
}

int main(void)
{
    fat = malloc(FATSZ * 512);
    b = &fat_bpbs[0];
    dc_init();

    setup(900000, 2);
    check("low hint", find(2), 900000, FATSZ / 32 + 8);
    cmds = 0;
    check("the next one", find(b->fsinfo.nextfree), 900000, 1);

    setup(5, 5);
    check("good hint", find(5), 5, 1);

    setup(900000, 950000);              /* wraps past the end */
    for (unsigned long c = 949888; c < CLUSTERS + 2; c++)
        fat[c] = 0x0fffffff;
    check("wrap", find(950000), 900000, FATSZ / 32 + 12);

    setup(CLUSTERS + 2, 2);
    check("full", find(2), 0, 2 * FATSZ);

    setup(CLUSTERS + 2, 2);             /* freed, still in the cache only */
    update_fat_entry32(b, 700000, 0);
    check("freed in the cache", find(2), 700000, 2 * FATSZ);

    setup(900000, 2);                   /* taken, still in the cache only */
    for (unsigned long c = 900000; c < 900300; c++)
        update_fat_entry32(b, c, 0x0fffffff);
    check("taken in the cache", find(2), 900300, FATSZ / 32 + 24);

    setup(900000, 2);
    fail_big = 1;
    check("run reads fail", find(2), 900000, FATSZ + 8);

#ifdef FAT_RUN_SEARCH
    {
        unsigned long pos = 0, from = 0;
        long calls = 0, most = 0;
        int rc;

        setup(900000, 2);
        do {
            long c0 = cmds;
            rc = fat_warm_free(&pos, &from);
            calls++;
            most = MAX(most, cmds - c0);
        } while (rc > 0);
        printf("warm: rc=%d calls=%ld hint=%lu\n", rc, calls,
               b->fsinfo.nextfree);
        bad += rc != 0 || most != 1;
        cmds = 0;
        check("after the warm-up", find(b->fsinfo.nextfree), 900000, 3);

        setup(900000, 2);               /* an allocation in between */
        pos = 0;
        fat_warm_free(&pos, &from);
        b->fsinfo.nextfree = 950000;
        rc = fat_warm_free(&pos, &from);
        bad += rc != 0 || b->fsinfo.nextfree != 950000;

        setup(CLUSTERS + 2, 2);         /* nothing free: the hint stays */
        for (pos = 0; (rc = fat_warm_free(&pos, &from)) > 0; )
            ;
        bad += rc != 0 && b->fsinfo.nextfree != 2;

        setup(2, 0xffffffff);           /* no hint at all */
        pos = 0;
        bad += fat_warm_free(&pos, &from) != -1;
    }
#endif

    srand(1);
    for (int t = 0; t < 60; t++)
    {
        unsigned long start, want = 0;

        setup(CLUSTERS + 2, 2);
        for (int k = rand() % 6; k > 0; k--)
        {
            unsigned long c = 2 + (unsigned long)rand() % CLUSTERS;
            if (rand() & 1)
                fat[c] = 0;
            else
                update_fat_entry32(b, c, 0);
        }
        start = 2 + (unsigned long)rand() % CLUSTERS;
        unsigned long c = find(start);
        /* free in the cache's view, or none is free at all */
        for (unsigned long k = 2; k < CLUSTERS + 2 && !want; k++)
            if (!fat[k])
                want = k;
        if (c)
        {
            dc_lock_cache();
            uint32_t *sec = cache_sector(b, RSVD + c / 128);
            if (sec[c % 128] & 0x0fffffff)
                bad++, printf("random %d: cluster %lu is used FAIL\n", t, c);
            dc_unlock_cache();
        }
        else if (want)
            bad++, printf("random %d: %lu is free, not found FAIL\n", t,
                          want);
    }
    chain_seeks();
    printf("freescan: %s\n", bad ? "FAIL" : "PASS");
    return bad ? 1 : 0;
}
