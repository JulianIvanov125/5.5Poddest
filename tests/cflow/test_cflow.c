/* Host tests of apps/ipodui/cflow_draw.c (tests/cflow/run.sh) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cflow_draw.h"

static int bad;
#define CHECK(c, ...) do { if (!(c)) { bad++; printf("FAIL %d: ", __LINE__); \
    printf(__VA_ARGS__); printf("\n"); } } while (0)

static np_px art[142 * 142], comp[NP_COMPOSED_W * NP_COMPOSED_H];
static np_px tex[9][CF_TEX_PX], fb[CF_W * (CF_H + 2)], tmp[CF_STRIP * CF_H];

static int diff(np_px a, np_px b)
{
    int r = abs((a >> 11) - (b >> 11));
    int g = abs(((a >> 5) & 63) - ((b >> 5) & 63)) / 2;
    int c = abs((a & 31) - (b & 31));

    r = r > g ? r : g;
    return r > c ? r : c;
}

/* a soft picture with a frame, another tint for every k */
static np_px paint(int k, int x, int y, int n)
{
    if (x < n / 16 || y < n / 16 || x >= n - n / 16 || y >= n - n / 16)
        return NP_RGB(40 * (k % 6), 200 - 20 * k, 60 + 20 * k);
    return NP_RGB(x * 255 / n, y * 255 / n, 25 * k);
}

static void cover(int k, np_px bg)
{
    struct np_canvas cv;
    int x, y;

    for (y = 0; y < 142; y++)
        for (x = 0; x < 142; x++)
            art[y * 142 + x] = paint(k, x, y, 142);
    for (x = 0; x < NP_COMPOSED_W * NP_COMPOSED_H; x++)
        comp[x] = bg;
    np_comp_canvas(&cv, comp);
    np_art_render(&cv, art, 142, 142, bg);
    cf_tex_composed(tex[k], comp);
}

static void ppm(const char *dir, const char *name)
{
    char path[512];
    FILE *f;
    int i;

    if (!dir)
        return;
    snprintf(path, sizeof(path), "%s/%s.ppm", dir, name);
    f = fopen(path, "wb");
    fprintf(f, "P6 %d %d 255\n", CF_W, CF_H);
    for (i = 0; i < CF_W * CF_H; i++)
    {
        np_px p = fb[CF_W + i];

        fputc((p >> 11) * 255 / 31, f);
        fputc(((p >> 5) & 63) * 255 / 63, f);
        fputc((p & 31) * 255 / 31, f);
    }
    fclose(f);
}

static int scene(int pos, int spin, np_px bg, bool smooth)
{
    struct cf_slide s[9];
    int d, n = 0, at = (pos + CF_ONE / 2) / CF_ONE;

    for (d = 0; d <= CF_SIDE; d++)
    {
        int near = pos >= at * CF_ONE ? 1 : -1, k = at + d * near;

        if (k >= 0 && k < 9 && cf_place(&s[n], tex[k], k * CF_ONE - pos,
                                        d ? 0 : spin))
            n++;
        k = at - d * near;
        if (d && k >= 0 && k < 9 && cf_place(&s[n], tex[k],
                                             k * CF_ONE - pos, 0))
            n++;
    }
    for (d = 0; d < CF_W * (CF_H + 2); d++)
        fb[d] = 0x1234;
    cf_draw(fb + CF_W, CF_W, 0, CF_W, s, n, bg, smooth, tmp);
    for (d = 0; d < CF_W; d++)
        CHECK(fb[d] == 0x1234 && fb[CF_W * (CF_H + 1) + d] == 0x1234,
              "drawn outside the scene at %d", d);
    return n;
}

int main(int c, char **v)
{
    const char *dir = c > 1 ? v[1] : NULL;
    np_px bg = NP_WHITE;
    int k, x, y, sum = 0, worst = 0, pos, last;

    for (k = 0; k < 9; k++)
        cover(k, bg);

    /* a cover taken back from the slant looks as it did */
    for (x = 12; x < CF_TEX - 12; x++)
        for (y = 12; y < CF_TEX - 12; y++)
        {
            int e = diff(tex[4][x * CF_TEX + y], paint(4, x, y, CF_TEX));

            sum += e;
            worst = e > worst ? e : worst;
        }
    CHECK(worst <= 2, "unslanted: %d steps off, %d in all", worst, sum);
    CHECK(diff(tex[4][0], paint(4, 0, 0, 128)) <= 1, "its corner");
    CHECK(diff(tex[4][CF_TEX_PX - 1], paint(4, 0, 0, 128)) <= 1, "its end");

    /* the front cover stands flat, pixel for pixel, at rest */
    scene(4 * CF_ONE, 0, bg, true);
    for (x = 0; x < CF_TEX; x++)
        for (y = 0; y < CF_TEX; y++)
            if (fb[(1 + CF_FLOOR - CF_TEX + y) * CF_W + CF_W / 2 - 64 + x]
                != tex[4][x * CF_TEX + y])
                worst = 99;
    CHECK(worst < 99, "the front cover is not itself");
    CHECK(fb[CF_W + 5] == bg, "the ground above");
    /* and the picture is the same both ways round */
    for (y = 20; y < CF_FLOOR; y += 7)
        for (x = 0; x < 90; x += 3)
            CHECK((fb[(1 + y) * CF_W + x] == bg)
                  == (fb[(1 + y) * CF_W + CF_W - 1 - x] == bg),
                  "uneven at %d,%d", x, y);
    ppm(dir, "rest");
    scene(4 * CF_ONE, 0, bg, false);
    ppm(dir, "plain");
    /* every place on the way, both ends of the list, every spin */
    for (pos = 0; pos <= 8 * CF_ONE; pos += 37)
        CHECK(scene(pos, 0, bg, pos & 1) >= 5, "covers at %d", pos);
    scene(4 * CF_ONE + CF_ONE / 3, 0, bg, true);
    ppm(dir, "third");
    for (k = 0; k <= CF_ONE; k += 16)
        scene(4 * CF_ONE, k, bg, false);
    scene(4 * CF_ONE, CF_ONE / 2, bg, true);
    ppm(dir, "spin");
    for (k = 0; k < 9; k++)
    {
        cover(k, NP_WHITE);
        np_comp_ground(comp, 0);
        cf_tex_composed(tex[k], comp);
    }
    scene(4 * CF_ONE, 0, 0, true);
    ppm(dir, "dark");

    /* a wide plain picture keeps its shape */
    for (k = 0; k < 100 * 50; k++)
        art[k] = 0xf800;
    cf_tex_plain(tex[0], art, 100, 50, bg);
    CHECK(tex[0][64 * CF_TEX + 20] == bg && tex[0][64 * CF_TEX + 64] == 0xf800
          && tex[0][64 * CF_TEX + 108] == bg && tex[0][64] == 0xf800, "wide");

    /* the glide arrives, both ways, never past the end */
    for (k = 0; k < 2; k++)
    {
        int to = k ? 0 : 7 * CF_ONE, n = 0;

        for (pos = 7 * CF_ONE - to; pos != to && n < 200; n++)
        {
            last = pos;
            pos = cf_glide(pos, to, 33);
            CHECK(k ? pos < last && pos >= 0 : pos > last && pos <= to,
                  "glide %d -> %d", last, pos);
        }
        CHECK(n > 5 && n < 40, "glide: %d frames", n);
    }
    printf("cflow: %d failure(s)\n", bad);
    return bad != 0;
}
